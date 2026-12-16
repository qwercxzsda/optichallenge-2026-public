# Native solver

This directory contains the pybind11 extension that executes the performance-critical construction, ALNS, schedule-compression, NFP, collision-mask, and crane-order phases.
The main [algorithm description](../../../../ALGORITHM.md) explains the search ideas.
The repository-level [implementation details](../../../../IMPLEMENTATION_DETAILS.md) explain the optimized representations, kernels, examples, trade-offs, and benchmark evidence.

## Runtime boundary

One `NativeProblem` owns one immutable native problem and makes one pybind11 call per solve.
The runtime pipeline is:

1. Python parses the JSON instance and computes exact orientation AABBs.
1. Python uses Shapely to intersect polygon layers with horizontal strips, using at most four workers.
1. C++ canonicalizes the raw strip intervals into slab layers and repeated-geometry groups.
1. C++ eagerly builds every canonical cross-block NFP table with up to four OpenMP workers.
1. C++ builds the configured greedy starts in sequential portfolio order, runs ALNS, applies the production schedule-compression policy, and returns the best complete incumbent.
1. Python independently rebuilds the incumbent's absolute polygons, validates every spatial and crane relation, topologically orders the resulting event DAGs, and serializes the final operation dictionary.
1. If that independent check rejects the incumbent, Python returns a globally serial placement fallback instead of emitting an unchecked solution.

No Python object is touched while native search runs, so the solve releases the GIL for the entire native phase.
The production path does not copy NFP tables or collision masks back to Python.

## Source layout

| Path                    | Ownership                                                                                                          |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------ |
| `solver.py`             | Production native facade and extension loading.                                                                    |
| `payload.py`            | Python/native problem, parameter, result, and diagnostics conversion.                                              |
| `testing.py`            | Differential-test facade over native debug bindings.                                                               |
| `cpp/core/`             | Stable domain types, solver parameters, diagnostics, and generic dense storage.                                    |
| `cpp/geometry/`         | Slab canonicalization, eager packed NFP construction, immutable pair lookup, and packed word readers.              |
| `cpp/search/collision/` | Entry-event enumeration, temporal transition schedules, collision-mask orchestration, and fused row kernels.       |
| `cpp/search/insertion/` | Block and candidate ordering, forced placement, candidate-task execution, and free-position cursors.               |
| `cpp/search/operators/` | Search-operator definitions plus initial, repair, and destroy portfolio construction and selection.                |
| `cpp/search/`           | Scoring, crane checks, greedy orchestration, schedule compression, and ALNS.                                       |
| `cpp/graph/`            | Generic directed-graph reachability and cycle detection.                                                           |
| `cpp/python/`           | Production input conversion, output conversion, the immutable `SolverProblem` facade, and module registration.     |
| `cpp/testing/`          | Test-only access adapters, synthetic graph/cursor helpers, Python test conversion, and debug binding registration. |
| `cpp/native_solver.cpp` | High-level native pipeline orchestration.                                                                          |
| `cmake/`                | Compiler options, developer targets, submission configuration, and linkage verification.                           |

The layout follows ownership instead of execution order.
For example, generic reachability is in `graph/`, while the interpretation of NFP bits as Entry or Exit crane edges remains in `search/crane_order.*`.
Within search, `greedy_search.*` owns initial-portfolio and repair orchestration, while `insertion/block_inserter.*` owns block insertion and candidate-task execution.

## Design contracts

### Core types

`Problem` owns parsed bays, blocks, orientations, and slab geometry and is read-only after construction.
`Placement` is the complete seven-field spatial and temporal decision.
Python and C++ each use a `SolverParams` type; the native copy contains only values consumed by C++.
The `initial_portfolio` setting alone selects `single` or `diverse` initial construction, independently of the ALNS iteration stopping rule.
The `nfp_threads` setting controls both Python slab preprocessing and the later native NFP batch, while `repair_threads` controls bay-orientation candidate tasks during initial construction and ALNS repair.
Destroy selection dispatches once per ALNS iteration through an exhaustive criterion switch.
Each criterion's scoring loop remains a statically bound helper without virtual or function-pointer dispatch.

### Cache and workspace lifetimes

One `NfpCache` belongs to one native solve and eagerly owns every canonical cross-block relation table.
`NfpRelation`, `NfpWordReader`, and prepared collision sources are non-owning views whose cache must outlive them.
Packed NFP domains expand their pairwise AABB displacement limits by `GEOMETRY_EPS`, while bay-containment domains remain exact.
This deliberately treats numerical boundary contact conservatively because the external Shapely checker rejects every positive intersection area, including floating-point slivers.
The exhaustive problem-40 block-84/block-270 audit represented 44,393,608 absolute placement pairs and checked 162,932 bay-specific relative states after this padding.
It found no Shapely-positive/native-zero states and no reverse-relation mismatches.
Initial construction and ALNS repair use one candidate task engine.
One shared `BlockInserter` receives `repair_threads` explicitly and owns that many candidate workspaces.
The same inserter owns one reusable temporal marker-and-successor workspace.
Schedule construction is serial before candidate tasks begin, so this workspace needs no synchronization and every completed schedule owns its event and action storage.
Solver statistics report dense-successor, sparse-fallback, and wide-horizon-fallback schedule counts separately.
Every non-copyable `CandidateWorkspace` owns a reusable collision mask and its bound statistics object, and workspace structural counters are reduced after each task region.
Each orientation task reserves its `phi_num` candidate limit once and reuses that capacity across temporal events.
Each mask is constructed without a domain and receives its task-specific containment domain when `CollisionMask::build` starts.
No worker-local clocks are sampled; `phi_seconds` records outer candidate-generation wall time.
Every orientation task owns a simple lazy crane-reachability cache; no cache synchronization is required.
The production collision-mask API accepts only validated temporal events; arbitrary windows and decoded counters exist only through `cpp/testing/` accessors.

### Graph representation

`ReachabilityMatrix` is a generic self-inclusive bit matrix with an explicit acyclic flag and words-per-row layout.
Crane-order code composes that graph primitive with placements, AABBs, and Entry or Exit relation semantics.

### Concurrency and SIMD

Python slab preprocessing and eager native NFP construction are sequential threaded phases controlled by `nfp_threads`, whose public default is four workers.
NFP construction uses one OpenMP work-sharing loop with dynamic chunks of 64 tables.
Each worker builds privately and publishes exactly one preassigned cache slot, while byte counts use an integer reduction.
The loop barrier completes every table before the initial search and ALNS receive an immutable cache.
Initial construction executes the enabled greedy operators sequentially in portfolio order through one reusable `BlockInserter`.
Each initial start and ALNS repair filters empty containment domains before entering one OpenMP region per inserted block and executes the selected bay-orientation pairs with up to four workers.
Each worker thread uses its own `CandidateWorkspace`; task results are stored separately and merged in original pair order.
An atomic earliest zero-wait index is the only shared mutable task control.
Workers return placements and deterministic score components without random state.
Serial selection combines those components after the ordered merge and draws repair-score noise from the solver's seeded random stream.
No greedy-search deadline check occurs during preprocessing, initial construction, or repair; ALNS checks its deadline only before admitting an iteration.
The hot row kernels still use compiler vector types for NEON, AVX2, and AVX-512 where available.
OpenMP discovery, linkage, local runtime configuration, and submission packaging support both threaded phases.

### Test surface

Production classes expose production methods only.
Friend access is confined to narrow test adapters, and all Python-visible debug names begin with `_debug_`.
Test sources are linked into local and submission builds so differential behavior is identical across artifacts.

## CMake organization

CMake configures the build graph, and Ninja compiles and links it.
The important files are:

- `CMakeLists.txt` selects C++20, lists translation units, creates `_solver_cpp`, links OpenMP, and applies the modules below.
- `CMakePresets.json` defines macOS release, macOS sanitizer, and Ubuntu submission configurations.
- `cmake/CompilerOptions.cmake` owns warnings, sanitizers, vectorization reports, and full LTO.
- `cmake/DeveloperTools.cmake` creates `format`, `format-check`, `tidy`, and `check` targets.
- `cmake/RunClangTidy.cmake` runs clang-tidy against the generated compilation database.
- `cmake/SubmissionBuild.cmake` validates Linux, x86-64, the requested CPU target, and the system compiler, then bundles `libgomp.so.1` beside the extension.
- `cmake/VerifySubmission.cmake` checks the `$ORIGIN` run path, bundled OpenMP resolution, missing shared libraries, and build-environment leakage.

Generated Ninja files and compiler caches live under `build/<preset>/` and are disposable.
The extension is written into the native Python package so `solver.py` can import it without installation.

## Build environment

For local use, the [public quick start](../../../../README.md#quick-start) builds and runs with a single environment.
The separate environments described below reproduce the development setup. Create the runtime with `conda env create -n ogc2026 -f environment.yml` from the repository root.


Compiler tools belong in `ogc2026-cpp-build`, while solver execution uses `ogc2026`.
Create or update the build environment from the repository root:

```sh
conda env create -f ogc2026/cpp_build_env.yml
conda env update -n ogc2026-cpp-build -f ogc2026/cpp_build_env.yml --prune
```

The update command is only needed for an existing environment.
The build requires Python 3.12 and pybind11 3.0.3 or newer because the runtime uses NumPy 2.
The build environment also supplies LLVM `libomp` for AppleClang, which does not ship its own OpenMP runtime.

## Local macOS builds

Configure and build the optimized local extension:
Pass `--parallel` without a numeric limit on every build command so CMake uses all available local cores.

```sh
cd ogc2026/baseline/src/native
conda run -n ogc2026-cpp-build cmake --preset mac-local
conda run -n ogc2026-cpp-build cmake --build --preset mac-local --parallel
```

The release preset uses the Apple system compiler, LLVM `libomp` from `ogc2026-cpp-build`, and full LTO.
Hot structural counters inside per-word and per-cursor loops are compiled out, while phase timings remain available.
The pybind11 target uses `NO_EXTRAS`, so optimization and stripping choices remain under project control.

Build the separate ASan/UBSan configuration when changing memory ownership, packed indexing, or cursor logic:

```sh
conda run -n ogc2026-cpp-build cmake --preset mac-asan
conda run -n ogc2026-cpp-build cmake --build --preset mac-asan --parallel
```

The sanitizer preset disables LTO and enables hot diagnostics for regression tests.

## Ubuntu submission build

Build the submission extension inside Ubuntu 24.04 x86-64.
The documented evaluator uses an AMD Ryzen Threadripper PRO 9955WX, so the preset selects GCC 14, `-march=znver5`, `-fipa-pta`, and full GCC LTO.
Do not use `-march=native` in an emulated or different build host.

Install the required system tools in the container:

```sh
apt-get update
apt-get install -y --no-install-recommends g++-14 binutils libgomp1
```

Create the runtime and build conda environments from their checked-in files.
Configure with the Python executable from the runtime `ogc2026` environment:

```sh
cd ogc2026/baseline/src/native
conda run -n ogc2026-cpp-build cmake --preset linux-submission \
  -DPython_EXECUTABLE=/opt/conda/envs/ogc2026/bin/python
conda run -n ogc2026-cpp-build cmake --build --preset linux-submission --parallel
```

The submission build copies the resolved GCC OpenMP runtime to `libgomp.so.1` beside the extension and sets the extension run path to `$ORIGIN`.
The verification step checks `ldd` and `readelf`, requires the bundled runtime to resolve, rejects missing libraries, and rejects conda build-prefix leakage from both files.
Include both `src/native/_solver_cpp*.so` and `src/native/libgomp.so.1` in the submission archive and test those exact artifacts in the runtime environment.

Useful manual checks are:

```sh
ldd _solver_cpp*.so
ldd libgomp.so.1
readelf -d _solver_cpp*.so | grep -E 'NEEDED|RPATH|RUNPATH'
```

## Formatting and linting

The repository `.clang-format` and `.clang-tidy` files are canonical.
Enabled clang-tidy diagnostics are treated as errors and cover static analysis, bug-prone constructs, API consistency, exception safety, include cycles, readability, and selected performance regressions.
After configuring `mac-local`, run:

```sh
conda run -n ogc2026-cpp-build cmake --build --preset mac-format --parallel
conda run -n ogc2026-cpp-build cmake --build --preset mac-check --parallel
```

`mac-format` rewrites every `.cpp` and `.hpp` below `cpp`.
`mac-check` verifies formatting and runs one clang-tidy process per available build job with the real compilation database.

## Tests and smoke checks

Run `make data` from the repository root first to fetch the organizer checker and public datasets. Then run the complete Python suite from the baseline directory.

```sh
cd ogc2026/baseline
conda run -n ogc2026 python -m unittest discover -s src/tests -t .
```

The suite includes scalar NFP and objective oracles, reversed-relation checks, arbitrary-window collision-mask rebuilds, temporal replay equivalence, schedule-compression invariants, cursor ordering, crane-cycle queries, search determinism, exact final-output validation, and integration tests.

Run a short end-to-end smoke problem from the repository root after rebuilding:

```sh
conda run -n ogc2026 python ogc2026/run.py \
  --prob-dir stage1_problems --problems prob_1.json \
  --workers 1 \
  --nfp-threads 1 \
  --max-alns-iterations 10
```

Use `utils.py` only at the external feasibility boundary, never inside solver logic.
Multi-problem benchmarks use an explicit `spawn` process context and execute at most one native solve in each worker process, so OpenMP and allocator state are not reused across jobs.

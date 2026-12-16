# Shipyard Block Scheduling

**Expert Optimizer Award** · **5th of 39** on the final leaderboard · LG CNS Optimization Grand Challenge 2026

We built a C++20 and Python solver that decides **where** to assemble each ship block, **when** to bring it into a bay, and **in what order** a crane can move the blocks. It combines packed collision tables, graph reachability, and adaptive large neighborhood search (ALNS).

[Problem and results](docs/challenge.md) · [Technical report](reports/technical-report.pdf) · [Final presentation](reports/final-presentation.pdf) · [Team talk](https://www.youtube.com/watch?v=QAZSHMwtN04) · [Algorithm notes](ALGORITHM.md)

<p align="center">
  <img src="docs/figures/slabs.png" width="720" alt="Two polygon layers sliced into horizontal strips. Their horizontal endpoints define forbidden relative displacements." />
</p>

Instead of intersecting polygons at every candidate position, we slice the layers into horizontal strips. Comparing two strips gives a whole interval of forbidden offsets at once. [See the C++ kernel](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp).

## Competition results

Team **최적화야호** received the **Expert Optimizer** award and KRW 10,000,000. The competition drew [958 registered teams from 55 countries](https://lg.co.kr/media/release/30584).

| Stage | Team result | Official record |
| --- | --- | --- |
| Preliminary | 12th of 408 ranked teams · 2,389 points | [Preliminary leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-results.md#full-team-ranking) |
| Final | 5th of 39 ranked teams · 277 points on eight hidden instances | [Final leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking) |
| Award | Expert Optimizer | [Awards and presentations](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-ranking.md#final-results) |

**Implementation lead** — Jeongho Son (손정호) led the native search engine, collision masks, no-fit polygon kernels, pybind11 integration, benchmark infrastructure, build, tuning, and performance analysis.

**Algorithm design lead** — 석민철 led the mathematical formulation, greedy and ALNS design, and MIP experiments. See [slides 37–38](reports/final-presentation.pdf#page=37) for the team's contributions and use of development tools.

## Quick start

The example runs locally without competition data, a GPU, or a commercial optimizer. It needs **Python 3.12**, a **C++20** compiler with **OpenMP**, CMake, Ninja, and Make. Run the commands from the repository root.

```sh
git clone https://github.com/qwercxzsda/optichallenge-2026-public.git
cd optichallenge-2026-public
```

### macOS

Install Xcode Command Line Tools and Conda or Miniforge. The environment supplies LLVM OpenMP for Apple Clang.

```sh
conda env create -f environment.yml
conda activate ogc-public
make demo
```

### Ubuntu 24.04

```sh
sudo apt-get update
sudo apt-get install -y build-essential python3.12-dev python3.12-venv
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
make demo
```

### What to expect

`make demo` compiles the native extension and solves [a two-bay example](examples/harbor.json) using one thread, seed 2026, and 250 ALNS iterations. In our macOS run the objective fell from **140 to 40**. The example uses synthetic data. Different C++ standard libraries and repair timings can change the trajectory, even with a fixed seed. The official leaderboard uses a different points system.

```text
harbor_16 | 16 blocks | 250 iterations
Objective: 140 -> 40
Verified schedule. See output/solution.json and output/placements.csv.
```

The JSON records all 32 ordered entry and exit operations. The CSV lists each block’s bay, orientation, coordinates and time window. Both are regenerated locally. To limit compiler memory on smaller machines, run `make demo JOBS=2`.

## Tests and real instances

| Command | What it does |
| --- | --- |
| `make build` | Build the native module for the active Python interpreter. |
| `make demo` | Build, solve, validate and export the bundled schedule. |
| `make data` | Download the official checker and 94 public problem instances with SHA-256 verification. |
| `make test` | Build, prepare data, validate the demo with the official checker, then run the 111 original tests. |
| `make benchmark` | Build and run a 10-iteration check on preliminary training instance 1. Write `output/benchmark.json`. |

The last three commands use the [organizer's public downloads](https://github.com/ogchallenge/ogc/blob/main/2026/release_versions.json) on the first run. Subsequent runs reuse verified archives. The test suite deliberately injects an invalid incumbent in one test to check the fallback, so an error log mentioning `injected invalid incumbent` is expected. The final test status should be `OK`.

For a custom run after `make data`, choose a problem directory and file:

```sh
python ogc2026/run.py --prob-dir stage2_problems --problems prob_1.json \
  --workers 1 --nfp-threads 2 --repair-threads 2 \
  --max-alns-iterations 100 --seed 2026 --json-output output/final-train-1.json
```

See [data, time limits and reproducibility](docs/running.md) for the original entry point, time-budgeted runs and the evaluator-specific Linux build.

## How the solver works

![Team presentation showing the greedy constructor and the destroy, repair and acceptance loop](docs/figures/alns.png)

1. **Reuse geometry.** The search revisits pairs of irregular blocks at many coordinates. Their interaction depends on relative displacement. [Horizontal slabs](ogc2026/baseline/src/geometry/slabs.py) bound the layer polygons, and [packed no-fit polygon tables](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) encode the two directions of crane obstruction.
2. **Reuse work over time.** Entry and exit events change which blocks are present. [Temporal schedules and collision masks](ogc2026/baseline/src/native/cpp/search/collision/) update affected positions across orientations without rescanning the entire bay.
3. **Check crane order.** Simultaneous moves impose precedence constraints. A cached [reachability graph](ogc2026/baseline/src/native/cpp/graph/directed_graph.cpp) lets [cycle checks](ogc2026/baseline/src/native/cpp/search/crane_order.cpp) reject insertions that would make the operation order impossible.
4. **Search and verify.** A portfolio of greedy starts feeds [ALNS](ogc2026/baseline/src/native/cpp/search/alns.cpp). Python then checks the exact polygon geometry and constructs a [feasible operation order](ogc2026/baseline/src/solution/validation.py).

## Experimental evidence

<p align="center">
  <img src="docs/figures/time-budget.png" width="680" alt="Objective gap to the 480-second run for eight problems at 60, 180 and 480 seconds." />
</p>

In the team's time-budget study, the mean objective gap to the 480-second reference narrowed as the search ran longer. Gray lines trace individual problems. The black line shows the mean with one standard deviation. [See the original figures and timings](reports/README.md#presentation-figures).

In the [technical report](reports/technical-report.pdf), six preliminary training instances were run with the same 270-second budget. A later offline version reduced the geometric mean objective by **10.23%** relative to the preliminary submission. [All milestones](reports/benchmarks/milestone_summary.csv) include a version with a lower mean still.

| Component measurement | Result | Scope |
| --- | --- | --- |
| [Collision-table construction](reports/benchmarks/01_slab_nfp/) | 2,407–12,769× speedup | Six selected block pairs vs. vectorized Shapely, excluding slab preprocessing |
| [Geometry accuracy](reports/benchmarks/01_slab_nfp/benchmark_results.csv) | 0 missed collisions, 56 conservative false positives | 15,410 relative offsets, including 7,045 reference collisions |
| [Temporal replay](reports/benchmarks/04_temporal_replay/) | 2.04× geometric mean speedup | Schedule construction plus replay compared with rescanning placements |

These are historical measurements. [Benchmark notes](reports/README.md) explain each baseline, its limitations, and how the report version differs from this snapshot.

## Repository guide

| Start here | Contents |
| --- | --- |
| [Problem and leaderboard](docs/challenge.md) | Constraints, objective, official rankings and source links |
| [Extended algorithm notes](ALGORITHM.md) | Original solver README, including notation, derivations and implementation notes |
| [Greedy and ALNS](GREEDY_ALNS.md) · [Tuning](ALNS_TUNING.md) | Operators, acceptance rules and benchmark history |
| [Kernel details](IMPLEMENTATION_DETAILS.md) · [Native build](ogc2026/baseline/src/native/README.md) | Data layouts, C++ ownership, profiling and advanced builds |
| [Entry point](ogc2026/baseline/myalgorithm.py) · [Python API](ogc2026/baseline/src/solver.py) · [Tests](ogc2026/baseline/src/tests/) | Solver interface, orchestration and differential tests |
| [Reports](reports/README.md) | Team report, final slides, raw measurements and official archive |

The solver is a source snapshot of the team's `main` commit `25478eb1196406c27612973160d45ff8bc9d6d35`. For portability, the test-only bindings identify libstdc++ and the destroy-selection regression test checks the corresponding reference stream. The search algorithm is unchanged. The [organizer's preliminary code archive](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-algorithms.md) preserves a separate, earlier submission.

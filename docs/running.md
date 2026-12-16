# Running the solver

The public build uses Python 3.12, C++20, OpenMP, Make, CMake and Ninja. It loads the native extension directly from the source tree. The small examples require no external instances, GPU or commercial optimizer.

## Installation

```sh
git clone https://github.com/qwercxzsda/optichallenge-2026-public.git
cd optichallenge-2026-public
```

### macOS

Install Xcode Command Line Tools and Conda or Miniforge, then create the environment with LLVM OpenMP.

```sh
conda env create -f environment.yml
conda activate ogc-public
make demo
make crane
```

### Ubuntu 24.04

```sh
sudo apt-get update
sudo apt-get install -y build-essential python3.12-dev python3.12-venv
python3.12 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
make demo
make crane
```

Keep the environment active and run the remaining commands from the repository root.

## Small example

```sh
make demo
```

[harbor.json](../examples/harbor.json) is a synthetic scheduling problem with two bays, sixteen single-layer blocks and two orientations per block. The demo validates the placements and writes a competition-format operation log to `output/solution.json`. Open `output/placements.csv` to inspect the location and time window of each block. IDs start at zero. Each run replaces these two output files.

The default uses seed 2026, one thread and 250 ALNS iterations. A reference macOS run reduced the objective from 140 to 40. Repair timings and the C++ standard library can change the trajectory. Try `make demo JOBS=2` to limit compiler memory.

After `make data`, the same script can export a solution for an official input.

```sh
python examples/demo.py stage1_problems/prob_1.json --iterations 10 --check
```

## Geometry examples

`make crane` exercises the native two-bit lookup, the count mask and the independent polygon validator. [The script](../examples/crane_order.py) tests five layouts against 13 time windows apiece, followed by a three-block cycle. With equal stays, code 1 produces entry order BA and exit order AB. Code 2 does the reverse.

```sh
make crane
make check-geometry
make benchmark-geometry
```

The last two targets prepare the public data. `make check-geometry` checks 29,545 training offsets and writes `output/relations.csv`. `make benchmark-geometry` times three builds each with one and four threads on all eight released final tests and writes `output/geometry.csv`. Large runs can use several GiB of memory. [Run a single case](../reports/benchmarks/09_final_geometry/README.md) or [compare construction to a 60-second search](../reports/benchmarks/08_search/README.md).

## Official instances

```sh
make data
make test
make benchmark
```

[fetch_data.py](../tools/fetch_data.py) downloads pinned archives, checks SHA-256 digests, and extracts the official inputs, checker and greedy reference implementation. It refuses to replace a different existing file. If a cached ZIP fails verification, move it aside before retrying. Downloaded data, the organizer checker, compiled modules and logs are excluded from version control.

| Directory | Contents |
| --- | --- |
| `stage1_problems/` | 40 preliminary training problems |
| `stage1_exercise_problems/` | Local copies of the first 20 preliminary problems for the runner's default path |
| `stage1_test_problems/` | Six preliminary test problems released after evaluation |
| `stage2_problems/` | 40 final training problems |
| `stage2_test_problems/` | Eight final test problems released after evaluation |
| `ogc2026/baseline/baseline_greedy.py` | The unchanged organizer baseline used by `make compare-baseline` |
| `ogc2026/baseline/utils.py` | The unchanged organizer checker from the [starter kit](https://github.com/ogchallenge/ogc/blob/main/2026/baselines/ogc2026_baseline.zip) |

`make test` checks both examples with the organizer's validator and runs the 111 original tests. The suite inserts a bad incumbent on purpose to check the fallback. An `injected invalid incumbent` log line is expected. Look for a final `OK`.

`make benchmark` runs ten iterations on Stage 1 training problem 1 and writes `output/benchmark.json`.

The [official release manifest](https://github.com/ogchallenge/ogc/blob/main/2026/release_versions.json) covers the instance archives. The runner, full tests, geometry timing script and examples with `--check` use the organizer checker. The solver has its own final validation pass.

## Comparing algorithms

`make compare-demo` runs the official starter and both of our variants on the small synthetic example. It downloads only the starter archive and writes `output/baseline-demo.csv`. On this tiny case search can cost more CPU time than the original greedy algorithm, even when the resulting schedule costs less.

`make compare-baseline` runs the organizer's greedy solver, our construction without search and our solver with 2,000 ALNS iterations. It uses one worker per solve. The default comparison covers final cases 3 and 6. The starter can take tens of minutes per case. For a single case after `make build data`, run `python tools/compare_baseline.py --cases 4`. The [comparison protocol](../reports/benchmarks/10_baseline/) covers the stopping rules and the data in `output/baseline.csv`.

`make benchmark-solve` measures the separate effect of one versus four workers in our solver. It holds the number of iterations fixed and disables timing-based weight updates. It writes `output/solve-times.csv`. See the [thread comparison](../reports/benchmarks/09_final_geometry/README.md#time-the-complete-solver).

## Fixed work or a time budget

Supply `--max-alns-iterations` for fixed work. Zero runs construction without ALNS. The elapsed-time limit does not stop fixed-iteration mode.

```sh
python ogc2026/run.py --prob-dir stage1_problems --problems prob_1.json \
  --workers 1 --nfp-threads 1 --repair-threads 1 --max-alns-iterations 10 \
  --json-output output/benchmark.json
```

For timed search, omit the iteration flag. The supplied budget includes Python slab creation, native cache construction and initial schedules. The last admitted iteration runs to completion. Parsing, final compression, validation and serialization can extend the measured wall time.

```sh
python ogc2026/run.py --prob-dir stage2_test_problems --problems prob_1.json \
  --workers 1 --nfp-threads 2 --repair-threads 2 --alns-timelimit 30 \
  --json-output output/timed.json
```

The runner prints feasibility, objective components, timings and counters. Its JSON file contains benchmark metrics. To obtain the actual ordered moves, use the demo or the Python entry point. For all controls, run `python ogc2026/run.py --help`. Larger instances can require substantial memory. Reduce `--workers` before changing search parameters.

## Original competition entry point

The [competition wrapper](../ogc2026/baseline/myalgorithm.py) derives its policy from instance features and the supplied limit. It reserves five seconds for returning the answer. The benchmark runner exposes individual parameters and can therefore choose a different policy.

```sh
PYTHONPATH=ogc2026/baseline python - <<'PY'
import json
from pathlib import Path
from myalgorithm import algorithm
from utils import check_feasibility

problem = json.loads(Path("examples/harbor.json").read_text())
solution = algorithm(problem, timelimit=6.0)
check = check_feasibility(problem, solution)
assert check["feasible"], check
Path("output").mkdir(exist_ok=True)
Path("output/entrypoint.json").write_text(json.dumps(solution, indent=2))
print(check["objective"])
PY
```

## Comparing runs

A fixed iteration count controls the number of ALNS steps. Individual iterations can take different amounts of work. Standard C++ permits different shuffle and bounded-integer sampling implementations. With the same seed, Apple's libc++ and GNU libstdc++ can therefore select different neighborhoods. The regression test checks exact block IDs and the next random draw for each library. The production solver still uses the original random-number engine.

Operator rewards can also depend on measured repair time. Use the same compiler, standard library, thread counts and instance when comparing results. To isolate throughput, set `--operator-reaction 0` and `--temperature-fraction 0` as described in the [implementation notes](../IMPLEMENTATION_DETAILS.md#reproducing-a-controlled-comparison).

## Build details

- Use Python 3.12. For separate build and runtime environments, activate the build environment and pass absolute paths with `make demo BUILD_PYTHON=/path/to/build/python PYTHON=/path/to/runtime/python`. Both interpreters must use the same Python ABI.
- On macOS, CMake looks for OpenMP headers and libraries under the activated Conda environment. Check that Xcode Command Line Tools are available and `CONDA_PREFIX` points to the intended environment.
- After switching compilers, environments or architectures, use a fresh build directory, for example `make demo BUILD_DIR=build/other`. The extension in the native package must be rebuilt for the new environment.
- The [native documentation](../ogc2026/baseline/src/native/README.md) covers sanitizers, profiling and the specialized Ubuntu submission preset. That preset targets the contest's Zen 5 evaluator. The ordinary Linux quick start uses the portable release configuration.

## Source snapshot

The team implementation came from `main` at `25478eb1196406c27612973160d45ff8bc9d6d35`. The public package adds build helpers, examples, the verified downloader, documentation and benchmark checks. The test-only bindings identify libstdc++ so the destroy-selection regression test can check the corresponding random stream. The solver itself retains its original selection, scoring and feasibility rules.

[Official preliminary archive](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-algorithms.md) · [Native implementation details](../IMPLEMENTATION_DETAILS.md) · [Greedy and ALNS reference](../GREEDY_ALNS.md) · [Tuning history](../ALNS_TUNING.md)

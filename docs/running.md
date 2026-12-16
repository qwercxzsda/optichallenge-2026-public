# Running the solver

Use the [quick start](../README.md#quick-start) first. The standard build targets the local CPU and loads the compiled extension from the source tree. Run the commands below from the repository root with the same Python environment active.

## Small example

```sh
make demo
```

[harbor.json](../examples/harbor.json) is a synthetic scheduling problem with two bays, sixteen single-layer blocks and two orientations per block. The demo validates the placements and writes a competition-format operation log to `output/solution.json`. Open `output/placements.csv` to inspect the location and time window of each block. IDs start at zero. Each run replaces these two output files.

After `make data`, the same script can export a solution for an official input. For example:

```sh
python examples/demo.py stage1_problems/prob_1.json --iterations 10 --check
```

## Official instances

```sh
make data
make test
make benchmark
```

[fetch_data.py](../tools/fetch_data.py) downloads pinned archives, checks SHA-256 digests, and extracts only the expected files. It refuses to replace a different existing file. If a cached ZIP fails verification, move it aside before retrying. Downloaded data, the organizer checker, compiled modules and logs are excluded from version control.

| Directory | Contents |
| --- | --- |
| `stage1_problems/` | 40 preliminary training problems |
| `stage1_exercise_problems/` | Local copies of the first 20 preliminary problems for the runner's default path |
| `stage1_test_problems/` | Six preliminary test problems released after evaluation |
| `stage2_problems/` | 40 final training problems |
| `stage2_test_problems/` | Eight final test problems released after evaluation |
| `ogc2026/baseline/utils.py` | The unchanged organizer checker from the [starter kit](https://github.com/ogchallenge/ogc/blob/main/2026/baselines/ogc2026_baseline.zip) |

The [official release manifest](https://github.com/ogchallenge/ogc/blob/main/2026/release_versions.json) covers the instance archives. Only the benchmark runner, full tests and demo's optional `--check` use the organizer checker. The solver has its own final validation pass.

## Fixed work or a time budget

Supply `--max-alns-iterations` for fixed work. Zero runs construction without ALNS. The elapsed-time limit does not stop fixed-iteration mode.

```sh
python ogc2026/run.py --prob-dir stage1_problems --problems prob_1.json \
  --workers 1 --nfp-threads 1 --repair-threads 1 --max-alns-iterations 10 \
  --json-output output/benchmark.json
```

For timed search, omit the iteration flag. Specify the budget in seconds. Setup and final validation can add wall-clock overhead.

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

Fixed iterations control the amount of work. Standard C++ permits different shuffle and bounded-integer sampling implementations. With the same seed, Apple's libc++ and GNU libstdc++ can therefore select different neighborhoods. The regression test checks exact block IDs and the next random draw for each library. The production solver still uses the original random-number engine.

Operator rewards can also depend on measured repair time. Use the same compiler, standard library, thread counts and instance when comparing results. To isolate throughput, set `--operator-reaction 0` and `--temperature-fraction 0` as described in the [implementation notes](../IMPLEMENTATION_DETAILS.md#reproducing-a-controlled-comparison).

## Build details

- Use Python 3.12. For separate build and runtime environments, activate the build environment and pass absolute paths with `make demo BUILD_PYTHON=/path/to/build/python PYTHON=/path/to/runtime/python`. Both interpreters must use the same Python ABI.
- On macOS, CMake looks for OpenMP headers and libraries under the activated Conda environment. Check that Xcode Command Line Tools are available and `CONDA_PREFIX` points to the intended environment.
- After switching compilers, environments or architectures, use a fresh build directory, for example `make demo BUILD_DIR=build/other`. The extension in the native package must be rebuilt for the new environment.
- The original [native documentation](../ogc2026/baseline/src/native/README.md) covers sanitizers, profiling and the specialized Ubuntu submission preset. That preset targets the contest's Zen 5 evaluator. The ordinary Linux quick start uses the portable release configuration.

# Shipyard Block Scheduling

**[5th of 39 teams on the final leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking)** · [**Expert Optimizer Award**](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-ranking.md#final-results)

LG CNS Optimization Grand Challenge 2026 · **KRW 10,000,000** (about [**US$7,546**](https://www.federalreserve.gov/releases/h10/20261214/) at the December 11, 2026 rate)

We built a C++20 and Python solver that decides **where** to assemble each ship block, **when** to bring it into a bay, and **in what order** a crane can move the blocks. Two blocks can fit together and still trap one another under the crane.

[Problem and results](docs/challenge.md) · [Technical report](reports/technical-report.pdf) · [Final presentation](reports/final-presentation.pdf) · [Team talk](https://www.youtube.com/watch?v=QAZSHMwtN04) · [Algorithm notes](ALGORITHM.md) · [Illustrated guide](docs/walkthrough.md)

<p align="center">
  <img src="docs/figures/slabs.png" width="720" alt="Two polygon layers sliced into horizontal strips. The endpoints determine which shifts can cause an obstruction." />
</p>

Our main contribution is the [**C++ geometry engine**](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp). It compares whole strips at once and saves the results in lookup tables. The search can then test new positions and schedules without repeating the polygon intersections.

## Competition results

Team **최적화야호** received the Expert Optimizer Award. The competition drew [958 registered teams from 55 countries](https://lg.co.kr/media/release/30584).

| Stage | Team result | Official record |
| --- | --- | --- |
| Preliminary | 12th of 408 ranked teams · 2,389 points | [Preliminary leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-results.md#full-team-ranking) |
| Final | 5th of 39 ranked teams · 277 points on eight hidden instances | [Final leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking) |
| Award | Expert Optimizer | [Awards and presentations](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-ranking.md#final-results) |

**Implementation lead** — Jeongho Son (손정호) led development of the C++ geometry and search engine, collision masks, pybind11 integration, benchmarks, build and tuning.

**Algorithm design lead** — 석민철 led the mathematical formulation, greedy construction, adaptive large neighborhood search (ALNS) design and MIP experiments. See [slides 37–38](reports/final-presentation.pdf#page=37) for the team's contributions and use of development tools.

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
| `make data` | Download the official starter code and 94 public instances with SHA-256 verification. |
| `make test` | Build, prepare data, validate the demo with the official checker, then run the 111 original tests. |
| `make benchmark` | Build and run a 10-iteration check on preliminary training instance 1. Write `output/benchmark.json`. |

The last three commands use the [organizer's public downloads](https://github.com/ogchallenge/ogc/blob/main/2026/release_versions.json) on the first run. Subsequent runs reuse verified archives. The test suite deliberately injects an invalid incumbent in one test to check the fallback, so an error log mentioning `injected invalid incumbent` is expected. The final test status should be `OK`.

After `make data`, you can run a specific case with the following command.

```sh
python ogc2026/run.py --prob-dir stage2_problems --problems prob_1.json \
  --workers 1 --nfp-threads 2 --repair-threads 2 \
  --max-alns-iterations 100 --seed 2026 --json-output output/final-train-1.json
```

See [data, time limits and reproducibility](docs/running.md) for the original entry point, time-budgeted runs and the evaluator-specific Linux build.

## How the solver works

[Follow the algorithm in pictures](docs/walkthrough.md) · [Read the mathematical derivations](ALGORITHM.md)

1. **Reuse geometry.** The [packed no-fit polygon tables](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) encode the crane constraints for each relative position. Code `0` is clear. Codes `1` and `2` each block one direction. Only `3` blocks both.
2. **Reuse work over time.** Entry and exit events change which blocks are present. [Temporal schedules and collision masks](ogc2026/baseline/src/native/cpp/search/collision/) update affected positions across orientations without rescanning the entire bay.
3. **Check crane order.** Simultaneous moves impose precedence constraints. A cached [reachability graph](ogc2026/baseline/src/native/cpp/graph/directed_graph.cpp) lets [cycle checks](ogc2026/baseline/src/native/cpp/search/crane_order.cpp) reject insertions that would make the operation order impossible.
4. **Search and verify.** A portfolio of greedy starts feeds [ALNS](ogc2026/baseline/src/native/cpp/search/alns.cpp). Python then checks the exact polygon geometry and constructs a [feasible operation order](ogc2026/baseline/src/solution/validation.py).

## Experimental evidence

The organizer’s greedy baseline tests crane paths for individual placements. Our solver reuses the C++ geometry tables and updates 64 positions at a time. The [benchmark notes](reports/README.md) compare the methods, report the cost of each step and link to the measurements.

<details>
<summary>Two short speedup comparisons</summary>

<p align="center">
  <img src="docs/tables/kernel-costs.png" width="695" alt="Individual operations on six training cases. C++ strip processing sped up selected table construction 11,164 times, packed counters 2.64 times and event replay 2.11 times." />
</p>

<p align="center">
  <img src="docs/tables/baseline.png" width="695" alt="Two single-worker examples. Compared with the organizer's greedy solver, 2,000 search steps gave a 33.39-fold speedup on final case 3 and a 38.61-fold speedup on case 6." />
</p>

The first comparison measures individual operations. The second shows complete solver calls for two cases. [Inputs and stopping rules](reports/benchmarks/10_baseline/)

</details>

## Repository guide

| Start here | Contents |
| --- | --- |
| [Problem and leaderboard](docs/challenge.md) | Constraints, objective, official rankings and source links |
| [Algorithm notes](ALGORITHM.md) · [Illustrated guide](docs/walkthrough.md) | Mathematical model, derivations and worked examples |
| [Greedy and ALNS](GREEDY_ALNS.md) · [Tuning](ALNS_TUNING.md) | Operators, acceptance rules and benchmark history |
| [Kernel details](IMPLEMENTATION_DETAILS.md) · [Native build](ogc2026/baseline/src/native/README.md) | Data layouts, C++ ownership, profiling and advanced builds |
| [Entry point](ogc2026/baseline/myalgorithm.py) · [Python API](ogc2026/baseline/src/solver.py) · [Tests](ogc2026/baseline/src/tests/) | Solver interface, orchestration and differential tests |
| [Reports](reports/README.md) | Team report, final slides, raw measurements and official archive |

The solver is a source snapshot of the team's `main` commit `25478eb1196406c27612973160d45ff8bc9d6d35`. For portability, the test-only bindings identify libstdc++ and the destroy-selection regression test checks the corresponding reference stream. The search algorithm is unchanged. The [organizer's preliminary code archive](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-algorithms.md) preserves a separate, earlier submission.

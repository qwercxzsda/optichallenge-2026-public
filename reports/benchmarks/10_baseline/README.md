# Comparing the organizer's baseline with our solver

[Results by method](comparison.csv) · [Benchmark script](../../../tools/compare_baseline.py) · [Official starter kit](https://github.com/ogchallenge/ogc/blob/ab5e576bc1470d29b18807a5c17474620cf25256/2026/baselines/ogc2026_baseline.zip)

These are two local examples on the released final problems **F3** (250 blocks) and **F6** (300 blocks). They were the first two cases to complete in a larger run that was stopped early. The comparison covers only those two cases. The official leaderboard used separate time limits and machines.

## Methods

1. **Organizer’s greedy solver.** The unmodified `baseline_greedy.py` places blocks by earliest due date. It tries positions based on the bay walls and the edges of existing bounding boxes, checks individual crane paths and repairs violations. The driver allows it to finish its normal repair loop by passing `math.inf` as the time limit. The built-in limit of ten repair passes remains.
2. **Our construction.** The solver precomputes obstruction tables, updates packed blocker counts and checks crane order during insertion. It selects the best of eight greedy starts, compresses the schedule and validates it.
3. **Our construction plus search.** The same settings allow 2,000 ALNS iterations between construction and final compression. Both of our methods use seed 2026, repair noise 10 and one worker. The search retains adaptive operator weighting.

## Measurement

Each method ran once on each problem on an Apple M2 Max. Up to three different problems ran concurrently. Each method used one worker. The table reports process CPU time for the complete algorithm call. The CSV also records wall time. File reads, JSON loading and the common external check are outside the timer. Each method's own preprocessing, construction and internal validation are inside it.

All six returned schedules passed the organizer's `check_feasibility`. Speedup is baseline CPU time divided by our CPU time. Objective reduction is one minus our objective divided by the baseline objective. Our solver changes both placement choices and the search itself, so the speedup cannot be attributed to the C++ kernel alone. [Individual operations](../07_stage2_training/) have their own measurements.

## Reproduction

From the repository root, after [installing the dependencies](../../../docs/running.md#installation), run

```sh
make build data
python tools/compare_baseline.py --cases 3 6 --verbose
```

The starter can take tens of minutes per case. The script writes `output/baseline.csv`. For a quick check on the synthetic 16-block example, run `make compare-demo`. It writes `output/baseline-demo.csv`. Timing, platform and adaptation can change the results.

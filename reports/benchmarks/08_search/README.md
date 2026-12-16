# Matched schedule experiments

These files accompany the team's September 2026 experiments. The solver source was `25478eb`. The study used a fixed configuration called C. It kept the default portfolios, eight starts, four NFP threads and four repair threads, with `repair_noise_weight=10` and final-only schedule compression. Configuration C keeps the same operator menu across problems. The operator weights still adapt within each run.

## Construction and search

[quality.csv](quality.csv) contains paired results on six released preliminary tests (S1) and eight Stage 2 training cases (S2). Each pair uses seed 2026 and the same input weights. The construction run stops after the initial portfolio and final compression. The search run uses the full supplied budget including setup and initial construction. The original measurements used an Apple M2 Max with two problems running at a time.

Run the first pair from the repository root after building the solver and preparing the data.

```sh
make build data
python ogc2026/run.py --prob-dir stage1_test_problems --problems prob_1.json \
  --workers 1 --seed 2026 --alns-timelimit 60 \
  --config-grid reports/benchmarks/08_search/fixed.json \
  --json-output output/compare.json
```

The [configuration file](fixed.json) overrides the public runner's defaults. This example runs one process at a time and uses the 60-second allowance for preliminary test 1. The other preliminary allowances were 120, 240, 480, 600 and 900 seconds. Each selected Stage 2 case received 480 seconds. The competition wrapper uses a [separate, feature-dependent policy](../../../ogc2026/baseline/src/runtime_policy.py).

The objective reduction is one minus the geometric mean of `final_objective / baseline_objective`. The on-time share is one minus the sum of late blocks divided by the sum of block counts. Throughput is `iterations / alns_seconds`, excluding preprocessing. The original config-C schedules passed feasibility checks. Timed runs can diverge across machines and repeated trials. A fresh check with the public build matched the recorded construction objectives, late-block counts and total tardiness on all 14 cases. The 60-second example reproduced 14,740 before search and 11,280 afterward.

## Related studies

- [budgets.csv](budgets.csv) compares separate 60-, 180- and 480-second solves for Stage 2 training cases 17–20 and 37–40. The last column matches the search objectives in the 14-case study. Compute each gap as `100 × (objective / objective_480s − 1)`. The chart uses the arithmetic mean and sample standard deviation over cases.
- [starts.csv](starts.csv) isolates three constructors on Stage 2 training problem 1. Start 1 uses release order and the base score. Start 2 uses earliest due date and a bounding-box penalty with up to four orientations. Start 3 uses release order and preference weighting with up to six orientations. An experimental build selected each single constructor and reset the random stream before ALNS. Initial probes had no compression. Full solves used final compression, seed 41001 and 100 seconds each. The public solver does not include this constructor-selection hook.
- [seeds.csv](seeds.csv) compares four 180-second runs per problem on Stage 2 training problems 1 and 27. Both had high variability in earlier testing. Configuration C was fixed. The four seeds were 41001, 41002, 41003 and 41005. Concurrency varied between runs. These observations describe two selected problems and do not estimate general seed sensitivity.

[Plots and interpretation](../../README.md#schedule-quality)

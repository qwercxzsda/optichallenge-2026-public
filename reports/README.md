# Reports and measurements

[Official leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking) · [Technical report](technical-report.pdf) · [Competition presentation](final-presentation.pdf) · [Illustrated guide](../docs/walkthrough.md) · [All 13 tables](algorithm-tables.pdf)

[Compare complete methods](#baseline-and-optimized-algorithms) · [Isolate parallel speedup](#one-worker-versus-four) · [Inspect geometry accuracy](#geometry-accuracy) · [Compare schedule quality](#schedule-quality)

**Which problems are these?** F1–F8 denote the eight final tests released after the contest. The training benchmarks use other files with similar names. In the 14-case quality study, S1 refers to the six released preliminary tests and S2 refers to eight final-round training cases. [Data directories and commands](../docs/running.md#official-instances)

## Baseline and optimized algorithms

The [official starter](https://github.com/ogchallenge/ogc/blob/ab5e576bc1470d29b18807a5c17474620cf25256/2026/baselines/ogc2026_baseline.zip) visits blocks in due-date order, checks individual positions and repairs violations. Our C++ engine precomputes how blocks interact, updates position counts and checks crane order during construction. ALNS can then improve an already feasible schedule.

<p align="center">
  <img src="../docs/tables/kernel-costs.png" width="710" alt="Compared with direct calculations, the C++ strip sweep built selected pair tables 11,164 times faster, packed counters updated 2.64 times faster and event replay was 2.11 times faster." />
</p>

The first table isolates individual operations. For a complete solver comparison, we timed the unmodified starter and our solver on two released final cases, **F3 and F6**. These were the first two cases to complete before the run was stopped. Each method used one worker and passed the organizer’s checker.

<p align="center">
  <img src="../docs/tables/baseline.png" width="710" alt="On F3 the starter used 1,267.85 CPU seconds versus our 37.97 seconds, a 33.39-fold speedup. On F6 the times were 1,315.77 and 34.08 seconds, a 38.61-fold speedup. The objective fell by 50.91 and 37.70 percent respectively." />
</p>

The starter had time to finish its repairs. Our solver used eight greedy starts and 2,000 search steps. These two examples include differences in geometry, scoring and search. They do not estimate the speedup on all eight cases or compare teams on the leaderboard.

[Six checked schedules and timings](benchmarks/10_baseline/comparison.csv) · [Methods and stopping rules](benchmarks/10_baseline/) · [Benchmark script](../tools/compare_baseline.py)

## One worker versus four

We measured how much faster our own solver could do the same work on four workers. Each run built the full cache, constructed eight schedules and performed 2,000 search steps. We disabled time-dependent operator updates for this diagnostic. The geometry stage sped up by **3.90×** and full wall time fell from **20.365 to 7.336 seconds** by geometric mean, a **2.78×** speedup.

<p align="center">
  <img src="../docs/tables/solve-times.png" width="690" alt="On our solver alone, moving from one to four workers reduced the geometric mean solve time from 20.365 to 7.336 seconds." />
</p>

The one-worker and four-worker runs matched on final schedules, objective components, candidate counts, acceptances, improvements and operator selection counts within each case. All 48 results passed the organizer's checker. This diagnostic changes both preprocessing and repair parallelism. The separate experiment below isolates the cost of C++ table construction.

[48 raw solves](benchmarks/09_final_geometry/solves.csv) · [Timing details](benchmarks/09_final_geometry/README.md#time-the-complete-solver) · [Run the measurement](../tools/benchmark_solve.py)

## Full cache builds

We timed [the public C++ implementation](../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) on **all eight released final tests**. One pass over the eight cases built 15,794,736 distinct cross-block orientation tables. The geometric mean of the eight one-thread to four-thread time ratios was **3.92×**.

<p align="center">
  <img src="../docs/tables/cache-build.png" width="750" alt="Eight cases had 579,140 to 6,458,400 pair tables each. Four-thread median build times were 0.959 to 11.819 seconds and per-case speedups ranged from 3.79 to 3.96 times." />
</p>

Each case used one immutable set of slabs. We alternated the order of one-thread and four-thread builds across three trials. The timer `nfp_seconds` includes enumeration of pair tasks and construction of their two bit planes. It starts after allocating the pointer slots. It excludes polygon slicing, greedy search, ALNS and final validation. The largest case used about 2 GiB for the packed planes alone.

The six runs for each case returned the same greedy placements, initial and final objectives, and packed byte count. The organizer's checker accepted each distinct schedule. This checks the downstream result. The [offset audit](#geometry-accuracy) tests individual relation bits separately.

```sh
make benchmark-geometry
```

[48 raw timings](benchmarks/09_final_geometry/builds.csv) · [Hardware and protocol](benchmarks/09_final_geometry/README.md) · [Benchmark code](../tools/benchmark_geometry.py)

## Building individual tables

The expensive reference operation intersects the two sets of polygon layers at every displacement and tests for positive area. The C++ builder starts from precomputed strips and writes intervals. A long interval costs one endpoint update per direction before the row scan.

<p align="center">
  <img src="../docs/tables/sample-times.png" width="760" alt="Twelve selected training pairs with block and orientation indices, cell counts, reference milliseconds, C++ microseconds and extra flagged cells. Stage 1 speedups span 2,407 to 12,769 times. Stage 2 spans 3,954 to 31,735 times." />
</p>

- **Stage 1.** The [technical report](technical-report.pdf) used an earlier lazy builder. Each pair maximized the product of offset count and layer-pair count in its case. [Protocol](benchmarks/01_slab_nfp/provenance.md) · [Timings](benchmarks/01_slab_nfp/benchmark_results.csv)
- **Stage 2.** [Competition slide 10](final-presentation.pdf#page=10) gives six different pairs. Their recorded times sum to 1,346.224 ms for vectorized Shapely and 120.581 µs for the packed builder. Converting units before division gives **11,164×**. [Pair data](benchmarks/07_stage2_training/pairs.csv)

These samples favor expensive pairs. The ratios measure table construction after preprocessing. Applying the largest ratio to the entire solver would overstate the effect.

### What does setup cost with slicing included?

The [next competition slide](final-presentation.pdf#page=11) measures **every table** on the same six Stage 2 training cases. Python prepares the strips, then C++ imports the geometry, merges runs and fills the cache. Combined median setup ranged from **1.819 to 7.659 seconds** per case.

<p align="center">
  <img src="../docs/tables/full-setup.png" width="715" alt="Full cache setup on the six training cases took between 1.819 and 7.659 seconds including strip generation, native import and table construction." />
</p>

[Training measurements](benchmarks/07_stage2_training/sweeps.csv) · [Measurement boundaries](benchmarks/07_stage2_training/README.md)

## Geometry accuracy

We reconstructed the 12 published pairs with the current extension and compared each offset with direct Shapely intersections of the original layers. A nonzero reference code can be a **one-way ordering requirement**. Counting all nonzero codes as fatal collisions would discard valid schedules.

<p align="center">
  <img src="../docs/tables/audit.png" width="730" alt="Stage 1 had 15,410 offsets, 7,045 nonzero reference codes and 56 new flags. Stage 2 had 14,135 offsets, 8,476 nonzero codes, 56 new flags and seven one-way codes upgraded to two-way. Neither sample had missing direction bits." />
</p>

- Of **29,545 offsets**, 112 went from clear to an interaction. Another seven changed from code 2 to code 3, all on Stage 2 training problem 20.
- **No reference bits were missing** in the sample. All reverse lookups at the negated offset swapped codes 1 and 2 and preserved 0 and 3.
- These checks cover the listed displacement domains. The conservative cover can rule out usable space. Final [polygon validation](../ogc2026/baseline/src/solution/validation.py) can detect an invalid selected placement, but it cannot recover a position that search already discarded.

```sh
make check-geometry
```

The [checker](../tools/check_geometry.py) writes counts by case, exact code and packed code to `output/relations.csv`. Compare them with the [archived result](benchmarks/09_final_geometry/relations.csv). Debug lookups rebuild tables and are unsuitable for timing.

## Updating the candidate grid

A repair move can try several start times and orientations. Two separate experiments isolate the cost of changing counters and the cost of deciding which changes to apply.

<p align="center">
  <img src="../docs/tables/sweeps.png" width="730" alt="For six Stage 2 training cases, compare scalar and packed counter updates, then compare rescanning placements with replaying the scheduled transitions." />
</p>

**Packed counters** reduced the sum of six counter-update times from 2,875.35 to 1,088.30 µs, a **2.64×** speedup. **Event replay** reduced the sum of six scan times from 2,162.81 to 1,026.21 µs, a **2.11×** speedup. Both replay paths used packed counters. The second measurement excludes action-list construction. [Stage 2 data](benchmarks/07_stage2_training/sweeps.csv)

The earlier report measured different workloads. Its [Stage 1 replay benchmark](benchmarks/04_temporal_replay/) includes building the action list and gives a geometric mean speedup of 2.04×. Its [counter benchmark](benchmarks/03_packed_mask/) also measures the cost of reading cached free positions.

The [crane reachability benchmark](benchmarks/06_cycle_lookup/) reported 38.4–61.2× faster queries with an existing cache. Building the cache costs time. Those query batches contained many empty relation sets and no positive cycles. For correctness on cyclic inputs, run [the three-block example](../examples/crane_order.py) and the [native graph tests](../ogc2026/baseline/src/tests/native/test_crane_order.py).

## Schedule quality

How much does ALNS buy after good greedy construction? We compared two runs per case with one fixed set of parameters. Both used eight greedy starts and final schedule compression. One stopped after construction. The other spent its remaining budget improving the schedule. Lower objective is better.

<p align="center">
  <img src="../docs/tables/search-quality.png" width="790" alt="Adding ALNS improved the objective on 13 of 14 problems and tied one. Geometric mean objective fell 41.31 percent and pooled on-time completion rose from 48.3 to 71.4 percent." />
</p>

The **41.31% reduction** gives every case equal weight. The calculation is one minus the geometric mean of the 14 ratios `with search / construction`. Pooling the blocks instead answers an operational question. **1,329 of 2,750** were on time before search and **1,964** afterward. Total tardiness fell from 28,483 to 16,081 block-days.

Individual delays can grow even while the total falls. On S2-P20, total tardiness dropped from 2,006 to 954 block-days while the worst delay rose from 26 to 62 days. The worst delay increased in eight of the 14 cases.

This is a single-seed comparison on public instances. The improvement includes the additional search time. It does not isolate any one geometry optimization or measure distance from an optimum. [Per-case objectives and delays](benchmarks/08_search/quality.csv) · [Settings and controls](benchmarks/08_search/README.md)

## Time budget and throughput

The gray lines compare three separate runs on each of eight Stage 2 training cases. The black line shows the arithmetic mean and the bars show one sample standard deviation. All gaps reach zero at 480 seconds because each case uses its own 480-second run as the reference.

<p align="center">
  <img src="../docs/figures/time-budget.png" width="745" alt="Across eight training instances, the average gap to the 480-second run was 13.84 percent after 60 seconds and 6.27 percent after 180 seconds." />
</p>

<p align="center">
  <img src="../docs/tables/budgets.png" width="670" alt="On P39, 180 seconds gave a 0.06 percent lower objective than 480 seconds. P40 retained a 16.80 percent gap at 180 seconds." />
</p>

The 180-second run on P39 was slightly better than its 480-second reference. A longer separate solve changes when the search cools and adapts. It need not follow the shorter run's trajectory. [24 recorded objectives](benchmarks/08_search/budgets.csv)

<p align="center">
  <img src="../docs/figures/throughput.png" width="475" alt="The original throughput table covers 14 cases. Measured rates ranged from 568.8 to 3,042.1 ALNS iterations per search second." />
</p>

Each rate divides completed iterations by measured ALNS seconds. A large neighborhood or many viable orientations can make one iteration more expensive. The [quality CSV](benchmarks/08_search/quality.csv) includes both the numerator and denominator.

### How much can a starting point or seed matter?

[Three isolated starts](benchmarks/08_search/starts.csv) on S2-P1 produced different final schedules under the same 100-second allowance. The [initial-solution plot](../docs/walkthrough.md#7-what-the-extra-search-buys) shows how their ordering changed.

<p align="center">
  <img src="../docs/figures/seed-spread.png" width="740" alt="Four 180-second runs on each of P1 and P27. Each point shows one run's deviation from the mean objective for that problem." />
</p>

In another experiment the same configuration ran with [four seeds per case](benchmarks/08_search/seeds.csv). The worst objective exceeded the best by 28.61% on P1 and 23.97% on P27. These two training cases were selected for historical variability. Timing also affects adaptation, so the spread includes runtime variation.

## Earlier solver versions

The [technical report](technical-report.pdf) records a separate six-case Stage 1 experiment. The last report revision beat the preliminary submission by **10.23%** on the geometric mean objective. The preceding revision had a lower mean still.

<p align="center">
  <img src="../docs/tables/milestones.png" width="680" alt="The preliminary submission had a mean objective of 608,919.37. Offline revision eb6a654 scored 533,532.19 and report revision dd7d19c scored 546,644.20." />
</p>

[Milestone data](benchmarks/milestone_summary.csv) · [MIP comparison](benchmarks/02_mip/). Reserving 60 of 270 seconds for mixed-integer optimization produced a 0.124% higher geometric-mean objective than spending the full budget on ALNS. The public solver requires no MIP package.

## Presentation figures

- [Editable PowerPoint](algorithm-figures.pptx) and [print PDF](algorithm-figures.pdf) contain the 18 figures used in the [English guide](../docs/walkthrough.md). [Slide sources and corrections](../docs/figures/README.md) explain how the two team presentations map to the guide.
- [The official 40-slide presentation](final-presentation.pdf) is preserved as published by [the organizer](https://github.com/ogchallenge/ogc/blob/main/2026/slides/최적화야호_slides.pdf). [Watch the talk](https://www.youtube.com/watch?v=QAZSHMwtN04).
- [The 10-page team report](technical-report.pdf) is the completed `draft.pdf` from the [report sources](https://github.com/qwercxzsda/optichallenge-2026-reports/tree/d6b16894e0ac61876a0214eb786dee1efa8e969d/latex). [Rebuild the guide tables](../docs/tables/README.md) from the published CSV files and LaTeX.
- The [organizer's preliminary code archive](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-algorithms.md) preserves an earlier submission. This repository uses the team's later `25478eb` solver snapshot.

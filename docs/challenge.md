# The Grand Shipyard Puzzle

[Official problem statement](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/problem-description.md) · [Problem PDF](https://github.com/ogchallenge/ogc/blob/main/2026/assets/ogc2026_problem_statement.pdf) · [Korean statement](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/ko/problem-description.md)

The 2026 LG CNS Optimization Grand Challenge asked teams to schedule the assembly of ship sections. The work areas are rectangular **bays**. Each **block** has its own release date, due date, processing time, workload and preference for each bay. Its shape consists of horizontal polygon layers. A crane moves the block vertically.

## Decisions and constraints

For every block choose one bay, one allowed orientation, an integer reference point and a pair of entry and exit times. The reference point is the first vertex of the bottom layer. Other vertices can have fractional coordinates.

1. Every layer must fit inside the chosen bay. The block remains fixed from entry to exit.
2. Entry must be at or after release. The block stays for at least its processing time. The solver enforces a one-tick minimum even when the input duration is zero.
3. Blocks present together in one bay cannot intersect with positive area on the same layer. Touching boundaries alone are permitted.
4. For each move the crane needs a clear path above the moving block. At any given time the output lists the moves in an executable order.

<p align="center">
  <img src="figures/overhang.png" width="760" alt="The green overhang permits coexistence when blue enters first and leaves last. A positive-area collision on layer 2 prevents coexistence." />
</p>

In the upper layout the lower block can stay from day 2 through day 10 while the upper block stays from day 4 through day 8. Schedule exits on days 11 and 9 respectively. If both blocks arrive together, the lower one must enter first. If they leave together, the higher one must exit first. [See the worked example](walkthrough.md#1-read-one-lookup).

## Scoring

A lower objective is better on one problem. The instance supplies three weights.

```math
Z=w_1\sum_i\max(0,e_i-D_i)
 + w_2\left\lfloor\max_j L_j-\min_j L_j\right\rfloor
 + w_3\sum_i\left(\max_j S_{ij}-S_{i,b_i}\right)
```

- **Tardiness** adds up days by which a block's exit `eᵢ` exceeds its due date `Dᵢ`.
- **Workload imbalance** uses the range of normalized bay loads, rounded down. A bay's load `Lⱼ` equals the workload assigned to it multiplied by the mean bay area divided by that bay's area.
- **Preference loss** measures how much each block gives up by using its assigned bay `bᵢ` instead of its highest-rated bay.

The [C++ search](../ogc2026/baseline/src/native/cpp/search/objective.cpp) evaluates complete schedules with this objective. The [Python finalizer](../ogc2026/baseline/src/core/objective.py) computes it again on the placements returned to the caller. Optimizing total tardiness need not minimize the single longest delay.

**Leaderboard points work in the opposite direction.** A feasible result earns the number of evaluated teams minus the number with a strictly better objective on that case. An infeasible solution, timeout or crash earns −1. Higher total points win. Prize decisions also considered reports, code and presentations. [Official ranking criteria](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/problem-description.md#33-leaderboard-and-ranking-criteria)

## Team record

Team **최적화야호** competed in both stages.

- **Preliminary round.** [12th of 408 ranked teams with 2,389 points](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-results.md#full-team-ranking). The competition drew [958 registrations from 55 countries](https://lg.co.kr/media/release/30584).
- **Regular final.** [5th of 39 ranked teams with 277 points](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking). Forty teams advanced. The eight hidden problems had 150–300 blocks, two to five bays and 180–600 seconds per case. Our points by problem were 36, 35, 36, 35, 31, 32, 35 and 37.
- **Award.** [Expert Optimizer, KRW 10,000,000](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-ranking.md#final-results). For scale, the [Federal Reserve H.10 release](https://www.federalreserve.gov/releases/h10/20261214/) quotes KRW 1,325.28 per US dollar for December 11, 2026. Dividing the prize by that rate gives about **US$7,546**. The prize was denominated in won.
- **Additional runs.** The organizer evaluated final submissions again at [70% of the original limits](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#short-time-limits-pks) and [133%–150% of the original limits](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#long-time-limits-pkl). Our team placed 5th with 278 points and 3rd with 286 points respectively. These runs did not change the official standings.

[Final evaluation PDF](https://github.com/ogchallenge/ogc/blob/main/2026/assets/Final_stage_submission_results.pdf) · [Preliminary evaluation PDF](https://github.com/ogchallenge/ogc/blob/main/2026/assets/preliminary_final_report.pdf) · [Algorithm](../ALGORITHM.md) · [Experiments](../reports/README.md) · [Quick start](../README.md#quick-start)

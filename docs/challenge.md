# The Grand Shipyard Puzzle

[Official English statement](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/problem-description.md) · [Problem PDF, v1.2](https://github.com/ogchallenge/ogc/blob/main/2026/assets/ogc2026_problem_statement.pdf) · [한국어 문제 설명](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/ko/problem-description.md)

A shipyard builds large parts of a vessel in rectangular work areas called bays. Each block occupies space for a different length of time. A block can have multiple polygonal layers, so a crane may have trouble lifting it past another block even if the two do not overlap while stationary.

## Decisions and constraints

For each block, choose a bay, an allowed orientation, an integer reference point, and an entry and exit time. The first vertex of the first layer defines the reference point. Each block stays fixed until it leaves. Entry cannot precede release, and the stay must cover the processing time.

The solution specifies an ordered list of moves at every event time.

- Blocks that coexist in the same bay cannot intersect on the same layer with positive area.
- The space above a moving block must be clear as the crane lowers or lifts it.
- Simultaneous moves can impose precedence constraints. A cycle makes an order impossible.
- An exit frees space for later entries. In the [example](../examples/harbor.json), blocks 00 and 11 use the same corner of bay A in successive time windows.

![Two directional bit planes encode the relative order of a pair of blocks](figures/nfp-table.png)

The highlighted offsets in a no-fit polygon (NFP) table can impose different crane orders. A position with both obstruction bits set is blocked. A single bit can impose an ordering requirement on simultaneous moves. The [implementation notes](../IMPLEMENTATION_DETAILS.md) explain how the solver interprets these bits at entry and exit.

## Scoring

Each instance sets weights for three quantities. A **lower weighted sum** is better on an individual instance.

| Component | Meaning |
| --- | --- |
| Tardiness | Sum of the number of time units by which each exit misses its due date |
| Workload imbalance | Floor of the difference between the highest and lowest area-normalized bay workloads |
| Preference loss | Sum of each block's best preference minus its assigned bay preference |

The implementation is in [objective.py](../ogc2026/baseline/src/core/objective.py). Organizers converted performance on each hidden instance into points. A **higher point total** determines leaderboard rank.

## Team record

Team **최적화야호** competed in the 2026 LG CNS Optimization Grand Challenge.

| Phase | Participants | Result | Evidence |
| --- | --- | --- | --- |
| Preliminary | 958 registered, 408 ranked | 12th · 2,389 points | [Full ranking](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-results.md#full-team-ranking) · [PDF](https://github.com/ogchallenge/ogc/blob/main/2026/assets/preliminary_final_report.pdf) |
| Final leaderboard | 40 advanced, 39 ranked | 5th · 277 points | [Full ranking](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking) · [PDF](https://github.com/ogchallenge/ogc/blob/main/2026/assets/Final_stage_submission_results.pdf) |
| Final award | Review of scores, reports, code and presentations | Expert Optimizer · KRW 10,000,000 | [Official awards](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-ranking.md#final-results) · [공식 수상 기록](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/ko/final-ranking.md) |

The eight final leaderboard instances covered 150–300 blocks and 2–5 bays with limits from 180 to 600 seconds. The organizer also published extra experiments under different time limits. The fifth-place figure above uses the regular final leaderboard.

[Mathematical formulation](../ALGORITHM.md) · [Search design](../GREEDY_ALNS.md) · [Run the solver](../README.md#quick-start) · [Reports](../reports/README.md)

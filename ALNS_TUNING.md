# ALNS tuning report: candidate-score diversity and repair portfolios

**Historical notes from August 12, 2026.** These experiments span multiple revisions. Some sections describe a retired MIP stage or portfolios that changed in later trials. The [illustrated guide](docs/walkthrough.md) and [current search reference](GREEDY_ALNS.md) describe the public solver. For the performance claims in the README, see the [measurement guide](reports/README.md).

## 2026-08-12 grouped full-ALNS campaign

This campaign gave the full post-margin budget to ALNS in every tuning, validation, and release job.
Selection ran four simultaneous jobs with two native threads each.
Validation and release ran two simultaneous jobs with four native threads each.
Stage-2 problems 1, 3, 7, 18, 20, 28, 37, and 40 were selected with `random.Random(20260812)`, stratified as two geometry, three large, two multi-bay, and one default instance, and remained sealed until the grouped policy was frozen.
The other 32 Stage-2 problems were used for selection.
No policy uses a problem name or a problem-specific override.
The directed A/B phase ran from 03:20 to 05:25 KST, or 2 hours 5 minutes of wall time.

### Frozen feature groups

Groups are evaluated in the following order.

| Group             | Feature rule                                                                        | Selected difference                                                           |
| ----------------- | ----------------------------------------------------------------------------------- | ----------------------------------------------------------------------------- |
| geometry          | mean orientation count at least 9                                                   | existing sparsifying events, ranked greedy repair, and final-only compression |
| large preference  | otherwise at least 240 blocks, mean orientations at least 7.5, and $w_3\ge500$      | final-only compression                                                        |
| large             | otherwise at least 240 blocks                                                       | existing final-and-new-best compression                                       |
| multi-bay blocker | otherwise at least 3 bays and either at most 150 blocks or schedule density below 8 | q08 global-preference and target-bay-blocker destroys                         |
| multi-bay         | otherwise at least 3 bays                                                           | existing multi-bay policy                                                     |
| default           | otherwise                                                                           | existing default policy                                                       |

Both multi-bay groups retain `long_full_bbox` and repair reaction 0.10.
The production entry point gives its complete post-margin budget to ALNS.

### A: blocking-destroy stash

Stash `6f136bccb2436f02f4918768b1035ef678990257` was inspected and reapplied on its exact parent for a fresh matched test.
The original stash was preserved after the experiment.
The fresh seed-2081 comparison used 180 seconds, two threads, and four simultaneous Stage-2 jobs.

| Problem |    Current | Blocking stash | Change |
| ------: | ---------: | -------------: | -----: |
|      10 |  3,320,455 |      3,125,285 | -5.88% |
|      13 | 65,993,676 |     66,445,314 | +0.68% |
|      19 | 15,208,651 |     15,383,068 | +1.15% |
|      39 | 41,576,476 |     41,889,131 | +0.75% |

The stash won 1/4 fresh comparisons and lost 3/4.
This agrees with its archived required matrix of 1 win, 2 ties, and 11 losses with geometric objective +8.25%, so the blocking replacement was rejected.

### B: Stage-1 test problem 3

Stage-1 test problem 3 has 200 blocks, three bays, mean orientation count 7.94, density 6.10, and objective weights `(17778,5,150)`.
The production seed-2082 180-second run reached 78,950 from an initial objective of 149,195, with components `(0,4120,389)`.
Because tardiness was already zero, the competitor objective 64,695 is primarily an assignment-preference and workload-balance gap rather than a missing tardiness move.

A geometry-free assignment relaxation reached 36,765, and assigning every block to a best-preference bay before balancing reached 47,275.
These lower constructions show that 64,695 is plausible and that coordinated reassignment to preferred bays is the missing neighborhood.

| P3 experiment                       | Budget and seed | Objective | Change against matched control |
| ----------------------------------- | --------------- | --------: | -----------------------------: |
| later-event initial greedy          | 180 s, 2082     |    84,765 |                         +7.37% |
| later-event repair                  | 180 s, 2082     |    89,015 |                        +12.75% |
| denser assignment repairs           | 240 s, 2083     |    77,320 |                         +2.34% |
| global preference q08               | 480 s, 2084     |    77,320 |                         +4.56% |
| global preference q08               | 480 s, 2085     |    80,230 |                         -1.79% |
| global q08 plus target-bay blockers | 480 s, 2101     |    75,025 |                         -8.16% |

The later-event initial heuristic improved its initial objective from 149,195 to 137,665 but reduced final ALNS quality, so it was not retained.
Preference-only repair expansions also regressed or reduced throughput.
The selected target-bay operator chooses among high-regret blocks, identifies the seed block's most-preferred bay, and removes temporally overlapping or nearest occupants of that target bay before random fill.
It attacks the coordinated reassignment mechanism while remaining a group operator.

### Stage-2 grouping evidence

The q08 global-preference destroy removes the largest preference penalties without restricting removal to the current bay.
Across three 480-second seeds on all seven multi-bay training instances, it had 13 wins, 2 ties, and 6 losses, with geometric change -1.76% but raw-sum change +0.33%.
On only the four regular 200-block multi-bay training instances, it had 6 wins and 6 losses, geometric change -0.33%, raw-sum change +0.91%, and worst change +5.37%.
The sealed regular multi-bay P18 comparison then worsened by 5.00%, so standalone global-preference removal was vetoed for that entire group.
It remains only in the small-or-sparse blocker group, where factorial screens showed that it assists the target-bay operator.

The large-preference subgroup contains training problems 15, 23, and 36.
Switching only this subgroup from new-best-and-final compression to final-only compression produced 11 wins and 4 losses over five independent seeds, geometric change -2.24%, raw-sum change -2.74%, and worst change +1.24%.
The final seed-2103 changes were +0.14%, -8.22%, and -4.51%.

Adding target-bay blockers on training problems 8, 22, and 24 produced 7 wins and 1 tie over eight matched 480-second comparisons, with geometric change -5.14% and raw-sum change -4.71%.
Broader use was rejected because denser 200-block problems 9, 29, and 32 had regression tails up to +7.57%.
The resulting group rule, at most 150 blocks or density below 8, includes four Stage-2 instances and was frozen before holdout.
Its untouched P7 holdout improved from 363,643 to 221,066, or -39.21%, so the group passed its veto without a boundary change.

### Other rejected refinements

| Candidate                                                       | Confirmation result                                       | Decision                                     |
| --------------------------------------------------------------- | --------------------------------------------------------- | -------------------------------------------- |
| global preference fractions q06, q10, and q12                   | q10 reversed on longer and Stage-1 P3 confirmation        | fixed q08 retained only inside blocker group |
| expanded geometry entry events on the 200-block subgroup        | fresh seed had losses of +14.57%, +5.93%, and +1.83%      | rejected                                     |
| multi-bay medium q10 plus destroy reaction 0.10                 | 1 win and 3 losses over two fresh seeds, geometric +0.76% | rejected                                     |
| final-only compression on every large problem                   | full large cohorts were unstable                          | restricted to the preference-heavy subgroup  |
| target-bay blockers on every multi-bay problem below density 15 | final integration produced P9 +7.57%                      | restricted to small-or-sparse subgroup       |

Identical configurations also differed by -18.30% on training P27 and +12.88% on training P34 in the final paired integration.
Those pairs demonstrate the stochastic tail and were excluded from causal scoring.

### Final frozen holdout

The frozen comparison used seed 2026, 480 seconds of full ALNS per arm, four native threads per problem, and two simultaneous problems.
All 16 comparison solutions were feasible and used zero forced placements and zero feasibility fallbacks.
The regular multi-bay candidate failed its P18 veto, so the final policy uses the pre-campaign arm for that entire group.
The final-policy column below therefore uses the candidate arm except for P18, where the group fallback uses the pre-campaign arm.

| Stage-2 problem | Group             | Pre-campaign | Final policy |  Change |
| --------------: | ----------------- | -----------: | -----------: | ------: |
|               1 | geometry          |      225,800 |      267,908 | +18.65% |
|               3 | geometry          |    3,759,906 |    3,716,924 |  -1.14% |
|               7 | multi-bay blocker |      363,643 |      221,066 | -39.21% |
|              18 | multi-bay         |    8,204,320 |    8,204,320 |  +0.00% |
|              20 | large             |    7,756,725 |    8,180,341 |  +5.46% |
|              28 | large             |   12,400,962 |   12,916,043 |  +4.15% |
|              37 | default           |   14,525,804 |   14,606,450 |  +0.56% |
|              40 | large             |    7,026,045 |    6,753,147 |  -3.88% |

The stitched exact final policy had 3 wins, 1 tie, and 4 losses against the paired opening arms, improving the per-instance geometric mean by 3.42% while worsening the raw sum by 1.11%.
Only P7 changes under the final policy and is causal evidence for a retained feature group.
P18 is an exact tie after the group fallback.
The other six rows compare repeated identical configurations and quantify run variance rather than policy effects.

### Required Stage-2 release matrix

The exact post-veto policy ran seed 2026 with four native threads, two simultaneous problems, and 480 seconds of full ALNS per problem.
All eight solutions were feasible and used zero forced placements and zero feasibility fallbacks.

| Stage-2 problem |  Objective | $Z_1$ | $Z_2$ | $Z_3$ | Commit 7743c5b |  Change |  Elapsed |
| --------------: | ---------: | ----: | ----: | ----: | -------------: | ------: | -------: |
|              17 |  4,490,262 |   914 | 4,725 | 4,687 |      4,870,029 |  -7.80% | 480.48 s |
|              18 |  8,065,560 | 2,007 |   486 | 2,099 |      8,904,645 |  -9.42% | 480.42 s |
|              19 | 14,780,564 |   930 | 3,037 | 7,916 |     17,993,921 | -17.86% | 480.33 s |
|              20 |  8,115,711 | 1,025 |   392 | 8,526 |      8,055,579 |  +0.75% | 480.54 s |
|              37 | 14,711,404 | 2,121 | 2,033 | 2,762 |     15,176,338 |  -3.06% | 480.35 s |
|              38 |  5,841,492 |   324 | 6,820 | 5,348 |      6,205,482 |  -5.87% | 480.58 s |
|              39 | 44,340,582 | 3,200 |   691 | 4,184 |     44,085,125 |  +0.58% | 480.33 s |
|              40 |  7,000,619 | 1,995 |   442 |   438 |      7,544,582 |  -7.21% | 480.50 s |

The exact final matrix had 6 wins and 2 losses against commit `7743c5b`, improving the per-instance geometric mean by 6.41% and the raw sum by 4.87%.

### Final required Stage-1 release matrix

The exact post-veto policy ran seed 2026 with four native threads and each stated full ALNS limit.
All six solutions were feasible and used zero forced placements and zero feasibility fallbacks.

| Stage-1 test problem | ALNS limit |  Objective | $Z_1$ | $Z_2$ | $Z_3$ | Prior policy | Change |  Elapsed |
| -------------------: | ---------: | ---------: | ----: | ----: | ----: | -----------: | -----: | -------: |
|                    1 |       60 s |     11,280 |     0 |    33 |    73 |       11,280 | +0.00% |  60.11 s |
|                    2 |      120 s |     31,368 |     0 | 3,342 |    90 |       31,368 | +0.00% | 120.17 s |
|                    3 |      240 s |     78,380 |     0 | 3,406 |   409 |       83,025 | -5.59% | 240.42 s |
|                    4 |      480 s |  1,822,524 |    93 | 1,665 | 3,806 |    1,679,440 | +8.52% | 480.23 s |
|                    5 |      600 s |  7,347,851 |   511 | 1,049 | 3,965 |    7,357,330 | -0.13% | 600.37 s |
|                    6 |      900 s | 23,013,355 | 3,329 | 1,264 | 5,392 |   23,321,887 | -1.32% | 900.70 s |

The final matrix had 3 wins, 2 ties, and 1 loss against the immediate prior policy, worsening the per-instance geometric mean by 0.16% while improving the raw sum by 0.55%.
Problem 3 improved by 5.59%, but its 78,380 objective remains 21.15% above the reported 64,695 competitor result.
Problem 4 is almost feature-identical to Stage-2 holdout problem 7, which improved by 39.21%, so separating those two would require a brittle near-instance-specific threshold and was rejected.

### Campaign inventory

The campaign ran from 03:20:53 to 18:46:58 KST, or 15 hours 26 minutes of wall time.
It completed 512 jobs and 52.160 aggregate ALNS-hours before native-thread parallelism.
Every recorded job was feasible and used zero forced placements and zero feasibility fallbacks.

## 2026-08-11 eight-hour repair-portfolio follow-up

This follow-up reserved Stage-2 problems 17--20 and 37--40 until the production candidate was frozen.
Selection used the other 32 Stage-2 problems, the same filename-independent geometry, large, multi-bay, and default groups, and six simultaneous workers with two native threads per problem on the 12-core host.
The required release benchmarks use four native threads per problem and three workers so they also remain within 12 cores.

### Selected geometry repair interaction

The selected policy changes only the geometry group.
Its five existing zero-wait greedy repair operators use rolling top-three block selection with rank probability proportional to $0.7^{r-1}$, while the other eight repairs retain their existing order.
The same group uses exact sparsifying entry events with `event_mode=2`.
No problem-specific configuration is used.

The campaign screened replacement and additive rank-k portfolios over $k\in\{2,3,4\}$, $q\in\{0.5,0.7,1.0\}$, greedy-only and broader operator subsets, and interactions with T0, T1, and T2 event sets.
On all nine geometry training problems, the exact selected replacement improved the 90-second geometric objective by 3.83% with 7/9 wins and improved the longer 180-second bracket by 6.08% with 6/9 wins.
The 180-second run also increased iteration throughput by 2.24%, so the ordering generalization did not impose measurable throughput cost.
T2 alone improved that longer bracket by 1.01%, and additive rank-k variants were weaker than replacement.
One all-32 120-second integration bracket was adverse, with geometry +2.79% and the overall objective +1.66%, so a fresh-seed exact-policy confirmation was required before holdout validation.
That final confirmation improved the nine-problem geometry objective by 4.45% with 6/9 wins at 120 seconds.

### Compression placement follow-up

The follow-up compared the retained A policy against final-only, every-group new-best, added geometry new-best, added multi-bay new-best, and disabled compression on 12 training problems.
The 90-second bracket was dominated by run variance: final-only and the control are identical on multi-bay but differed by 14.20%, while disabled compression appeared 4.10% better even though final compression is monotone for a fixed incumbent.
The added geometry and every-group variants worsened the overall geometric objective by 5.84% and 4.62%.
Added multi-bay appeared 3.96% better overall, but its multi-bay change was within the identical-policy drift and contradicted the earlier all-32 +6.26% loss.
The policy therefore still applies cheap final compression to every group and new-best compression only to the large group.

### Rejected portfolio and parameter candidates

| Candidate                                |                      Screen result | Broader result and decision                                                                        |
| ---------------------------------------- | ---------------------------------: | -------------------------------------------------------------------------------------------------- |
| A few no-truncate D repairs              |              -5.13% on 12 problems | Geometry +2.03%, multi-bay +0.09%, and large -0.03% with roughly 15--18% fewer iterations; removed |
| Smaller `waiting` destroy size           |              -7.08% on 12 problems | Geometry +2.09%, multi-bay +4.37%, and large -0.41% with only 5/15 large wins; rejected            |
| Larger `slack_related` destroy size      |              -6.00% on 12 problems | Large +0.12% with 6/15 wins; rejected                                                              |
| Deduplicated random destroy sizes        |              -1.73% on 12 problems | Large +1.16% with 4/15 wins; rejected                                                              |
| Replacement `schedule` initial portfolio |              +7.81% with 2/32 wins | Rejected; the diverse initial portfolio remains                                                    |
| Remove greedy-return repairs             | +1.75% and 13.85% fewer iterations | Rejected; greedy return remains                                                                    |
| Greedy repairs only                      |                             +4.08% | Rejected                                                                                           |
| Remove constrained repair                |                Confirmation +1.73% | Rejected; 26--46% of sampled blocks also lost at least one feasible bay-orientation option         |
| `phi_num=4` or `kappa_mode=1`            |               Short multi-bay wins | Full multi-bay +5.55% and +8.17%; rejected                                                         |

The full-group reversals also rejected other per-operator destroy sizes, repair pruning, and D interactions with T2, destroy sizes, `phi_num`, and `kappa_mode`.
The earlier two micro-LNS C variants had already worsened their objectives by 8.51% and 17.94%, so C was not restored.
Only the geometry rank-k/T2 interaction met the evidence threshold for production.
The selection phase completed 1,660 jobs and 39.032 aggregate ALNS-hours before native thread parallelism.
Every job was feasible and used zero forced placements and zero feasibility fallbacks.

### Frozen follow-up holdout

The frozen candidate then ran once on the eight reserved Stage-2 problems with seed 2026, four native threads per problem, and 480 seconds of full ALNS.
All eight solutions passed the external feasibility check.

| Stage-2 problem |  Objective | Commit 7743c5b |  Change |
| --------------: | ---------: | -------------: | ------: |
|              17 |  4,606,355 |      4,870,029 |  -5.41% |
|              18 |  8,463,010 |      8,904,645 |  -4.96% |
|              19 | 14,944,388 |     17,993,921 | -16.95% |
|              20 |  7,646,143 |      8,055,579 |  -5.08% |
|              37 | 15,294,075 |     15,176,338 |  +0.78% |
|              38 |  5,768,107 |      6,205,482 |  -7.05% |
|              39 | 40,965,929 |     44,085,125 |  -7.08% |
|              40 |  6,565,031 |      7,544,582 | -12.98% |

The candidate won 7/8 comparisons against commit 7743c5b, improved the per-instance geometric mean by 7.48%, and improved the raw sum by 7.61%.
Only problem 38 belongs to the changed geometry group; it improved by 12.02% against the immediate pre-campaign policy while iterations changed by -0.36%.
Across all eight problems, including stochastic reruns of the three unchanged groups, the geometric mean improved by 0.39% and the raw sum worsened by 0.93% against the immediate pre-campaign benchmark.
The holdout made 772 schedule-compression calls in 0.600 seconds, recorded 4,573,204 units of direct reduction, and used zero forced placements or feasibility fallbacks.

### Required Stage-1 follow-up matrix

The required Stage-1 matrix used seed 2026, four native threads per problem, and each stated full ALNS limit.
All six solutions passed the external feasibility check and used zero forced placements and zero feasibility fallbacks.

| Stage-1 test problem | ALNS limit |  Objective | $Z_1$ | $Z_2$ | $Z_3$ |  Elapsed |
| -------------------: | ---------: | ---------: | ----: | ----: | ----: | -------: |
|                    1 |       60 s |     11,280 |     0 |    33 |    73 |  60.11 s |
|                    2 |      120 s |     31,368 |     0 | 3,342 |    90 | 120.17 s |
|                    3 |      240 s |     83,025 |     0 | 3,525 |   436 | 240.43 s |
|                    4 |      480 s |  1,679,440 |    86 | 1,886 | 3,464 | 480.23 s |
|                    5 |      600 s |  7,357,330 |   514 | 1,534 | 3,710 | 600.37 s |
|                    6 |      900 s | 23,321,887 | 3,365 | 3,304 | 5,740 | 900.64 s |

Against commit 7743c5b, this matrix had three wins, two ties, and one loss, improving the per-instance geometric mean by 7.70% and the raw sum by 13.98%.
Against the immediate pre-campaign matrix it also had three wins, two ties, and one loss, improving the geometric mean by 2.75% while the raw sum worsened by 0.43%.
The follow-up ran from 07:29:09 to 16:04:09 KST, exactly 8 hours 35 minutes of real-world time, and accumulated 40.749 ALNS-hours before native thread parallelism across selection and release jobs.

## 2026-08-11 grouped Stage-2 optimization

This campaign reserved Stage-2 problems 17--20 and 37--40 as an eight-problem holdout and used the other 32 problems for selection.
The filename-independent groups are evaluated in order: geometry when mean orientation count is at least 9, otherwise large when block count is at least 240, otherwise multi-bay when bay count is at least 3, and default otherwise.
Most screens used six simultaneous problems with two threads each on the 12-core development host.
That campaign's required release benchmark used four threads per problem and three simultaneous problems.

The selected change runs relation-preserving schedule compression on every final incumbent.
It additionally compresses every accepted strict global best only for the large group.
The geometry group uses annealing terminal ratio 0.01, while every other group retains 0.001.
At that campaign checkpoint, the existing diverse initial, destroy, and repair portfolios remained unchanged.
That checkpoint retained `event_mode=1` and did not retain the tested rank-k, micro-LNS, or no-truncate operators.

### Schedule-compression placement

The initial 12-problem, 120-second screen compared final-only compression with four application points.

| Application point                 | Geometric objective change |
| --------------------------------- | -------------------------: |
| Initial solution only             |                     -2.20% |
| Every accepted strict global best |                     -8.05% |
| New best after 25% of budget      |                     -3.24% |
| One activation at 25% of budget   |                     -0.25% |

The broader fresh-seed comparison of every-new-best against final-only compression used all 32 training problems for 180 seconds each.
It changed the overall objective by +1.20%, with geometry +1.99%, large -1.49%, multi-bay +6.26%, and default +0.45%.
The policy therefore retains aggressive compression only for the large group.
Large-group comparisons changed by -0.34%, -0.51%, and -1.49% across three seeds.

On the 32-problem aggressive run, 5,508 compression calls consumed 3.858 seconds out of 5,760 solver-seconds, or 0.067%.
The 32 final-only calls consumed 0.020 seconds and directly removed 526,676 objective units.
All returned solutions were feasible.

### Rejected implementations and parameter screens

Rolling top-k was tested globally with `(k,q)` equal to `(2,0.5)`, `(3,0.7)`, and `(3,0.1)`, worsening four-problem screens by 16.24%, 20.17%, and 6.05%.
A mixed portfolio that retained every deterministic repair and added five rank-k variants worsened the 12-problem objective by 12.45%.
A narrower portfolio with two rank-k greedy variants worsened it by 4.21%; its apparent -2.28% large-group screen reversed to +1.28% with only 4/15 wins on the full large training group.
Rank-k was therefore removed at that checkpoint.

Two late deterministic micro-LNS variants worsened the four-problem objective by 8.51% and 17.94% despite increasing iteration throughput, so implementation C was removed.
Initial no-truncate construction worsened the eight-problem objective by 2.53%, a single no-truncate repair worsened the four-problem objective by 3.49%, and the requested mixed portfolio of four or five added no-truncate repairs worsened the 12-problem objective by 5.78% while reducing iterations by 21.76%.
Implementation D was therefore removed.

The T0 entry-event screen initially improved the 12-problem objective by 4.45% with 6.41% more iterations.
On all 32 training problems it instead worsened every group against the production-shaped T1 reference: default +3.66%, geometry +1.39%, large +1.25%, and multi-bay +6.35%.
That checkpoint retained T1.
The existing complete required benchmark for exact sparsifying T2 changed the geometric mean by -0.16% but the raw sum by +0.42%, so T2 remained opt-in at that checkpoint.

Cooling 0.01 changed the final nine-problem geometry comparison by -0.92% with 3/9 wins.
It remains selected because earlier geometry cohorts changed by -3.12%, -5.55%, -6.17%, and -9.10%, with one +1.48% seed.
The prior 41.704-solver-hour portfolio campaign had already rejected 1.25-times destroy sizes, focused repair pruning, additional release repairs, higher `phi_num`, zero top-edge weight, smoothing/reward/update changes, and extra initial release starts.
Those retained portfolio decisions were not reopened from noisy short-run operator ranks.

### Frozen holdout

The frozen policy opened the eight reserved Stage-2 problems once, using seed 2026, four threads per problem, and 480 seconds of full ALNS.
All eight solutions passed the external feasibility check.

| Stage-2 problem |  Objective | Commit 7743c5b |  Change |
| --------------: | ---------: | -------------: | ------: |
|              17 |  4,441,445 |      4,870,029 |  -8.80% |
|              18 |  8,335,360 |      8,904,645 |  -6.39% |
|              19 | 14,665,372 |     17,993,921 | -18.50% |
|              20 |  7,578,352 |      8,055,579 |  -5.92% |
|              37 | 14,715,681 |     15,176,338 |  -3.04% |
|              38 |  6,556,201 |      6,205,482 |  +5.65% |
|              39 | 40,163,148 |     44,085,125 |  -8.90% |
|              40 |  6,838,014 |      7,544,582 |  -9.37% |

The candidate won 7/8 comparisons against the user-specified implementation lineage, improved the per-instance geometric mean by 7.12%, and improved the raw sum by 8.46%.
Against the immediate pre-campaign HEAD it won 5/8, improved the geometric mean by 0.13%, and improved the raw sum by 3.37%.
The holdout made 759 compression calls in 0.588 seconds, recorded 5,396,597 units of cumulative direct reduction, and used zero forced placements or feasibility fallbacks.

### Required Stage-1 release matrix

The required Stage-1 matrix used seed 2026, four threads per problem, and each stated full ALNS limit.
All six solutions passed the external feasibility check and used zero forced placements or feasibility fallbacks.

| Stage-1 test problem | ALNS limit |  Objective | $Z_1$ | $Z_2$ | $Z_3$ |  Elapsed |
| -------------------: | ---------: | ---------: | ----: | ----: | ----: | -------: |
|                    1 |       60 s |     11,280 |     0 |    33 |    73 |  60.11 s |
|                    2 |      120 s |     31,368 |     0 | 3,342 |    90 | 120.17 s |
|                    3 |      240 s |     84,490 |     0 | 3,338 |   452 | 240.42 s |
|                    4 |      480 s |  1,943,014 |   100 | 2,202 | 3,962 | 480.24 s |
|                    5 |      600 s |  7,594,710 |   530 | 1,512 | 3,892 | 600.37 s |
|                    6 |      900 s | 22,679,135 | 3,277 | 2,297 | 5,420 | 900.64 s |

Against commit 7743c5b, this matrix had three wins, two ties, and one loss, improving the per-instance geometric mean by 5.09% and the raw sum by 14.35%.
The complete fresh campaign contains 367 finished jobs and 14.786 aggregate ALNS-hours before counting native thread parallelism.

## Current-campaign outcome

The selected policy adds seeded additive repair-only score noise, specializes multi-bay repair, and keeps every original repair operator in every instance group.
It uses the additive score $S+10U$ with $U\in[0,1)$ and the eight-start diverse initial portfolio everywhere.
It adds `long_full_bbox` only for the multi-bay group.
The specialist name refers to the existing axis-aligned bounding-box score, not a convex hull.

The policy is filename-independent and uses four groups evaluated in this order:

| Repair group | Feature rule                        | Stage-2 count | Selected repair portfolio      | Reaction |
| ------------ | ----------------------------------- | ------------: | ------------------------------ | -------: |
| Geometry     | Mean orientation count at least 9   |            10 | Diverse base, 13               |     0.25 |
| Large        | Otherwise, block count at least 240 |            18 | Diverse base, 13               |     0.25 |
| Multi-bay    | Otherwise, bay count at least 3     |             9 | Base plus `long_full_bbox`, 14 |     0.10 |
| Default      | Otherwise                           |             3 | Diverse base, 13               |     0.25 |

The schedule-density classifier still selects the destroy profile and update interval.
Every class now uses diverse initial construction and additive repair noise 10.
`phi_num=3`, top-edge weight, destroy size, smoothing, rewards, and annealing retain their prior production values.
Late-phase improvement instrumentation was used only for this campaign and is not retained in production.

## Protocol

Experiment A and B used Stage-2 problems 19, 20, 39, and 40, four threads per problem, and 480 seconds of full construction and ALNS.
The post-B repair campaign used Stage-2 problems 5, 10, 18, 19, 20, 38, 39, and 40, two threads per problem, eight simultaneous problems, the same 480-second full ALNS budget, and the diverse initial portfolio.
Candidates were chosen sequentially from preceding results rather than enumerated as a grid.
The post-B artifacts contain 39 completed eight-problem cohorts, 312/312 feasible jobs, and 41.704 aggregate solver-hours before holdout validation.

Same-seed controls were placed before and after the most important candidates.
For a bracket, the reference objective is the geometric midpoint of the two controls.
Independent seeds test random-stream robustness, while brackets reduce but do not eliminate wall-clock contention noise.

## Experiment A: candidate-score noise

The main screen compared additive and multiplicative noise, zero top-edge weight, and `phi_num=6` against the original repair score.
Noise was applied only to ALNS repair after the deterministic OpenMP result merge; initial construction was unchanged.

| Configuration       | Four-problem geometric objective | Change from baseline | Total latter-40% improvement |
| ------------------- | -------------------------------: | -------------------: | ---------------------------: |
| Baseline            |                       14,690,570 |                    - |                    1,144,838 |
| Additive 10         |                       13,671,972 |               -6.93% |                    1,788,045 |
| Multiplicative 1e-5 |                       13,848,567 |               -5.73% |                    1,205,336 |
| Additive 10, top 0  |                       13,993,522 |               -4.75% |                    1,159,196 |
| Additive 10, phi 6  |                       13,896,187 |               -5.41% |                    1,662,505 |

Additive 10 improved the late-stage total by 56.2% and had the best objective in the main screen.
It then beat its matched control on all four primary problems with seeds 2027 and 2028 and on adjacent problems 17, 18, 37, and 38 with seed 2026.
Together with the main seed, additive 10 won all 16 paired problem-seed comparisons.
A discarded additive-1 calibration run on problem 40 failed the external feasibility check; the selected additive-10 confirmations and every post-B job were feasible.

## Experiment B: convex-hull compactness

The convex-hull implementation used Graham scan and the Shoelace formula and was tested only after experiment A.
The primary release-order hull operator produced objectives 16,270,011, 8,236,018, 39,655,663, and 6,775,387 on problems 19, 20, 39, and 40.
Its matched AABB controls were 14,896,746, 7,984,761, 39,758,980, and 6,688,086, so the hull lost three of four problems.
The diverse-hull, zero block-area, and zero top-edge variants lost all four matched comparisons, while `phi_num=6` won only problem 20.
These additional full cohorts did not provide concrete evidence for a broad or feature-group hull operator.

One process-pool cohort aborted while launching a later hull profile with LLVM OpenMP's `unknown scheduling type` diagnostic.
The exact root cause was not proven.
[LLVM's dispatch source](https://openmp.llvm.org/doxygen/kmp__dispatch_8cpp_source.html) emits that diagnostic when the internal schedule value is outside the accepted enumeration range.
The local audit found no runtime OpenMP schedule setting and only fixed valid schedules in source, while the original hull sort comparator did not satisfy the ordering contract required by `std::sort`.
The comparator was repaired for the additional experiments, the complete hull implementation was later removed, and no convex-hull, Graham-scan, or Shoelace code remains in production.
The benchmark runner now uses an explicit `spawn` context and one native job per fresh process so allocator and OpenMP runtime state are never reused across benchmark jobs, following the isolation mechanisms documented for [process contexts](https://docs.python.org/3/library/multiprocessing.html#contexts-and-start-methods) and [`max_tasks_per_child`](https://docs.python.org/3/library/concurrent.futures.html#concurrent.futures.ProcessPoolExecutor).

At that campaign checkpoint, the optimized test suite passed 78/78 tests.
The same 78/78 tests passed with AddressSanitizer and UndefinedBehaviorSanitizer enabled in the native extension.
The release extension links exactly one OpenMP runtime, `libomp`, and hundreds of fresh-process optimized jobs completed after hardening without another scheduling diagnostic.
These checks support the safety of the retained code and runner isolation but do not establish the exact cause of the one historical diagnostic.

## Directed post-B repair tuning

The campaign first tested the requested 1.25-times destroy sizes clipped to 12--25 and rejected them after the full cohort worsened.
It also rejected zero top weight, higher `phi_num`, global and repair-only smoothing changes, update interval 100, focused repair pruning, release-order additions, altered quality rewards, reaction 0.05, reaction 0.15, and several interactions.
This sequence was directed by aggregate and per-group results, operator credit, latter-40% improvements, throughput, and control drift rather than a Cartesian grid.

Repair reaction 0.10 was the strongest broad adaptation candidate across the three tuning seeds before holdout validation.
Its geometry-group changes against matched controls were -3.30%, -9.69%, and -1.27% for seeds 2026, 2027, and 2028.
The multi-bay `long_full_bbox` specialist changed its group by -2.43%, -3.02%, and -1.26%.
The large `large_compact_bbox` specialist changed its group by -2.72%, -5.82%, and -2.49%.
Stitching those pre-holdout group candidates changed the eight-problem geometric objective by -0.60%, -5.70%, and -2.69% against the opening controls for those seeds.

## First feature-group holdout and simplification

The first holdout used problems 3, 7, 13, 17, 29, 30, 31, and 37 and was locked before its jobs ran.
It contained two geometry, two multi-bay, three large, and one default instance.
Against the geometric midpoint of controls before and after, the pre-holdout policy changed geometry by +3.20%, multi-bay by -8.79%, large by +1.82%, and default by +5.98%.

A directed reaction-only isolation cohort then removed both specialists while retaining reaction 0.10.
Its large result was -0.11%, showing that `large_compact_bbox`, rather than the slower reaction alone, caused the broad large-group loss.
The large specialist was therefore removed instead of defining a narrower rule around problems 20 and 40.
The default reaction lost in both holdout repetitions and reverted to 0.25.
The multi-bay specialist remains because it won both holdout instances and its three tuning-seed group comparisons.

## Final unseen validation

The second holdout used seed 2029 and previously unused problems 1, 4, 6, 8, 14, 21, 24, and 25.
It deliberately covered geometry precedence over block and bay counts, three large instances, and two multi-bay instances.
The candidate changed geometry by +1.68%, large by +3.30%, and multi-bay by -5.75% against its closing control envelope.
Reaction 0.10 was therefore reverted for geometry and large rather than retained from the eight tuning problems.
The final policy keeps reaction 0.10 and `long_full_bbox` only for multi-bay instances; every other group uses reaction 0.25 and the diverse base repairs.

## Required release benchmark

The amended-refactor benchmark used Release/LTO binary SHA-256 `8f0d17f2aede72fa93150740b5fce6709853748bfb975eef40697696f011969b`, seed 2026, four threads per problem, and each stated production `alns_timelimit`.
Stage-1 problems 1--5 ran serially; from Stage-1 problem 6 onward, two problems ran concurrently as two independent four-thread lanes.
All 14 returned solutions passed the external feasibility check without forced placements or feasibility fallbacks, and every native and finalized objective component equaled the externally computed value.

| Stage-1 test problem | ALNS limit |  Objective | $Z_1$ | $Z_2$ | $Z_3$ |  Elapsed |
| -------------------: | ---------: | ---------: | ----: | ----: | ----: | -------: |
|                    1 |       60 s |     11,280 |     0 |    33 |    73 |  60.07 s |
|                    2 |      120 s |     31,368 |     0 | 3,342 |    90 | 120.13 s |
|                    3 |      240 s |     82,290 |     0 | 3,618 |   428 | 240.27 s |
|                    4 |      480 s |  1,767,318 |    86 | 2,140 | 4,038 | 480.13 s |
|                    5 |      600 s |  7,852,430 |   554 | 4,415 | 3,271 | 600.24 s |
|                    6 |      900 s | 23,652,898 | 3,408 | 1,364 | 6,139 | 900.40 s |

| Stage-2 problem | ALNS limit |  Objective | $Z_1$ | $Z_2$ | $Z_3$ |  Elapsed |
| --------------: | ---------: | ---------: | ----: | ----: | ----: | -------: |
|              17 |      480 s |  4,673,856 |   944 | 6,888 | 4,908 | 480.38 s |
|              18 |      480 s |  8,487,575 | 2,145 |    85 | 2,026 | 480.27 s |
|              19 |      480 s | 14,856,359 |   941 |   903 | 7,694 | 480.21 s |
|              20 |      480 s |  8,251,302 | 1,038 | 1,482 | 8,794 | 480.40 s |
|              37 |      480 s | 14,486,985 | 2,078 |   151 | 3,158 | 480.15 s |
|              38 |      480 s |  6,184,076 |   334 | 2,660 | 6,170 | 480.46 s |
|              39 |      480 s | 40,337,257 | 2,915 | 1,381 | 3,672 | 480.11 s |
|              40 |      480 s |  7,070,896 | 2,000 |    48 |   506 | 480.38 s |

Queue rebalancing produced a second problem-40 observation with the same binary, seed, limit, and thread count.
The standalone run above was designated as the required-table row before either run completed; the additional run was also feasible and returned objective 6,956,475 with components 1,991, 236, and 400 in 480.35 seconds.
The 1.6% spread illustrates why timing-adaptive wall-clock results are not deterministic and why the fixed-work comparison below is the behavior-preservation evidence.

### Refactor-equivalence check

The pre-amend refactor tree and the amendment worktree were built in isolated directories.
With seed 2026, one NFP thread, one repair thread, fixed iteration counts, and adaptive operator-weight updates disabled, the serialized placements, native and finalized objectives, validation result, NFP storage, and every non-timing search statistic matched byte for byte.

| Instance           | Iterations |  Objective | $Z_1$ | $Z_2$ | $Z_3$ | Snapshot SHA-256                                                          |
| ------------------ | ---------: | ---------: | ----: | ----: | ----: | ------------------------------------------------------------------------ |
| Stage-1 test 1     |        500 |     11,280 |     0 |    33 |    73 | `475178f78d00517f88e387b4e20fd88e25d4e61abe3ee5372fb5cbc8e9a8faa8` |
| Stage-2 problem 18 |        120 | 12,284,675 | 3,239 |   253 | 2,172 | `28e576138ddc065b15e89f928cb9b0d7f1beb927751094cba7ff3d30e45e9ce5` |
| Stage-2 problem 40 |         80 | 11,432,347 | 3,337 |   663 |   386 | `2c1c33e958ff9ffbd30a0a5695aad550ebd503418d97a3f016d80790a9a9717a` |

Phase durations were excluded because capacity reuse intentionally changes allocation timing.
Production operator rewards are normalized by measured repair duration, so timing changes can alter the adaptive trajectory after a weight update even when scoring, selection, and random-number-consumption semantics are unchanged.
The required wall-clock matrix therefore verifies feasibility and bounded-time solution quality rather than bit-for-bit trajectory identity.

The focused performance comparison used Stage-1 test problem 1, five Release/LTO repetitions, 5,000 fixed iterations, one NFP thread, one repair thread, seed 2026, and disabled adaptive weight updates.
Both revisions generated 1,467,188 candidates and returned objective 11,280 in every repetition.

| Median duration | Pre-amend refactor | Amended refactor | Change |
| --------------- | -----------------: | ---------------: | -----: |
| Full solve      |            5.660 s |          5.578 s |  -1.4% |
| ALNS            |            1.382 s |          1.311 s |  -5.1% |
| Repair          |            1.341 s |          1.274 s |  -5.0% |
| Destroy         |           25.84 ms |         22.52 ms | -12.8% |

## 2026-08-12 MIP retirement decision

Stash `4b2c3855424e5b30542e62312f8cd5fcb588b42e` records the controlled experiment used to retire the solution-bundle MIP.
Both the placement master and the bay-pattern master compared 450 seconds of ALNS plus 30 seconds of MIP with a fresh 480-second full-ALNS control, using seed 2026 and four threads per problem.
Each master finished 2 wins, 1 tie, and 5 losses on the eight-problem holdout.
The bay-pattern master then finished 4 wins and 4 losses on the required Stage-2 validation set, worsened the pooled objective ratio to 1.008385, and increased the objective sum by 874,476.
The MIP itself improved only one of those eight validation incumbents, by 13,265; its other apparent wins were already present in the 450-second ALNS incumbents.

The restricted candidate family helps explain the weak recovery.
In a two-bay instance, selecting one bay's block set fixes the complementary set in the other bay, so recombination usually substitutes schedules within an existing assignment partition instead of discovering a new partition.
Relation-preserving compression was necessary to make those patterns useful, but it consumed 6.5--17.2 seconds on validation.
Skipping compression weakened or eliminated the MIP gains, while native pattern extraction itself took only 0.13--0.37 seconds, so the bottleneck was not the C++ grouping implementation.

The production entry point already disabled MIP and returned the compressed ALNS incumbent before this removal.
Removing its dormant implementation and settings therefore does not change the production result-selection path.

## Archived ALNS tuning report: runtime difficulty and budget policy

Prepared: 2026-07-15

Historical-only note: the sections below describe a retired solver revision that included a solution-bundle MIP.
They are retained solely as benchmark provenance; their pipeline, settings, command-line options, and recommendations do not describe the current ALNS-only solver.

| Field                    | Value                                                 |
| ------------------------ | ----------------------------------------------------- |
| Tuning analyzed          | Runtime difficulty- and budget-aware ALNS policy      |
| Behavior-changing commit | `8259dcd809b6e2c3b8501f68022a3cf6517fb566`            |
| Commit date              | 2026-07-13 16:33:26 KST                               |
| Commit subject           | `Tune ALNS by runtime difficulty and budget`          |
| Benchmark data           | Seven local runtime-policy result artifacts, 172 jobs |
| Result convention        | Lower objective is better                             |

## Executive summary

The last completed ALNS tuning replaced one static search policy with a filename-independent
runtime policy. It classifies an instance as easy, dense, or extreme from schedule density, mean
slack, and block count, then chooses the initial-solution portfolio, destroy portfolio, and
adaptation interval from both the class and the available ALNS budget.

The selected policy uses:

- the existing eight-start diverse and 14-destroy policy for easy instances;
- a six-start schedule portfolio and 12 compact destroy operators for short dense runs;
- the schedule portfolio, 16 destroy operators, and a 50-iteration update interval for long dense
  runs;
- the schedule portfolio and 8 compact destroy operators for short and medium extreme runs; and
- the schedule portfolio and 15 full destroy operators for long extreme runs.

The latest campaign contains 172/172 feasible jobs and 9.380 aggregate solver-hours. In the final
270-second ALNS plus 60-second MIP benchmark, the runtime policy beat the simultaneous static
control on all four extreme problems. Its geometric objective ratio was 0.97514 before MIP and
0.97487 after MIP, equivalent to improvements of 2.49% and 2.51%. All twelve required selected
solutions were feasible.

One validation gap is material: the 60-second dense result reported as support for the final short
dense policy used an update interval of 50, while production uses 20 in that regime. The compact
portfolio and schedule starts were tested, but their exact production combination was not rerun.

## 1. Scope and evidence boundary

This report gives full detail only for the last behavior-changing tuning, commit
`8259dcd`. It intentionally does not reproduce earlier tuning campaigns, multi-seed
studies, polygon experiments, or historical default comparisons.

The next commit, `4c5a1bc`, refactored the selected portfolios, renamed
`seeded_curated` to `standard`, and replaced exclusion strings with explicit
compact profiles. Its stated intent was to preserve the selected behavior. It ran an 8/8-feasible
10-second smoke test but did not repeat the complete tuning campaign. Commit `f498421`
only changed submission packaging.

The raw campaign artifacts and per-job logs still exist in this working copy under
`tmp/`, but that directory is ignored by Git. The tuning commit and this report are
versioned; the raw JSONs are not.

## 2. Objective and measurement conventions

For a feasible complete solution $K$, the official objective is

```math
Z(K) = w_1 Z_1(K) + w_2 Z_2(K) + w_3 Z_3(K),
```

where $Z_1$ is total tardiness, $Z_2$ is floored normalized workload imbalance, and $Z_3$ is
the bay-preference penalty. All reported objectives use this floored official objective, and lower
is better.

During ALNS operator selection, MIP was disabled. A stated 60-, 180-, 270-, or 600-second budget
therefore covered native preprocessing, greedy multi-start construction, and ALNS. The final
required benchmark separately allocated 270 seconds to that search phase and 60 seconds to the
unchanged solution-bundle MIP.

For an ordinary bracketed cohort, let $C_p^-$ and $C_p^+$ be the control-before and control-after
objectives for problem $p$, and $X_p$ be a candidate objective. The reported
aggregate is

```math
R =
\exp\left(
\frac{1}{|P|}
\sum_{p\in P}
\log\frac{X_p}{\sqrt{C_p^-C_p^+}}
\right).
```

Thus, $R<1$ favors the candidate. Robust W/N/L counts a candidate below both controls, inside
their envelope, or above both controls. The controls use the same random seed; bracketing addresses
wall-clock drift rather than providing independent random replications.

## 3. Runtime classifier

Let $\widetilde P_i=\max(1,P_i)$. The tuning uses

```math
d =
\frac{\sum_i\widetilde P_i}
{m\max(1,\max_i D_i-\min_i R_i)},
\qquad
\bar s =
\frac{1}{n}
\sum_i(D_i-R_i-\widetilde P_i).
```

Classification is evaluated in this order:

1. extreme if $n\ge240$ and $d\ge13$;
1. otherwise dense if $d>8.5$ or $\bar s>3$; and
1. easy otherwise.

The rule does not read the problem name or number. On the 40 stage-1 problems, it maps problems
1--20 and 22 to easy, 21 and 23--36 to dense, and 37--40 to extreme. Mean slack catches problem 24,
the density outlier. In the throughput data reused to design the classifier, density had a Pearson
correlation of 0.699 with milliseconds per ALNS iteration.

The total evaluator budget is split in the fixed 90:20 ALNS/MIP ratio:

```math
t_{\mathrm{ALNS}}=\frac{9}{11}t_{\mathrm{total}},
\qquad
t_{\mathrm{MIP}}=\frac{2}{11}t_{\mathrm{total}}.
```

Accordingly, the 120-second dense ALNS threshold corresponds to a total limit of about 146.7
seconds, and the 450-second extreme threshold corresponds to 550 seconds total.

## 4. Selected policy

| Runtime class | ALNS budget | Initial portfolio  |    Destroy profile | Update interval |
| ------------- | ----------: | ------------------ | -----------------: | --------------: |
| Easy          |         Any | Diverse, 8 starts  |       Standard, 14 |              20 |
| Dense         |    $<120$ s | Schedule, 6 starts |  Dense compact, 12 |              20 |
| Dense         |  $\ge120$ s | Schedule, 6 starts |     Dense full, 16 |              50 |
| Extreme       |    $<450$ s | Schedule, 6 starts | Extreme compact, 8 |              20 |
| Extreme       |  $\ge450$ s | Schedule, 6 starts |   Extreme full, 15 |              20 |

### 4.1 Initial-solution portfolios

The primary construction is always release ordered, uses the official score, and searches all bays
and orientations. The lowest official objective among all completed starts becomes the ALNS
incumbent.

| Start                 | Block order       | Score             | Orientation limit | Schedule | Diverse |
| --------------------- | ----------------- | ----------------- | ----------------: | :------: | :-----: |
| Primary               | Release           | Official          |               All |   Yes    |   Yes   |
| Release/bbox/o6       | Release           | Bounding box      |                 6 |   Yes    |   Yes   |
| Release/preference/o6 | Release           | Preference biased |                 6 |   Yes    |   Yes   |
| Release/bbox/all      | Release           | Bounding box      |               All |   Yes    |   Yes   |
| Release/preference/o4 | Release           | Preference biased |                 4 |   Yes    |   Yes   |
| EDD/bbox/o4           | Earliest due date | Bounding box      |                 4 |   Yes    |   Yes   |
| Preference/bbox/o4    | Preference regret | Bounding box      |                 4 |    No    |   Yes   |
| Preference/bbox/all   | Preference regret | Bounding box      |               All |    No    |   Yes   |

Across matched dense and extreme candidates, the schedule portfolio reduced summed initial
construction time by 23.7%--25.9%, approximately the reported 25% saving.

### 4.2 Destroy neighborhood size

An operator suffix `qNN` is a fraction $f$ of the block count. The realized number of
removed blocks is fixed for that operator at ALNS startup:

```math
q =
\operatorname{clamp}
\left(
\operatorname{round}_{\mathrm{even}}(nf),
12,
20
\right),
```

with the bounds adjusted to keep $1\le q\le n$.

All profiles contain three random sizes, schedule clustering, and three stochastic mixed-score
operators. The mixed features are tardiness, waiting, removable workload imbalance, preference
penalty, congestion, and geometry, min-max normalized in the current solution.

| Mixed operator   | Weights in feature order             | Rank exponent |
| ---------------- | ------------------------------------ | ------------: |
| Objective r4 q06 | (0.35, 0.05, 0.25, 0.20, 0.10, 0.05) |             4 |
| Schedule r2 q06  | (0.30, 0.25, 0.05, 0.05, 0.25, 0.10) |             2 |
| Space r2 q06     | (0.10, 0.10, 0.10, 0.05, 0.40, 0.25) |             2 |

The tuned portfolio membership is:

| Operator or group      | Standard | Dense compact | Dense full | Extreme compact | Extreme full |
| ---------------------- | :------: | :-----------: | :--------: | :-------------: | :----------: |
| Random q03, q12, q40   |   Yes    |      Yes      |    Yes     |       Yes       |     Yes      |
| Schedule cluster q06   |   Yes    |      Yes      |    Yes     |       Yes       |     Yes      |
| Related q06            |   Yes    |      No       |    Yes     |       No        |     Yes      |
| Slack-related q04      |   Yes    |      Yes      |    Yes     |       No        |     Yes      |
| Slack-related q08      |   Yes    |      No       |    Yes     |       No        |     Yes      |
| Waiting q06            |   Yes    |      Yes      |    Yes     |       No        |     Yes      |
| Tardy q08              |   Yes    |      Yes      |    Yes     |       No        |     Yes      |
| Temporal q08           |   Yes    |      No       |    Yes     |       No        |     Yes      |
| Overload q08           |   Yes    |      No       |    Yes     |       No        |     Yes      |
| Three mixed operators  |   Yes    |      Yes      |    Yes     |       Yes       |     Yes      |
| Objective-related q04  |    No    |      Yes      |    Yes     |       Yes       |     Yes      |
| Preference-related q08 |    No    |      Yes      |    Yes     |       No        |      No      |
| **Total**              |  **14**  |    **12**     |   **16**   |      **8**      |    **15**    |

Objective-related q04 seeds the block with the largest weighted contribution from tardiness,
removable imbalance, and preference loss, then expands through same-bay related placements.
Preference-related q08 uses the largest preference penalty as its seed. Compact profiles remove
operators whose extra diversity did not justify their short-budget cost.

### 4.3 Parameters held constant

The last tuning changed runtime classification, initial portfolio, destroy portfolio, and the long
dense update interval. The following settings were controls, not newly tuned in this campaign:

| Parameter                              | Retained value                                         |
| -------------------------------------- | ------------------------------------------------------ |
| Random seed                            | 2026                                                   |
| Repair portfolio                       | All 13 selected repair operators                       |
| Repair pruning in production           | None                                                   |
| Candidate count per orientation        | `phi_num=3`                                            |
| Entry-time events                      | `event_mode=1`                                         |
| Position order                         | Diagonal, `kappa_mode=0`                               |
| Destroy bounds                         | 12--20 blocks                                          |
| Objective / wait / compactness weights | 1 / 0.01 / 0.001                                       |
| Bounding-box / block-area scales       | 200 / 160                                              |
| Temperature fraction / terminal ratio  | 0.01 / 0.001                                           |
| Exploration smoothing / reaction       | 0.12 / 0.25                                            |
| Outcome rewards                        | Best 8, improving 3, equal 0.25, worse 0.1, rejected 0 |
| Bundle mode                            | Accepted solutions; generated phi candidates disabled  |
| MIP                                    | Unchanged                                              |

`event_mode=1` remains the production default and retains both directional equality times.
The later `event_mode=2` alternative keeps only exact per-placement sparsifying events and was not part of this tuning campaign.

The 13 repairs are constrained-medium, long-bbox, preference-fast, urgent-fast, random-fast,
constrained-fast, release-medium, large-full, release/preference/area zero-wait,
release/objective/height zero-wait, large/objective/height zero-wait,
hybrid/objective/area zero-wait, and preference/preference/height zero-wait.

Destroy and repair families are sampled and adapted independently. For either family
$\mathcal U$, an operator $h$ selected in an update window receives

```math
w_h\leftarrow
(1-\rho)\max(0.05,w_h)
+\rho\max\left(0.05,\frac{R_h}{t_h}\right),
\qquad \rho=0.25,
```

and

```math
p_h =
\frac{0.12}{|\mathcal U|}
+0.88\frac{w_h}{\sum_{q\in\mathcal U}w_q}.
```

Here $R_h/t_h$ is reward per accumulated repair second. The 12% term is total uniform
exploration mass, not a per-operator probability floor.

Worse solutions use elapsed-budget simulated annealing:

```math
\Pr(\mathrm{accept}) =
\exp\left(-\frac{\Delta}{T(f)}\right),
\qquad
T(f)=T_0(0.001)^f,
\qquad
T_0=\max(1,0.01Z(S_0)).
```

There is no restart, reheating, stagnation counter, or patience stop. Production stops at the
shared construction/ALNS deadline and returns the best complete solution found.

## 5. Latest-campaign design and inventory

All selection jobs used stage-1 problems, seed 2026, eight concurrent processes, one NFP thread per
job, and no MIP. Except for the 600-second extreme comparison, each candidate had one run per
problem. Control-before and control-after were same-seed repeats. The final benchmark used one NFP
and one MIP thread per job so that eight processes could run concurrently.

| Cohort                    | Problems                       | Configurations |    Jobs | Feasible | Aggregate elapsed |    Iterations |
| ------------------------- | ------------------------------ | -------------: | ------: | -------: | ----------------: | ------------: |
| Dense 60 s                | 21, 23, 25, 28, 31, 32, 34, 36 |              6 |      48 |       48 |       2,885.896 s |       147,823 |
| Extreme 60 s              | 37--40                         |              5 |      20 |       20 |       1,205.622 s |        15,320 |
| Dense 180 s               | 21, 23, 25, 28, 31, 32, 34, 36 |              6 |      48 |       48 |       8,647.700 s |       526,394 |
| Extreme 270 s             | 37--40                         |              6 |      24 |       24 |       6,491.140 s |       142,014 |
| Extreme 600 s             | 37--40                         |              4 |      16 |       16 |       9,611.264 s |       230,030 |
| Required easy 270+60 s    | 1--4, 17--20                   |              1 |       8 |        8 |       2,345.815 s |     2,292,808 |
| Required extreme 270+60 s | 37--40                         |              2 |       8 |        8 |       2,579.688 s |        46,846 |
| **Total**                 |                                |                | **172** |  **172** |  **33,767.125 s** | **3,401,235** |

The campaign consumed 9.380 aggregate solver-hours, including 8.465 aggregate ALNS hours and
599.669 aggregate MIP seconds. The seven batches ran in about 77 minutes 56 seconds of wall time,
from the first job log at 15:11:38 to the final artifact at 16:29:34 KST.

### 5.1 Exact cohort configurations

The static controls used the standard 14-destroy portfolio, diverse eight-start construction, and
update interval 20.

- Dense 60 seconds tested full/diverse, full/schedule, repair-pruned full/schedule, and
  compact/schedule candidates. All four dense candidates used update interval 50. The repair-pruned
  candidate excluded `random_fast`, `constrained_fast`, and
  `preference_pref_height_greedy`.
- Extreme 60 seconds tested full/schedule, repair-pruned full/schedule, and compact/schedule. The
  repair-pruned candidate excluded `preference_fast`, `urgent_fast`,
  `random_fast`, `constrained_fast`,
  `hybrid_obj_area_greedy`, and
  `preference_pref_height_greedy`. All used update interval 20.
- Dense 180 seconds crossed full versus compact destroy profiles with diverse versus schedule
  starts. All four candidates used update interval 50.
- Extreme 270 seconds crossed full versus compact destroy profiles with diverse versus schedule
  starts. All four candidates used update interval 20.
- Extreme 600 seconds compared two full/schedule repetitions with two compact/schedule
  repetitions, all at update interval 20.
- The final required extreme comparison ran static control and compact/schedule runtime policy
  simultaneously. The eight easy problems ran the unchanged static policy only.

## 6. Aggregate candidate results

| Cohort        | Candidate                     | Geometric ratio |      Robust W/N/L | Worst ratio |
| ------------- | ----------------------------- | --------------: | ----------------: | ----------: |
| Dense 60 s    | Full, diverse                 |          0.9802 |             4/2/2 |       1.110 |
|               | Full, schedule                |          1.0129 |             3/1/4 |       1.094 |
|               | Repair-pruned schedule        |          1.0026 |             4/0/4 |       1.093 |
|               | **Compact schedule**          |      **0.9839** |         **3/5/0** |   **1.067** |
| Extreme 60 s  | Full schedule                 |          1.0125 |             1/1/2 |       1.049 |
|               | Repair-pruned schedule        |          1.0134 |             1/0/3 |       1.036 |
|               | **Compact schedule**          |      **0.9944** |         **2/2/0** |   **1.002** |
| Dense 180 s   | Full, diverse                 |          0.9650 |             4/1/3 |       1.168 |
|               | **Full, schedule, update 50** |      **0.9437** |         **5/1/2** |   **1.035** |
|               | Compact, diverse              |          0.9765 |             4/1/3 |       1.062 |
|               | Compact, schedule             |          0.9582 |             4/2/2 |       1.086 |
| Extreme 270 s | Full, diverse                 |          0.9957 |             2/1/1 |       1.064 |
|               | Full, schedule                |          0.9550 |             3/0/1 |       1.006 |
|               | Compact, diverse              |          0.9709 |             3/1/0 |       0.985 |
|               | **Compact, schedule**         |      **0.9424** |         **4/0/0** |   **0.974** |
| Extreme 600 s | Compact / full pooled         |          1.0088 | 2 wins / 2 losses |       1.034 |

The selected dense 60-second candidate was not the lowest aggregate-ratio candidate. Full/diverse
had a slightly lower geometric ratio, but two robust losses and a 1.110 worst case. Compact/schedule
had no robust loss, lower construction cost, and a 1.067 worst case. This was a robustness and
runtime-overhead choice.

At 600 seconds, compact beat full on problems 37 and 40 but lost on 38 and 39. Compact/full had a
pooled ratio of 1.0088, so the long extreme policy selects full. This row compares two repeated
profile midpoints and is not a control-envelope W/N/L count.

## 7. Per-problem selected confirmation

Controls are shown as before/after. Ratios use their geometric midpoint.

### 7.1 Dense, 60 seconds

The selected artifact configuration was compact schedule with update interval **50**.

| Problem |              Controls |  Selected |  Ratio | Robust |
| ------: | --------------------: | --------: | -----: | :----: |
|      21 |     513,680 / 500,431 |   448,648 | 0.8849 |   W    |
|      23 | 2,402,186 / 2,373,446 | 2,329,504 | 0.9756 |   W    |
|      25 |     231,100 / 225,391 |   230,548 | 1.0102 |   N    |
|      28 | 1,441,695 / 1,471,981 | 1,385,823 | 0.9513 |   W    |
|      31 | 6,706,740 / 6,573,024 | 6,623,295 | 0.9976 |   N    |
|      32 | 2,416,439 / 2,298,682 | 2,321,359 | 0.9850 |   N    |
|      34 |     450,914 / 392,129 |   448,570 | 1.0668 |   N    |
|      36 |     121,257 / 125,672 |   124,631 | 1.0096 |   N    |

Aggregate: 0.983854, robust 3/5/0, 25,292 selected-candidate iterations.

### 7.2 Extreme, 60 seconds

| Problem |                Controls | Compact schedule |  Ratio | Robust |
| ------: | ----------------------: | ---------------: | -----: | :----: |
|      37 |   3,849,480 / 3,910,244 |        3,887,968 | 1.0021 |   N    |
|      38 | 45,299,579 / 45,865,991 |       45,203,621 | 0.9917 |   W    |
|      39 |   9,353,352 / 9,771,743 |        9,457,572 | 0.9893 |   N    |
|      40 |   2,182,131 / 2,182,131 |        2,170,060 | 0.9945 |   W    |

Aggregate: 0.994375, robust 2/2/0, 3,077 selected-candidate iterations.

### 7.3 Dense, 180 seconds

| Problem |              Controls | Full schedule, update 50 |  Ratio | Robust |
| ------: | --------------------: | -----------------------: | -----: | :----: |
|      21 |     438,942 / 491,587 |                  394,478 | 0.8492 |   W    |
|      23 | 2,299,181 / 2,424,067 |                2,010,927 | 0.8518 |   W    |
|      25 |     207,424 / 210,532 |                  202,556 | 0.9693 |   W    |
|      28 | 1,469,286 / 1,384,056 |                1,261,010 | 0.8843 |   W    |
|      31 | 5,877,183 / 5,724,724 |                5,799,303 | 0.9998 |   N    |
|      32 | 1,945,782 / 2,038,649 |                1,944,615 | 0.9764 |   W    |
|      34 |     369,267 / 375,029 |                  385,198 | 1.0351 |   L    |
|      36 |     117,863 / 118,441 |                  118,649 | 1.0042 |   L    |

Aggregate: 0.943718, robust 5/1/2, 89,909 selected-candidate iterations.

### 7.4 Extreme, 270 seconds

| Problem |                Controls | Compact schedule |  Ratio | Robust |
| ------: | ----------------------: | ---------------: | -----: | :----: |
|      37 |   3,289,909 / 3,325,919 |        3,194,739 | 0.9658 |   W    |
|      38 | 39,686,773 / 39,726,131 |       36,815,935 | 0.9272 |   W    |
|      39 |   8,802,730 / 8,357,859 |        7,758,888 | 0.9046 |   W    |
|      40 |   1,870,154 / 1,948,708 |        1,858,476 | 0.9735 |   W    |

Aggregate: 0.942351, robust 4/0/0, 24,333 selected-candidate iterations.

### 7.5 Extreme, 600 seconds

This cohort used two full and two compact same-seed repetitions per problem.

| Problem |        Full repetitions |     Compact repetitions | Compact/full |
| ------: | ----------------------: | ----------------------: | -----------: |
|      37 |   3,083,845 / 2,971,752 |   3,045,207 / 2,922,684 |       0.9855 |
|      38 | 36,313,528 / 33,457,152 | 36,314,108 / 35,735,361 |       1.0335 |
|      39 |   7,617,767 / 7,778,993 |   8,096,759 / 7,711,107 |       1.0265 |
|      40 |   1,723,484 / 1,700,861 |   1,816,902 / 1,583,088 |       0.9906 |

Pooled compact/full ratio: 1.008773. Full-profile repetitions totaled 114,465 iterations; compact
repetitions totaled 115,565.

## 8. Operator diagnostics

For the selected compact-schedule candidate on extreme problems at 270 seconds,
objective-related q04 was selected 2,412 times and earned reward 1,188.05. Its reward-share divided
by selection-share was 1.446, the strongest destroy efficiency in that cohort.

| Destroy operator      | Selections |   Reward | Reward-share / selection-share |
| --------------------- | ---------: | -------: | -----------------------------: |
| Objective-related q04 |      2,412 | 1,188.05 |                          1.446 |
| Random q03            |      6,676 | 2,620.45 |                          1.152 |
| Objective mix r4 q06  |      2,891 |   953.25 |                          0.968 |
| Random q12            |      2,182 |   688.15 |                          0.926 |
| Schedule mix r2 q06   |      3,240 |   967.65 |                          0.877 |
| Space mix r2 q06      |      3,390 |   957.80 |                          0.829 |
| Random q40            |      2,007 |   525.90 |                          0.769 |
| Schedule cluster q06  |      1,535 |   387.50 |                          0.741 |

The highest mean final repair probabilities were release/objective/height zero-wait (0.332),
release-medium (0.200), release/preference/area zero-wait (0.130), large-full (0.083), and
long-bbox (0.058). Repair-pruned candidates lost on aggregate in both 60-second screens, so the
13-repair portfolio was retained.

## 9. Final 270-second ALNS plus 60-second MIP benchmark

All selected solutions were feasible. MIP status 2 means optimal and status 9 means the time limit
was reached with a feasible incumbent.

### 9.1 Easy selected results

| Problem | Class | Pre-MIP | Post-MIP | Delta | $Z_1/Z_2/Z_3$   | MIP status and gap        |
| ------: | ----- | ------: | -------: | ----: | --------------- | ------------------------- |
|       1 | Easy  |   1,499 |    1,499 |     0 | 0 / 157 / 2     | Optimal, 0%               |
|       2 | Easy  |   3,690 |    3,690 |     0 | 0 / 144 / 15    | Optimal, 0%               |
|       3 | Easy  |  39,050 |   39,050 |     0 | 0 / 2,330 / 105 | Optimal, 0%               |
|       4 | Easy  |  15,946 |   15,946 |     0 | 0 / 2,278 / 0   | Optimal, approximately 0% |
|      17 | Easy  |  54,308 |   54,308 |     0 | 0 / 6,794 / 204 | Optimal, 0%               |
|      18 | Easy  |  23,343 |   23,343 |     0 | 0 / 4,406 / 43  | Time limit, 8.698%        |
|      19 | Easy  |  52,781 |   52,781 |     0 | 0 / 4,118 / 273 | Optimal, 0%               |
|      20 | Easy  |  64,873 |   64,873 |     0 | 0 / 2,208 / 413 | Time limit, 7.275%        |

### 9.2 Extreme selected results

| Problem | Class   |    Pre-MIP |   Post-MIP |  Delta | $Z_1/Z_2/Z_3$         | MIP status and gap |
| ------: | ------- | ---------: | ---------: | -----: | --------------------- | ------------------ |
|      37 | Extreme |  3,196,719 |  3,190,034 |  6,685 | 790 / 6,041 / 888     | Time limit, 3.408% |
|      38 | Extreme | 37,927,583 | 37,895,508 | 32,075 | 2,728 / 1,942 / 5,064 | Time limit, 3.631% |
|      39 | Extreme |  8,057,874 |  8,026,981 | 30,893 | 541 / 1,107 / 5,396   | Optimal, 0%        |
|      40 | Extreme |  1,898,029 |  1,892,283 |  5,746 | 2,652 / 4,475 / 9,148 | Time limit, 0.166% |

MIP improved 4/12 selected solutions, all in the extreme class, by 75,399 objective units. The
geometric post/pre ratio across the twelve selected runs was 0.999183.

### 9.3 Simultaneous extreme-class control

| Problem |         Static pre/post |        Runtime pre/post | Pre change | Post change |
| ------: | ----------------------: | ----------------------: | ---------: | ----------: |
|      37 |   3,253,172 / 3,243,173 |   3,196,719 / 3,190,034 |    -1.735% |     -1.638% |
|      38 | 38,850,561 / 38,822,723 | 37,927,583 / 37,895,508 |    -2.376% |     -2.388% |
|      39 |   8,468,100 / 8,462,472 |   8,057,874 / 8,026,981 |    -4.844% |     -5.146% |
|      40 |   1,916,106 / 1,907,999 |   1,898,029 / 1,892,283 |    -0.943% |     -0.824% |

The runtime policy won 4/4. Its geometric ratios were 0.975143 pre-MIP and 0.974872 post-MIP.
Treating the eight unchanged easy policies as conceptual ties gives 0.991645 pre-MIP and 0.991553
post-MIP across the required twelve. These easy cases were not paired with simultaneous controls,
so the all-twelve statistic is a policy-change summary, not a twelve-pair experimental comparison.

## 10. Decision

The last tuning promoted the runtime policy in Section 4. The strongest evidence is:

- the compact extreme schedule policy at 270 seconds, with a 0.9424 ratio and 4/4 robust wins;
- the full dense schedule policy at 180 seconds, with a 0.9437 ratio;
- the final extreme 270+60 comparison, with 4/4 wins against simultaneous static controls; and
- the 600-second extreme reversal, which supports restoring the full profile at long budgets.

The schedule portfolio is selected for dense and extreme classes because it consistently saves
about one quarter of construction time and combines well with the winning long-dense and
medium-extreme profiles. The unchanged 13-repair portfolio remains because the short repair-pruning
screens were not competitive.

## 11. Limitations and reproducibility risks

1. **Dense-short update mismatch.** The 60-second dense winner used update interval 50. Production
   uses 20 below 120 ALNS seconds. No exact compact-dense + schedule + update-20 confirmation is
   present in the latest artifacts.
1. **No dense final MIP validation.** The required end-to-end benchmark contains easy and extreme
   problems only. Dense evidence is pre-MIP.
1. **Single seed.** Every latest-campaign job used seed 2026. Same-seed control repeats measure
   wall-clock variability, not between-seed robustness.
1. **Threshold interpolation.** The dense boundary at 120 seconds was inferred from 60 and 180
   seconds. The extreme boundary at 450 seconds was inferred from 270 and 600 seconds. Neither
   boundary was tested locally.
1. **Classifier overfitting risk.** Thresholds were chosen to recover tiers on the same 40 stage-1
   problems whose throughput informed the features. There is no held-out instance cohort.
1. **Wall-clock and contention noise.** Eight processes shared the development machine. Identical
   controls can differ because a wall-clock run executes a variable number of iterations.
1. **MIP incompleteness.** Five selected final MIP runs ended at their time limit with nonzero gaps.
   Their incumbents are feasible, but not proven optimal over the restricted bundle.
1. **Unversioned raw evidence.** JSON results, config grids, and logs are ignored under
   `tmp/`. A fresh clone cannot independently recompute every ratio from committed data.
1. **Source provenance.** The results predate the `4c5a1bc` refactor and current
   uncommitted solver documentation changes. The refactor has smoke-test, not full-campaign,
   equivalence evidence.
1. **Environment provenance.** The campaign used the `ogc2026` environment and a local
   macOS release build, but complete hardware, compiler, solver-license, and package-build
   fingerprints were not recorded.

## 12. Artifact manifest

1. `tmp/runtime-policy-hard-screen8-60s.json`

   SHA-256: `d46f77916234307353d1fa350a8594aea89c128012dc725eef0ec44cb85bffeb`

1. `tmp/runtime-policy-extreme4-60s.json`

   SHA-256: `5110b921117db0b140fbc54868e9e2b5caf57d2b2a9d83028b8f1ba85db46b0a`

1. `tmp/runtime-policy-hard-confirm8-180s.json`

   SHA-256: `19fa2ea3d9141ed030ff9ea9214e7f9b41f364cc95b5f5efcdb06126c72eafd8`

1. `tmp/runtime-policy-extreme-confirm4-270s.json`

   SHA-256: `1ccaa4db8cf951e6b430134c21a209684bfae3693e47d6a7e520abb2b5406124`

1. `tmp/runtime-policy-extreme4-600s.json`

   SHA-256: `a041fe270fd45146eada8008b512aae3a6507a76bbdf5fb2af8ed1e8d5d9a70e`

1. `tmp/runtime-policy-required-easy8-270s-mip60s.json`

   SHA-256: `9d72dafb5f1acc4102943cd9fac3b12624494e100c7a4d8a300b171c9d439b88`

1. `tmp/runtime-policy-required-extreme4-270s-mip60s.json`

   SHA-256: `6f223895183eea2bcfd9edabff8ce20f0cf468c2c0d5546594fd9253025a2fb2`

Per-job logs are in the corresponding timestamped directories under
`tmp/benchmark_logs/`.

## 13. Source references

- [OGC 2026 problem statement](https://github.com/ogchallenge/ogc/blob/main/2026/assets/ogc2026_problem_statement.pdf)
- [Solver overview](ALGORITHM.md)
- [Greedy and ALNS implementation reference](GREEDY_ALNS.md)
- [Runtime policy](ogc2026/baseline/src/runtime_policy.py)
- [Destroy portfolio construction](ogc2026/baseline/src/native/cpp/search/operators/destroy_portfolio.cpp)
- [Destroy selection](ogc2026/baseline/src/native/cpp/search/operators/destroy_selection.cpp)
- [Initial portfolio](ogc2026/baseline/src/native/cpp/search/operators/initial_portfolio.cpp)
- [Repair portfolio](ogc2026/baseline/src/native/cpp/search/operators/repair_portfolio.cpp)
- [ALNS acceptance and adaptation](ogc2026/baseline/src/native/cpp/search/alns.cpp)

## 14. Time-normalization and fixed-cost ablation

The production updater divides each operator's accumulated reward by its accumulated repair time.
The same outer repair duration is charged to the selected destroy operator and the selected composite repair profile, which includes the repair-order and candidate-score choices, so the measurement cannot isolate either side's actual cost.
It also makes adaptation sensitive to scheduler and timing noise.

### 14.1 Alternatives

The ablation compared the production reward-per-second policy with three timing-independent policies.

- Raw reward used the accumulated reward directly.
- The two-tier policy divided destroy rewards by fixed penalties 1.00 or 1.45 and repair rewards by 1.00 or 1.35.
- The three-tier policy divided destroy rewards by fixed penalties 1.00, 1.20, or 1.70 and repair rewards by 1.00, 1.15, or 1.45.

The fixed groups were ranked using average operator costs from earlier full-budget four-thread timing logs.
The two-tier slow destroy group contained preference-related q08, random q12, and random q40, while its slow repair group contained large-full and long-full-bbox.
The three-tier policy retained those slow groups and placed objective-related q04, slack-related q04, and waiting q06 in the fast destroy group.
Its fast repair group contained hybrid-objective-area-greedy, random-fast, constrained-fast, preference-preference-height-greedy, preference-fast, and urgent-fast.
All remaining operators were in the middle group.
The penalties were fixed before each run, and no live duration affected the alternative policies' adaptive decisions.

### 14.2 Fixed-work repeatability

The repeatability check used stage-1 test problem 1, 300 ALNS iterations, seed 2026, four repair threads, and no MIP.
Three production-policy repetitions reached the same objective but diverged after adaptation, with accepted-move counts 195, 179, and 183 and bundle sizes 2,313, 2,245, and 2,320.
Three raw-reward repetitions matched exactly in objective, accepted-move count, bundle size, operator selections, and final weights.
Duplicate two-tier and three-tier repetitions also matched exactly.
Removing live timing therefore eliminates this source of fixed-work nondeterminism.
Production wall-clock runs can still diverge because the stop boundary and elapsed-budget annealing remain time-dependent.

### 14.3 Quality screen

The quality screen used two same-seed repetitions per policy and instance, four threads, and no MIP.
It covered all six stage-1 test problems at 20 seconds and stage-2 problems 17-20 and 37-40 at 25 seconds.
All returned solutions were feasible.
Ratios below 1.0 favor the candidate over production time normalization.

| Policy      | Stage-1 pooled ratio | Stage-1 geometric ratio | Stage-1 W/T/L | Stage-2 pooled ratio | Stage-2 geometric ratio | Stage-2 W/T/L |
| ----------- | -------------------: | ----------------------: | ------------: | -------------------: | ----------------------: | ------------: |
| Raw reward  |             0.997983 |                0.999725 |         2/2/2 |             1.010405 |                1.004331 |         3/0/5 |
| Two tiers   |             0.999739 |                1.006640 |         2/2/2 |             1.030527 |                1.024050 |         1/0/7 |
| Three tiers |             0.991959 |                0.997994 |         3/2/1 |             1.045061 |                1.032267 |         2/0/6 |

Raw rewards were effectively tied on stage 1 and slightly worse on stage 2.
The three-tier policy was strongest on stage 1 but failed to generalize, and both grouped policies were materially worse on stage 2.
The timing-independent alternatives were therefore rejected, and the production reward-per-second policy remains unchanged.
The raw evidence is stored in `tmp/time-normalization-*.json*` and `tmp/fixed-cost*.json*`.

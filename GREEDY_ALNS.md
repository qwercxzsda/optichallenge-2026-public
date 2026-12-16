# Greedy construction and adaptive search

[Illustrated walkthrough](docs/walkthrough.md) · [Source](ogc2026/baseline/src/native/cpp/search/) · [Search experiments](reports/README.md#schedule-quality) · [Historical tuning log](ALNS_TUNING.md)

This reference describes the competition wrapper’s tuned policy. The demonstration and benchmark runner can select other settings. An axis-aligned bounding box (AABB) is the smallest rectangle parallel to the coordinate axes that contains every layer of a block.

## Search pipeline

The native search has two phases:

1. Build several complete greedy solutions and keep the one with the lowest official objective.
1. Improve that incumbent with ALNS. Each iteration independently selects a destroy operator and a
   repair operator, removes a fixed-size neighborhood, reconstructs a complete solution, applies a
   simulated-annealing acceptance rule, and updates the best complete incumbent.

The production entry point always uses the diverse initial portfolio and chooses destroy and repair portfolios from instance features and the supplied time limit.
It never branches on the instance name or an assumed evaluation budget.
Slab creation, native preprocessing and initial construction consume part of the budget before ALNS begins.
Worker results merge in task order. Fixed iterations alone do not guarantee identical trajectories because operator adaptation reads the measured repair time. See [comparing runs](docs/running.md#comparing-runs).

Throughout this document, the effective duration of block $i$ is

```math
\tilde P_i := \max(1, P_i),
```

because EXIT operations precede ENTRY operations on the same day.

## Greedy initial solution

### Construction loop

For a search operator $g$, construction begins with an empty placement set. Blocks are ordered by
the operator's block-order rule and inserted one at a time. For each block, the solver:

1. orders and optionally limits the bays;
1. orders and optionally limits the orientations;
1. enumerates relevant entry times;
1. scans integer positions in the orientation's feasible bay domain;
1. rejects spatially infeasible positions with the collision mask;
1. rejects positions that would make same-time ENTRY or EXIT precedence cyclic;
1. retains up to `phi_num` valid positions at the first feasible retained time for each selected bay and orientation; and
1. selects the candidate with the lowest operator score.

The [insertion engine](ogc2026/baseline/src/native/cpp/search/insertion/block_inserter.cpp) builds an ordered list of bay and orientation pairs and removes those with empty containment domains.
It uses the viable pairs inside both operator limits when that set is nonempty and otherwise uses the viable pairs outside the limits.
There is no second unrestricted retry.
The forced-placement fallback schedules the block after every overlapping placement in the first preference-ordered bay and AABB-area-ordered orientation that can contain it.
The fallback is spatially and temporally feasible because it places the block in an empty bay interval; it raises an error if no orientation fits any bay.

For competition instances in which every block fits at least one bay/orientation, every construction
is complete. Within multi-start construction, the official floored objective chooses the winning
complete solution; individual candidates are compared with the operator score below. ALNS later
uses the same floored objective for acceptance and incumbent comparison.

### Initial portfolios

The primary start is always `initial_release_official`: release-time block order, official score
weights, every bay, and every orientation.
`initial_portfolio="single"` runs only this start.
`initial_portfolio="diverse"` selects the eight-start portfolio below.
The configured initial portfolio is independent of `max_alns_iterations`; a fixed iteration limit of zero skips ALNS but does not suppress initial starts.
Initial construction never checks the wall-clock deadline.
The enabled operators execute sequentially in their fixed order.
Each start reuses the same `BlockInserter` and its `repair_threads` collision-mask workspaces.
The fixed portfolio order preserves the first-start objective tie-break.

The **diverse** portfolio contains eight starts including the primary:

| Start                           | Block order       | Score profile     | Orientation limit |
| ------------------------------- | ----------------- | ----------------- | ----------------: |
| `initial_release_official`      | release           | official          |               all |
| `initial_release_bbox_o6`       | release           | bounding box      |                 6 |
| `initial_preference_bbox_o4`    | preference regret | bounding box      |                 4 |
| `initial_release_preference_o6` | release           | preference biased |                 6 |
| `initial_release_bbox_oall`     | release           | bounding box      |               all |
| `initial_preference_bbox_oall`  | preference regret | bounding box      |               all |
| `initial_release_preference_o4` | release           | preference biased |                 4 |
| `initial_edd_bbox_o4`           | EDD               | bounding box      |                 4 |

All initial starts consider every bay. An orientation limit applies after orientations are sorted by
ascending AABB area, then height, then width.

### Block ordering rules

The same ordering implementation is shared by initial construction and ALNS repair. Stable sorting
preserves the incoming order when all listed keys tie.

| Order         | Priority, from first to last                                                                     |
| ------------- | ------------------------------------------------------------------------------------------------ |
| `release`     | smaller release time                                                                             |
| `edd`         | smaller due date, processing time, then release time                                             |
| `large`       | larger maximum orientation AABB area                                                             |
| `long`        | larger $\tilde P_i$ times maximum AABB area, smaller slack, then due date                        |
| `constrained` | fewer feasible bay-orientation pairs, smaller slack, then larger AABB area                       |
| `preference`  | larger gap between the best and second-best bay preference, earlier due date, then smaller slack |
| `critical`    | smaller slack, longer duration, larger AABB area, then earlier due date                          |
| `hybrid`      | larger normalized weighted priority, smaller slack, then block ID                                |
| `random`      | seeded random shuffle                                                                            |

Slack is $D_i-R_i-\tilde P_i$. A bay-orientation pair is counted as feasible when its translated
AABB domain is nonempty; this option count does not perform collision checks.

The hybrid priority is

```math
0.35c_i^{\mathrm{slack}}
{}+0.30c_i^{\mathrm{impact}}
{}+0.20c_i^{\mathrm{scarcity}}
{}+0.15c_i^{\mathrm{regret}},
```

where each feature is min-max normalized over the blocks being repaired. Small slack and few
options are favorable; large duration-AABB impact and large preference regret are favorable. A
constant feature contributes zero.

## Candidate generation and ordering

### Bay order

`preference` sorts bays by descending $S_{ij}$. `objective` estimates the change produced by
assigning the block to each bay before geometry is considered:

```math
\lambda_L w_2\Delta\tilde Z_2 + \lambda_S w_3\rho_{ij}.
```

The lowest estimate is searched first. A nonnegative bay limit truncates the resulting order.

### Orientation order

`area` sorts orientations by AABB area, height, and width. `height` sorts by AABB height, width,
and area. A nonnegative orientation limit truncates the resulting order.

### Entry-time order

Candidate entry times are unique and ascending.
They always include the block release time and the exit time of every placement that exits no earlier than the release date.
The default `EntryEventMode.EXPANDED` additionally includes every qualifying existing entry and `existing exit - block duration` as a legacy expanded event set.
The geometry runtime group uses `EntryEventMode.SPARSIFYING` for both initial construction and repair; it instead includes the earlier of those two times when both occupancy durations exceed one.
The smaller event set targets times when a previously blocked position can become usable. The [state-change boundaries](ogc2026/baseline/src/native/cpp/search/collision/temporal_assembly.hpp) used for replay are computed separately.

At insertion, `EXIT = ENTRY + duration`. Schedule compression can subsequently lengthen a stay by advancing the entry more than the exit.

### Position order and `phi_num`

For `kappa_mode=0`, integer positions are visited by increasing $x+y$. Within a diagonal the solver prefers a larger squared distance from the origin, then a smaller y coordinate.
For `kappa_mode=1`, positions are visited row-major by ascending $y$, then ascending $x$.

For each selected bay and orientation, the search stops at the first retained event with a valid placement. It keeps at most `phi_num` crane-safe positions there, even if later events could supply more. The tuned value is three.
The native parameter boundary asserts `phi_num > 0` before construction starts.

### Feasibility filters

The collision mask stores, for every integer translation, how many existing placements forbid the
candidate during its proposed time window. Moving to the next event time incrementally applies only
the placements whose temporal collision state changed. A zero mask count means that the candidate
satisfies spatial collision and the simple crane constraints.

Same-time crane feasibility is checked separately.
Existing ENTRY and EXIT precedence graphs are topologically sorted and represented by transitive-reachability bitsets.
Candidate incoming and outgoing arcs are rejected when they close a cycle.
Every orientation task owns one private current-event cache slot, initializes it only after the event's first spatially free position, and replaces it when the monotone event scan advances.
The same cache implementation is used at every worker count in initial construction and ALNS repair.

When `stop_on_zero_wait` is enabled, the operator stops searching later orientations and bays after
an orientation returns candidates whose first entry equals the block release time. All candidates
already collected remain eligible for scoring.

### Shared parallel candidate engine

For each repaired block, let $V$ be the fully ordered bay-orientation pairs whose integer containment domain is nonempty, and let $R\subseteq V$ contain the pairs inside both operator limits.
The task list is $L=R$ when $R$ is nonempty and otherwise $L=V\setminus R$; a competition-valid block must make $L$ nonempty.
The containment-domain filter and the per-bay temporal schedules are built before candidate execution.
Initial construction and ALNS repair both execute each candidate list in an OpenMP region with up to `repair_threads` workers.
Setting `repair_threads` to one makes candidate execution sequential without changing task logic or reduction order.
Each candidate workspace owns a reusable collision mask and private statistics, while the immutable problem, NFP cache, placements, loads, and bay temporal schedules are shared read-only.
No clocks are sampled inside candidate workspaces; their structural counters are summed after the barrier.
`phi_seconds` remains outer wall time and `candidates_generated` counts only deterministically merged candidates.

Tasks write to preassigned result slots and are merged in the original order, preserving serial score ties.
For a zero-wait operator, an atomic `zero_wait_cutoff` stores the smallest task index known to return release-time candidates; only larger indices may be skipped, and speculative results after the final cutoff are ignored.
No other task-control atomic is used.

Because the last candidate entry event occurs after all existing bay occupancy, every task with a nonempty domain must produce a candidate.
Violation of this invariant or any task exception makes the current and remaining blocks use sequential empty-bay forced placement.
Only the resulting `forced_placements` count is retained.

## Placement score

All initial and repair operators use this base score in [objective.cpp](ogc2026/baseline/src/native/cpp/search/objective.cpp). Lower is better.

```math
\begin{aligned}
\operatorname{Score}(k\mid K)
={}&\lambda_{\mathrm{obj}}\bigl(
 \lambda_Tw_1T_k
 +\lambda_Lw_2\Delta\tilde Z_2(k\mid K)
 +\lambda_Sw_3\rho_k\bigr)\\
&+\lambda_{\mathrm{wait}}\max(0,\mathrm{Entry}_k-R_{i_k})
 +\lambda_{\mathrm{top}}\,\operatorname{AABBTop}(k)
 +C_{\mathrm{bbox}}(k\mid K).
\end{aligned}
```

Here $T_k$ is the new block’s tardiness, $\rho_k$ is its bay preference loss and $\Delta\tilde Z_2$ is the unfloored workload-imbalance change. The simple compactness term
is the candidate's top AABB coordinate and therefore favors placements lower in the bay. Default
coefficients are `objective_weight=1`, `slack_weight=0.01`, and
`compactness_weight=0.001`.

The official initial profile uses $\lambda_T=\lambda_L=\lambda_S=1$. The preference-biased
profile uses `(0.95, 0.9, 1.2)`. A bounding-box profile keeps the official objective coefficients,
reduces the top-edge coefficient to 20%, and adds the following term, where $\mathcal A(X)$ denotes
the area of planar region $X$:

```math
C_{\mathrm{bbox}}=
\lambda_{\Delta BB}
\frac{\max(0,\mathcal A(BB(K\cup\{k\}))-\mathcal A(BB(K)))}{A_{j_k}}
{}+\lambda_{\mathrm{block}}\frac{\mathcal A(\operatorname{AABB}(k))}{A_{j_k}}.
```

Only placements in the same bay whose occupancy overlaps the candidate contribute to the enclosing
bounding box. With defaults, the two scales are `200 * compactness_weight` and
`160 * compactness_weight`.
The base repair portfolio has one bounding-box operator, and both multi-bay groups add one specialist described below.

The five zero-wait repair operators in the geometry group replace their deterministic block traversal with a rolling top-three order.
At each insertion step, ordered rank $r$ in the current window is sampled with probability proportional to $0.7^{r-1}$, the selected block is swapped into the current position, and the window advances.
The other eight geometry repairs and every repair in the other groups retain their original block-order behavior.
The implementation leaves the order and random stream unchanged with window size one; with rank decay one and a window covering every remaining block, it becomes a uniform random permutation.

Initial construction uses the deterministic score above without noise.
For ALNS repair, the production candidate score is

```math
\operatorname{RepairScore}(k\mid K)
=\operatorname{Score}(k\mid K)+10U,
\qquad U\sim\operatorname{Uniform}[0,1).
```

OpenMP tasks return placements and deterministic score components without drawing noise.
After task results are merged in their original order, serial selection combines the components and draws noise from the solver's seeded random stream.
The draws therefore share state with ALNS operator, destroy, ordering, and acceptance decisions but do not depend on task scheduling.

## ALNS iteration

Let $S$ be the current complete solution and $S^\ast$ the best solution found. One iteration:

1. samples one destroy operator from the adaptive destroy distribution;
1. samples one repair operator independently from the adaptive repair distribution;
1. removes the selected block IDs from $S$;
1. reinserts every removed block with the repair operator;
1. evaluates the complete repaired solution;
1. accepts it if it is no worse, or probabilistically if simulated annealing allows it;
1. compresses an accepted strict global best when the large-group policy enables it; and
1. rewards the selected destroy and repair operators equally for the outcome.

Destroy and repair are not materialized as a Cartesian-product portfolio. Their probabilities are
learned independently, which lets inexpensive repair strategies combine with every neighborhood.

## Relation-preserving schedule compression

Schedule compression keeps every block's bay, orientation, and coordinates fixed.
For each geometrically interacting pair, it also preserves whether the incumbent separates the pair in time or nests one crane-compatible placement inside the other.
It introduces entry and exit vertices with release and duration lower bounds.
A disjoint pair contributes an earlier-exit to later-entry edge.
A nested pair contributes outer-entry to inner-entry and inner-exit to outer-exit edges, with weight one for a strict incumbent date order and zero for a same-date order.

The original event times satisfy every constraint.
Vertices are processed by incumbent date, with zero-weight closure inside each equal-date group and longest-path propagation to later groups.
The resulting componentwise-earliest schedule cannot move an operation later or worsen the official objective, and it leaves workload imbalance and bay preference unchanged.

The production runtime policy compresses every final ALNS incumbent before independent validation.
The ordinary large group also compresses every accepted strict global best immediately, so later neighborhoods use the earlier schedule.
The preference-heavy large subgroup and every other group retain final-only compression because more aggressive placement was not robust in validation.

## Destroy operators

### Neighborhood size

The suffix `qNN` is the configured fraction of all blocks. The actual count is

```math
q=\operatorname{clamp}(\operatorname{round}_{\mathrm{even}}(n\cdot\mathrm{fraction}),
\mathrm{min\_destroy},\mathrm{max\_destroy}),
```

with bounds adjusted so at least one and at most $n$ blocks are removed. Defaults are 12 and 20.
Thus, fractions remain distinct adaptive choices even when clamping makes their realized counts
equal on a small instance.

Ranked criteria add a seeded random perturbation below $10^{-9}$ to break equal scores.

### Criteria

| Criterion           | Selection rule                                                                                                            |
| ------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| random              | uniformly shuffle all placements                                                                                          |
| tardy               | remove the largest tardiness values                                                                                       |
| overload            | remove blocks from the bay with the largest normalized workload; rank by workload, then fill randomly if necessary        |
| temporal            | choose a random seed and remove same-bay placements with the closest entry/exit midpoint; fill randomly if necessary      |
| related             | choose a random seed and rank same-bay spatial, temporal, and due-date distance                                           |
| schedule cluster    | choose a random block and rank normalized release, due-date, and duration distance, independent of bay                    |
| waiting             | remove the largest `entry - release` waits                                                                                |
| slack related       | seed the smallest remaining `due - exit`, then use same-bay related distance                                              |
| objective related   | seed the largest weighted tardiness, removable imbalance, and preference contribution, then use same-bay related distance |
| preference related  | seed the largest bay-preference penalty, then use same-bay related distance                                               |
| global preference   | remove the largest bay-preference penalties without restricting the neighborhood to one bay                               |
| target-bay blockers | choose a high-regret seed, then remove temporally nearby occupants of its most-preferred bay                              |
| mixed               | weight six features and sample from the resulting ranking                          |

The related distance is 45% normalized squared AABB-center distance, 45% normalized time-midpoint
distance, and 10% normalized due-date distance. Different bays have infinite related distance.

Mixed features are tardiness, waiting, imbalance reduction if removed, preference penalty,
congestion, and geometry. Geometry is AABB area times occupancy duration divided by bay area.
Congestion multiplies geometry by the number of other temporally overlapping placements.

**Implementation caveat.** The [mixed removal helper](ogc2026/baseline/src/native/cpp/search/operators/destroy_selection.cpp#L112-L124) keeps an iterator to the minimum while scaling the vector in place. Once it writes zero to that element, subsequent entries subtract zero. A positive minimum can therefore make the ranking depend on placement order. This affects which neighborhood the search explores. The official objective and the feasibility checks are separate.

| Mixed operator         | Feature weights `(tardy, wait, imbalance, preference, congestion, geometry)` | Rank exponent |
| ---------------------- | ---------------------------------------------------------------------------- | ------------: |
| `mix_objective_r4_q06` | `(0.35, 0.05, 0.25, 0.20, 0.10, 0.05)`                                       |             4 |
| `mix_schedule_r2_q06`  | `(0.30, 0.25, 0.05, 0.05, 0.25, 0.10)`                                       |             2 |
| `mix_space_r2_q06`     | `(0.10, 0.10, 0.10, 0.05, 0.40, 0.25)`                                       |             2 |

For stochastic ranking, a position is drawn as
`floor(U^exponent * remaining_size)` without replacement. Exponents above one bias selection toward
the top of the ranking while continuing to explore lower-ranked blocks.

### Runtime portfolios

| Operator                                 | standard | dense compact | dense  | extreme compact | extreme |
| ---------------------------------------- | :------: | :-----------: | :----: | :-------------: | :-----: |
| `random_q03`, `random_q12`, `random_q40` |   yes    |      yes      |  yes   |       yes       |   yes   |
| `schedule_cluster_q06`                   |   yes    |      yes      |  yes   |       yes       |   yes   |
| `related_q06`                            |   yes    |      no       |  yes   |       no        |   yes   |
| `slack_related_q04`                      |   yes    |      yes      |  yes   |       no        |   yes   |
| `slack_related_q08`                      |   yes    |      no       |  yes   |       no        |   yes   |
| `waiting_q06`, `tardy_q08`               |   yes    |      yes      |  yes   |       no        |   yes   |
| `temporal_q08`, `overload_q08`           |   yes    |      no       |  yes   |       no        |   yes   |
| three mixed operators                    |   yes    |      yes      |  yes   |       yes       |   yes   |
| `objective_related_q04`                  |    no    |      yes      |  yes   |       yes       |   yes   |
| `preference_related_q08`                 |    no    |      yes      |  yes   |       no        |   no    |
| **Base total**                           |  **14**  |    **12**     | **16** |      **8**      | **15**  |

The small-or-sparse multi-bay subgroup adds `preference_global_q08` and `target_bay_blockers_q08` to the selected base profile.

## Repair operators

Every runtime group retains the complete 13-operator diverse base portfolio.
Both multi-bay groups add one feature-selected specialist without removing a base operator.
Limits select the viable in-limit task list; viable out-of-limit pairs are used only when the in-limit list has no nonempty containment domain.

| Operator                        | Block order | Bay/orientation limits | Objective weights `(T,L,S)` | Bay order  | Orientation order | Zero-wait | Compactness  |
| ------------------------------- | ----------- | ---------------------- | --------------------------- | ---------- | ----------------- | :-------: | ------------ |
| `constrained_medium`            | constrained | all / 4                | `(1,1,1)`                   | preference | area              |    no     | simple       |
| `long_bbox`                     | long        | all / 4                | `(1,1,1)`                   | preference | area              |    no     | bounding box |
| `preference_fast`               | preference  | 2 / 4                  | `(0.95,0.9,1.2)`            | preference | area              |    no     | simple       |
| `urgent_fast`                   | critical    | 2 / 4                  | `(1.15,0.9,0.9)`            | preference | area              |    no     | simple       |
| `random_fast`                   | random      | 2 / 2                  | `(1,1,1)`                   | preference | area              |    no     | simple       |
| `constrained_fast`              | constrained | 2 / 2                  | `(1.05,0.95,0.95)`          | preference | area              |    no     | simple       |
| `release_medium`                | release     | all / 4                | `(1,1,1)`                   | preference | area              |    no     | simple       |
| `large_full`                    | large       | all / all              | `(1,1,1)`                   | preference | area              |    no     | simple       |
| `release_pref_area_greedy`      | release     | all / all              | `(1,1,1)`                   | preference | area              |    yes    | simple       |
| `release_obj_height_greedy`     | release     | all / all              | `(1,1,1)`                   | objective  | height            |    yes    | simple       |
| `large_obj_height_greedy`       | large       | all / 4                | `(1,1,1)`                   | objective  | height            |    yes    | simple       |
| `hybrid_obj_area_greedy`        | hybrid      | 2 / 2                  | `(1,1,1)`                   | objective  | area              |    yes    | simple       |
| `preference_pref_height_greedy` | preference  | 2 / 4                  | `(0.95,0.9,1.2)`            | preference | height            |    yes    | simple       |
| `long_full_bbox`                | long        | all / all              | `(1,1,1)`                   | preference | area              |    no     | bounding box |

`long_full_bbox` is present only in the two multi-bay groups.

## Acceptance and adaptation

### Elapsed-budget annealing

If the repaired objective differs from the current objective by $\Delta$, every
$\Delta\le0$ solution is accepted. For temperatures above the numerical cutoff of `1e-9`, a worse solution is accepted with probability

```math
\exp(-\Delta/T(f)),\qquad
T(f)=T_0\gamma^f,qquad
T_0=
\begin{cases}
0, & \tau\le0,\\
\max\!\left(1,\max(0,Z(S_0))\tau\right), & \tau>0.
\end{cases}
```

Defaults are `temperature_fraction` $\tau=0.01$ and terminal ratio `cooling` $\gamma=0.001$.
In wall-clock mode, $f$ is elapsed ALNS time divided by the native ALNS budget.
The deadline is checked only when an iteration starts.
The competition entry point reserves five seconds for final validation and return handling.
In fixed-iteration mode, $f$ is `iteration / (max_iterations - 1)` for two or more iterations. Shorter runs use zero.
When $T_0=0$, every worse solution is rejected; thus, `temperature_fraction <= 0` disables
worse-solution acceptance exactly.

The solver draws a random acceptance value for every worse candidate even when temperature is
effectively zero. This deliberately keeps seeded random streams aligned across temperature
ablations until their accept/reject decisions diverge.

### Rewards and probability updates

The selected destroy and repair operators receive the same outcome reward:

| Outcome                  | Default reward |
| ------------------------ | -------------: |
| new global best          |              8 |
| accepted improvement     |              3 |
| accepted equal objective |           0.25 |
| accepted worse objective |            0.1 |
| rejected                 |              0 |

Let $\mathcal U^D$ and $\mathcal U^R$ denote the active destroy and repair operator families,
respectively. For an operator $h$ in either family
$\mathcal U\in\{\mathcal U^D,\mathcal U^R\}$, the observed value is its window reward $R_h$
divided by its accumulated repair time $t_h$. The weight update is

```math
w_h\leftarrow(1-\rho)\max(0.05,w_h)
{}+\rho\max\left(0.05,\frac{R_h}{t_h}\right),
```

with production reaction $\rho_D=0.25$ for destroy operators.
Repair uses $\rho_R=0.10$ in both multi-bay groups and 0.25 in every other group.
Operators not selected during the window retain their old weight.
Updated weights are normalized and mixed with a uniform distribution.
For family $\mathcal U$, the resulting probabilities are

```math
p_h=\frac{s}{|\mathcal U|}+(1-s)\frac{w_h}{\sum_{q\in\mathcal U}w_q},
```

where default smoothing $s=0.12$ is the total uniform exploration mass, not a per-operator
floor. Updates normally occur every 20 iterations; the long dense policy uses 50.
Because $t_h$ is outer wall time, changing `repair_threads` can change relative operator weights and therefore the sampled ALNS trajectory after the first update window.
Deterministic task merging guarantees the same repair result for the same state and repair operator; fixed-work equivalence checks disable adaptive updates so they test that guarantee directly.

## Final feasibility barrier

The selected placement set is not returned solely on the authority of the native packed NFP.
Python rebuilds all layer polygons at their absolute coordinates with Shapely and independently checks completeness, bay and orientation validity, containment, timing, every overlapping spatial/crane relation, and every same-time crane DAG.
It constructs the final operation order from those checked relations, with every Exit before every Entry at the same time.

If this check rejects the selected set, the solver increments `feasibility_fallbacks` and constructs a globally serial schedule using one fitting bay/orientation per block.
No two fallback blocks coexist, so pairwise spatial and crane interference is impossible.
The fallback is checked by the same independent path, and an instance in which some block fits nowhere raises an error instead of returning an unchecked solution.
The complete barrier and any fallback work are reported in `feasibility_seconds`.

## Runtime policy

Let

```math
d=\frac{\sum_i\tilde P_i}{m\max(1,\max_iD_i-\min_iR_i)},\qquad
\bar s=\frac1n\sum_i(D_i-R_i-\tilde P_i).
```

An instance is **extreme** when `block_count >= 240` and $d\ge13$. Otherwise it is **dense**
when $d>8.5$ or $\bar s>3$, and **easy** otherwise. Extreme takes precedence over dense.

The policy thresholds use the supplied solver budget after the five-second return allowance, before subtracting preprocessing or construction time.

| Runtime class |    ALNS budget | Initial portfolio | Destroy profile    | Update interval |
| ------------- | -------------: | ----------------- | ------------------ | --------------: |
| easy          |            any | diverse, 8 starts | standard, 14       |              20 |
| dense         |    below 120 s | diverse, 8 starts | dense compact, 12  |              20 |
| dense         | at least 120 s | diverse, 8 starts | dense, 16          |              50 |
| extreme       |    below 450 s | diverse, 8 starts | extreme compact, 8 |              20 |
| extreme       | at least 450 s | diverse, 8 starts | extreme, 15        |              20 |

Repair classification is evaluated separately and in this order:

| Repair group      | Feature rule                                                                    | Portfolio behavior                                           | Events      | Cooling | Compression         |
| ----------------- | ------------------------------------------------------------------------------- | ------------------------------------------------------------ | ----------- | ------: | ------------------- |
| geometry          | mean orientation count at least 9                                               | base 13; five greedy orders use window 3/decay .7            | sparsifying |    0.01 | final only          |
| large preference  | otherwise, at least 240 blocks, mean orientations at least 7.5, and $w_3\ge500$ | diverse base, 13                                             | expanded    |   0.001 | final only          |
| large             | otherwise, block count at least 240                                             | diverse base, 13                                             | expanded    |   0.001 | final and new bests |
| multi-bay blocker | otherwise, at least 3 bays and either at most 150 blocks or $d<8$               | repairs base plus `long_full_bbox`; destroys +global/+target | expanded    |   0.001 | final only          |
| multi-bay         | otherwise, bay count at least 3                                                 | repairs base plus `long_full_bbox`                           | expanded    |   0.001 | final only          |
| default           | otherwise                                                                       | diverse base, 13                                             | expanded    |   0.001 | final only          |

The policy also fixes `phi_num=3` and additive repair noise 10.
Repair reaction is 0.10 in both multi-bay groups, while every other group retains 0.25.
All groups retain the temperature fraction and reward schedule.

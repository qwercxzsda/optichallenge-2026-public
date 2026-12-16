# OGC 2026

## Notation

### Decision Variables

A placement is denoted by

$$
k := \left(i_k, j_k, o_k, x_k, y_k, \mathrm{Entry}_k, \mathrm{Exit}_k\right).
$$

- $i_k \in N := \left\lbrace 1, 2, \dots, n \right\rbrace$: block of the placement; these are decision variables and $i_k = i_{k'}$ may hold, i.e., they are not unique.
- $j_k \in M := \left\lbrace 1, 2, \dots, m \right\rbrace$: bay of the placement
- $o_k \in \mathcal{O}_{i_k} := \left\lbrace 1, 2, \dots, O_{i_k} \right\rbrace$: orientation of the placement
- $(x_k, y_k) \in \mathbb{N}_0^2$: integer placement coordinates
- $\mathrm{Entry}_k \in \mathbb{N}_0$: time at which the block is placed into a bay
- $\mathrm{Exit}_k \in \mathbb{N}_0$: time at which the block leaves the bay

We denote a general placement set as $\mathbf{K}$; it may contain duplicate blocks.
When the placements have unique blocks, we denote the placement set as $K$.

$$
i_k \ne i_{k'}
\quad \forall k, k' \in K,\ k \ne k'.
$$

We say a placement set is complete iff the blocks are unique and all blocks in $N$ are in the set.

$$
K \text{ is complete}
\iff \left\lbrace i_k \ \middle|\ k \in K \right\rbrace = N.
$$

### Block/Bay Properties

- $W_j \times H_j$: size of the bay $j$.
- $\mathcal A(X)$: area of a planar region $X$.
- $A_j := W_j H_j$: area of the bay $j$.
- $K_i$: number of polygonal layers forming a 3D structure.
- $O_i$: number of possible orientation options.
- $R_i$: release date; the earliest time at which block $i$ can start processing.
- $D_i$: due date; the desired completion time of block $i$.
- $P_i$: processing time; the time required to process block $i$.
- $L_i$: workload; the total workload required during the processing of block $i$.
- $S_{ij}$: preference; the preference score of block $i$ to be assigned to bay $j$.
- $\mathcal{P}_{i, l}^{o, x, y}$: polygon of layer $l$ of block $i$ positioned at location $(x, y)$ with orientation $o$.
- $\mathrm{int}(\cdot)$: the set of interior points of the closed polygon, excluding its edges.

### Time and Occupancy

Placement $k$ occupies its assigned bay during

$$
\left[ \mathrm{Entry}_k, \mathrm{Exit}_k \right).
$$

Temporal feasibility requires

$$
\begin{aligned}
\mathrm{Entry}_k &\ge R_{i_k}, \\
\mathrm{Exit}_k - \mathrm{Entry}_k &\ge P_{i_k}.
\end{aligned}
$$

When performing the operations in a bay, we perform all Exit operations before any Entry operations.
As a result, even if $P_i = 0$,

$$
\mathrm{Exit}_k - \mathrm{Entry}_k \ge 1.
$$

Thus, we define

$$
\tilde P_i := \max\left(1, P_i\right).
$$

Define the subset of placements that are assigned to the bay $j$ as

$$
B_K(j) := \left\lbrace k \in K \ \middle|\ j_k = j \right\rbrace.
$$

Define the subset of placements that are assigned to the bay $j$ and stay in the bay at the time $t$ as

$$
N_K(t, j)
:= \left\lbrace k \in B_K(j) \ \middle|\ \mathrm{Entry}_k \le t < \mathrm{Exit}_k \right\rbrace.
$$

즉, $N_K(t, j)$ 는 $t$ 이전에 place돼서 $t$ 보다 나중에 나가는 placement의 집합이다.

### Collision and Constraints

- Spatial Collision: Block들의 spatial collision이 있는 경우, 즉 겹치는 layer가 존재하는 경우이다.
- Simple Crane Collision: Block들의 직접적인 crane collision이 있는 경우이다.
  예를 들어, block $a, b$ 가 있을 때, $a$ 가 먼저 Exit해야 하지만 $a$ 가 $b$ 아래에 있는 경우가 있다.
- Cycle Crane Collision: Block들의 crane operation 순서를 정할 수 없는 경우이다.
  예를 들어, block $a, b, c$ 가 있을 때, $a$ 가 $b$ 보다 먼저, $b$ 가 $c$ 보다 먼저, $c$ 가 $a$ 보다 먼저 Exit해야 하는 경우가 있다.

### Optimization Objective

$K$ 의 optimization objective는 다음과 같다.

For each placement $k$, define tardiness by

$$
T_k := \max\left(0, \mathrm{Exit}_k - D_{i_k}\right).
$$

Then

$$
Z_1(K) := \sum_{k \in K} T_k.
$$

Define the average bay area and bay-normalization coefficient by

$$
\bar A := \frac{1}{m} \sum_{j \in M} A_j,
$$

$$
u_j := \frac{\bar A}{A_j}.
$$

Larger bays have smaller $u_j$, so the same workload contributes less congestion in larger bays.

We define the unfloored normalized workload imbalance

$$
\tilde Z_2(K) :=
\max_{\substack{j_1, j_2 \in M \\ j_1 \ne j_2}}
\left|
u_{j_1} \sum_{k \in B_K(j_1)} L_{i_k} -
u_{j_2} \sum_{k \in B_K(j_2)} L_{i_k}
\right|,
$$

the official normalized workload imbalance

$$
Z_2(K) :=
\left\lfloor
\tilde Z_2(K)
\right\rfloor.
$$

For each block, define its maximum preference score as

$$
S_i^{\max} := \max_{j \in M} S_{ij}.
$$

For each placement $k$, define preference penalty by

$$
\rho_k := S_{i_k}^{\max} - S_{i_k j_k}.
$$

The total preference penalty is

$$
\begin{aligned}
Z_3(K)
&:= \sum_{j \in M} \sum_{k \in B_K(j)} \rho_k \\
&= \sum_{k \in K} \rho_k.
\end{aligned}
$$

Thus $Z_3 = 0$ iff every block is assigned to one of its most preferred bays.

The unfloored objective is

$$
\tilde Z(K) := w_1 Z_1(K) + w_2 \tilde Z_2(K) + w_3 Z_3(K),
$$

and the official objective is

$$
Z(K) := w_1 Z_1(K) + w_2 Z_2(K) + w_3 Z_3(K).
$$

Greedy and repair scoring use $\tilde Z(K)$ as a smooth local surrogate, while complete-solution comparisons use the official objective $Z(K)$.

## Overall Procedure

A. Block Aggregation

$R_i, P_i$ 가 같은 block끼리 모양을 보고 합친다.
(둘이 합쳐도 AABB 증가율이 x% 이하면 합치기)

B. Greedy Initial Solution

Greedy하게 initial solution을 만든다.

C. ALNS

ALNS를 통해 solution $S$ 를 improve한다.

## A. Block Aggregation

일단 이 과정은 생략한다.
나중에 block이 너무 많아지면 사용할 계획이다.

## B. Greedy Initial Solution

The production solver builds a deterministic portfolio of complete greedy solutions and sends the one with the lowest official objective to ALNS.
Every start inserts blocks one at a time while checking spatial feasibility, simple crane interference, and same-time crane-order cycles.

The original high-level construction pseudocode is retained below:

$$
\begin{aligned}
&K \leftarrow \varnothing \\
&\mathbf{for}\ i^\ast \in \mathrm{GISOrder}\left(N; \lambda^{\mathrm{GIS}, \kappa}\right): \\
&\qquad \hat\Phi_{0, i^\ast}
  \leftarrow \Phi\left(i^\ast, K; \lambda^{\mathrm{GIS}, \Phi}\right) \\
&\qquad k^\ast, \mathbf{w}^\ast
  \leftarrow
  \arg\min_{\left(k, \mathbf{w}\right) \in \hat\Phi_{0, i^\ast}}
  \mathrm{GreedyScore}\left(
    k, \mathbf{w} \mid K; \lambda^{\mathrm{GIS}, \mathrm{GreedyScore}}
  \right) \\
&\qquad K \leftarrow K \cup \left\lbrace k^\ast \right\rbrace.
\end{aligned}
$$

The primary start uses release-time order, official objective weights, every bay, and every orientation.
The `initial_portfolio` setting is the sole initial-construction control: `single` runs only the primary start and `diverse` runs eight starts.
Every production runtime group runs the eight-start diverse portfolio.
The additional starts combine release, preference-regret, and EDD block orders with preference-biased or bounding-box scores and orientation limits of four, six, or unlimited.
The selected portfolio runs sequentially in its fixed order.
The ALNS iteration limit does not change the configured initial portfolio.
Within each start, bay-orientation candidate tasks use up to `repair_threads` workers.
The fixed portfolio order preserves the original first-start objective tie-break.

Candidate generation orders bays, orientations, event-derived entry times, and integer positions.
It filters empty containment domains once, uses the viable in-limit bay-orientation pairs when any exist, and otherwise uses the viable out-of-limit pairs.
Initial construction and ALNS repair share the parallel candidate-task engine.
Provided every block fits at least one bay in some orientation, a final empty-bay-time fallback keeps construction complete if normal candidate generation fails.

Let $g$ denote the active placement-search operator: one greedy multi-start profile during initial construction or the selected repair profile during ALNS.
The operator $g$ fixes the block, bay, and orientation ordering rules, search limits, and all score coefficients below.
Both stages minimize

$$
\begin{aligned}
\operatorname{Score}(k\mid K;g)
={}&\lambda_{\mathrm{obj}}(g)\left(
 \lambda_T(g) w_1T_k
 +\lambda_L(g) w_2\Delta\tilde Z_2(k\mid K)
 +\lambda_S(g) w_3\rho_k\right)\\
&+\lambda_{\mathrm{wait}}(g)\max(0,\mathrm{Entry}_k-R_{i_k})
 +\lambda_{\mathrm{top}}(g)\operatorname{AABBTop}(k)
 +C_{\mathrm{bbox}}(k\mid K;g).
\end{aligned}
$$

Here $\Delta\tilde Z_2$ is the unfloored workload-imbalance change and $C_{\mathrm{bbox}}(\cdot;g)=0$ for operators that use only the inexpensive top-edge compactness score.
Thus, $g$ is an operator/profile identifier, not a block, bay, objective component, or iteration index.
Initial construction uses this deterministic score unchanged, while ALNS repair adds $10U$ from the solver's seeded random stream during serial selection after the ordered task merge, so OpenMP scheduling cannot change the draw order.

See [Greedy Multi-Start and ALNS Search](GREEDY_ALNS.md) for the exact starts, ordering rules, placement score, candidate enumeration, feasibility filters, and fallback behavior.

## C. ALNS

ALNS maintains a complete current solution and the best complete solution found.
Each iteration samples a destroy operator and a repair operator independently, removes a fixed-size neighborhood, reinserts every removed block, and evaluates the repaired solution.
Improving and equal solutions are accepted; worse solutions may be accepted by elapsed-budget simulated annealing.

The original high-level ALNS pseudocode is retained below.
In the current implementation, $\mathbf P$ contains independently learned destroy and repair distributions.

$$
\begin{aligned}
&\mathbf{D}_{e+1}
  \leftarrow
  \mathrm{Destroy}\left(S_e; \mathbf{P}, \lambda^{\mathrm{ALNS}, \mathrm{Destroy}}\right) \\
&K \leftarrow S_e \setminus \mathbf{D}_{e+1} \\
&\mathbf{for}\ i^\ast
  \in \mathrm{RepairOrder}\left(
    \mathbf{D}_{e+1}; \mathbf{P}, \lambda^{\mathrm{ALNS}, \kappa}
  \right): \\
&\qquad \hat\Phi_{e+1, i^\ast}
  \leftarrow \Phi\left(i^\ast, K; \lambda^{\mathrm{ALNS}, \Phi}\right) \\
&\qquad k^\ast, \mathbf{w}^\ast
  \leftarrow
  \arg\min_{\left(k, \mathbf{w}\right) \in \hat\Phi_{e+1, i^\ast}}
  \mathrm{RepairScore}\left(
    k, \mathbf{w} \mid K; \mathbf{P},
    \lambda^{\mathrm{ALNS}, \mathrm{RepairScore}}
  \right) \\
&\qquad K \leftarrow K \cup \left\lbrace k^\ast \right\rbrace \\
&\mathbf{if}\ \mathrm{Accept}\left(K, S_e; \lambda^{\mathrm{ALNS}, \mathrm{Accept}}\right): \\
&\qquad S_{e+1} \leftarrow K \\
&\mathbf{else}: \\
&\qquad S_{e+1} \leftarrow S_e \\
&\mathbf{if}\ (e + 1) \equiv 0
  \pmod{\lambda^{\mathrm{ALNS}, \mathrm{ProbUpdate}, \mathrm{Iter}}}: \\
&\qquad \mathbf{P}
  \leftarrow
  \mathrm{ProbUpdate}\left(
    \mathbf{P}; \lambda^{\mathrm{ALNS}, \mathrm{ProbUpdate}}
  \right).
\end{aligned}
$$

The selected destroy and repair operators receive the same outcome reward, but their weights and probabilities are learned independently from reward per repair second.
This favors improvements that make effective use of the wall-clock budget without fixing destroy-repair pairs in advance.

The production runtime policy passes every returned ALNS incumbent through relation-preserving schedule compression before independent validation.
The transform fixes bay, orientation, coordinates, and each interacting pair's disjoint or nested temporal relation, then solves the resulting lower-bound difference constraints for the componentwise-earliest entry and exit dates.
It cannot move an operation later or worsen the official objective.
The ordinary large repair group additionally compresses every accepted strict global best so later ALNS neighborhoods use the earlier schedule.
The preference-heavy large subgroup and every other group use final-only compression.

### Destroy

Destroy operators cover random removal, tardiness, normalized bay overload, temporal and spatiotemporal neighborhoods, schedule clusters, waiting, global or related preference regret, objective-related neighborhoods, and stochastic mixed scores.
An operator includes its criterion, size fraction, and optional rank bias; size is rounded and clamped by `min_destroy` and `max_destroy`.

The runtime policy selects a fixed profile without inspecting the problem name.
The base easy profile uses 14 operators.
Dense instances use 12 base operators for short ALNS budgets and 16 otherwise; extreme instances use 8 for short budgets and 15 otherwise.
The small-or-sparse multi-bay subgroup adds a q08 global preference-regret operator and a q08 target-bay blocker operator that removes a high-regret block and temporally nearby occupants of its preferred bay.

### Repair

Every runtime group retains the same diverse base portfolio of 13 repair operators.
Both multi-bay groups add an all-orientation long-order bounding-box operator.
The default, geometry, and both large groups use only the base portfolio.
Each defines a block order, separate tardiness, workload-imbalance and preference coefficients, bay/orientation limits, bay and orientation order, compactness mode, and whether to stop expanding the search after finding zero-wait candidates.
For each repaired block, the solver first filters the fully ordered bay-orientation pairs by nonempty containment domain.
It uses the viable pairs inside the operator limits when that set is nonempty; otherwise it uses the viable pairs outside the limits.
The selected pairs are OpenMP tasks, with one collision-mask workspace and one statistics object per worker, one immutable temporal schedule per selected bay, and one private lazy crane-reachability cache per orientation.
Task results are reduced in original pair order, and zero-wait operators use one atomic cutoff index to skip or ignore only later tasks.
One configured worker executes this exact task loop sequentially; there is no separate serial generator.
The repair path does not retry an unrestricted candidate search and does not poll the deadline after an ALNS iteration starts.
An empty viable task list, a task exception, or an unexpectedly empty task result makes the current and remaining blocks use sequential empty-bay forced placement.
Only `forced_placements` records this fallback.

The base portfolio has eight operators that use constrained, duration-area, preference-regret, urgency, random, release, or large-geometry orders.
Five zero-wait operators combine release, large-geometry, hybrid, and preference-regret orders with preference or estimated-objective bay order and area- or height-first orientation order.
The base `long_bbox` operator and the optional multi-bay specialist evaluate AABB growth; the remaining repairs use the cheaper top-edge compactness score.
In the geometry group, those five zero-wait operators use a rolling top-three block order with rank decay 0.7, while the other eight repair operators retain deterministic or fully random block orders.
At each insertion step, rank $r$ among the next three blocks has probability proportional to $0.7^{r-1}$; the selected block is swapped into the current position and the window advances.
The geometry group also uses the exact sparsifying entry-event set `EntryEventMode.SPARSIFYING`; every other group retains `EntryEventMode.EXPANDED`.

### Repair-Cost-Normalized Adaptation

The selected destroy and repair operators receive reward 8 for a new best, 3 for another accepted improvement, 0.25 for an accepted tie, 0.1 for an accepted worse solution, and 0 for rejection.
Weights react to reward divided by accumulated repair time, so equally successful but slower operators receive less probability.
A 12% uniform mixture preserves exploration.
Updates occur every 20 iterations, except for long dense runs, which use 50.
Destroy weights use reaction 0.25.
The independently adapted repair weights use reaction 0.10 for multi-bay instances and 0.25 for every other group.

Let $\mathcal U^D$ and $\mathcal U^R$ denote the active destroy and repair operator families, respectively.
For an operator $h$ in either family $\mathcal U\in\{\mathcal U^D,\mathcal U^R\}$, let $R_h$ be its window reward and $t_h$ its accumulated repair time.
With reaction $\rho$, minimum weight $\epsilon$, and uniform mixture $s$, the update is

$$
w_h\leftarrow(1-\rho)\max(\epsilon,w_h)
{}+\rho\max\left(\epsilon,\frac{R_h}{t_h}\right),
\qquad
p_h=\frac{s}{|\mathcal U|}+(1-s)\frac{w_h}{\sum_{q\in\mathcal U}w_q}.
$$

### Elapsed-Budget Annealing

Temperature follows elapsed budget rather than iteration count:

$$
f:=\operatorname{clamp}\left(
\frac{t^{\mathrm{now}}-t^{\mathrm{ALNS,start}}}
{t^{\mathrm{deadline}}-t^{\mathrm{ALNS,start}}},0,1\right),
\qquad
T(f):=T_0\gamma^f.
$$

A repaired solution with objective difference $\Delta=Z(\widetilde S)-Z(S)$ is accepted whenever $\Delta\le0$; for $T(f)>0$, a worse solution is accepted with probability $\exp(-\Delta/T(f))$.

The default initial temperature is 1% of the initial objective and the terminal ratio $\gamma$ is 0.001.
The geometry repair group uses the tuned terminal ratio 0.01.
Different instances therefore traverse the same temperature trajectory over their supplied ALNS budgets even when their iteration throughput differs.
A zero initial-temperature fraction disables uphill acceptance.
Wall-clock ALNS checks its deadline only when admitting an iteration and completes every admitted iteration without further deadline polling.
NFP preprocessing and greedy initial construction always finish without checking that deadline.
The competition entry point subtracts one five-second return margin and gives the entire remaining solver budget to ALNS.

The complete operator tables, formulas, ordering definitions, adaptation equations, annealing details, and runtime thresholds are in [Greedy Multi-Start and ALNS Search](GREEDY_ALNS.md).
Experimental evidence and rejected variants remain in [ALNS tuning results](ALNS_TUNING.md).

### Final Feasibility Barrier

Before returning the operation dictionary, the production solver independently rebuilds every selected polygon at its absolute output coordinates with Shapely.
It checks assignment completeness, containment, duration, all overlapping spatial and crane relations, and same-time Entry and Exit acyclicity, then derives the final event order from those full-polygon relations.
This last check is independent of the packed native NFP.
If it rejects the selected placements, the solver records one `feasibility_fallbacks` event and returns a globally serial schedule in which no two blocks coexist.
Provided every block fits at least one bay/orientation, that fallback is feasible by construction; otherwise the solver fails closed rather than returning an unchecked solution.

## Axis-Aligned Bounding Box

Block $i$, orientation $o$ 의 AABB는 다음과 같이 x좌표 2개, y좌표 2개로 정의된다.

$$
\mathrm{AABB}(i, o)
:=
\left(
\mathrm{BB}^{x, 1}(i, o),
\mathrm{BB}^{x, 2}(i, o),
\mathrm{BB}^{y, 1}(i, o),
\mathrm{BB}^{y, 2}(i, o)
\right).
$$

AABB를 이용해 block $i$, orientation $o$ 가 bay $j$ 에서 가질 수 있는 $x, y$ 의 범위를 알 수 있다.

$$
\begin{aligned}
0 \le x + \mathrm{BB}^{x, 1}(i, o)
&< x + \mathrm{BB}^{x, 2}(i, o) \le W_j, \\
-\mathrm{BB}^{x, 1}(i, o) \le x
&\le W_j - \mathrm{BB}^{x, 2}(i, o).
\end{aligned}
$$

마찬가지로,

$$
-\mathrm{BB}^{y, 1}(i, o) \le y \le H_j - \mathrm{BB}^{y, 2}(i, o).
$$

Bounding box가 fractional한 경우를 고려해 domain $\mathcal D$ 를 다음과 같이 정의한다.

$$
\mathcal D(i, j, o) :=
\left\lbrace
(x, y) \in \mathbb{N}_0^2 \ \middle|\ \begin{array}{l}
\left\lceil -\mathrm{BB}^{x, 1}(i, o) \right\rceil \le x \le \left\lfloor W_j - \mathrm{BB}^{x, 2}(i, o) \right\rfloor, \\
\left\lceil -\mathrm{BB}^{y, 1}(i, o) \right\rceil \le y \le \left\lfloor H_j - \mathrm{BB}^{y, 2}(i, o) \right\rfloor
\end{array}
\right\rbrace.
$$

Polygon을 이루는 첫 번째 점이 $0, 0$이라는 정의로 인해 $\mathrm{BB}^{x, 1}(i, o), \mathrm{BB}^{y, 1}(i, o)$ 는 0 보다 클 수 없다.
따라서 $x, y$가 $\mathbb{Z}^2$ 가 아닌 $\mathbb{N}_0^2$ 에 속한다는 점이 모순이 아니다.

## Collision Detection

NFP + precompute for every $(\Delta x, \Delta y)$ 방식을 사용한다.

$(x, y)$ 좌표가 정수이므로 $(\Delta x, \Delta y)$ 에 대해 precompute 해 놓으면 O(1)에 collision detection이 가능하다. 따라서, 모든 block $i_1, i_2$ 의 모든 orientation 조합에 대해 NFP를 precompute한다.

Block $i_1, i_2$ 의 orientation을 $o_1, o_2$, 위치를 $(x_1, y_1), (x_2, y_2)$ 이라고 하자.
이때, $\Delta x, \Delta y$ 는 다음과 같다.

$$
\Delta x = x_2 - x_1,
\qquad
\Delta y = y_2 - y_1.
$$

$\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y)$ 는 다음과 같다.

$$
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) :=
\left\lbrace
\begin{array}{c l}
0, & \text{no collision}, \\
1, &
  \begin{array}{l}
  \text{crane collision; } i_1 \text{ is above } i_2, \\
  \text{Entry: } i_1 \text{ after } i_2 \ \left(i_1 \leftarrow i_2\right), \\
  \text{Exit: } i_1 \text{ before } i_2 \ \left(i_1 \rightarrow i_2\right),
  \end{array} \\
2, &
  \begin{array}{l}
  \text{crane collision; } i_1 \text{ is below } i_2, \\
  \text{Entry: } i_1 \text{ before } i_2 \ \left(i_1 \rightarrow i_2\right), \\
  \text{Exit: } i_1 \text{ after } i_2 \ \left(i_1 \leftarrow i_2\right),
  \end{array} \\
3, & \text{spatial collision}.
\end{array}
\right.
$$

$\mathrm{NFP}$ 의 특성상 다음과 같은 대칭이 존재한다.

$$
\begin{aligned}
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) = 0
&\iff \mathrm{NFP}(i_2, i_1, o_2, o_1)\left(-\Delta x, -\Delta y\right) = 0 \\
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) = 1
&\iff \mathrm{NFP}(i_2, i_1, o_2, o_1)\left(-\Delta x, -\Delta y\right) = 2 \\
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) = 2
&\iff \mathrm{NFP}(i_2, i_1, o_2, o_1)\left(-\Delta x, -\Delta y\right) = 1 \\
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) = 3
&\iff \mathrm{NFP}(i_2, i_1, o_2, o_1)\left(-\Delta x, -\Delta y\right) = 3
\end{aligned}
$$

Block에 ordering을 줄 수 있으므로, $i_1 < i_2$ 인 경우에 대해서만 $\mathrm{NFP}$ 를 계산하면 된다.

$\Delta x, \Delta y$ 의 범위는 다음과 같다.

$$
\begin{aligned}
\Delta x_{i_1, i_2, o_1, o_2}^{\min}
&\le \Delta x
< \Delta x_{i_1, i_2, o_1, o_2}^{\max}, \\
\Delta y_{i_1, i_2, o_1, o_2}^{\min}
&\le \Delta y
< \Delta y_{i_1, i_2, o_1, o_2}^{\max}.
\end{aligned}
$$

$\Delta x^{\min}, \Delta x^{\max}, \Delta y^{\min}, \Delta y^{\max}$ 는 다음을 만족하는 값으로 정의한다.

$$
\begin{aligned}
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) &= 0 \\
&\quad \forall \Delta x \in
\left(-\infty, \Delta x_{i_1, i_2, o_1, o_2}^{\min}\right)
\cup
\left[\Delta x_{i_1, i_2, o_1, o_2}^{\max}, \infty\right),
\ \forall \Delta y, \\
\mathrm{NFP}(i_1, i_2, o_1, o_2)(\Delta x, \Delta y) &= 0 \\
&\quad \forall \Delta x,\ \forall \Delta y \in
\left(-\infty, \Delta y_{i_1, i_2, o_1, o_2}^{\min}\right)
\cup
\left[\Delta y_{i_1, i_2, o_1, o_2}^{\max}, \infty\right).
\end{aligned}
$$

최대한 범위를 좁히는 것도 좋지만, 일단은 다음과 같이 AABB를 이용해 간단히 범위를 구할 예정이다.

$$
\begin{aligned}
\Delta x_{i_1, i_2, o_1, o_2}^{\min}
&= \mathrm{BB}^{x, 1}_{i_1, o_1} - \mathrm{BB}^{x, 2}_{i_2, o_2} \\
\Delta x_{i_1, i_2, o_1, o_2}^{\max}
&= \mathrm{BB}^{x, 2}_{i_1, o_1} - \mathrm{BB}^{x, 1}_{i_2, o_2} \\
\Delta y_{i_1, i_2, o_1, o_2}^{\min}
&= \mathrm{BB}^{y, 1}_{i_1, o_1} - \mathrm{BB}^{y, 2}_{i_2, o_2} \\
\Delta y_{i_1, i_2, o_1, o_2}^{\max}
&= \mathrm{BB}^{y, 2}_{i_1, o_1} - \mathrm{BB}^{y, 1}_{i_2, o_2}.
\end{aligned}
$$

### Production Slab and Collision Details

The description above presents the NFP lookup as an all-pairs precomputation.
The production solver eagerly builds every canonical cross-block orientation-pair table before initial construction and ALNS.
It first represents every polygon layer by conservative horizontal slabs.
Because placement coordinates are integers, a positioned pair is reduced to one integer displacement and its relation is retrieved in $O(1)$ time.

#### Slab Creation

Let $P$ be one polygonal layer, let $r$ be `nfp_slab_scale_power`, and set

$$
s := 2^r,
\qquad
\varepsilon := 10^{-9}.
$$

The horizontal grid has row height $1/s$.
For every

$$
q \in
\left\lbrace
\left\lfloor s y_{\min}(P) \right\rfloor,
\ldots,
\left\lceil s y_{\max}(P) \right\rceil - 1
\right\rbrace,
$$

clip $P$ by the slightly enlarged strip

$$
H_q^\varepsilon :=
\left[x_{\min}(P)-\varepsilon,x_{\max}(P)+\varepsilon\right]
\times
\left[\frac{q}{s}-\varepsilon,\frac{q+1}{s}+\varepsilon\right].
$$

Each connected component $C$ of $P\cap H_q^\varepsilon$ contributes the horizontal interval

$$
I(C):=
\left[x_{\min}(C)-\varepsilon,x_{\max}(C)+\varepsilon\right].
$$

Overlapping intervals in the same row are merged.
The resulting layer representation is

$$
\mathcal S_s(P):=
\left\lbrace
\left(q,[a,b]\right)
\ \middle|\
[a,b]\text{ is a merged interval in row }q
\right\rbrace.
$$

Equivalently, the slabs define the conservative cover

$$
\widehat P_s :=
\bigcup_{\left(q,[a,b]\right)\in\mathcal S_s(P)}
[a,b]\times\left[\frac q s,\frac{q+1}{s}\right],
\qquad
P\subseteq\widehat P_s.
$$

The cover can report extra collisions around boundaries, but it does not omit a true polygon overlap at an integer translation.
Increasing $r$ makes the rows thinner and usually tightens the cover, at the cost of more slab intervals.

The slab-construction pseudocode is

$$
\begin{aligned}
&s \leftarrow 2^r \\
&\mathcal R \leftarrow \left\langle\right\rangle \\
&\mathbf{for}\ q \leftarrow
  \left\lfloor s y_{\min}(P)\right\rfloor
  \ \mathbf{to}\
  \left\lceil s y_{\max}(P)\right\rceil-1: \\
&\qquad H \leftarrow H_q^\varepsilon \\
&\qquad \mathbf{for}\ C \in \operatorname{Components}(P\cap H): \\
&\qquad\qquad
  \mathcal R \leftarrow
  \mathcal R \mathbin{\Vert}
  \left(q,x_{\min}(C)-\varepsilon,x_{\max}(C)+\varepsilon\right) \\
&\mathcal R \leftarrow \operatorname{Sort}_{(q,x_0,x_1)}(\mathcal R) \\
&\mathcal R \leftarrow \operatorname{MergeRowOverlaps}(\mathcal R) \\
&\mathcal R \leftarrow \operatorname{GroupByResidue}(\mathcal R,s) \\
&\mathbf{return}\ (s,\mathcal R).
\end{aligned}
$$

#### NFP Relation-Table Construction

Let orientations $A$ and $B$ have $K_A$ and $K_B$ layers, respectively, and AABBs

$$
\begin{aligned}
\operatorname{AABB}(A)
&=[a_x^-,a_x^+]\times[a_y^-,a_y^+],\\
\operatorname{AABB}(B)
&=[b_x^-,b_x^+]\times[b_y^-,b_y^+].
\end{aligned}
$$

If $B$ is translated relative to $A$ by

$$
\delta=(\delta_x,\delta_y):=(x_B-x_A,y_B-y_A)\in\mathbb Z^2,
$$

the packed table uses the conservative inclusive integer domain

$$
\begin{aligned}
d_x^-&:=\left\lfloor a_x^- - b_x^+ - \varepsilon\right\rfloor+1,
&
d_x^+&:=\left\lceil a_x^+ - b_x^- + \varepsilon\right\rceil-1,\\
d_y^-&:=\left\lfloor a_y^- - b_y^+ - \varepsilon\right\rfloor+1,
&
d_y^+&:=\left\lceil a_y^+ - b_y^- + \varepsilon\right\rceil-1,\\
\mathcal D_{A,B}
&:=\left([d_x^-,d_x^+]\times[d_y^-,d_y^+]\right)\cap\mathbb Z^2.
\end{aligned}
$$

Without $\varepsilon$, the strict open-interior bounds would exclude pure AABB edge contact, which the problem statement allows.
The padding retains the immediately adjacent integer boundary rows and columns so numerical Shapely slivers cannot fall outside the packed table.
Slab rasterization still decides the relation code, so exact edge contact may remain 0, while displacements outside $\mathcal D_{A,B}$ have relation code 0.

Consider slab runs $(q_A,[a_0,a_1])$ and $(q_B,[b_0,b_1])$ from layers $\ell_A$ and $\ell_B$.
Since $\delta_y$ is integral, the two horizontal rows align only when

$$
q_A\equiv q_B\pmod s,
\qquad
\delta_y=\frac{q_A-q_B}{s}.
$$

At that vertical displacement, the conservative horizontal intervals overlap for every integer

$$
\delta_x\in
\left[
\left\lceil a_0-b_1-\varepsilon\right\rceil,
\left\lfloor a_1-b_0+\varepsilon\right\rfloor
\right]\cap[d_x^-,d_x^+].
$$

For each such slab hit, the table cell at $\delta$ accumulates a flag according to the layer indices, which are ordered from bottom to top:

$$
\operatorname{flag}(\ell_A,\ell_B):=
\begin{cases}
\mathsf{same}, & \ell_A=\ell_B,\\
\mathsf{above}, & \ell_A>\ell_B,\\
\mathsf{below}, & \ell_A<\ell_B.
\end{cases}
$$

Let $F_\delta$ be the accumulated flag set.
The final two-bit relation code is

$$
\operatorname{NFP}_{A,B}(\delta):=
\begin{cases}
3,
& \mathsf{same}\in F_\delta
  \ \lor\
  \left\lbrace\mathsf{above},\mathsf{below}\right\rbrace\subseteq F_\delta,\\
1, & \mathsf{above}\in F_\delta,\\
2, & \mathsf{below}\in F_\delta,\\
0, & \text{otherwise}.
\end{cases}
$$

The codes mean:

- 0: no interaction;
- 1: $A$ is above $B$, so $A$ must enter after and exit before $B$;
- 2: $A$ is below $B$, so $A$ must enter before and exit after $B$; and
- 3: infeasible interaction, caused by a same-layer spatial hit or by contradictory above/below crane directions.

The later time-dependent collision checks decide whether a code 1 or 2 relation is compatible with the proposed Entry and Exit times.

The relation-table pseudocode is

$$
\begin{aligned}
&F_\delta \leftarrow \varnothing
  \qquad \forall \delta\in\mathcal D_{A,B} \\
&\mathbf{for}\ \ell_A \in \left\lbrace 0,\ldots,K_A-1\right\rbrace: \\
&\qquad \mathbf{for}\ \ell_B \in \left\lbrace 0,\ldots,K_B-1\right\rbrace: \\
&\qquad\qquad \beta \leftarrow \operatorname{flag}(\ell_A,\ell_B) \\
&\qquad\qquad
  \mathbf{for}\ (q_A,[a_0,a_1])\in\mathcal S_s(A_{\ell_A}): \\
&\qquad\qquad\qquad
  \mathbf{for}\ (q_B,[b_0,b_1])\in\mathcal S_s(B_{\ell_B}): \\
&\qquad\qquad\qquad\qquad
  \mathbf{if}\ q_A\not\equiv q_B\pmod s:
  \ \mathbf{continue} \\
&\qquad\qquad\qquad\qquad
  \delta_y \leftarrow \frac{q_A-q_B}{s} \\
&\qquad\qquad\qquad\qquad
  \mathbf{if}\ \delta_y\notin[d_y^-,d_y^+]:
  \ \mathbf{continue} \\
&\qquad\qquad\qquad\qquad
  d_{\min}\leftarrow
  \max\left(d_x^-,\left\lceil a_0-b_1-\varepsilon\right\rceil\right) \\
&\qquad\qquad\qquad\qquad
  d_{\max}\leftarrow
  \min\left(d_x^+,\left\lfloor a_1-b_0+\varepsilon\right\rfloor\right) \\
&\qquad\qquad\qquad\qquad
  \mathbf{for}\ \delta_x\leftarrow d_{\min}\ \mathbf{to}\ d_{\max}: \\
&\qquad\qquad\qquad\qquad\qquad
  F_{(\delta_x,\delta_y)}
  \leftarrow F_{(\delta_x,\delta_y)}\cup\left\lbrace\beta\right\rbrace \\
&\mathbf{for}\ \delta\in\mathcal D_{A,B}: \\
&\qquad \mathcal T[\delta]\leftarrow\operatorname{NFP}_{A,B}(\delta) \\
&\mathbf{return}\ \operatorname{PackTwoBit}(\mathcal T).
\end{aligned}
$$

Only one canonical table is built for each orientation pair with $i_1 < i_2$, and every such table is complete before search begins.
A reversed query negates the displacement and exchanges codes 1 and 2:

$$
\operatorname{NFP}_{B,A}(-\delta)
=\operatorname{swap}\left(\operatorname{NFP}_{A,B}(\delta)\right),
\qquad
\left(\operatorname{swap}(0),\operatorname{swap}(1),
\operatorname{swap}(2),\operatorname{swap}(3)\right)=(0,2,1,3).
$$

The implementation packs 32 two-bit cells into each `uint64_t`.
For positioned placements $k_1$ and $k_2$, collision calculation is therefore the constant-time lookup

$$
\operatorname{NFP}(k_1,k_2)
=\operatorname{NFP}_{i_{k_1},o_{k_1};\,i_{k_2},o_{k_2}}
\left(x_{k_2}-x_{k_1},y_{k_2}-y_{k_1}\right).
$$

The production storage layouts, incremental kernels, and throughput measurements are documented in [NFP and Collision-Mask Implementation Details](IMPLEMENTATION_DETAILS.md).
Python ownership is separated into `core`, `geometry`, `native`, and `solution` packages, while native search code groups insertion, collision, and operator policy in dedicated subdirectories.
The native source ownership, build presets, submission checks, and test commands are documented in the [native solver README](ogc2026/baseline/src/native/README.md).

## Placing a Block $i^\ast$ of Orientation $o^\ast$ at Bay $j^\ast$

Given

$$
\begin{aligned}
K &: \text{Placement Set}, \\
i^\ast \notin \left\lbrace i_k \ \middle|\ k \in K \right\rbrace &: \text{Block}, \\
j^\ast &: \text{Bay}, \\
o^\ast &: \text{Orientation}.
\end{aligned}
$$

we want to find the new placement

$$
k^\ast = \left(i^\ast, j^\ast, o^\ast, x^\ast, y^\ast, \mathrm{Entry}^\ast, \mathrm{Exit}^\ast\right).
$$

이를 위해

$$
r^\ast = \left(i^\ast, j^\ast, o^\ast, \mathrm{Entry}^\ast, \mathrm{Exit}^\ast\right).
$$

를 먼저 정한 후 $k^\ast$ 를 정한다.
즉, $\mathrm{Entry}^\ast, \mathrm{Exit}^\ast$ 를 먼저 정하고 $x^\ast, y^\ast$ 를 정한다.

$k \in K$ 중 $r^\ast$ 와 collision이 발생할 가능성이 있는 subset

$$
\begin{aligned}
C_K(r^\ast)
&:= \left\lbrace
k \in B_K(j^\ast) \ \middle|\ \mathrm{Entry}^\ast < \mathrm{Exit}_k \land \mathrm{Entry}_k < \mathrm{Exit}^\ast
\right\rbrace \\
&= \bigcup_{t \in \left[\mathrm{Entry}^\ast, \mathrm{Exit}^\ast\right)}
N_K(t, j^\ast).
\end{aligned}
$$

를 정의하자.
$(x^\ast, y^\ast)$ coordinates를 정할 때 spatial / simple crane / cycle crane constraint의 확인은 $C_K(r^\ast)$ 의 원소에 대해서만 진행하면 된다.

### Spatial Constraint and Simple Crane Constraint

$$
\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast)
:=
\begin{cases}
\mathrm{NFP}(i_k, i^\ast, o_k, o^\ast)(x^\ast - x_k, y^\ast - y_k),
& k \in C_K(r^\ast), \\
0,
& \text{otherwise}.
\end{cases}
$$

#### Validating Spatial Constraint Through NFP

Spatial constraint를 violate하는 condition $P$.

$$
\text{Condition } P: \quad
\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 3.
$$

#### Validating Simple Crane Constraint Through NFP

Entry, Exit time에 따라 simple crane constraint를 만족하기 위한 $\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast)$ 의 값은 다음과 같다.

$$
\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) \in
\begin{cases}
\left\lbrace 0, 2 \right\rbrace,
& \mathrm{Entry}_k < \mathrm{Entry}^\ast
  \quad \text{(Entry: } i \rightarrow i^\ast \text{, } i \text{ below } i^\ast \text{)}, \\
\left\lbrace 0, 1 \right\rbrace,
& \mathrm{Entry}^\ast < \mathrm{Entry}_k
  \quad \text{(Entry: } i \leftarrow i^\ast \text{, } i \text{ above } i^\ast \text{)}, \\
\left\lbrace 0, 1, 2 \right\rbrace,
& \mathrm{Entry}_k = \mathrm{Entry}^\ast
  \quad \text{(Entry: order unknown)}, \\
\left\lbrace 0, 1 \right\rbrace,
& \mathrm{Exit}_k < \mathrm{Exit}^\ast
  \quad \text{(Exit: } i \rightarrow i^\ast \text{, } i \text{ above } i^\ast \text{)}, \\
\left\lbrace 0, 2 \right\rbrace,
& \mathrm{Exit}^\ast < \mathrm{Exit}_k
  \quad \text{(Exit: } i \leftarrow i^\ast \text{, } i \text{ below } i^\ast \text{)}, \\
\left\lbrace 0, 1, 2 \right\rbrace,
& \mathrm{Exit}_k = \mathrm{Exit}^\ast
  \quad \text{(Exit: order unknown)}.
\end{cases}
$$

따라서 simple crane constraint를 violate하는 condition $Q, R$ 은 다음과 같다.

$$
\begin{aligned}
\text{Condition } Q &: \quad
\left(\mathrm{Entry}_k < \mathrm{Entry}^\ast \lor \mathrm{Exit}^\ast < \mathrm{Exit}_k\right)
\land \mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 1, \\
\text{Condition } R &: \quad
\left(\mathrm{Entry}^\ast < \mathrm{Entry}_k \lor \mathrm{Exit}_k < \mathrm{Exit}^\ast\right)
\land \mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 2.
\end{aligned}
$$

#### Validating Spatial Constraint and Simple Crane Constraint

따라서 $\mathrm{Collision}$ 을 다음과 같이 정의한다.

$$
\begin{aligned}
\mathrm{Collision}(k, r^\ast)(x^\ast, y^\ast)
&:=
\begin{cases}
1,
& \mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 3, \\
1,
& \begin{aligned}
  &\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 1 \\
  &{}\land
  \left(\mathrm{Entry}_k < \mathrm{Entry}^\ast \lor \mathrm{Exit}^\ast < \mathrm{Exit}_k\right),
  \end{aligned} \\
1,
& \begin{aligned}
  &\mathrm{nfp}(k, r^\ast)(x^\ast, y^\ast) = 2 \\
  &{}\land
  \left(\mathrm{Entry}^\ast < \mathrm{Entry}_k \lor \mathrm{Exit}_k < \mathrm{Exit}^\ast\right),
  \end{aligned} \\
0,
& \text{otherwise}.
\end{cases}
\end{aligned}
$$

#### Collision Mask

$r^\ast$ 를 $(x^\ast, y^\ast)$ 에 place할 때 기존의 block들과의 spatial, simple crane collision을 검사하는 mask는 다음과 같다.

$$
\mathrm{CM}_K(r^\ast)(x^\ast, y^\ast)
:= \sum_{k \in C_K(r^\ast)} \mathrm{Collision}(k, r^\ast)(x^\ast, y^\ast) \qquad
\left((x^\ast, y^\ast) \in \mathcal D(i^\ast, j^\ast, o^\ast)\right).
$$

#### Updating Collision Mask

$\mathrm{CM}$ 은 $\mathrm{Collision}$ 의 합이다. ($\mathrm{CM}$ 은 OR mask가 아니다)
즉, 어떤 위치 $(x^\ast, y^\ast)$ 에 대해 충돌을 일으키는 placement의 개수를 저장한다.
따라서, $\mathrm{CM}$ 의 update는 변화된 $\mathrm{Collision}$ 을 더하고 빼주면 된다.

$\left[\mathrm{Entry}_0^\ast, \mathrm{Exit}_0^\ast\right)$ 가 $\left[\mathrm{Entry}_1^\ast, \mathrm{Exit}_1^\ast\right)$ 로 변한 경우를 생각해보자.

$$
\begin{aligned}
r_0^\ast &:= \left(i^\ast, j^\ast, o^\ast, \mathrm{Entry}_0^\ast, \mathrm{Exit}_0^\ast\right) \\
r_1^\ast &:= \left(i^\ast, j^\ast, o^\ast, \mathrm{Entry}_1^\ast, \mathrm{Exit}_1^\ast\right) \\
\mathrm{CM}_K(r_0^\ast)(x^\ast, y^\ast)
&= \sum_{k \in C_K(r_0^\ast)} \mathrm{Collision}(k, r_0^\ast)(x^\ast, y^\ast) \\
\mathrm{CM}_K(r_1^\ast)(x^\ast, y^\ast)
&= \sum_{k \in C_K(r_1^\ast)} \mathrm{Collision}(k, r_1^\ast)(x^\ast, y^\ast).
\end{aligned}
$$

$\mathrm{Collision}$ 의 변화를 표현하기 위해 아래와 같이 변수들을 정의한다.
Condition $Q, R$ 의 Entry, Exit time 조건은 아래와 같다.

$$
\sigma_n(k) :=
\left(
\begin{array}{c}
\mathbf{1}\left[\mathrm{Entry}_k < \mathrm{Entry}_n^\ast \lor \mathrm{Exit}_n^\ast < \mathrm{Exit}_k\right] \\
\mathbf{1}\left[\mathrm{Entry}_n^\ast < \mathrm{Entry}_k \lor \mathrm{Exit}_k < \mathrm{Exit}_n^\ast\right]
\end{array}
\right).
$$

따라서 $\mathrm{Collision}$ 이 변한 집합들을 아래와 같이 나눌 수 있다.

$$
\begin{aligned}
\text{added }A_K &:= C_K(r_1^\ast) \setminus C_K(r_0^\ast) \\
\text{discarded }D_K &:= C_K(r_0^\ast) \setminus C_K(r_1^\ast) \\
\text{overlapping }\Omega_K &:= C_K(r_0^\ast) \cap C_K(r_1^\ast) \\
\text{overlapping changed }\Omega_K^\Delta
&:= \left\lbrace k \in \Omega_K \ \middle|\ \sigma_0(k) \ne \sigma_1(k) \right\rbrace.
\end{aligned}
$$

결론적으로 $\mathrm{CM}$ 의 update는 다음과 같다.

$$
\begin{aligned}
\mathrm{CM}_K(r_1^\ast)(x^\ast, y^\ast)
&= \mathrm{CM}_K(r_0^\ast)(x^\ast, y^\ast) \\
&+ \sum_{k \in A_K} \mathrm{Collision}(k, r_1^\ast)(x^\ast, y^\ast) \\
&- \sum_{k \in D_K} \mathrm{Collision}(k, r_0^\ast)(x^\ast, y^\ast) \\
&+ \sum_{k \in \Omega_K^\Delta} \left(
\mathrm{Collision}(k, r_1^\ast)(x^\ast, y^\ast) - \mathrm{Collision}(k, r_0^\ast)(x^\ast, y^\ast)
\right).
\end{aligned}
$$

### Cycle Crane Constraint (Validating Entry / Exit Operation Order)

Entry/Exit order validation을 위한 directed graph

$$
\begin{aligned}
G_{K, k^\ast}^{(n)}
&= G^{c, n}\left(
K \cup \left\lbrace k^\ast \right\rbrace, j^\ast, \mathrm{Entry}^\ast
\right), \\
G_{K, k^\ast}^{(x)}
&= G^{c, x}\left(
K \cup \left\lbrace k^\ast \right\rbrace, j^\ast, \mathrm{Exit}^\ast
\right).
\end{aligned}
$$

를 정의하자.

Entry order, Exit order validation은 각각 $G_{K, k^\ast}^{(n)}, G_{K, k^\ast}^{(x)}$ 에 cycle이 존재하는지 확인하면 된다.
일반적으로, $k^\ast$ 가 없었을 때 valid 했을 테니 $k^\ast$ 를 포함하는 cycle만 검사하면 된다.

### Collision Mask 기반 BL

$r^\ast$ 가 spatial constraint와 simple crane constraint를 violate하지 않고 place될 수 있는 $(x^\ast, y^\ast)$ 좌표의 집합

$$
\mathbf{cm}_K(r^\ast)
:=
\left\lbrace
\left(x^\ast, y^\ast\right) \in \mathcal{D}(i^\ast, j^\ast, o^\ast) \ \middle|\ \mathrm{CM}_K(r^\ast)(x^\ast, y^\ast) = 0
\right\rbrace.
$$

$\mathbf{cm}_K(r^\ast)$ 을 $\kappa(x, y)$ 를 기준으로 정렬한 후, cycle crane constraint를 만족하는 원소만 filter 해 첫 번째부터 사용하면 Bottom-Left로 동작한다.

$$
\varphi(r^\ast, K; \kappa)
:=
\left\langle
\left(x, y\right) \in \mathbf{cm}_K(r^\ast) \ \middle|\ (k^\ast = r^\ast \mathbin{\Vert} \left(x, y\right))
\land k^\ast \text{ satisfies the cycle crane constraint}
\right\rangle_{\uparrow \kappa(x, y)}
$$

이때, $\kappa$ 의 계산은 쉽고 cycle crane constraint 확인은 어렵기에 필요한 만큼만 lazy하게 filter한다.

일반적으로 사용하는 $\kappa$ 는 다음과 같다.

$$
\begin{aligned}
\kappa^{(0)}(x, y) &:= \left(x + y, -x^2 - y^2, y\right), \\
\kappa^{(1)}(x, y) &:= \left(y, x\right).
\end{aligned}
$$

$\kappa^{(0)}$ 는 x+y가 같은 점 상에서 x 또는 y값이 큰 corner를 우선하는 방식이다.
$\kappa^{(1)}$ 은 y가 작은 점을 우선하는 방식이다.

$\varphi(r^\ast, K; \kappa)$ 에서 첫 $\lambda^{\phi, \mathrm{num}}$ element를 선택해 만든 집합을 다음과 같이 정의한다.

$$
\phi(r^\ast, K; \lambda^{\phi})
:=
\left\lbrace
\left(k^\ast, \mathbf{w}\right) \ \middle|\ k^\ast \text{ is among the first } \lambda^{\phi, \mathrm{num}}
\text{ elements of } \varphi(r^\ast, K; \kappa^{(\lambda^{\phi, \kappa})})
\right\rbrace
$$

$\mathbf{w}$ compactness에 대한 정보이다.
정보가 많은수록 더 좋은 placement를 고를 수 있지만, 계산에 필요한 시간이 늘어난다.
$\lambda^{\phi, \mathbf{w}}$ 에 따라 계산하는 정보의 양을 조절한다.
$\mathbf{w}$ 에 포함되는 정보는 다음과 같다.

1. Sum of AABB of the blocks in the bay divided by the area of the bay.
1. The area of the bounding polygon of the blocks divided by the area of the bay.
1. AABB of the polygon - the increased area of the bounding polygon.

### Placement Procedure

Given $(i^\ast, j^\ast, o^\ast)$, we want to generate candidates of $(\mathrm{Entry}^\ast, \mathrm{Exit}^\ast, x^\ast, y^\ast)$.

The algorithm is simple.
We try configurable sets of event times.
The set of event times is defined as

$$
\begin{aligned}
\mathbf{T}^{(0)}(i^\ast, K, j^\ast) &:=
\left\lbrace R_{i^\ast} \right\rbrace
\cup
\left\lbrace
\mathrm{Exit}_k \ \middle|\ k \in K,\ j_k = j^\ast
\right\rbrace, \\
\mathbf{T}^{(1)}(i^\ast, K, j^\ast) &:=
\mathbf{T}^{(0)}(i^\ast, K, j^\ast)
\cup
\left\lbrace
\mathrm{Entry}_k \ \middle|\ k \in K,\ j_k = j^\ast
\right\rbrace
\cup
\left\lbrace
\mathrm{Exit}_k - \tilde P_{i^\ast} \ \middle|\ k \in K,\ j_k = j^\ast
\right\rbrace, \\
\mathbf{T}^{(2)}(i^\ast, K, j^\ast) &:=
\mathbf{T}^{(0)}(i^\ast, K, j^\ast)
\cup
\left\lbrace
\min\left(\mathrm{Entry}_k, \mathrm{Exit}_k - \tilde P_{i^\ast}\right)
\ \middle|\ \begin{aligned}
&k \in K,\ j_k = j^\ast, \\
&\min\left(\tilde P_{i^\ast}, \mathrm{Exit}_k - \mathrm{Entry}_k\right) > 1
\end{aligned}
\right\rbrace.
\end{aligned}
$$

For each entry time $e$, we choose the exit time

$$
f \leftarrow e + \tilde P_{i^\ast}.
$$

Then, we greedily choose the smallest $e$ for which $\phi(r^\ast, K; \lambda^{\phi})$ is nonempty.

Define

$$
\begin{aligned}
\tilde{\mathbf{T}}_{i^\ast, K, j^\ast; \lambda^{\tilde{\mathbf{T}}}} &:=
\left\langle
t \in \mathbf{T}^{(\lambda^{\tilde{\mathbf{T}}, \mathbf{T}})}(i^\ast, K, j^\ast) \ \middle|\ R_{i^\ast} \le t
\right\rangle_{\uparrow t}, \\
\tilde{\mathbf{cm}}_K(r, M) &:= \text{Computes }\mathbf{cm}_K(r) \text{ using } M \text{ as a hint}, \\
\tilde \phi(r, K, \mathbf{m}; \lambda^{\phi}) &:= \text{Computes }\phi(r, K; \lambda^{\phi}) \text{ using } \mathbf{m} \text{ as a hint}.
\end{aligned}
$$

The pseudocode is as follows.

$$
\begin{aligned}
&\mathbf{if} \ \mathcal{D}(i^\ast, j^\ast, o^\ast) = \varnothing: \\
&\qquad \mathbf{return}\ \left\langle \right\rangle \\
&r^\ast \leftarrow \left(i^\ast, j^\ast, o^\ast, R_{i^\ast}, R_{i^\ast} + \tilde P_{i^\ast}\right) \\
&M \leftarrow \mathrm{CM}_K(r^\ast) \\
&\mathbf{for}\ e \in \tilde{\mathbf{T}}_{i^\ast, K, j^\ast; \lambda^{\tilde{\mathbf{T}}}}: \\
&\qquad f \leftarrow e + \tilde P_{i^\ast} \\
&\qquad M, r^\ast \leftarrow \mathrm{Update}(M, r^\ast, e, f, K) \\
&\qquad \mathbf{m} \leftarrow \tilde{\mathbf{cm}}_K(r^\ast, M) \\
&\qquad \hat\phi \leftarrow \tilde \phi(r^\ast, K, \mathbf{m}; \lambda^{\phi}) \\
&\qquad \mathbf{if}\ \hat\phi \ne \left\langle \right\rangle: \\
&\qquad\qquad \mathbf{return}\ \hat\phi \\
&\triangleright \text{In the last iteration, there is no temporal overlap}. \\
&\triangleright \text{So the algorithm must not reach this part}.
\end{aligned}
$$

where the function $\mathrm{Update}(M, r^\ast, e, f, K)$ updates $M, r^\ast$ to new Entry/Exit times $e, f$.

The time complexity of the algorithm is

$$
O\left(
|K|_{j^\ast}
\left(
|\mathcal D(i^\ast, j^\ast, o^\ast)|
{}+ |\mathrm{NFP}|_{i^\ast, K, j^\ast}^{\max}
\right)
\right)
$$

where

$$
\begin{aligned}
|K|_{j^\ast}
&: \text{the number of placements in bay } j^\ast, \\
|\mathcal D(i^\ast, j^\ast, o^\ast)|
&: \text{the size of the collision mask of bay } j^\ast, \\
|\mathrm{NFP}|_{i^\ast, K, j^\ast}^{\max}
&: \text{the maximum size of the } \mathrm{NFP}
   \text{ between } i^\ast \text{ and blocks placed in bay } j^\ast.
\end{aligned}
$$

$\hat\phi$ is defined as

$$
\hat\phi(\left(i^\ast, j^\ast, o^\ast\right), K; \lambda^{\hat \phi})
:= \hat\phi \text{ calculated by the above algorithm}.
$$

새롭게 place할 block $i^\ast$ 가 주어지면 가능한 모든 $j^\ast, o^\ast$ 에 대해 placement 후보 집합을 계산한다.

$$
\Phi(i^\ast, K; \lambda^{\Phi}) :=
\bigcup_{\substack{j^\ast \in M \\ o^\ast \in \mathcal{O}_{i^\ast}}}
\hat\phi\left(\left(i^\ast, j^\ast, o^\ast\right), K; \lambda^{\Phi, \hat \phi}\right).
$$

$\lambda^{\Phi, \mathrm{greedy}}$ 에 따라서 $S_{i^\ast, j^\ast}$ 가 높은 $j^\ast$ 부터 검사하고, candidate tardiness가 0이면 이후 bay와 orientation에 대한 계산을 생략할 수 있다.

#### Justification of $\mathbf{T}^{(0)}, \mathbf{T}^{(1)}, \mathbf{T}^{(2)}$

$\mathbf{T}^{(1)}$ retains both directional equality times as an expanded legacy event set.
$\mathbf{T}^{(2)}$ removes the redundant equality time and keeps exactly the sparsifying events derived below.

Let the existing block $k$ occupy the time interval

$$
[a, b)
$$

and the new block $k^\ast$ occupy the time interval

$$
[e, e + d)
$$

Recalling the definition of $C_K(r^\ast)$, the two intervals overlap iff

$$
e < b \quad \land \quad a < e + d.
$$

Rewriting the second condition,

$$
a - d < e < b.
$$

So overlap starts at $a-d+1$ and ends at $b$.
The start only adds a collision contribution, while the end removes it.
Therefore, only $b$ can make the collision mask less restrictive.

While the intervals overlap, the two directional conditions are

$$
\begin{aligned}
Q(e) &:= a < e \lor e + d < b, \\
R(e) &:= e < a \lor b < e + d.
\end{aligned}
$$

If $d < b-a$, $R(e)$ first becomes false at

$$
e = a.
$$

If $d > b-a$, $Q(e)$ first becomes false at

$$
e + d = b.
$$

Equivalently,

$$
e = b - d.
$$

When $d=b-a$, both changes occur at the same timestamp.
Consequently, the first event at which the source contribution becomes less restrictive is

$$
e = \min(a,b-d).
$$

This transition exists only when $\min(d,b-a)>1$.
Otherwise, containment starts at the same integer timestamp as overlap and adds a collision contribution.
The other equality timestamp is not a sparsifying event because the opposite strict-order condition is already active.
Thus, each existing placement contributes $b$ and, when $\min(d,b-a)>1$, $\min(a,b-d)$ to $\mathbf{T}^{(2)}$, subject to the release-time filter.

## Formatting

### Markdown

mdformat + mdformat-myst + pymarkdownlnt

Note that the Python package name of pymarkdown is pymarkdownlnt.

```sh
mdformat .
pymarkdown scan -r .
```

### Python

ruff

```sh
ruff check --fix . && ruff format .
pyright
```

### C++

clang-format + clang-tidy

After configuring the `mac-local` CMake preset, run from `ogc2026/baseline/src/native`:

```sh
conda run -n ogc2026-cpp-build cmake --build --preset mac-format --parallel
conda run -n ogc2026-cpp-build cmake --build --preset mac-check --parallel
```

Passing `--parallel` without a numeric limit makes CMake use all available local cores.
The `tidy` target exposes each translation unit as a separate build job, so `mac-check` uses the same full parallelism for clang-tidy.
`mac-format` formats every `.cpp` and `.hpp` file under `cpp`.
`mac-check` verifies formatting and runs clang-tidy without modifying the source files.

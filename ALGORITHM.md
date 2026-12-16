# Shipyard scheduling algorithm

[Illustrated walkthrough](docs/walkthrough.md) · [Implementation details](IMPLEMENTATION_DETAILS.md) · [Search policies](GREEDY_ALNS.md) · [Problem statement](docs/challenge.md)

A solution gives every block a fixed position and an occupancy interval. It also specifies an order for crane moves with the same timestamp. We first define feasibility using the original polygons, then derive the conservative lookup tables and incremental tests used during search.

1. [Placements and objective](#1-placements-and-objective)
2. [Pairwise geometry](#2-pairwise-geometry)
3. [Time and crane order](#3-time-and-crane-order)
4. [Building the packed tables](#4-building-the-packed-tables)
5. [Incremental collision counts](#5-incremental-collision-counts)
6. [Which start times matter](#6-which-start-times-matter)
7. [Candidate generation and scoring](#7-candidate-generation-and-scoring)
8. [Greedy construction and ALNS](#8-greedy-construction-and-alns)
9. [Schedule compression and validation](#9-schedule-compression-and-validation)

## 1. Placements and objective

### Decisions

Use zero-based indices as in the input. Let $N$ be the set of $n$ blocks, $M$ the set of $m$ bays and $\mathcal O_i$ the orientations allowed for block $i$. A placement is

```math
k=(i_k,j_k,o_k,x_k,y_k,a_k,b_k).
```

The first three entries select a block, bay and orientation. The integer vector $p_k=(x_k,y_k)$ translates the block's reference point. The block enters at $a_k$ and exits at $b_k$. It cannot move or rotate between these operations.

A set of alternatives may contain several placements for one block. A partial schedule $K$ contains at most one. It is complete when

```math
\sum_{k\in K}\mathbf{1}[i_k=i]=1
\quad\text{for every }i\in N.
```

Block $i$ has release time $R_i$, due date $D_i$, processing time $P_i$, workload $L_i$ and preference $S_{ij}$ for bay $j$. The solver uses integer times and requires

```math
d_i=\max(1,P_i),\qquad
a_k\ge R_{i_k},\qquad b_k-a_k\ge d_{i_k}.
```

All exits precede all entries at a timestamp. The one-tick minimum prevents a block from exiting before it has entered when $P_i=0$. Define its half-open stay $I_k=[a_k,b_k)$ and the bay populations

```math
\begin{aligned}
B_K(j)&=\{k\in K\mid j_k=j\},\\
N_K(t,j)&=\{k\in B_K(j)\mid a_k\le t\lt b_k\}.
\end{aligned}
```

$N_K(t,j)$ describes the bay **after** the moves at $t$. A departing block and a newly arriving one can use the same space.

### Bay containment

The polygon $P_{i\ell}^{o}$ describes layer $\ell$ of oriented block $(i,o)$ in local coordinates. Layers are numbered upward from zero. At placement $k$ the polygon becomes $P_{i_k\ell}^{o_k}+p_k$. Let the smallest axis-aligned box containing all its untranslated layers be $[x^-,x^+]\times[y^-,y^+]$.

For a bay of width $W_j$ and height $H_j$, the exact integer translation domain $\mathcal D(i,j,o)$ consists of all integer pairs satisfying

```math
\begin{aligned}
\lceil-x^-\rceil&\le x\le\lfloor W_j-x^+\rfloor,\\
\lceil-y^-\rceil&\le y\le\lfloor H_j-y^+\rfloor.
\end{aligned}
```

These inequalities are necessary and sufficient because the bay is rectangular. The reference vertex is $(0,0)$, so the lower bounds are nonnegative even if some local vertices are negative. An inverted bound makes the domain empty.

### Cost of a complete schedule

Bay area $A_j=W_jH_j$ determines the workload normalization. Write

```math
\bar A=\frac1m\sum_{j\in M} A_j,\qquad
U_j(K)=\frac{\bar A}{A_j}\sum_{k\in B_K(j)}L_{i_k}.
```

The three costs are total tardiness, the floored spread of normalized workloads and total preference loss. Define

```math
\begin{aligned}
T_k&=\max(0,b_k-D_{i_k}),\\
\rho_k&=\max_{j\in M} S_{i_kj}-S_{i_kj_k},\\
Z_1(K)&=\sum_{k\in K}T_k,\\
\widetilde Z_2(K)&=\max_{j\in M}U_j(K)-\min_{j\in M}U_j(K),\\
Z_2(K)&=\lfloor\widetilde Z_2(K)\rfloor,\\
Z_3(K)&=\sum_{k\in K}\rho_k.
\end{aligned}
```

The workload range equals the largest pairwise absolute difference and is zero for one bay. Empty bays have zero load. The official problem minimizes

```math
Z(K)=w_1Z_1(K)+w_2Z_2(K)+w_3Z_3(K)
```

over complete feasible schedules. The weights come from the instance. Only the workload range is rounded down. Candidate scoring uses its unfloored change so that sub-unit improvements can affect insertion choices.

[Problem representation](ogc2026/baseline/src/core/problem.py) · [C++ objective](ogc2026/baseline/src/native/cpp/search/objective.cpp) · [Python objective](ogc2026/baseline/src/core/objective.py)

## 2. Pairwise geometry

### Ordered displacement

Fix two distinct blocks and their orientations. Call the first $A$ and the second $B$. During insertion, $A$ is an existing placement and $B$ is the candidate. Translate both by $-p_A$. Their relative displacement is

```math
\delta=p_B-p_A=(x_B-x_A,\ y_B-y_A).
```

Let $A_u$ and $B_v$ be their local layer polygons. For a vertical crane, the relevant layer pairs are those whose horizontal projections have positive intersection area. Define

```math
J(\delta)=\{(u,v)\mid
\mathrm{area}(A_u\cap(B_v+\delta))\gt 0\}.
```

Edges or vertices touching alone have area zero. Translation invariance makes $J$ independent of the absolute bay coordinates.

### Two obstruction bits

The no-fit polygon (NFP) lookup is a discrete relation at each integer displacement. Define the two Boolean bits

```math
\begin{aligned}
H(\delta)&=\mathbf{1}[\exists (u,v)\in J(\delta)\colon u\ge v],\\
L(\delta)&=\mathbf{1}[\exists (u,v)\in J(\delta)\colon u\le v],\\
\nu_{AB}(\delta)&=H(\delta)+2L(\delta).
\end{aligned}
```

- **0** means neither direction is obstructed.
- **1** means A is above B wherever their projections interact. B must enter first and leave last if they coexist.
- **2** means A is below B. A must enter first and leave last if they coexist.
- **3** means both bits are set. The pair cannot coexist at that displacement.

A same-layer intersection sets both bits at once. Separate intersections with $u\gt v$ and $u\lt v$ also set both, even without any same-layer contact. Thus only code 3 prohibits *every* overlapping stay. Codes 1 and 2 each specify one direction.

Swapping the blocks transposes $J$ and exchanges the inequalities. Therefore

```math
\nu_{BA}(-\delta)=\pi(\nu_{AB}(\delta)),\qquad
(\pi(0),\pi(1),\pi(2),\pi(3))=(0,2,1,3).
```

The implementation stores only the canonical block order. Reversing a query changes the coordinates and the two labels, preserving the physical order of operations.

## 3. Time and crane order

### When two placements can coexist

Consider two stays $I_A=[a,b)$ and $I_B=[e,f)$ in the same bay. They overlap exactly when $e\lt b$ and $a\lt f$. Different bays and disjoint stays impose no pairwise restriction, even for code 3.

For code 1, B must already be present when A enters and must remain until A leaves. Thus $e\le a$ and $b\le f$. For code 2 the inequalities reverse. With $c=\nu_{AB}(\delta)$, an overlapping pair violates at least one condition precisely when

```math
\begin{aligned}
P&=[c=3],\\
Q&=[c=1]\land(a\lt e\lor f\lt b),\\
R&=[c=2]\land(e\lt a\lor b\lt f).
\end{aligned}
```

Use brackets for truth values. Let $F(A,B)$ be one when the bays agree, the stays overlap and $P\lor Q\lor R$ holds, and zero otherwise. The allowed codes during an overlap are equivalently

```math
\mathcal C(I_A,I_B)=
\begin{cases}
\{0,1,2\} & I_A=I_B,\\
\{0,1\} & I_A\subsetneq I_B,\\
\{0,2\} & I_B\subsetneq I_A,\\
\{0\} & \text{otherwise}.
\end{cases}
```

Strict containment of sets can include a shared endpoint. At that endpoint the order of the tied moves matters.

For example, take $I_A=[4,9)$ and $c=1$. The stay $[2,11)$ for B is compatible, $[5,8)$ is blocked and $[9,12)$ is disjoint. For an equal stay $[4,9)$, B must enter before A on day 4 and exit after A on day 9.

### Tied operations

For each bay $j$ and time $t$, construct one directed graph for entries and a separate graph for exits. Their vertices are the placements in $B_K(j)$ with $a_k=t$ or $b_k=t$, respectively. An edge points from the operation performed earlier to the one performed later.

For interacting vertices A and B, the edges are

```math
\begin{aligned}
c=1&\implies B\to A\text{ at entry},\quad A\to B\text{ at exit},\\
c=2&\implies A\to B\text{ at entry},\quad B\to A\text{ at exit}.
\end{aligned}
```

Add an edge only to a graph containing both vertices. Code 0 adds none. Code 3 has already failed the pair test.

**Feasibility criterion.** With the original polygon relations, a complete assignment satisfying bay containment, release times and minimum durations is executable precisely when all pair tests pass and every event graph is acyclic.

Necessity follows from the vertical path of the crane. A legal order must respect every edge. For sufficiency, process times in ascending order. At each time, topologically order the exits in each bay and then the entries. For a block staying through that event, the pair test rules out any obstruction to the moving block. For another block moving at the same event, the edge order clears its path. Exits precede arrivals, and same-layer intersections during occupancy have already been excluded.

### Testing an insertion

Adding B can affect only its entry and exit graphs. Suppose an old graph is acyclic. Let $U$ be the vertices with edges into B and $V$ the vertices with edges out of B. Write $\mathcal R(v)$ for the old vertices reachable from $v$, including $v$ itself. The insertion closes a cycle exactly when

```math
U\cap\left(\bigcup_{v\in V}\mathcal R(v)\right)\ne\varnothing.
```

Any new cycle must leave B, follow an old path and return to B. Conversely, such a path constructs a cycle. For example, adding $B\to C$ and $C\to A$ to an existing $A\to B$ gives no valid first entry.

In reverse topological order, compute $\mathcal R(v)$ by taking the union of $\{v\}$ and its successors' reachability sets. Up to 64 existing vertices fit in one word per set. Larger graphs use several words.

[Crane precedence](ogc2026/baseline/src/native/cpp/search/crane_order.cpp) · [Reachability](ogc2026/baseline/src/native/cpp/graph/directed_graph.cpp) · [Exact event ordering](ogc2026/baseline/src/solution/validation.py)

## 4. Building the packed tables

The exact definition above is the reference for validation. Native search uses a conservative approximation $\widehat\nu$ built from horizontal strips.

### Slab cover

Let $s=2^r$ be the number of rows per coordinate unit. The default is $r=3$, hence $s=8$. Set $\varepsilon=10^{-9}$. For a nonempty polygon $P$, enumerate the scaled rows

```math
\lfloor s y_{\min}(P)\rfloor\le q\lt \lceil s y_{\max}(P)\rceil.
```

Clip $P$ to the band from $q/s-\varepsilon$ through $(q+1)/s+\varepsilon$, spanning its padded horizontal bounds. Each connected piece $C$ contributes an interval

```math
I(C)=[x_{\min}(C)-\varepsilon,\ x_{\max}(C)+\varepsilon].
```

Within each row, sort the padded intervals by their left endpoints. Merge intervals that overlap or have a gap of at most `1e-9`. Keep larger gaps open. Let $\mathcal S_s(P)$ be the resulting set of row and interval pairs. It describes a cover

```math
\widehat P_s=
\bigcup_{(q,I)\in\mathcal S_s(P)}
I\times[q/s,(q+1)/s].
```

Every point in the polygon belongs to a covered piece, so $P\subseteq\widehat P_s$ in exact arithmetic. A slanted edge can leave unused space inside a covering rectangle. The resulting table can add restrictions. The final check re-evaluates the original polygons.

### Displacement bounds

For axis $z\in\{x,y\}$, write $[A_z^-,A_z^+]$ and $[B_z^-,B_z^+]$ for the projections of the two bounding boxes. Open interiors can intersect only for

```math
A_z^- - B_z^+ \lt \delta_z \lt A_z^+ - B_z^-.
```

After padding and integer rounding, the kernel uses the inclusive bounds

```math
\begin{aligned}
d_z^-&=\lfloor A_z^- - B_z^+ - \varepsilon\rfloor+1,\\
d_z^+&=\lceil A_z^+ - B_z^- + \varepsilon\rceil-1.
\end{aligned}
```

Outside these bounds a lookup returns zero. This numerical padding applies to the pair table. Bay containment still uses the unpadded bounds from section 1.

### Which rows and offsets interact?

Consider runs $(q_A,[a_0,a_1])$ and $(q_B,[b_0,b_1])$. Moving B vertically by an integer shifts its scaled row by a multiple of $s$. Consequently the two runs can align only if

```math
q_A\equiv q_B\pmod s,\qquad \delta_y=(q_A-q_B)/s.
```

This remains true for negative row indices when residues are normalized into $\{0,\ldots,s-1\}$. Within a residue group the rows are sorted. For a fixed normalized A row $u$, eligible B rows lie between $u-d_y^+$ and $u-d_y^-$. Both bounds advance monotonically as $u$ increases.

At a matching row, B's translated interval is $[b_0+\delta_x,b_1+\delta_x]$. The two endpoint inequalities give the inclusive integer range $[l,h]$, where

```math
\begin{aligned}
l&=\max(d_x^-,\lceil a_0-b_1-\varepsilon\rceil),\\
h&=\min(d_x^+,\lfloor a_1-b_0+\varepsilon\rfloor).
\end{aligned}
```

Skip the pair if $l\gt h$. Otherwise it contributes its layer bits to every offset from $l$ through $h$. For example, $[2,6]$ and $[1,3]$ give offsets $-1$ through $5$ before clipping. The two extreme shifts are pure contact for ideal intervals, illustrating why a conservative hit need not imply positive area.

A positive-area intersection has a point away from strip boundaries. At an integer translation that point lies in aligned rows, and the two horizontal intervals cover its x coordinate. This explains why the cover retains each true interaction in exact arithmetic. Floating-point polygon operations still require independent validation.

If several physical layers have identical canonical runs, group them by their set of indices. For groups $G_A,G_B$, the above bit is needed exactly when $\max G_A\ge\min G_B$. The below bit is needed exactly when $\min G_A\le\max G_B$. These extrema preserve the OR of all layer-pair contributions.

### Accumulating intervals

For one row and direction, subtract $d_x^-$ to obtain zero-based indices. Initialize an endpoint array $E$ to zero. For each contributing interval $[l',h']$ in these indices, update

```math
E[l']\gets\max(E[l'],h'+1).
```

Scan left to right. At index $x$, set

```math
r_x=\max_{0\le t\le x}E[t],\qquad
m_x=\mathbf{1}[x\lt r_x].
```

An interval covers $x$ precisely when it starts by $x$ and its exclusive end exceeds $x$. Thus the prefix maximum writes the union. For $[1,4]$ and $[3,6]$, the stored ends are 5 and 7. Indices 0 through 7 produce `01111110` in increasing index order.

One row of width $W$ with $h$ interval hits takes $O(h+W)$ time for accumulation and packing. This cost excludes finding the matching runs. A more complex polygon can have many runs per row.

### Storage and lookup

The number of canonical tables is

```math
\sum_{i\lt j}\lvert\mathcal O_i\rvert\,\lvert\mathcal O_j\rvert.
```

C++ builds them before the initial schedules. A table of width $W$ and height $H_{\mathrm{rows}}$ occupies

```math
16\, H_{\mathrm{rows}}\,\lceil W/64\rceil\ \text{bytes}
```

for its two packed planes, excluding metadata and scratch space. One 64-bit word represents 64 consecutive horizontal offsets in one direction. Two words represent both bits at those same offsets. A scalar lookup locates the row, word and bit in constant time. A reversed word lookup also reverses horizontal bit order and exchanges the planes.

[Clipping](ogc2026/baseline/src/geometry/slabs.py) · [Slab grouping](ogc2026/baseline/src/native/cpp/geometry/slab.cpp) · [Packed NFP construction](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp)

## 5. Incremental collision counts

Fix the candidate block, bay $j$, orientation and duration $d$. At proposed entry $e$, let $B(e,p)$ denote its placement at position $p$ with exit $e+d$. The set of placements that may interact with the candidate is

```math
C_e=\{k\in B_K(j)\mid a_k\lt e+d,\ e\lt b_k\}.
```

Write $f_k(e,p)$ for the pairwise rejection indicator $F(k,B(e,p))$ from section 3 using the packed relation. It is zero outside $C_e$. The count and the set of positions passing the pairwise test are

```math
\begin{aligned}
M_e(p)&=\sum_{k\in B_K(j)}f_k(e,p),\\
\mathcal F_e&=\{p\in\mathcal D(i,j,o)\mid M_e(p)=0\}.
\end{aligned}
```

**A relation code and a count have different meanings.** Code 2 is one direction. Count 2 means two different placements forbid the candidate. A single code-3 source contributes at most one.

### Selecting a forbidden word

At a fixed y row, align the two relation words $H,L$ with the candidate grid by subtracting the existing placement's coordinates. Bits outside the stored pair domain are zero. Write $I$ for the existing stay and $J$ for the proposed stay. The word of forbidden positions is

```math
D(I,J)=
\begin{cases}
0 & I\cap J=\varnothing,\\
H\land L & I=J,\\
H & J\subsetneq I,\\
L & I\subsetneq J,\\
H\lor L & \text{crossing stays}.
\end{cases}
```

The Boolean operations act independently on the 64 bits. This is the complement of the allowed-code rule from section 3 at each position.

### Applying a change

When the start moves from $e$ to $e'$, let $A=C_{e'}\setminus C_e$ be newly active placements and $D=C_e\setminus C_{e'}$ departed ones. Let $U$ be the placements active at both times whose word-selection rule changed. Suppress the common position $p$ in the notation. Then

```math
\begin{aligned}
M_{e'}={}&M_e+\sum_{k\in A}f_k(e')-\sum_{k\in D}f_k(e)\\
&+\sum_{k\in U}\bigl(f_k(e')-f_k(e)\bigr).
\end{aligned}
```

This identity follows by subtracting the two sums defining $M$. Contributions from unchanged sources cancel. For an old forbidden word $X$ and a new one $Y$, the additions and removals are

```math
A^+=Y\land\neg X,\qquad A^-=X\land\neg Y.
```

The words are disjoint. For $n_j$ existing placements in the bay, counts from 0 through $n_j$ require $\lceil\log_2(n_j+1)\rceil$ binary planes. Let $C_q$ be the old word at binary digit $q$. Starting with carry $u_0=A^+$ and borrow $v_0=A^-$, the recurrence from low to high bits is

```math
\begin{aligned}
C'_q&=C_q\oplus u_q\oplus v_q,\\
u_{q+1}&=u_q\land C_q,\\
v_{q+1}&=v_q\land\neg C_q.
\end{aligned}
```

The free word is the valid-domain mask AND the complement of the OR of all counter planes. A change invalidates the cached free word for that part of the grid. The next request recomputes it.

[Time-state flags](ogc2026/baseline/src/native/cpp/search/collision/temporal.hpp) · [Packed updates](ogc2026/baseline/src/native/cpp/search/collision/mask_rows.cpp) · [Free-word cache](ogc2026/baseline/src/native/cpp/search/collision/mask.cpp)

## 6. Which start times matter

### State changes for one source

Let an existing block occupy $[a,b)$ and a candidate occupy $[e,e+d)$ with $d\ge1$. The overlap condition is

```math
a-d\lt e\lt b.
```

For integer $e$, overlap begins at $a-d+1$ and ends at $b$. Within the overlap, one interval contains the other when

```math
\min(a,b-d)\le e\le\max(a,b-d).
```

To see this, when $d\lt b-a$ the candidate fits inside the existing stay for $a\le e\le b-d$. When $d\gt b-a$, the existing stay fits inside the candidate for $b-d\le e\le a$. Equal lengths give one coincident window at $e=a$.

The four possible transition times, in nondecreasing order, are therefore

```math
a-d+1,\quad \min(a,b-d),\quad
\max(a,b-d)+1,\quad b.
```

The third boundary includes the extra tick because the last containment start is still valid. Several boundaries can coincide.

### Candidate starts and replay events

These transition times tell the solver **when to update a mask**. A separate rule chooses **which starts to try**. Let $R$ be the new block's release and use all $k\in B_K(j)$ in the sets below. Discard values below $R$, deduplicate and sort.

```math
\begin{aligned}
T_0&=\{R\}\cup\{b_k\mid k\in B_K(j)\},\\
T_1&=T_0\cup\bigcup_{k\in B_K(j)}\{a_k,b_k-d\},\\
T_2&=T_0\cup\{\min(a_k,b_k-d)\mid k\in J_d\},\\
J_d&=\{k\in B_K(j)\mid \min(d,b_k-a_k)\gt 1\}.
\end{aligned}
```

- `EXITS_ONLY` uses $T_0$. It includes a final empty-bay opportunity but can miss earlier feasible containment.
- `EXPANDED` uses $T_1$. Both endpoint equalities are available.
- `SPARSIFYING` uses $T_2$. It keeps the containment boundary where restrictions can relax. The geometry-heavy profile uses this mode.

For example, let $[a,b)=[4,9)$, $R=3$, $d=3$ and the fixed offset have code 2. The start at 3 crosses the existing stay. At 4 the candidate can enter above the existing block and leave at 7. $T_0$ would next try 9, whereas both larger sets include 4.

**Why the smaller set works for fixed-duration insertion.** Moving forward by one tick, the start of overlap can only add restrictions. Entering containment can remove a restriction. Leaving containment can only add one. At $b$ the source disappears. If either duration is one, containment starts together with overlap, so there is no earlier crossing restriction to remove. This leaves only the events in $T_2$, plus release, as possible first openings of the pairwise mask.

A tied cycle cannot hide an earlier feasible position between these events. Suppose a fixed position works at $e\gt R$ and $e\notin T_2$. Its pairwise mask was already clear at $e-1$. If a cycle at that earlier start prevented insertion, it had to contain the candidate and an outgoing edge from it. For an entry edge, the candidate had to enter before a tied block. For an exit edge, it had to leave before a tied block. Delaying one tick violates that precedence while they still overlap. The only escape is that the other block has already left by $e$, which would make $e$ an exit event. Thus the first feasible start for that position is retained, assuming a valid existing schedule and the same geometric predicates at both times.

This argument concerns fixed positions and durations. It gives no global optimality guarantee for the choice of bay, orientation, position or neighborhood.

**Replay.** For each source, map each boundary to the first retained start at or after it. Also evaluate the first retained start to initialize the state. Coalesce repeated indices and emit an action only when the state differs from the preceding one. A boundary after the last retained start needs no action. One action list per bay serves all orientations of the candidate. With $n_j$ existing placements in the bay, the number of retained starts and the number of changes are both $O(n_j+1)$.

[Boundary construction](ogc2026/baseline/src/native/cpp/search/collision/temporal_assembly.hpp) · [Dense and sparse selection](ogc2026/baseline/src/native/cpp/search/collision/temporal.cpp)

## 7. Candidate generation and scoring

### From a free cell to a candidate

Let $g$ specify a construction or repair rule. It orders the available bays and orientations and can cap either list. Keep pairs with nonempty containment domains inside both limits. If none fit, use the fitting pairs outside the limits. Denote the resulting ordered list by $\mathcal L_g$.

For one pair $(j,o)$ and one entry $e$, visit the free positions $\mathcal F_e$ in ascending lexicographic order. The two supported keys are

```math
\begin{aligned}
\kappa_0(x,y)&=(x+y,-x^2-y^2,y),\\
\kappa_1(x,y)&=(y,x).
\end{aligned}
```

The default $\kappa_0$ scans diagonals and favors their outer ends. The row-major alternative $\kappa_1$ visits low rows first.

Let $V_e$ be the ordered sequence of positions in $\mathcal F_e$ that preserve acyclicity at entry and exit. The implementation tests these lazily. For the chosen start-time set $T$ and limit $q$, define

```math
\begin{aligned}
e^{\ast}&=\min\{e\in T\mid V_e\ne\varnothing\},\\
\Phi_{jo}&=\mathrm{take}_q(V_{e^{\ast}}).
\end{aligned}
```

Each position in $\Phi_{jo}$ becomes a placement with stay $[e^{\ast},e^{\ast}+d)$. The default $q$ is three. If only one valid position exists at the first feasible start, the task returns just that one. It does not add candidates from later starts.

Existence follows from the last retained event. The maximum of release and all existing exits is in every mode. At that time no previous block remains in the bay. Any point of the nonempty containment domain therefore works.

The solver concatenates task outputs in $\mathcal L_g$ order. A zero-wait rule truncates this list after the first task that offers entry at release. Parallel tasks can finish out of order, but results beyond the final cutoff are ignored. Zero wait means $e=R$. The cutoff tests the entry time against release. A later start can still finish on time.

### Work per insertion task

For a domain of width $W$ and height $H$, a full grid contains $G=H\lceil W/64\rceil$ words per plane. If the task visits $t$ starts and processes $u$ changes, a worst-case bound for mask updates and free-word reads is

```math
O\!\left((t+u)G\left(1+\lceil\log_2(n_j+1)\rceil\right)\right).
```

This bound allows every change to touch every word and propagate across all digits. Usually only part of the grid changes. Cursor ordering, building event graphs, checking cycles and scoring the surviving candidates are separate costs.

### Local cost

For a candidate $k$ define the unfloored change in workload spread

```math
\Delta_k=\widetilde Z_2(K\cup\{k\})-\widetilde Z_2(K).
```

Let $Y_k$ be the upper y coordinate of its translated bounding box and $W_k^{\mathrm{wait}}=a_k-R_{i_k}$. The operator supplies coefficients for

```math
\begin{aligned}
D_g(k)&=\lambda_T w_1 T_k+\lambda_L w_2\Delta_k
       +\lambda_S w_3\rho_k,\\
s_g(k)&=\lambda_{\mathrm{obj}}D_g(k)
       +\lambda_{\mathrm{wait}}W_k^{\mathrm{wait}}
       +\lambda_{\mathrm{top}}Y_k+C_g(k).
\end{aligned}
```

The basic rule sets $C_g(k)=0$. For a compactness rule, let $X$ be the same-bay placements whose stays overlap the candidate. Let $B(X)$ denote the area of their enclosing axis-aligned box, with $B(\varnothing)=0$. Then

```math
C_g(k)=
\lambda_{\mathrm{grow}}\frac{B(X\cup\{k\})-B(X)}{A_{j_k}}
+\lambda_{\mathrm{area}}\frac{B(\{k\})}{A_{j_k}}.
```

These are additive costs. They can affect the result even when the other terms differ. Initial construction minimizes $s_g$. The competition repair policy minimizes $s_g+\eta U$ with an independent draw $U\sim\mathrm{Uniform}[0,1)$ per candidate and $\eta=10$. Noise is drawn in merged task order. The first minimum wins a score tie.

[Candidate ordering](ogc2026/baseline/src/native/cpp/search/insertion/candidate_order.cpp) · [Insertion loop](ogc2026/baseline/src/native/cpp/search/insertion/block_inserter.cpp) · [Scoring](ogc2026/baseline/src/native/cpp/search/objective.cpp)

## 8. Greedy construction and ALNS

### Construction

For each initial rule $g$, start with $K_0=\varnothing$. At step $t$, take the next unscheduled block $i_t$ in that rule's order. Write $\Phi_g(i_t,K_t)$ for the merged list from section 7. The recurrence is

```math
\begin{aligned}
k_t&=\underset{k\in\Phi_g(i_t,K_t)}{\arg\min}\ s_g(k),\\
K_{t+1}&=K_t\cup\{k_t\}.
\end{aligned}
```

Every normal insertion preserves the pair and event tests. The primary rule uses release order and all bays and orientations. The competition policy runs eight starts sequentially, varying block order, candidate limits and score coefficients. It chooses the first complete schedule minimizing the official $Z$. A single-start mode is also available. Blocks are scheduled individually throughout.

### Neighborhood search

Adaptive large neighborhood search (ALNS) maintains a current solution $S$ and a best solution $S^{\ast}$. Initially both equal the best greedy start. Each iteration samples a destroy rule and a repair rule independently.

For a destroy fraction $f$ and $n\gt 0$ blocks, the default removal count is

```math
q=\min\bigl(n,\max(12,\min(20,\mathrm{roundEven}(nf)))\bigr).
```

The rounding rule takes the nearest integer with ties to even. Let $D$ contain the selected placements. Remove them from $S$ and reinsert their block IDs using the repair rule and the same candidate engine. Denote the resulting complete schedule by $S'$. The decision uses

```math
\Delta=Z(S')-Z(S).
```

Accepting replaces $S$ with the repaired schedule, possibly after the compression step below. Rejecting preserves $S$. If the accepted result improves on $S^{\ast}$, save it separately. An accepted uphill move can change the current schedule without losing the best one.

### Acceptance

In timed mode, progress $u$ is the fraction of the available ALNS budget elapsed, clamped to $[0,1]$. The deadline includes preprocessing and initial construction. The remaining budget is measured at the start of ALNS. In a fixed run of $I\gt 1$ steps, iteration $t$ uses $u=t/(I-1)$ starting from zero. For a single step use $u=0$.

With initial schedule $S_0$, temperature fraction $\tau$ and terminal ratio $\gamma$,

```math
\begin{aligned}
T_0&=
\begin{cases}
0 & \tau\le0,\\
\max(1,\tau\max(0,Z(S_0))) & \tau\gt 0,
\end{cases}\\
T(u)&=T_0\gamma^u.
\end{aligned}
```

The solver clamps the terminal ratio to the interval `[1e-12, 1]`. The competition defaults are $\tau=0.01$ and $\gamma=0.001$. The geometry-heavy profile uses $\gamma=0.01$. The implemented acceptance probability is

```math
\Pr(\mathrm{accept})=
\begin{cases}
1 & \Delta\le0,\\
\exp(-\Delta/T(u)) & \Delta\gt 0,\ T(u)\gt 10^{-9},\\
0 & \text{otherwise}.
\end{cases}
```

The time limit is checked before admitting an iteration. An admitted repair runs to completion. The [competition entry point](ogc2026/baseline/myalgorithm.py) subtracts a five-second return allowance. The runtime policy sets a minimum solver budget of 0.1 seconds.

### Learning which rules to use

Both selected rules receive the same reward. A new global best earns 8, another improvement 3, a tie 0.25, an accepted worse solution 0.1 and a rejection 0. The two families update separately.

For an operator $h$ let $r_h$ be its reward total and $t_h$ its accumulated **repair time** in the current window. Starting from unit weights, update selected operators with $t_h\gt 10^{-9}$ by

```math
w'_h=(1-\alpha)\max(0.05,w_h)
+\alpha\max(0.05,r_h/t_h).
```

Other weights stay unchanged. For an active family $\mathcal U$, the next sampling probabilities are

```math
p_h=\frac{0.12}{\lvert\mathcal U\rvert}
+0.88\frac{w'_h}{\sum_{g\in\mathcal U}w'_g}.
```

The competition policy normally updates every 20 iterations and uses 50 for the longer dense profile. The reaction $\alpha$ is 0.25 for destroy rules and normally 0.25 for repair rules, dropping to 0.10 for the two multi-bay profiles. Measured repair times affect later sampling, so fixed seeds and iteration counts alone do not imply identical trajectories.

[Initial portfolio](ogc2026/baseline/src/native/cpp/search/operators/initial_portfolio.cpp) · [ALNS loop](ogc2026/baseline/src/native/cpp/search/alns.cpp) · [Runtime policy](ogc2026/baseline/src/runtime_policy.py)

## 9. Schedule compression and validation

### Earliest times for a fixed layout

Compression fixes the bay, orientation and coordinates of every block. For each entry and exit create a vertex whose variable $t_v$ is its new time. An edge $u\to v$ of weight $g$ enforces

```math
t_v\ge t_u+g.
```

Each entry has its release time as a lower bound. Each block contributes an entry-to-exit edge of weight $d_i$. For pairs in a common bay, the solver skips disjoint bounding-box interiors and zero NFP codes. For the remaining pairs it preserves the current temporal relationship.

- If A exits by the time B enters, add a zero-weight edge from A’s exit to B’s entry. If B exits by the time A enters, the edge goes from B’s exit to A’s entry.
- If the lower block encloses the upper block in time, add edges from the lower entry to the upper entry and from the upper exit to the lower exit. Use weight one for an originally strict order and zero for a tie.

Every edge points forward or stays within a group of equal original times. Process the groups in order, propagating zero-gap bounds within each group to a fixed point before sending bounds to later groups. Starting from release and zero lower bounds, each relaxation is

```math
t_v\gets\max(t_v,t_u+g).
```

The original times satisfy every bound, so no relaxation can force a time beyond its original value. Each update is necessary in any feasible assignment of these bounds. The fixed point is therefore the componentwise earliest schedule for this constraint system. A stay may lengthen if its entry advances more than its exit. No exit is delayed, and bay assignments are unchanged, so $Z$ cannot increase.

The competition policy compresses the final schedule. The ordinary large-instance profile also compresses accepted strict bests during search. The flag for the best schedule avoids redundant final work.

### Returning an executable schedule

The [independent validator](ogc2026/baseline/src/solution/validation.py) rebuilds the absolute polygons, checks assignment, containment and duration, and computes the original positive-area relations. It verifies all overlapping pairs and topologically orders exits and entries separately. It emits exits before entries at each timestamp.

Two recovery paths serve different purposes. If native insertion fails, the [forced-placement routine](ogc2026/baseline/src/native/cpp/search/insertion/forced_placement.cpp) looks for an empty time window in a fitting bay for the current and remaining blocks. If final polygon validation fails, Python constructs a globally serial schedule. For blocks indexed in fallback order, its starts and exits satisfy

```math
a_i=\max(R_i,b_{i-1}),\qquad b_i=a_i+d_i,
```

with the previous exit initialized to zero. Each block uses a fitting orientation and position. There is no simultaneous occupancy. This fallback is independently validated too. If a block fits nowhere, the solver raises an error.

[Compression implementation](ogc2026/baseline/src/native/cpp/search/schedule_compression.cpp) · [Finalization](ogc2026/baseline/src/solution/finalization.py) · [Tests](ogc2026/baseline/src/tests/)

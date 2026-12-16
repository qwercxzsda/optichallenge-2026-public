# From polygon layers to a crane schedule

[Mathematical notes](../ALGORITHM.md) · [Run the examples](../README.md#quick-start) · [PowerPoint](../reports/algorithm-figures.pptx) · [Printable figures](../reports/algorithm-figures.pdf) · [Measurements](../reports/README.md) · [C++ implementation](../IMPLEMENTATION_DETAILS.md)

A crane lowers a new block into an assembly bay. The block fits on the floor, but another block has a lip hanging above it. Can the crane still put it there?

**Yes, if the lower block goes in first and comes out last.** That observation is why the solver stores two directions of obstruction for every pair of shapes. It lets the search keep useful placements that a single collision flag would discard.

<p align="center">
  <img src="figures/overhang.png" width="790" alt="Block 1 overhangs Block 2 in the upper cross-section. Shifting Block 2 left creates a positive-area overlap on layer 2, shown in red." />
</p>

The upper drawing permits a shared stay. In the lower drawing no crane order can resolve the red overlap. The rest of the guide follows those two possibilities from a lookup in C++ to the final list of moves.

## 1. Read one lookup

Let **A** be the first block in the query and **B** the second. During insertion, A is already scheduled and B is the candidate. Both orientations are fixed. The lookup key is the **position of B minus the position of A**.

```math
(\Delta x,\Delta y)=(x_B-x_A,\ y_B-y_A)
```

A no-fit polygon (NFP) describes relative positions where two shapes interfere. We tabulate the result at integer offsets. For each interacting pair of layers, let `i` be A's layer index and `j` be B's. Higher indices are higher in the bay.

- Set the low bit, value **1**, when `i >= j`.
- Set the high bit, value **2**, when `i <= j`.
- Combine contributions from all layer pairs with bitwise OR. Equal indices set both bits. Two different layer pairs can also contribute opposite directions.

<p align="center">
  <img src="tables/relations.png" width="740" alt="Code 0 imposes no constraint. Code 1 means A above B, with B entering first and A exiting first. Code 2 reverses this. Code 3 forbids a shared stay." />
</p>

The order of arguments matters. Querying `(B, A)` negates the displacement and swaps codes 1 and 2. Codes 0 and 3 stay the same. The physical order of the moves stays the same too.

<p align="center">
  <img src="figures/reverse-lookup.png" width="760" alt="The same cross-section has code 1 when queried as Block 1 then Block 2 and code 2 when queried in reverse. Block 2 always enters first and exits last if they coexist." />
</p>

### Try it with rectangular layers

In [the executable example](../examples/crane_order.py), A has a two-unit base and a six-unit upper layer. B has a two-unit base only. The shapes have the same depth and share a y coordinate.

- Put B at `x = 8` relative to A. It clears both layers, so the code is `0`.
- Move B to `x = 4`. Its base spans 4–6, under A's overhang. The code is `1`. Query the same placement in reverse at `x = −4` to get `2`.
- Move B to `x = 1`. The two bases now overlap from 1 to 2. The code is `3`.
- A separate example puts A above B in one part of the bay and B above A in another. No same-layer material overlaps, but neither block can pass the other. The code is again `3`.

After `make build`, run `python examples/crane_order.py` to test those cases over 13 different pairs of time windows. The script also checks the three-block cycle in [section 5](#5-find-an-order-the-crane-can-execute).

[Bit definitions](../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.hpp) · [Layer comparisons](../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) · [Independent polygon check](../ogc2026/baseline/src/solution/validation.py)

## 2. Build a table from strips

The largest released final instance has 300 blocks with 12 orientations each. Comparing each orientation of one block with every orientation of a different block gives `300 × 299 / 2 × 12² = 6,458,400` tables. A single table may contain thousands of offsets. Repeating a polygon intersection at each cell would spend much of the search budget on geometry.

### Slice each layer once

Python clips each polygon against horizontal strips. The default strip height is `1/8` of a coordinate unit. A concave polygon can cut a strip in two or more places. We preserve the separate pieces so an empty notch can remain usable.

<p align="center">
  <img src="figures/slice.png" width="32%" alt="A horizontal strip crosses a concave polygon twice." />
  <img src="figures/trace.png" width="32%" alt="Red outlines mark the two clipped components." />
  <img src="figures/cover.png" width="32%" alt="Each clipped component becomes a red interval. The notch stays empty." />
</p>

The gray strip intersects two pieces of the green layer. The two red rectangles cover those pieces. They can include a little extra area at a sloped edge, so the approximation can reject a legal position. The [sample audit](../reports/README.md#geometry-accuracy) measures that cost.

[C++ canonicalizes the strips](../ogc2026/baseline/src/native/cpp/geometry/slab.cpp) by sorting intervals, merging touching runs on the same row and grouping identical layers. It preserves each group's lowest and highest layer indices so either obstruction direction can still be detected.

### Get an interval from two subtractions

A vertical shift by one unit moves a layer by eight strip rows. Only rows with the same remainder modulo eight can line up. For example, rows 19 and 3 align at `Δy = (19 − 3) / 8 = 2`. C++ scans matching row groups with two forward-moving bounds.

<p align="center">
  <img src="figures/slabs.png" width="770" alt="The two strips have endpoints x1 and x2, and x3 and x4. Translating the second strip gives the horizontal offset bounds x1 minus x4 through x2 minus x3, padded by epsilon." />
</p>

Keep A fixed. If its strip covers `[a₀, a₁]` and B's local strip covers `[b₀, b₁]`, translating B by `Δx` moves its endpoints to `b₀ + Δx` and `b₁ + Δx`. Their conservative intersection gives the inclusive integer range

```math
\left\lceil a_0-b_1-\varepsilon\right\rceil
\leq \Delta x \leq
\left\lfloor a_1-b_0+\varepsilon\right\rfloor .
```

The kernel uses `ε = 10⁻⁹` and clips this range to the table bounds. For `A = [2, 6]` and `B = [1, 3]` the range is **−1 through 5**. At −1 and 5 the ideal intervals merely touch. The final polygon validator requires positive intersection area. The strip builder can conservatively keep that contact.

### Record endpoints, then pack one row at a time

Within a table row, subtract its minimum displacement to turn offsets into zero-based indices. Each interval writes its exclusive end at its start index. If several intervals start at the same index, keep the largest end.

<p align="center">
  <img src="figures/interval-sweep.png" width="760" alt="Intervals covering indices 1 through 4 and 3 through 6 write 5 and 7 at their starts. A left-to-right maximum marks the union 1 through 6 as 01111110." />
</p>

At index 1, the running end becomes 5. At index 3, it reaches 7. It stays there even after the first interval expires. The scan sets a bit whenever the current index is smaller than the running end. Each interval needs one update per affected direction, regardless of its length.

The two directions are independent. In the grids below, read the same offset in both planes. A red cell in both grids gives `1 + 2 = 3`. A red cell in just the right grid gives `2`.

<p align="center">
  <img src="figures/nfp-table.png" width="760" alt="Two illustrative displacement grids. The above plane contributes bit 1, and the below plane contributes bit 2." />
</p>

The production cache packs **64 consecutive horizontal offsets per 64-bit word, per direction**. A pair of words therefore describes 64 offsets. Consecutive y rows of the same word column sit next to each other in memory, so the compiler can process several rows together on supported CPUs.

<p align="center">
  <img src="figures/packed-nfp.png" width="760" alt="Separate above and below words store 64 consecutive horizontal offsets at a common vertical displacement." />
</p>

C++ stores one canonical table per unordered cross-block orientation pair. Reversed queries read it in the opposite direction and swap the planes. For table width `W` and height `H`, the plane payload is `16 × ceil(W / 64) × H` bytes. The table objects and allocation overhead use additional memory.

[Strip extraction](../ogc2026/baseline/src/geometry/slabs.py) · [Interval accumulation and packing](../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) · [Measured setup costs](../reports/README.md#full-cache-builds)

## 3. Turn geometry into a decision about time

A stay `[entry, exit)` includes the entry time and excludes the exit time. At a shared timestamp the crane performs exits before entries. A block leaving on day 4 can free space for another block entering on day 4, even at a code-3 offset.

Suppose A stays **[4, 9)** and the lookup returns **1**. A is above B.

- If B stays **[2, 11)**, lower B first. Place A on day 4 and remove it on day 9. B can leave on day 11.
- If B stays **[5, 8)**, A is already overhead when B needs to enter. Reject that position.
- If B also stays **[4, 9)**, order the moves on both days. B enters before A, then A leaves before B.

For the full rule, call the first-above word `H` and the first-below word `L`. The time relationship selects the word of positions to reject.

<p align="center">
  <img src="tables/windows.png" width="740" alt="With A fixed, disjoint stays reject nothing. Crossing rejects any nonzero code. A containing B rejects 1 and 3, B containing A rejects 2 and 3, and equal stays reject 3 before crane-order checks." />
</p>

Containment can share one endpoint. At the shared endpoint the crane still needs a feasible move order. For equal stays, `H & L` rejects both-bit offsets and passes one-way offsets to the order check.

### Advance only when something changes

For a candidate of duration `d` the usual start-time list contains its release time and each scheduled block's entry, exit and exit minus `d`. The solver removes duplicates and times before release. A geometry-heavy problem can use a smaller event list. The [policy](../ogc2026/baseline/src/runtime_policy.py) chooses the mode.

<p align="center">
  <img src="figures/before-exit.png" width="49%" alt="Initially the proposed orange stay crosses the stays of blocks 1 and 3 and contains the stay of block 2." />
  <img src="figures/after-exit.png" width="49%" alt="Moving the candidate to block 2's exit removes block 2's constraint. Blocks 1 and 3 still cross the orange stay." />
</p>

In the first frame, the orange candidate contains Block 2's stay. In the second frame, Block 2 has just left. Its contribution can be removed. Blocks 1 and 3 still cross the orange stay, so their masks remain valid.

The solver builds one action list per candidate block and bay. All selected orientations in that bay reuse the list. Each orientation has its own spatial grid. [Temporal assembly](../ogc2026/baseline/src/native/cpp/search/collision/temporal_assembly.hpp) maps four possible state transitions for each existing block onto the retained start times.

## 4. Count blockers, then scan the open positions

A **relation code** describes one pair of blocks. A **blocker count** describes one candidate position after considering every scheduled block in the bay. A code of 2 means one direction. A count of 2 means two different blocks prevent this placement.

<p align="center">
  <img src="figures/blocker-count.png" width="730" alt="A candidate grid contains zeros, ones and twos. Positions blocked by both existing blocks have a count of two." />
</p>

Why count? If two blocks rule out a position and one leaves, the count goes from 2 to 1. Clearing a single Boolean flag would incorrectly open the position. Conversely, a single code-3 relation contributes **at most one** to the count.

The engine stores each binary digit of the count in its own plane. The number of planes depends on all the blocks scheduled in the bay, including those absent during the proposed stay. The diagram uses three planes, enough to count up to seven blocks. A count of 2 is binary `010`, so only the middle plane is set. A packed update adds or subtracts one across selected positions by propagating carries or borrows between planes.

<p align="center">
  <img src="figures/counter-planes.png" width="760" alt="The count matrix decomposes into low, middle and high bit planes. A value of two sets the middle bit alone." />
</p>

A position is open if all its count bits are zero. The [mask kernel](../ogc2026/baseline/src/native/cpp/search/collision/mask_rows.cpp) marks changed words. The [free-word cache](../ogc2026/baseline/src/native/cpp/search/collision/mask.cpp) recomputes those words only when the scan needs them.

<p align="center">
  <img src="figures/diagonal-scan.png" width="730" alt="Green diagonals show how the solver starts near the bottom left and visits open positions by increasing x plus y." />
</p>

The default scan orders points by increasing `x + y`, then decreasing `x² + y²`, then increasing `y`. This favors the outer ends of each diagonal. The [cursor](../ogc2026/baseline/src/native/cpp/search/insertion/position_cursor/diagonal.cpp) skips blocked bits. Every zero still needs one more check.

## 5. Find an order the crane can execute

Three blocks can pass every pairwise test and still leave the crane with no legal first move. In this example the blocks have identical stays. The letters in each column show which layers occupy the same patch of floor.

<p align="center">
  <img src="figures/crane-cycle.png" width="770" alt="B is over A in one column, C over B in another, and A over C in the third. Tied entries would require A before B before C before A." />
</p>

An arrow means “must move before.” A and B already require **A → B** at entry. Inserting C would add **B → C** and **C → A**. Starting at C and following the arrows returns to C, so every possible first move violates a constraint.

The solver builds separate graphs for entries and exits at each relevant bay and time. It caches which existing vertices can reach which others. A new placement closes a cycle exactly when one of its successors can reach one of its predecessors. For up to 64 existing vertices the final intersection fits in a single machine word. Larger events use several words.

[Runnable cycle example](../examples/crane_order.py) · [Crane precedence](../ogc2026/baseline/src/native/cpp/search/crane_order.cpp) · [Graph reachability](../ogc2026/baseline/src/native/cpp/graph/directed_graph.cpp)

## 6. Improve the schedule under a time limit

The [insertion engine](../ogc2026/baseline/src/native/cpp/search/insertion/block_inserter.cpp) tries a ranked set of bay and orientation pairs. For each pair it keeps **up to three crane-safe positions at the earliest retained time that works**. Some repair rules stop considering later pairs once a candidate can start at release.

The solver uses this same engine to build eight initial schedules and to repair partial schedules. The best initial schedule starts adaptive large neighborhood search (ALNS).

<p align="center">
  <img src="figures/alns.png" width="830" alt="After precomputing pair relations and constructing initial schedules, the solver removes blocks, finds and scores replacements, accepts or rejects the new schedule, and retains the best." />
</p>

**Remove a neighborhood.** One optional rule picks a block from the four with the largest preference losses, then targets occupants of its preferred bay. It prioritizes overlapping stays and compares their midpoints. The four removals below illustrate the idea. In the tuned solver the usual limits are 12–20 blocks, capped by the available count.

<p align="center">
  <img src="figures/target-bay.png" width="690" alt="The dark blue block would prefer bay 2. Removing it and nearby occupants of that bay gives the repair step an opportunity to reassign them." />
</p>

**Reinsert and score.** The search estimates tardiness, workload balance and preference loss. It also considers waiting and height. Some rules add a penalty for expanding the bounding box around blocks that coexist with the candidate. This can change the ranking even when the other costs differ.

<p align="center">
  <img src="figures/compactness.png" width="690" alt="Two candidate positions expand a group's bounding box by different amounts. With other costs equal, the smaller expansion gets the lower score." />
</p>

**Accept or reject.** Complete schedules are compared on the [official objective](challenge.md#scoring). Improvements and ties are accepted. Simulated annealing sometimes accepts a more expensive schedule to escape a local minimum. The best schedule is retained separately. Destroy and repair rules are sampled independently and learn from reward per second of repair time.

**Compress and validate.** The tuned policy can move events earlier while preserving the temporal relationships of interacting blocks. Python then rebuilds the original polygons, checks containment, positive-area intersections and crane constraints, and topologically orders the moves. If validation fails, it constructs a serial fallback and validates that schedule before returning it.

[Search rules](../GREEDY_ALNS.md) · [Schedule compression](../ogc2026/baseline/src/native/cpp/search/schedule_compression.cpp) · [Validation](../ogc2026/baseline/src/solution/validation.py) · [Fallback](../ogc2026/baseline/src/solution/finalization.py)

## 7. What the extra search buys

On Stage 2 training problem 1, three separate 100-second solves started from different greedy schedules. The start with the highest initial cost finished with the lowest cost, falling from **1,231,438 to 315,098**. A good starting score alone did not predict the best result on this case.

<p align="center">
  <img src="figures/initial-search.png" width="730" alt="The release-order start fell from 844,149 to 327,453. The due-date start fell from 1,231,438 to 315,098. A preference-biased start fell from 1,093,173 to 398,923." />
</p>

This experiment isolated one constructor per run. The standard solver selects among eight starts. In the [14-case study](../reports/README.md#schedule-quality), adding ALNS to that eight-start baseline improved 13 cases and tied one. The [benchmark guide](../reports/README.md) separates schedule quality from table construction, event replay and raw iteration throughput.

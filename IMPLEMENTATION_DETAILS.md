# Native Implementation Details and Throughput

[Illustrated guide](docs/walkthrough.md) · [C++ source](ogc2026/baseline/src/native/cpp/) · [Native build](ogc2026/baseline/src/native/README.md) · [Public benchmarks](reports/README.md)

This reference follows the memory layout and update rules of the public solver. The final section separates development measurements from the [new cache timings](reports/README.md#full-cache-builds). The small code fragments illustrate the kernels using simplified variable names.

## Scope and execution path

For each block considered by initial construction or ALNS repair, the native path:

1. reuses orientation slabs prepared once from the input polygons;
1. reads canonical orientation-pair NFP tables eagerly completed before search;
1. creates one temporal transition schedule for the candidate block and bay;
1. replays that schedule for each orientation while updating one reusable collision-count mask;
1. enumerates only zero-count positions in the selected geometric order;
1. builds same-time crane reachability only after a spatially free position is found;
1. scores the requested candidate prefix; and
1. selects the best candidate after the deterministic task merge.

High throughput is achieved because every stage consumes the packed representation produced by the previous stage.
The implementation does not expand packed NFP planes into scalar cells, rebuild full masks at every event, or rescan the entire domain to find free positions.

## Semantic contracts

The following contracts are correctness boundaries and are preserved by every optimization:

- Occupancy is the half-open interval `[ENTRY, EXIT)`, so touching time endpoints do not overlap.
- Every candidate coordinate is an integer translation inside the exact AABB-derived bay domain.
- The polygon validator allows boundary contact. Positive-area overlap on the same layer prevents coexistence. A conservative strip can reject a boundary placement during search.
- An NFP lookup uses the second position minus the first. Code `0` is clear. Codes `1` (first above) and `2` (first below) are one-way constraints. Code `3` sets both bits. It can come from same-layer intersection, opposite directions at different locations or conservative coverage.
- Stationary overlap checks compare equal physical layers, while crane checks compare the moving block against equal or higher layers.
- Entry and Exit use opposite precedence directions, and same-type operations must remain acyclic.
- A collision mask counts existing blocks that forbid one candidate position for its proposed time window. Each contributes zero or one.
- Canonical pair reversal negates displacement and exchanges relation bits `1` and `2`.
- Row-major and diagonal cursors emit exactly their specified scalar ordering.
- Fixed-work equivalence requires equal objectives, placement decisions, candidate counts, acceptance decisions, and structural counters.
- `utils.py` remains an external returned-solution check; solver logic uses a separate Shapely barrier and never imports it.

## 1. Python geometry and native slab ownership

### Keep irregular polygon clipping in Shapely

Python intersects each polygon layer with horizontal strips because that work is irregular, library-driven, and performed once per orientation.
The Python/native boundary sends raw scaled strip rows and horizontal intervals to C++.
C++ owns the repeated numeric work: validation, sorting, merging, residue grouping, normalized-row storage, and NFP rasterization.

This boundary avoids many fine-grained Python calls while retaining Shapely for the operation it implements robustly.
The Python preprocessing pool is bounded by `nfp_threads`, whose default and maximum practical value are four.
The same setting is sent to C++ for the later eager NFP batch, and the two threaded phases do not overlap.
Native NFP construction uses one OpenMP dynamic work-sharing loop with chunks of 64 independent tables.

### Canonicalize rows once

[`slab.cpp`](ogc2026/baseline/src/native/cpp/geometry/slab.cpp) sorts raw runs by scaled-row residue, row, and interval endpoints.
Intervals on the same row are merged when they overlap or meet within the geometry epsilon.
Rows are then normalized within each residue group:

```cpp
sort(runs, [](const Run& a, const Run& b) {
    return tuple(positive_mod(a.y, scale), a.y, a.x0, a.x1)
         < tuple(positive_mod(b.y, scale), b.y, b.x0, b.x1);
});

merge_intervals_on_equal_rows(runs);

for (int residue = 0; residue < scale; ++residue) {
    for (const Run& run : runs_with_residue(residue)) {
        slab_row.push_back((run.y - residue) / scale);
        x0.push_back(run.x0);
        x1.push_back(run.x1);
    }
    residue_offsets[residue + 1] = slab_row.size();
}
```

The structure-of-arrays layout keeps rows and interval endpoints contiguous during pair sweeps.
Negative scaled rows use a positive modulo operation so they join the correct residue group.

### Group repeated physical geometry without losing layer meaning

Several physical layers can have exactly the same canonical slab geometry.
The solver retains the original layer sequence but groups equal geometries by the lowest and highest physical layer indices where they occur.
For groups `A` and `B`, the stored relation bits are:

```math
\begin{aligned}
\text{above bit} &\iff \max(A) \ge \min(B),\\
\text{below bit} &\iff \min(A) \le \max(B).
\end{aligned}
```

A pair of equal geometries is rasterized once even when it occurs on many layers.
The extrema preserve every stationary and crane relation that the repeated physical layers imply.

## 2. Packed NFP tables

### Pad the open-interior AABB domain conservatively

For first and second AABBs, the NFP domain starts from the integer displacements where their open interiors can overlap and pads numerical boundaries by $\varepsilon=10^{-9}$.
For the x dimension the bounds are:

```math
d_x^- = \lfloor x_{1,\min} - x_{2,\max} - \varepsilon \rfloor + 1,
\qquad
d_x^+ = \lceil x_{1,\max} - x_{2,\min} + \varepsilon \rceil - 1.
```

The y bounds use the same formula.
The padding preserves immediately adjacent integer boundary rows and columns for slab examination while leaving exact bay-containment domains unchanged.
This can conservatively record a boundary relation, but it prevents a positive Shapely intersection sliver from being omitted before rasterization.

### Sweep equal-residue rows with monotone pointers

At slab scale `s`, two scaled rows can differ by an integer translation only when their residues modulo `s` are equal.
Normalized rows within one residue are sorted.
For first row `a_y`, eligible second rows satisfy:

```math
a_y-d_y^+ \le b_y \le a_y-d_y^-.
```

Both bounds move forward as `a_y` increases, so [`accumulate_slab_pair`](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) uses two monotone pointers instead of repeated binary searches:

```cpp
while (second_lo < second_end && second_y[second_lo] < ay - domain.y_hi) {
    ++second_lo;
}
second_hi = max(second_hi, second_lo);
while (second_hi < second_end && second_y[second_hi] <= ay - domain.y_lo) {
    ++second_hi;
}
for (size_t b = second_lo; b < second_hi; ++b) {
    accumulate_horizontal_overlap(first_run, second_run[b]);
}
```

For scale four, scaled rows `1`, `5`, and `9` share residue one and normalize to `0`, `1`, and `2`.
Moving from normalized first row zero to one can only advance the eligible range in the second layer.

### Rasterize interval unions through their furthest endpoint

An aligned strip pair contributes an inclusive range of horizontal displacements to one or both obstruction planes. Time determines whether these offsets are forbidden.
Many pairs contribute overlapping intervals, so writing every cell for every pair repeats work.
For each output y row, relation plane, and interval start x, the implementation stores only the largest exclusive endpoint:

```math
E_{y,b}[x] = \max\left\{d_{\max}+1:[d_{\min},d_{\max}]\text{ starts at }x\text{ and contributes to plane }b\right\}.
```

A left-to-right prefix maximum emits the union:

```cpp
int reach = 0;
for (int x = 0; x < width; ++x) {
    reach = max(reach, endpoint[x]);
    words[x / 64] |= uint64_t{reach > x} << (x & 63);
}
```

In the [illustrated sweep](docs/figures/interval-sweep.png), the inclusive index ranges `[1, 4]` and `[3, 6]` give `E[1] = 5` and `E[3] = 7`. The running maximum covers positions 1 through 6. It continues across word boundaries.
A row with `M` interval hits and width `W` costs `O(M + W)`.

### Store two logical bitplanes

The relation remains a two-bit value, but the hot mask path asks which of 64 displacements contains one relation bit.
[`PackedNfpTable`](ogc2026/baseline/src/native/cpp/geometry/packed_nfp.hpp) therefore stores one 64-cell word in the above plane and one 64-cell word in the below plane:

```text
above plane: 00110100 ...
below plane: 00011100 ...
relation 3:  bits set in both planes
```

Scalar `value_at(dx, dy)` reconstructs codes for crane queries and differential tests.
The collision kernel consumes the requested plane, intersection, or union directly and never decodes interleaved two-bit cells.

### Store one canonical pair and reverse views

Only the lower block-ID order owns a table.
A reversed query negates `(d_x, d_y)`, reverses the logical word direction, and exchanges above with below.
`NfpRelation` presents this as a view, so callers use the requested order without duplicating storage.

The number of global orientations is known at solve start.
Canonical orientation pairs use a pre-sized strict-upper-triangle vector of nullable owning pointers instead of an `unordered_map`.
For `0 <= i < j < n`, the slot is:

```cpp
slot = i * (2 * n - i - 1) / 2 + j - i - 1;
```

Lookup is arithmetic plus one pointer access into tables completed before search.
The trade-off is `O(n^2)` zeroed pointer metadata, including slots that same-block queries never use.

### Make consecutive y rows contiguous

The endpoint array uses one column per x index. A packed plane uses one column per 64 x indices. Consecutive y rows occupy adjacent addresses in both layouts.

```text
value(word_column, y_row) = storage[word_column * y_count + y_row]
```

The NFP rasterizer and collision kernel can therefore process the same 64 x positions for four y rows on NEON or AVX2 and eight rows on AVX-512.
Each logical x row is padded to a 64-bit boundary so every y row has a fixed stride.

Padding increases memory but avoids scalar edge layouts and enables vertical SIMD.
Recorded p1, p17, and p40 tables grew from unpadded estimates of 12.5, 33.7, and 82.1 MB to padded storage of 40.3, 72.6, and 167.0 MB.

### Read unaligned logical words without materialization

`NfpWordReader` prepares primary and optional spill columns for a requested 64-position output word.
It records the bit shift, masks invalid edge columns to zero, masks output bits outside the logical domain, and uses a negative y stride for reversed relations.
The scalar and SIMD row kernels consume those non-owning views directly.

Virtual-zero edge columns are represented by a zero mask over a safe in-range pointer.
This sends clipped edge words and full interior words through the same update kernel without allocating temporary rows.

## 3. Temporal collision replay

### Candidate times come from state changes

The search includes the block release time and every exit at or after that release.
`EntryEventMode.EXPANDED` also includes both `existing.entry` and `existing.exit - candidate.duration` when they are not earlier than release.
`EntryEventMode.SPARSIFYING` includes only their minimum when both occupancy durations exceed one.
This containment-start boundary and the existing exit are exactly the per-source transitions at which the collision contribution can become less restrictive for a fixed-duration candidate.
The production schedule builder enumerates these candidate times with 64-bit intermediate arithmetic.
For a horizon size `H` from the release time through the latest existing exit and `r` generated candidate-time occurrences before deduplication, it selects dense indexing when `H <= 65,536` and `H <= 8r`.
It marks the selected integer times in reusable byte storage and scans forward to reproduce the exact sorted, unique event vector.
Sparse or unusually wide horizons retain the sort-and-unique path.
An isolated cutoff study tested limits of 12, 16, 24, and 32 on captured builder inputs.
For the 172 real calls newly promoted by the 12-slot limit, 15 paired alternating trials measured 237.76 nanoseconds per dense build versus 220.50 for fallback, or 6.75 percent longer, and dense won none of the trials.
Higher promoted bands regressed further.
The production limit therefore remains eight.

### Encode temporal state beside relation bits

`CollisionState` uses an overlap bit of value 4 and two direction flags. These flags select which NFP bits forbid a placement. They describe the time window, while the NFP bits describe geometry.
For an existing interval and candidate interval:

- disjoint intervals select no forbidden NFP plane;
- an existing interval containing a shorter candidate stay selects the above plane (codes 1 and 3);
- a candidate stay containing a shorter existing stay selects the below plane (codes 2 and 3);
- crossing intervals select the union of both planes; and
- equal windows select the intersection, rejecting code 3 before the event-order check.

The old and new state therefore determine the exact forbidden-word delta without branching on raw times inside the row kernel.

### Bucket four boundaries per source

For source interval `[a, b)` and candidate duration `d`, collision state is piecewise constant over candidate Entry time.
The schedule computes at most four boundaries:

```cpp
containment_start = d <= (b - a) ? a : b - d;
containment_stop  = d <  (b - a) ? b - d + 1 : a + 1;
boundaries = {a - d + 1, containment_start, containment_stop, b};
```

On the dense path, a backward scan records the first retained event at or after every integer time in the compact horizon.
The successor table stores 16-bit event indices: the largest stored index is 65,535 at the exact horizon limit, while the unstored end sentinel remains a full-width value.
Each boundary then maps through that successor table in constant time, with boundaries at or below the release time mapped to event zero and boundaries beyond the horizon mapped to the end sentinel.
The fallback maps the same boundaries with monotone `lower_bound` searches.
Duplicate event indices and no-op state changes disappear.
A stable counting scatter writes an event-major CSR schedule:

```text
entries: [e0, e1, e2, ...]
offsets: [0,  3,  3,  7, ...]
actions: [three actions for e0][none for e1][four for e2]...
```

For source `[10, 15)` and duration three, the boundaries are `8`, `10`, `13`, and `15`.
For retained entries `[7, 9, 12, 15]`, the boundaries map to events `9`, `12`, `15`, and `15`, and the duplicate final event is coalesced after comparing states.

[`temporal.cpp`](ogc2026/baseline/src/native/cpp/search/collision/temporal.cpp) selects dense or sparse construction once per block and bay.
[`temporal_dense.cpp`](ogc2026/baseline/src/native/cpp/search/collision/temporal_dense.cpp) owns marker-and-successor construction, while [`temporal_sparse.cpp`](ogc2026/baseline/src/native/cpp/search/collision/temporal_sparse.cpp) owns sorted-entry and `lower_bound` fallback construction.
One reusable marker-and-successor workspace belongs to the serial `BlockInserter` and retains its capacity across dense schedules.
The builder owns the statistics reference and records dense, sparse-fallback, and wide-horizon-fallback choices after successful construction.
Every orientation replays the same actions because time relations do not depend on orientation.

## 4. Incremental collision-count masks

### Store blocker counts in bit planes

A Boolean mask cannot support removal when two existing placements forbid the same coordinate.
The production mask stores an integer count for every coordinate, but transposes the count bits across each 64-cell word:

```text
counter plane 0: low bit for 64 independent cell counts
counter plane 1: next bit for the same 64 counts
counter plane 2: ...
```

The number of planes is `bit_width(source_count)`.
Adding or subtracting one forbidden word is a carry or borrow across those planes:

```cpp
for (size_t plane = 0; plane < counter_bits; ++plane) {
    uint64_t old = counter[plane];
    counter[plane] = old ^ added ^ removed;
    added &= old;
    removed &= ~old;
    if ((added | removed) == 0) break;
}
```

Each machine operation updates one counter bit for 64 candidate positions.
Assertions verify that the allocated counter width absorbs every final carry and borrow.

### Prepare source geometry lazily

Many temporal actions refer repeatedly to the same existing placement.
On first use, `CollisionMask::prepare_source` caches:

- the canonical or reversed NFP relation view;
- the affected x-word interval after clipping to the candidate domain;
- the relative y interval after NFP-domain clipping;
- the source y coordinate; and
- the prepared `NfpWordReader` alignment.

Sources whose NFP domain never intersects the candidate domain receive an internal irrelevant sentinel and are skipped thereafter.
The prepared data remains valid across every temporal update for that block and orientation.

### Fuse relation selection, deltas, dirtiness, and counters

[`mask_rows.cpp`](ogc2026/baseline/src/native/cpp/search/collision/mask_rows.cpp) performs one fused pass for each changed source and x word:

1. load only the relation planes required by the old or new temporal state;
1. derive old and new forbidden words;
1. compute `added = new & ~old` and `removed = old & ~new`;
1. mark only changed cached free words dirty; and
1. propagate bit-sliced carry or borrow.

The SIMD path processes consecutive y rows and the scalar tail handles remaining rows or unsupported targets.
No full-height relation, added, removed, or dirty scratch arrays are materialized.

### Cache derived free words lazily

A word is free wherever every counter plane is zero:

```math
\operatorname{free} = \operatorname{valid}\mathbin{\&}\neg(C_0\mathbin{|}C_1\mathbin{|}\cdots).
```

The mask caches that derived word.
An update marks only counter words whose value changed, and the first later cursor request recomputes each dirty word.
Unchanged requests are cache hits.

The layout deliberately follows two access directions:

- counter planes and dirty-word groups are column-major because updates batch consecutive y rows; and
- cached free words are row-major because position cursors move horizontally.

One recorded Stage 3 workload served 92,902,306 of 94,065,964 free-word requests from cache, a 98.763 percent hit rate.

### Reuse serial and worker-private search workspaces

Each `BlockInserter` constructs one domain-free `CandidateWorkspace` per configured candidate thread.
`CandidateWorkspace` is non-copyable and owns both its statistics and the collision mask bound to those statistics.
Each task supplies its nonempty containment domain to `CollisionMask::build`, which resets the workspace's reusable mask while standard vectors retain capacity across tasks of similar size.
Initial construction and ALNS repair invoke the same candidate task engine without a separate serial generator.
`GreedySearch` owns one `repair_threads`-sized inserter shared by initial construction and ALNS repair.

Native NFP construction eagerly batches every canonical cross-block orientation pair in one OpenMP region.
Dynamic chunks contain 64 table builds, each worker publishes only its unique preassigned slots, and an implicit barrier completes the cache before search.
OpenMP discovery, linkage, macOS `libomp` configuration, Linux `libgomp` bundling, and the four-thread deployment ceiling support this batch.
Initial starts execute sequentially in portfolio order through the reusable `BlockInserter`.
The `initial_portfolio` setting alone selects the initial starts, independently of the ALNS iteration stopping rule.
Both initial construction and ALNS repair give each candidate workspace a collision mask and statistics object, write candidates into ordered task slots, and merge them serially before selecting a placement.
Worker results contain placements and deterministic score components rather than final scores.
After the ordered merge, serial selection combines those components and draws repair-only perturbations from the solver's seeded random stream, so task completion order cannot change the draws.
No clocks are sampled inside candidate workspaces; structural counters are reduced after the barrier, while the outer candidate-generation wall time remains meaningful.

## 5. Free-position cursors

### Enumerate bits instead of cells

The common primitive skips zero words and finds the next set bit with `countr_zero`:

```cpp
while (row_word < words_per_row) {
    uint64_t word = free_word(y, row_word) & first_word_suffix;
    if (word != 0) {
        x = x_lo + 64 * row_word + countr_zero(word);
        return true;
    }
    ++row_word;
}
```

On a recorded problem-40 construction workload, 1,810,660 word visits represented 90,013,126 logical domain cells.

### Keep order policies as separate classes

[`position_cursor/row_major.cpp`](ogc2026/baseline/src/native/cpp/search/insertion/position_cursor/row_major.cpp) advances by ascending y and then ascending x without a heap.
[`position_cursor/diagonal.cpp`](ogc2026/baseline/src/native/cpp/search/insertion/position_cursor/diagonal.cpp) merges one increasing stream per row with the exact key `(x + y, -x^2 - y^2, y)`.
Separate cursor classes keep ordering policy out of the collision-mask data structure.

The diagonal cursor seeds rows lazily.
An unseeded row cannot beat the heap minimum while `x_lo + y` is larger than the current minimum sum.
Rows at equality are seeded before popping so radius and y tie-breaks remain exact.
This makes a short candidate prefix nearly independent of a tall unused suffix.

## 6. Crane-order reachability

### Reject AABB-disjoint pairs before NFP lookup

Every event stores translated AABBs beside placements.
Pairs with disjoint open AABB interiors cannot have an NFP relation and are skipped before consulting the immutable scalar cache.
This reduces point-query traffic.

### Make Entry or Exit an explicit type

`CraneEvent` is an enum rather than an ambiguous Boolean.
[`classify_crane_precedence`](ogc2026/baseline/src/native/cpp/search/crane_order.cpp) converts one NFP code into unrelated, incoming, outgoing, or spatial from the candidate's event perspective.
The same relation therefore receives the opposite edge interpretation for Entry and Exit where required by crane motion.

### Build generic self-inclusive reachability once

[`directed_graph.cpp`](ogc2026/baseline/src/native/cpp/graph/directed_graph.cpp) topologically orders an event DAG and propagates reachability in reverse topological order.
Each row includes its own vertex.
`ReachabilityMatrix` owns the acyclic flag, vertex count, words per row, and packed rows, while crane code owns placements and geometry.

For a candidate vertex, let `incoming` be existing vertices that must precede it and let `outgoing_reach` be vertices reachable from existing vertices that it must precede.
The candidate creates a cycle exactly when:

```cpp
(incoming & outgoing_reach) != 0
```

Events with at most 64 placements use one `uint64_t` per reachability row and allocate nothing per candidate query.
Larger events use the same algorithm over multiple words.
The one-word and fallback paths are observable through diagnostics and share differential tests.

Reachability caches are keyed by bay, candidate Entry, and candidate Exit during one block-candidate generation.
A destroy and repair step builds fresh caches because the retained placement set has changed.

## 7. Candidate scoring and schedule compression

### Avoid workload-vector copies

Candidate scoring needs the unfloored workload imbalance after adding one block to one bay.
The implementation scans the current bay workloads and applies the hypothetical change only when visiting the affected bay:

```cpp
double workload = bay_workloads[bay_id];
if constexpr (ApplyWorkloadChange) {
    if (bay_id == changed_bay_id) workload += workload_change;
}
normalized_workload = area_weight[bay_id] * workload;
```

Compile-time specialization removes the workload-change branch from complete-solution evaluation.
`workload_imbalance` returns the official floored value, while `unfloored_workload_imbalance` names the value used for candidate discrimination.
Sophisticated bounding-box growth terms are computed only for operators that give them nonzero weight.

### Compress retained schedules by witnessed difference constraints

Relation-preserving compression never re-enters polygon search.
It keeps every spatial placement fixed and scans only same-bay pairs whose AABBs overlap before reading their packed NFP relation.
Disjoint temporal pairs create exit-to-entry edges, while nested crane-compatible pairs create entry-to-entry and exit-to-exit edges.
Strict incumbent date orders use unit weights and same-date orders use zero weights.

The incumbent dates prove the graph feasible and order every positive-weight edge forward in time.
The implementation closes zero-weight edges inside equal-date groups and propagates longest-path lower bounds to later groups, avoiding a generic optimization or graph solver.
The production runtime policy runs final compression for every group before independent validation.
Large-group strict global bests are also compressed inside ALNS.
Diagnostics report call count, total seconds, and cumulative direct objective reduction.

### Validate the final output independently

After native search, Python reconstructs every layer polygon at its absolute output coordinates with Shapely.
It independently checks assignment completeness, containment, duration, pairwise temporal and spatial compatibility, and same-time crane DAGs.
The final Entry and Exit order is topologically sorted from these reconstructed relations rather than inferred from packed NFP relations.
An invalid incumbent increments `feasibility_fallbacks` and is replaced by a globally serial schedule, which is then passed through the same check.
The full barrier and any fallback work are reported in `feasibility_seconds`.
This path is outside the hot ALNS loop; 30 warm checks of a valid 300-block problem-40 incumbent had a 0.045-second median on the development host.

## 8. Diagnostics and build choices

Fine timing inside per-word, per-mask, per-cursor, and per-cycle-query loops can perturb release throughput.
`OGC2026_ENABLE_HOT_DIAGNOSTICS` is disabled in release and submission presets and enabled in the sanitizer preset.
Coarse phase timings and structural counts remain available in every build.

Project-controlled full LTO is enabled in optimized presets and disabled with sanitizers.
The Ubuntu preset uses GCC 14, `-march=znver5`, and `-fipa-pta` for the documented evaluator.
The pybind11 target uses `NO_EXTRAS`, so the project controls LTO and stripping.

The native extension uses one OpenMP region to build the complete NFP cache before search.
Compiler vector types select four-row NEON or AVX2 kernels and eight-row AVX-512 kernels at compile time, with a scalar fallback and tail.

## Why the combined path is fast

| Repeated direct cost                                    | Production replacement                                                              |
| ------------------------------------------------------- | ----------------------------------------------------------------------------------- |
| Canonicalize strip intervals in Python loops            | One native sort, merge, residue grouping, and normalization pass.                   |
| Binary-search every slab row pair                       | Two monotone pointers per residue group.                                            |
| Write every displacement for every overlapping interval | Furthest-endpoint accumulation plus one prefix raster.                              |
| Rasterize repeated layer geometry                       | Exact geometry groups with physical-layer extrema.                                  |
| Decode interleaved two-bit NFP cells                    | Two directly consumable 64-cell relation planes.                                    |
| Hash every orientation-pair lookup                      | Arithmetic indexing into an eager immutable dense triangular cache.                 |
| Materialize shifted NFP rows and special edge paths     | Prepared primary and spill column views with masked virtual-zero edges.             |
| Rescan every placement at every candidate time          | Four-boundary event-major replay shared by orientations.                            |
| Update one scalar collision count per coordinate        | Bit-sliced 64-cell add and subtract.                                                |
| Recompute all free coordinates after an update          | Dirty, lazily derived free-word cache.                                              |
| Scan every domain cell                                  | Skip zero words and enumerate set bits.                                             |
| Seed every diagonal row before emitting a prefix        | Lower-bound-driven lazy row activation.                                             |
| Recompute transitive paths for every crane candidate    | One lazy current-event reachability cache per orientation task.                     |
| Allocate bit vectors for common crane events            | One-word reachability for events up to 64 vertices.                                 |
| Copy bay loads for every score                          | One max-min scan with a virtual delta for one bay.                                  |
| Pay hot-loop instrumentation in release                 | Compile fine diagnostics out of optimized builds.                                   |
| Build NFP tables during search                          | One eager four-worker OpenMP batch before initial construction and ALNS.            |
| Search repair orientations serially                     | Ordered bay-orientation tasks with workspace-private masks, caches, and statistics. |

No single replacement explains the total throughput.
The compounding effect matters: temporal replay selects logical relation planes, the prepared reader presents those planes in update order, the fused kernel updates counters and cache validity, and cursors consume free words without returning to scalar cells.

## Recorded benchmark evidence

The following development measurements describe the team’s earlier controlled runs. The [current public experiment](reports/benchmarks/09_final_geometry/) covers a different dataset and a separate timer.
Across all 40 Stage 2 training problems, four-worker full-cache construction had a 2.500-second median, a 2.768-second mean, and a 0.757-to-8.824-second range.
Including slab preprocessing, mean startup was 4.460 seconds and the maximum was 12.112 seconds.
A focused ablation of the removed outer initial-portfolio loop used four workers, seed 2026, the diverse eight-start portfolio, and a zero ALNS wall-time budget.
Stage 1 test problem 1 improved from 0.022873 to 0.007712 initial seconds, or 2.966x, while Stage 2 problem 17 improved from 0.156454 to 0.102320 seconds, or 1.529x.
Both pairs retained the same official objective, selected initial operator, and structural counters with zero forced placements.
The absolute savings were only 0.015161 and 0.054134 seconds, so the production implementation keeps the initial portfolio sequential and retains candidate-task parallelism within each start and ALNS repair.
The remaining controlled measurements were recorded in the optimization commits before the feature-branch rebase.
Those historical measurements explain mechanisms and attribution rather than claiming fresh post-refactor speedups.
Fixed-work runs used equal seeds and search controls and checked objective and structural equivalence before comparing time.
Percentages from different rows are not additive.

A final parallel-candidate ablation used seed 2026, 200 fixed ALNS iterations, disabled adaptive updates, and Stage 2 problems 17, 20, 37, and 40.
One- and four-worker runs produced identical objectives and deterministically merged candidate counts on every problem, with zero forced placements.
Aggregate measured ALNS repair time improved 1.707x with four workers, with per-problem speedups from 1.575x to 1.798x; including initial construction, aggregate `phi_seconds` improved 1.770x.
Aggregate ALNS throughput increased from 348.6 to 591.8 iterations per second, or 1.697x.
A separate 2,000-iteration run with default reward-per-second adaptation improved aggregate ALNS throughput 1.800x; equal-iteration objectives diverged because the changed repair times intentionally change adaptive operator weights, so that run is throughput evidence rather than an equivalence check.
A temporary synchronized bay-shared crane cache reduced reachability-cache builds by 35.3 percent but was about 2.6 percent slower in aggregate than simple orientation-private caches with four workers, so the shared design was removed.
An isolated adaptive temporal-successor benchmark measured only entry enumeration and deduplication, boundary mapping, and CSR action-schedule assembly.
The control called the legacy entry builder followed by the legacy event builder, while the candidate reused one production builder, and every schedule was compared field by field before timing.
The 3,078-build corpus used scenarios derived from solved schedules for Stage 1 test problem 1 and Stage 2 problems 17, 37, and 40; 1,128 were repair-shaped cases and all selected dense indexing.
Across three Release and full-LTO process runs with 15 paired alternating samples each, pooled repair construction improved from 8.14 to 1.87 microseconds per build.
This is a 77.0 percent temporal self-time reduction or 4.340x speedup, with process-level paired medians from 4.330x to 4.350x.
The repair-cohort speedup was 3.192x on problem 1, 4.476x on problem 17, 4.815x on problem 37, and 4.967x on problem 40 as source counts grew.
By source-count cohort, the speedups were 1.523x below 16 placements, 2.756x for 16 to 31, 3.563x for 32 to 63, 4.430x for 64 to 127, and 5.195x at 128 or more.
Synthetic sparse fallback cases ran at 0.93x to 0.97x of the legacy-only path because adaptive selection adds one scan, bounding the uncommon fallback overhead at about three to seven percent.
A separate seven-run fixed-work comparison used Stage 1 test problem 1, seed 2026, 5,000 ALNS iterations, one NFP worker, one repair worker, disabled schedule compression, and disabled adaptive updates.
The legacy and adaptive builds returned objective 11280 with identical non-timing search diagnostics in every run.
Median ALNS time improved from 1.199503 to 0.914903 seconds, repair time improved from 1.162232 to 0.878623 seconds, and `phi_seconds` improved from 1.146962 to 0.860249 seconds.
These are speedups of 1.311x, 1.323x, and 1.333x, respectively, while total elapsed time improved 1.074x from 5.547172 to 5.166010 seconds.
Every final adaptive run recorded 162,424 dense schedules, zero sparse fallbacks, and zero wide-horizon fallbacks.

| Area                                | Controlled result                                                                                                     |
| ----------------------------------- | --------------------------------------------------------------------------------------------------------------------- |
| Eager four-worker NFP batch         | Full-cache time improved 3.90x on p1, 3.92x on p17, and 3.85x on p40, with equal table counts and packed bytes.       |
| Sorted residue sweep                | Aggregate NFP construction on p1, p9, p17, p24, and p40 improved from 4.803806 s to 3.564105 s, or 1.348x.            |
| Native slab canonicalization        | Aggregate complete slab preprocessing on the same set improved from 8.574590 s to 7.982981 s, or 1.074x.              |
| Bit-sliced counters                 | Aggregate single-thread mask work improved from 0.239578 s to 0.167259 s, or 1.432x.                                  |
| Lazy free-word cache                | Initial construction improved 1.054x with a 98.763 percent cache hit rate.                                            |
| Word cursor                         | Representative construction improved 1.13x, and p40 used 1.81 million word visits for 90.01 million cells.            |
| Temporal replay                     | Fixed-iteration elapsed time improved 11.5 to 17.9 percent on p1, p17, p37, and p40.                                  |
| Adaptive temporal successor         | Isolated hot-repair temporal schedule construction improved 4.340x, from 8.14 to 1.87 microseconds per build.         |
| Dense NFP pair slots                | Equal-15-second iteration counts improved 4.8, 9.6, 8.2, and 12.4 percent on p1, p17, p37, and p40.                   |
| One-word crane reachability         | Fixed 300-iteration ALNS time improved 1.40 percent, and the recorded 12-problem matrix used no large-event fallback. |
| SIMD row-batched NFP and mask stack | Fixed-work repair time improved 13.62 to 29.44 percent over its parent implementation.                                |
| Repeated-geometry grouping          | Direct NFP time improved 16.25, 20.29, and 29.46 percent on p1, p17, and p40.                                         |
| Event-major CSR refinement          | Fixed-work elapsed time improved 7.65 percent on p17 and 5.37 percent on p40.                                         |
| Lazy diagonal seeding               | A first-32-position microbenchmark improved 1.40x to 16.63x as height grew from 32 to 2048.                           |
| Final fused row kernel              | Phi time per built mask improved 3.40 to 13.83 percent, and initial construction improved 4.91 to 10.85 percent.      |
| Four-worker bay-orientation repair  | Aggregate fixed-work repair time improved 1.707x on Stage 2 p17, p20, p37, and p40 with identical outputs.            |

Important trade-offs and caveats are:

- x-word row padding approximately doubled or tripled packed-NFP memory on measured instances;
- dense pair slots add quadratic pointer metadata and one-time zero initialization;
- lazy diagonal seeding greatly improves short-prefix microbenchmarks but did not improve every whole-solver median under host variance;
- full LTO was throughput-neutral in recorded AppleClang workloads, although the unstripped extension became 24.6 percent smaller;
- equal-wall-time ALNS is path-dependent because faster kernels change iteration count, cooling progress, adaptive rewards, and the search trajectory; and
- the repository-standard end-to-end guardrail gives the full post-margin per-problem budget to ALNS, separately from the fixed-work throughput evidence above.

## Verification strategy

Optimization tests compare against simpler independent representations rather than only testing the optimized path against itself.
The test surface includes:

- scalar NFP lookups over every displacement in small domains;
- canonical and reversed relation symmetry;
- negative rows, duplicate slab rows, repeated geometries, unaligned words, and integer boundaries;
- scalar arbitrary-window collision-mask rebuilds against event replay;
- decoded counter values and cached free words;
- exact row-major and diagonal cursor order over synthetic bitmaps;
- candidate edge classification and one-word or multiword cycle queries;
- fixed-iteration native search determinism and objective equality; and
- final feasibility and integration smoke checks.

Production classes expose only production operations.
Arbitrary windows, decoded counters, synthetic graphs, and test payload conversions are isolated under [`cpp/testing`](ogc2026/baseline/src/native/cpp/testing).

## Reproducing a controlled comparison

From the repository root, use the [quick-start environment](docs/running.md#installation) and run the following commands.

```sh
make build data
python ogc2026/run.py \
  --prob-dir stage2_problems --problems prob_1.json,prob_17.json,prob_40.json \
  --workers 1 \
  --nfp-threads 1 \
  --initial-portfolio single \
  --max-alns-iterations 500 \
  --temperature-fraction 0 \
  --operator-reaction 0 \
  --seed 2026 \
  --json-output output/fixed-work.json
```

Use the same problem files, compiler, preset, seed, iteration count, and preprocessing worker count for both revisions.
Compare phase timing only after objective, feasibility, iteration count, candidate count, acceptance count, mask count, and any separately captured placement digest agree.
See the [benchmark notes](reports/README.md) for the scope of the historical measurements.

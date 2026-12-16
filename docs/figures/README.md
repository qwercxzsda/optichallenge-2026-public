# PowerPoint figures and technical corrections

[Editable figures](../../reports/algorithm-figures.pptx) · [Print PDF](../../reports/algorithm-figures.pdf) · [Illustrated algorithm](../walkthrough.md) · [Original competition deck](../../reports/final-presentation.pdf)

The 18-slide figure edition follows the public solver source. We edited a separate copy in Microsoft PowerPoint for Mac. The PDF embeds Malgun Gothic for text and Cambria Math for equations. Use the PDF to see the original layout on a computer that lacks those fonts.

## Where the drawings came from

**The 40-slide team presentation** (`opti2026 2.pptx`) supplies the shapes and theme. Its [published PDF](../../reports/final-presentation.pdf) remains the competition record.

- Slides 16–19 became figures 1–4. They follow a polygon through slicing, clipping, conservative covering and offset calculation.
- Figure 5 traces the C++ interval sweep. Figures 6 and 7 use the original layer shapes to compare a physical shift with a change in lookup direction.
- Slides 21 and 26 became figures 8 and 9. The original bit grids are schematic. A cell in each grid at the same displacement describes one pair.
- Slides 24–25 became figures 10–11. Slides 22, 27 and 23 became figures 12–14. Their grid values count blockers.
- Figure 15 depicts the [three-block regression case](../../ogc2026/baseline/src/tests/fixtures.py). The three columns correspond to the same three blocks seen at different positions.
- Slides 28, 31 and 34 became figures 16–18. They show the ALNS loop, a removal example and a compactness score.

**The 23-slide presentation** (`opti2026-final-presentation.pptx`) supplies four original embedded images. Slide 6 contains the [initial-solution chart](initial-search.png), slide 7 the [seed experiment](seed-spread.png), slide 9 the [budget chart](time-budget.png) and slide 10 the [LaTeX throughput table](throughput.png). The [measurements](../../reports/benchmarks/08_search/) identify the inputs and controls. Neither original PPTX is required to build the solver.

## Reading the original slides against the code

**Which block moves?** The formula on slide 19 of the long deck and slide 12 of the short deck describes shifting Block 1 relative to Block 2. [The implementation](../../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) uses the opposite convention. Figure 4 holds Block 1 fixed and translates Block 2. The guide also shows the integer rounding and clipping step.

**What scales linearly?** Slide 20 of the long deck refers to the strip calculation. Once the matching intervals are known, [the row sweep](../../ALGORITHM.md#accumulating-intervals) takes time proportional to the number of interval hits plus the row width. Finding matching runs and constructing all orientation pairs are separate costs.

**What does an offset mean?** A binary collision grid can illustrate one layer. The complete relation uses two bits. Codes 1 and 2 are opposite one-way obstructions. Code 3 blocks coexistence at the queried offset. Disjoint stays can reuse that offset. A conservative hit can also exclude a legal position. The [exact validator](../../ogc2026/baseline/src/solution/validation.py) checks the original polygons.

**How were the cross-sections checked?** In figures 6–9, treating each drawn layer as a rectangle of unit depth reproduces code 1 in the forward direction and code 2 in reverse for the overhang. Moving the blue block to the red overlap in figure 6 gives code 3 both ways. After building the solver, run [`python docs/figures/check.py`](check.py) to compare the six cross-sections in the PowerPoint file with native lookups and reconstruct the illustrated count grid from its binary planes. The [crane example](../../examples/crane_order.py) exercises the same four cases and the cycle in figure 15.

**What gets added?** On slides 22–25 of the long deck, each existing block contributes either zero or one at a candidate position. The [time-window rule](../../ALGORITHM.md#selecting-a-forbidden-word) decides which positions it rules out. A single interaction with code 3 adds at most one blocker. A count of 2 always requires two different sources.

**What is packed?** One 64-bit word represents 64 horizontal offsets in one direction. The other direction has its own word. A blocker count is a different quantity and can need several bit planes. The [timing data](../../reports/README.md#updating-the-candidate-grid) measure the benefit directly.

**Which positions are tried?** The default [scan](../../ogc2026/baseline/src/native/cpp/search/insertion/position_cursor/diagonal.cpp) is diagonal. A separate row-major cursor is available. Each selected bay and orientation contributes at most three valid positions at its first feasible retained entry time. Individual operators may cap the candidates or stop at zero waiting time.

**Which blocks get removed?** The four-block example illustrates an optional preference-based operator. The [runtime policy](../../ogc2026/baseline/src/runtime_policy.py) enables this operator only for the `multi_bay_blocker` profile. The drawing shows the two bays involved in the move. The full instance has at least three bays. The default size limits are 12–20, subject to the available block count. Bay ordering uses preference or an estimate combining preference loss and imbalance change. A busy bay can still be selected.

**How is a layout scored?** Some operators add normalized bounding-box growth and block area to their [candidate score](../../ogc2026/baseline/src/native/cpp/search/objective.cpp). Compactness can change the ranking before a tie occurs. The official objective for a complete solution uses tardiness, floored workload imbalance and preference loss.

**Are the timing labels guarantees?** The setup times on slides 4–5 of the long deck describe particular runs. The implementation finishes preprocessing and greedy construction even if the allotted budget is exhausted. In a [separate test of all eight released final cases](../../reports/README.md#full-cache-builds), the largest cache took 11.82 seconds to build using four threads.

**What do the experiments show?** The report, the long presentation and the short presentation cover different samples. The official leaderboard measures complete submitted schedules. The [measurement guide](../../reports/README.md) separates published competition results, historical training measurements and fresh checks of the public code.

## Refresh the PNGs

Open `reports/algorithm-figures.pptx` in PowerPoint. Export all slides as `reports/algorithm-figures.pdf` with **Best for printing** selected. From the repository root, run `sh docs/figures/render.sh` with Poppler installed. The script rasterizes those PDF pages in order. It leaves the four original images from the shorter presentation untouched.

[Table sources and font details](../tables/README.md)

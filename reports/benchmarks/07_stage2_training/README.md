# Stage 2 training measurements

These historical measurements use `stage2_problems/prob_N.json` for N = 18, 19, 20, 38, 39 and 40. We transcribed the team's Stage 2 LaTeX benchmark tables, retaining the precision displayed there. The [competition slides](../../final-presentation.pdf#page=9) show the iteration, pair, setup and counter comparisons on pages 9–12. The replay experiment comes from the accompanying table source.

## Individual pairs

[Each row](pairs.csv) gives two zero-based (block, orientation) pairs and the size of the integer displacement domain. The reference checks positive intersection area with vectorized Shapely. The native builder starts from strips that have already been prepared. The columns use different units. Multiply `shapely_ms` by 1,000 before dividing by `native_us`.

The aggregate speedup divides the sum of reference times by the sum of native times. The sample covers six selected pairs. Their costs do not estimate a random pair's construction time. The [independent geometry audit](../09_final_geometry/relations.csv) counts stronger one-way restrictions separately from interactions at reference-zero offsets.

## Full setup and search sweeps

[The second file](sweeps.csv) groups four experiments by problem.

- **Cache setup.** Both phases use four workers in sequence. Python creates strips and prepares the native payload. C++ imports and canonicalizes it and constructs all cross-block orientation pairs. Each column is the median of five runs after a warm-up. The total uses the median of paired sums, which can differ from the sum of the separate medians.
- **Counter update.** One sweep covers a candidate block and bay across all fitting orientations. Scalar 16-bit counters and packed counter planes receive the same workload. `placements`, `events` and `orientations` describe its size.
- **Event replay.** Both implementations use packed counters. One rescans existing placements at each event. The other replays changes from a prepared schedule. Times are median native wall times over 15 paired trials after three warm-ups. The recorded resulting masks matched. Action-list construction is excluded.
- **ALNS iteration.** The tuned policy for a 480-second budget used four repair workers. Each of seeds 2026–2028 contributed 5,000 timed iterations after 500 warm-ups per case. The measurements include destroy, repair, scoring, acceptance, any in-loop compression and adaptation. Cache setup, greedy initialization and final compression are outside this timer.

The [current full-cache benchmark](../09_final_geometry/) uses the eight released final tests and a narrower timer. It starts after native slab import.

# Benchmark provenance

Ours is the production lazy NFP-table builder.
The naive implementation is vectorized Shapely `intersection.area > 0`, matching the feasibility utility's interior-overlap semantics without importing `utils.py` into solver or benchmark logic.

The benchmark covers `prob_18.json` through `prob_20.json` and `prob_38.json` through `prob_40.json` in `stage1_problems`.
For each file it chooses the orientation pair maximizing displacement-domain cells times physical-layer pairs, constructs one table per timed repetition, performs one warm-up, and reports the median of 11 measurements.
Polygon parsing, validity repair, displacement-grid construction, slab preprocessing, and native cache-slot initialization are excluded from the per-table comparison.
The whole-instance slab preprocessing time is retained separately in the raw CSV and JSON.

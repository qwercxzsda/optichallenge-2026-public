# Benchmark provenance

Ours is the production four-boundary stable-CSR temporal schedule and replay.
The naive placement-rescan implementation uses the test-only arbitrary-window mask updater and is compiled into the same optimized binary.

Stage 1 problems 18-20 and 38-40 were solved with one deterministic initial start, zero ALNS iterations, no MIP, and four NFP-preprocessing threads.
For every problem, the selected leave-one-out workload maximizes existing placements times retained events times fitting orientations.
The naive implementation rescans every placement at every event inside every orientation; ours constructs one schedule per bay and shares it across orientations.

NFP relations are prewarmed before timing.
Each reported value is a median of seven native trials after one warm-up, normalized to one complete block/bay/all-orientation sweep.
Initial solving, workload selection, event-entry generation, NFP construction, correctness decoding, cursor traversal, cycle checks, and scoring are excluded.
Untimed validation compares every scheduled action, full counter grid, and free word after every event and recorded zero mismatches.

# Benchmark provenance

Ours consists of the production packed collision mask and lazy free-word cache.
The naive row-major `uint16_t` counter mask and uncached counter-plane OR are compiled into the same optimized binary.

Stage 1 problems 18-20 and 38-40 were solved with one deterministic initial start, zero ALNS iterations, no MIP, and four NFP-preprocessing threads.
For each problem, the leave-one-out workload maximizes existing placements times retained events times fitting orientations.

The naive and packed paths consume the same temporal schedule and NFP word stream across every fitting orientation.
NFP construction, schedule construction, workload selection, and exact validation are outside the update timers.
The cache comparison uses the identical exhaustive row-major free-position request trace after every event; mask updates are outside these query-only timers.
Each result is a median of seven native trials after one warm-up, normalized to one block/bay/all-orientation sweep.
Untimed per-event validation and timed checksums recorded zero mismatches.

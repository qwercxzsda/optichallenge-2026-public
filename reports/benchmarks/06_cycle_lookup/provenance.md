# Benchmark provenance

Ours is the production cached-reachability implementation.
The naive full color-DFS implementation is compiled into the same optimized binary.

Stage 1 problems 18-20 and 38-40 were solved with one deterministic initial start, zero ALNS iterations, no MIP, and four NFP-preprocessing threads.
For each problem, the benchmark selected the largest same-bay, same-time event DAG in that solution and reclassified every other placement in the same bay as a hypothetical event candidate.
Spatially rejected candidates were excluded, empty relation sets were retained, and the common AABB/NFP classification was outside both timers.
The distinct relation-set batch was repeated to at least 100,000 queries and each table entry is a median of seven optimized C++ trials after one warm-up.
Every DFS and cached answer matched.

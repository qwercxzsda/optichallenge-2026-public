# Reproducing the geometry checks

The commands run from the repository root with the [standard build environment](../../../README.md#quick-start). They download the public cases if needed and write new measurements under `output/`. The checked-in CSV files stay unchanged.

## Time the cache

```sh
make benchmark-geometry
```

[builds.csv](builds.csv) contains the 48 measurements from December 16, 2026. We used an Apple M2 Max, macOS 27.3 arm64, Apple Clang 21, OpenMP, a Release build with `-O3`, CPython 3.12.13, NumPy 2.1.3, Shapely 2.1.2 and GEOS 3.13.1. Inputs were the eight `stage2_test_problems` files. Each case ran separately.

[The driver](../../../tools/benchmark_geometry.py) makes one native problem per case. Each call to `solve` then constructs a new cache. The count is the sum of the products of orientation counts over all unordered pairs of different blocks. Trials request 1 then 4 threads, 4 then 1, and 1 then 4. There are no discarded warm-up builds.

The [native timer](../../../ogc2026/baseline/src/native/cpp/geometry/packed_nfp.cpp) measures task enumeration and parallel table construction after pointer-slot allocation. `plane_bytes` is the payload of both packed bit planes. It omits temporary endpoint buffers, metadata, pointer slots and allocator overhead. The geometric mean uses the per-case ratio of the median one-thread time to the median four-thread time.

A single greedy start with one repair worker, seed 2026 and zero ALNS iterations runs outside the timer. The first schedule per case goes through the independent polygon validator and the organizer's checker. Subsequent results must match its placements, objectives and packed byte count. The benchmark checks the table count against the combinatorial count for every trial.

To try a smaller run after `make build data`, use `python tools/benchmark_geometry.py --cases 5 --repeats 1`. The default full run can need several GiB of free memory because it builds all tables for one case at a time.

## Check individual bits

```sh
make check-geometry
```

[relations.csv](relations.csv) covers the 12 selected **training** pairs from the [Stage 1 report](../01_slab_nfp/benchmark_results.csv) and [Stage 2 presentation](../07_stage2_training/pairs.csv). The [verification script](../../../tools/check_geometry.py) uses each original pair of layer sets. For every integer displacement in the stored domain it compares direct positive-area polygon intersections with the native table and verifies the reversed lookup at the negated displacement.

Rows count how many offsets produced a particular pair of reference and packed codes. Zero-frequency rows are omitted. Count an extra interaction where `exact_code == 0` and `packed_code != 0`. A nonzero `exact_code & ~packed_code` would indicate a missing direction. Upgrading an existing code 2 to 3 adds a direction without turning a clear cell into a blocked cell.

The archived counts refer to the versions above. Boundary behavior may vary with geometry-library versions. [See the results](../../README.md#geometry-accuracy).

## Time the complete solver

```sh
make benchmark-solve
```

[The solve benchmark](../../../tools/benchmark_solve.py) compares one and four workers throughout our own solver. It sets both `nfp_threads` and `repair_threads` to the requested count. Each call starts from the same parsed JSON dictionary. The outer timer includes instance conversion, slab generation, native preprocessing, eight starts, 2,000 search steps, final compression and independent polygon validation. File reading and rechecking with the organizer's validator fall outside the timer.

To keep the search work comparable, we set `update_interval=0` for this diagnostic. That disables changes to the operator probabilities based on measured repair times. The seed is 2026. The temperature schedule is active, repair noise is 10, and final compression is enabled. One and four workers must produce identical serialized schedules, objective components, candidate counts, acceptance counts, improvements and per-operator selection counts. Each schedule also has to pass the organizer's checker. The script aborts on any mismatch.

[The 48 measurements](solves.csv) use the same eight released final cases and alternating order as the cache study. We report the geometric mean of the eight per-case median times for each phase. The phases are summarized independently, so the values need not add to the total. The run used one solve at a time, with other local activity possible. Compare these results within this experiment. The [organizer comparison](../10_baseline/) keeps adaptation enabled and gives each solver a single worker.

To check one case after `make build data`, run `python tools/benchmark_solve.py --cases 5 --repeats 1`. New results go to `output/solve-times.csv`.

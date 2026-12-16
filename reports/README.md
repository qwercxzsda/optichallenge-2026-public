# Reports and measurements

## Competition documents

- [Technical report · 10 pages](technical-report.pdf) — the team's English, anonymized report. It covers geometry, search operators, a rejected MIP hybrid, offline results, contributions and AI use. The PDF is the completed `latex/draft.pdf` from the [report repository](https://github.com/qwercxzsda/optichallenge-2026-reports/tree/d6b16894e0ac61876a0214eb786dee1efa8e969d/latex). The file named `[OGC2026_TechReport]_TeamName.pdf` in that repository is a blank template.
- [Final presentation · 40 slides](final-presentation.pdf) — the [team deck in the official archive](https://github.com/ogchallenge/ogc/blob/main/2026/slides/최적화야호_slides.pdf). [Watch the talk](https://www.youtube.com/watch?v=QAZSHMwtN04).
- [Problem and award records](../docs/challenge.md) — the organizer's statement, leaderboard and award links.

## Which version produced which result?

| Artifact | Version and interpretation |
| --- | --- |
| Public source in this repository | Team solver snapshot `25478eb` from August 22, 2026. The main implementation eagerly constructs canonical cross-block relation tables in parallel. |
| Technical report | Earlier development milestones through `dd7d19c`. Its geometry implementation built relation tables lazily. |
| [Official preliminary code](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/preliminary-algorithms.md) | The organizer lists our team under 최적화야호. [Download that earlier submission](https://github.com/ogchallenge/ogc/releases/download/ogc-2026-assets/2026_algorithms_ucd5cuc801ud654uc57cud638_v1.0.0.zip) or [open the organizer's report copy](https://github.com/ogchallenge/ogc/blob/main/2026/techreports/최적화야호_tech_report.pdf). |
| [Final leaderboard](https://github.com/ogchallenge/ogc/blob/main/2026/markdown/en/final-results.md#full-team-ranking) | Official evaluation on eight hidden instances. The public demo and the report's training runs are separate experiments. |

## Presentation figures

The polygon strips, obstruction tables and ALNS loop in the repository come from slides 19, 21 and 28 of the [40-slide team presentation](final-presentation.pdf). They are exported from its official PDF. The time-budget plot and throughput table are original figures from slides 9 and 10 of the team’s shorter 23-slide presentation.

![The time-budget study compares eight problems against their individual 480-second reference runs](../docs/figures/time-budget.png)

The reference changes with the problem. A curve ending at zero means that the run is being compared with itself. This experiment does not establish optimality.

<img src="../docs/figures/throughput.png" width="520" alt="Table of measured ALNS iterations per second across 14 instances, with each problem's blocks, bays and mean orientation count." />

Throughput varies with problem size, geometry and the search workload. These timings are from the presentation. A fresh run on a different CPU can have different throughput.

## Offline milestones

[Recorded objectives](benchmarks/milestone_summary.csv) cover preliminary training problems 18–20 and 38–40, with seed 2026, 270 seconds of full ALNS per instance, a single thread and no MIP. The geometric mean objective fell from 608,919.37 for the preliminary submission to 546,644.20 at `dd7d19c`, a 10.23% reduction. The preceding milestone, `eb6a654`, reached 533,532.19. These results belong to the named revisions. The public snapshot does not contain their private Git history.

## Kernel measurements

The data below accompany the report. Timing comparisons apply only to the measured operation and baseline. To run the current solver on public examples see the [run guide](../docs/running.md).

| Experiment | Data | Reading the numbers |
| --- | --- | --- |
| [Slab geometry](benchmarks/01_slab_nfp/provenance.md) | [CSV](benchmarks/01_slab_nfp/benchmark_results.csv) | Six selected orientation pairs, one per instance. Table construction excludes polygon parsing and slab preprocessing. The conservative cover flagged 56 additional positions and missed none of the 7,045 reference collisions. |
| [Hybrid MIP search](benchmarks/02_mip/provenance.md) | [CSV](benchmarks/02_mip/benchmark_results.csv) | Allocating 60 of 270 seconds to MIP produced a slightly worse geometric mean than using all 270 seconds for ALNS. No MIP package is needed for this snapshot. |
| [Packed masks](benchmarks/03_packed_mask/provenance.md) | [CSV](benchmarks/03_packed_mask/benchmark_results.csv) | Counter updates and free-word lookups have distinct baselines. |
| [Temporal replay](benchmarks/04_temporal_replay/provenance.md) | [CSV](benchmarks/04_temporal_replay/benchmark_results.csv) | Compare the cost of building and replaying one schedule against rescanning placements for each orientation. |
| [Cycle checks](benchmarks/06_cycle_lookup/provenance.md) | [CSV](benchmarks/06_cycle_lookup/benchmark_results.csv) | The 38.4–61.2× query speedups exclude cache construction. The six sampled batches contain many empty relation sets and no cycle-positive queries. See [separate correctness tests](../ogc2026/baseline/src/tests/native/test_crane_order.py) for cycle cases. |

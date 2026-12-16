# Rebuilding the LaTeX tables

[View the tables](../../reports/algorithm-tables.pdf) · [LaTeX source](guide.tex) · [CSV renderer](render.py) · [Measurements](../../reports/benchmarks/)

The tables use the team's [report template](https://github.com/qwercxzsda/optichallenge-2026-reports/tree/d6b16894e0ac61876a0214eb786dee1efa8e969d/latex), with T1-encoded Computer Modern, LLNCS captions and `booktabs` rules. The original class was the blind-review version of LLNCS 2.24. Its `llncs.cls` SHA-256 is `9ded18e3265514b9d2c4f9e3c27c486fca28b33cf986868b010f542814418172`.

Install Python 3.12, pdfLaTeX with LLNCS, CM-Super and `booktabs`, plus `pdfcrop`, Ghostscript and Poppler. From the repository root run

```sh
python docs/tables/render.py
```

For the original class, put the directory containing the report's `llncs.cls` first on the TeX search path.

```sh
TEXINPUTS="/path/to/report/latex:" python docs/tables/render.py
```

The script reads the CSVs, generates rows in `build/guide-tables/`, compiles twice and checks for overfull boxes and unexpected page counts. It crops each page, saves `reports/algorithm-tables.pdf` and renders the PNGs in this directory at 360 dpi. The installed LLNCS release may differ slightly in spacing.

- Table 1 uses [the team's Stage 2 component measurements](../../reports/benchmarks/07_stage2_training/).
- Table 2 compares [the organizer's solver, construction and ALNS](../../reports/benchmarks/10_baseline/).
- Tables 3 and 4 use [matched solves and isolated cache builds](../../reports/benchmarks/09_final_geometry/).
- Tables 5 and 6 describe the [C++ obstruction and time rules](../walkthrough.md#3-turn-geometry-into-a-decision-about-time). Run `make crane` to exercise them.
- Tables 7, 9 and 10 use [the report benchmark](../../reports/benchmarks/01_slab_nfp/) and [Stage 2 training measurements](../../reports/benchmarks/07_stage2_training/).
- Table 8 uses [the offset audit](../../reports/benchmarks/09_final_geometry/relations.csv).
- Tables 11 and 12 use [the matched search experiments](../../reports/benchmarks/08_search/).
- Table 13 uses [the original milestone objectives](../../reports/benchmarks/milestone_summary.csv).

The throughput table under [figures](../figures/throughput.png) is the original LaTeX image embedded in the 23-slide presentation.

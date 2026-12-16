"""Render the guide tables from the archived CSV files with the report's LaTeX template."""

from __future__ import annotations

import csv
import re
import shutil
import statistics
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BUILD = ROOT / "build" / "guide-tables"
DATA = ROOT / "reports" / "benchmarks"
TRAIN = "07_stage2_training"
SEARCH = "08_search"
CHECKS = "09_final_geometry"
type Row = dict[str, str]


def read(path: str) -> list[Row]:
    with (DATA / path).open(encoding="utf-8", newline="") as stream:
        return list(csv.DictReader(stream))


def row(*cells: object) -> str:
    return " & ".join(map(str, cells)) + r" \\"


def save(stem: str, rows: list[str]) -> None:
    (BUILD / f"{stem}.tex").write_text("\n".join(rows) + "\n", encoding="utf-8")


def ratio(value: float, decimals: int = 2) -> str:
    return f"{value:,.{decimals}f}" + r"$\times$"


def percent(value: float, decimals: int = 2) -> str:
    return f"{100 * value:,.{decimals}f}" + r"\%"


def geometry_rows() -> None:
    builds = read(f"{CHECKS}/builds.csv")
    rows, ratios = [], []
    for case in range(1, 9):
        runs = [r for r in builds if r["case"] == f"prob_{case}"]
        first = runs[0]
        for key in ("blocks", "tables", "plane_bytes"):
            assert len({r[key] for r in runs}) == 1
        elapsed = [
            [float(r["nfp_seconds"]) for r in runs if int(r["threads"]) == n] for n in (1, 4)
        ]
        assert all(len(times) == 3 for times in elapsed)
        serial, parallel = map(statistics.median, elapsed)
        ratios.append(serial / parallel)
        rows.append(
            row(
                f"F{case}",
                first["blocks"],
                f"{int(first['tables']):,}",
                f"{int(first['plane_bytes']) / 2**20:,.1f}",
                f"{serial:.3f}",
                f"{parallel:.3f}",
                ratio(ratios[-1]),
            )
        )
    rows.extend(
        [
            r"\midrule",
            row(
                r"\multicolumn{6}{@{}l}{Geometric mean speedup}",
                ratio(statistics.geometric_mean(ratios)),
            ),
        ]
    )
    save("cache-build", rows)

    pairs = read(f"{TRAIN}/pairs.csv")
    sweeps = read(f"{TRAIN}/sweeps.csv")
    compare = [
        (
            "Vectorized Shapely intersections",
            "Merge strip overlaps in C++",
            pairs,
            "shapely_ms",
            "native_us",
        ),
        (
            "One scalar counter per position",
            "Update 64 positions at once",
            sweeps,
            "scalar_us",
            "packed_us",
        ),
        (
            "Rescan placements at each event",
            "Replay only changed constraints",
            sweeps,
            "rescan_us",
            "replay_us",
        ),
    ]
    summary = []
    for baseline, optimized, records, a, b in compare:
        reference = sum(float(r[a]) for r in records) * (1000 if a.endswith("_ms") else 1)
        native = sum(float(r[b]) for r in records)
        speedup = ratio(reference / native, 0 if a.endswith("_ms") else 2)
        summary.append(row(baseline, optimized, speedup))
    save("kernel-costs", summary)

    samples, audit = [], []
    checks = read(f"{CHECKS}/relations.csv")
    for stage, group in enumerate([read("01_slab_nfp/benchmark_results.csv"), pairs], start=1):
        if stage == 2:
            samples.append(r"\midrule")
        counts = [[0] * 4 for _ in range(4)]
        for r in group:
            name = r["problem"]
            results = [c for c in checks if int(c["stage"]) == stage and c["training_case"] == name]
            assert sum(int(c["offsets"]) for c in results) == int(r["cells"])
            for c in results:
                counts[int(c["exact_code"])][int(c["packed_code"])] += int(c["offsets"])
            if stage == 1:
                ref = 1000 * float(r["shapely_area_median_seconds"])
                cpp = 1e6 * float(r["native_median_seconds"])
            else:
                ref, cpp = float(r["shapely_ms"]), float(r["native_us"])
                assert round(1000 * ref / cpp) == int(r["reported_speedup"])
            pair = "--".join(
                f"$({r[f'{p}_block']},{r[f'{p}_orient']})$" for p in ("first", "second")
            )
            samples.append(
                row(
                    f"S{stage}-P{name[5:]}",
                    pair,
                    f"{int(r['cells']):,}",
                    f"{ref:.3f}",
                    f"{cpp:.3f}",
                    ratio(1000 * ref / cpp, 0),
                    r["false_collision_cells"],
                )
            )
        missed = sum(counts[i][j] * (i & ~j).bit_count() for i in range(4) for j in range(4))
        audit.append(
            row(
                f"Stage {stage}",
                f"{sum(map(sum, counts)):,}",
                f"{sum(map(sum, counts[1:])):,}",
                sum(counts[0][1:]),
                counts[1][3] + counts[2][3],
                missed,
            )
        )
    save("sample-times", samples)
    save("audit", audit)
    save(
        "full-setup",
        [
            row(
                "P" + r["problem"][5:],
                f"{int(r['tables']):,}",
                r["shapely_s"],
                r["cpp_s"],
                r["paired_total_s"],
            )
            for r in sweeps
        ],
    )
    save(
        "sweeps",
        [
            row(
                "P" + r["problem"][5:],
                "/".join(r[k] for k in ("placements", "events", "orientations")),
                r["scalar_us"],
                r["packed_us"],
                r["rescan_us"],
                r["replay_us"],
            )
            for r in sweeps
        ],
    )


def baseline_rows() -> None:
    records = read("10_baseline/comparison.csv")
    assert len(records) == 6
    rows = []
    for case in ("F3", "F6"):
        group = {r["method"]: r for r in records if r["case"] == case}
        assert set(group) == {"starter", "construction", "search"}
        assert len({r["blocks"] for r in group.values()}) == 1
        starter, search = group["starter"], group["search"]
        assert int(search["iterations"]) == 2000
        before, after = (float(r["cpu_seconds"]) for r in (starter, search))
        old, new = (int(r["objective"]) for r in (starter, search))
        rows.append(
            row(
                case,
                f"{before:,.2f}",
                f"{after:.2f}",
                ratio(before / after),
                f"{old:,}",
                f"{new:,}",
                percent(1 - new / old),
            )
        )
    save("baseline", rows)


def solve_rows() -> None:
    observations = read(f"{CHECKS}/solves.csv")
    groups = [[r for r in observations if r["case"] == f"prob_{case}"] for case in range(1, 9)]
    for runs in groups:
        assert len(runs) == 6
        assert {(r["workers"], r["trial"]) for r in runs} == {
            (n, trial) for n in ("1", "4") for trial in ("1", "2", "3")
        }
        assert {r["iterations"] for r in runs} == {"2000"}
        for key in (
            "tables",
            "solution_sha256",
            "objective",
            "candidates",
            "accepted",
            "improvements",
        ):
            assert len({r[key] for r in runs}) == 1
    rows = []
    for label, field in [
        ("Strip preparation", "slab_seconds"),
        ("C++ table construction", "nfp_seconds"),
        ("Schedule search", "search_seconds"),
        (r"\textbf{Full solve}", "solve_seconds"),
    ]:
        serial, parallel = [
            statistics.geometric_mean(
                statistics.median(float(r[field]) for r in runs if r["workers"] == workers)
                for runs in groups
            )
            for workers in ("1", "4")
        ]
        if field == "solve_seconds":
            rows.append(r"\midrule")
        rows.append(row(label, f"{serial:.3f} s", f"{parallel:.3f} s", ratio(serial / parallel)))
    save("solve-times", rows)


def search_rows() -> None:
    quality = read(f"{SEARCH}/quality.csv")
    rows, ratios = [], []
    for r in quality:
        before, after = int(r["baseline_objective"]), int(r["final_objective"])
        if r["case"] == "S2-P17":
            rows.append(r"\midrule")
        ratios.append(after / before)
        on_time = [
            percent(1 - int(r[p + "_late_block_count"]) / int(r["block_count"]), 1)
            for p in ("baseline", "final")
        ]
        rows.append(
            row(
                r["case"],
                r["budget_seconds"],
                f"{before:,}",
                f"{after:,}",
                percent(1 - after / before),
                *on_time,
            )
        )
    total = sum(int(r["block_count"]) for r in quality)
    pooled = [
        percent(1 - sum(int(r[p + "_late_block_count"]) for r in quality) / total, 1)
        for p in ("baseline", "final")
    ]
    rows.extend(
        [
            r"\midrule",
            row(
                r"\multicolumn{4}{@{}l}{All 14 cases}",
                percent(1 - statistics.geometric_mean(ratios)),
                *pooled,
            ),
        ]
    )
    save("search-quality", rows)

    rows, short, medium = [], [], []
    for r in read(f"{SEARCH}/budgets.csv"):
        ref = int(r["objective_480s"])
        assert any(q["case"] == r["case"] and int(q["final_objective"]) == ref for q in quality)
        short.append(int(r["objective_60s"]) / ref - 1)
        medium.append(int(r["objective_180s"]) / ref - 1)
        rows.append(row(r["case"], percent(short[-1]), percent(medium[-1]), f"{ref:,}"))
    rows.extend(
        [
            r"\midrule",
            row(
                "Mean gap", percent(statistics.mean(short)), percent(statistics.mean(medium)), "---"
            ),
        ]
    )
    save("budgets", rows)

    history = read("milestone_summary.csv")
    names = ["Baseline", "Submission", "Offline 1", "Offline 2", "Report version"]
    submitted = float(history[1]["geometric_mean_objective"])
    rows = []
    for name, r in zip(names, history, strict=True):
        value = float(r["geometric_mean_objective"])
        rows.append(
            row(
                name,
                r"\texttt{" + r["commit"][:7] + "}",
                f"{value:,.2f}",
                percent(1 - value / submitted),
            )
        )
    save("milestones", rows)


def main() -> None:
    BUILD.mkdir(parents=True, exist_ok=True)
    geometry_rows()
    baseline_rows()
    solve_rows()
    search_rows()
    source = HERE / "guide.tex"
    names = re.findall(r"^% image: ([-a-z]+)$", source.read_text(encoding="utf-8"), re.M)
    for _ in range(2):
        subprocess.run(
            [
                "pdflatex",
                "-no-shell-escape",
                "-halt-on-error",
                "-interaction=nonstopmode",
                str(source),
            ],
            cwd=BUILD,
            check=True,
        )
    log = (BUILD / "guide.log").read_text(encoding="utf-8")
    if "Overfull" in log or f"({len(names)} pages," not in log:
        raise RuntimeError(f"Check page count and layout in {BUILD / 'guide.log'}")
    subprocess.run(["pdfcrop", "--margins", "9", "guide.pdf", "tables.pdf"], cwd=BUILD, check=True)
    shutil.copyfile(BUILD / "tables.pdf", ROOT / "reports/algorithm-tables.pdf")
    for i, name in enumerate(names, 1):
        subprocess.run(
            [
                "pdftoppm",
                "-r",
                "360",
                "-png",
                "-singlefile",
                "-f",
                str(i),
                "-l",
                str(i),
                "tables.pdf",
                str(HERE / name),
            ],
            cwd=BUILD,
            check=True,
        )
    print(f"Rendered {len(names)} tables.")


if __name__ == "__main__":
    main()

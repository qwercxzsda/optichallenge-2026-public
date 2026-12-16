"""Compare C++ NFP builds on identical, already sliced final-round instances."""

from __future__ import annotations

import argparse
import csv
import json
import statistics
import sys
from _csv import Writer
from dataclasses import replace
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import Instance, SolverParams  # noqa: E402
from src.core.stats import SolverStats  # noqa: E402
from src.native.solver import NativeProblem  # noqa: E402
from src.solution.validation import serialize_feasible_solution  # noqa: E402


def measure(path: Path, repeats: int, writer: Writer) -> None:
    from utils import check_feasibility

    data = json.loads(path.read_text(encoding="utf-8"))
    instance = Instance.from_dict(data)
    counts = [len(block.orientations) for block in instance.blocks]
    tables = (sum(counts) ** 2 - sum(count * count for count in counts)) // 2
    params = SolverParams(
        max_alns_iterations=0, initial_portfolio="single", nfp_threads=4, repair_threads=1
    )
    # Each solve allocates and populates a fresh cache. Only the slabs are shared.
    problem = NativeProblem(instance, params)
    reference = None
    times: dict[int, list[float]] = {1: [], 4: []}
    for trial in range(repeats):
        for threads in (1, 4) if trial % 2 == 0 else (4, 1):
            stats = SolverStats()
            result = problem.solve(
                replace(params, nfp_threads=threads), stats, alns_time_budget_seconds=0
            )
            if stats.nfp_tables_built != tables or stats.iterations:
                raise RuntimeError(f"Unexpected work for {path.name}")
            if reference is None:
                reference = result
                solution = serialize_feasible_solution(instance, result.placements)
                checked = check_feasibility(data, solution)
                if not checked["feasible"]:
                    raise RuntimeError(f"Organizer checker rejected {path.name}: {checked}")
            elif result != reference:
                raise RuntimeError(f"Placement, objective or storage mismatch for {path.name}")
            times[threads].append(stats.nfp_seconds)
            writer.writerow(
                [
                    path.stem,
                    len(counts),
                    sum(counts),
                    tables,
                    result.nfp_storage_bytes,
                    trial + 1,
                    threads,
                    f"{stats.nfp_seconds:.9f}",
                ]
            )
    serial, parallel = (statistics.median(times[t]) for t in (1, 4))
    print(
        f"{path.stem}: {tables:,} tables | {serial:.3f}s / {parallel:.3f}s "
        f"= {serial / parallel:.2f}x | verified",
        flush=True,
    )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cases", nargs="+", type=int, choices=range(1, 9), default=range(1, 9))
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--output", type=Path, default=ROOT / "output" / "geometry.csv")
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("--repeats must be positive")
    paths = [ROOT / "stage2_test_problems" / f"prob_{n}.json" for n in args.cases]
    if (
        not all(path.is_file() for path in paths)
        or not (ROOT / "ogc2026/baseline/utils.py").is_file()
    ):
        parser.error("Run 'make build data' first")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(
            [
                "case",
                "blocks",
                "orientations",
                "tables",
                "plane_bytes",
                "trial",
                "threads",
                "nfp_seconds",
            ]
        )
        for path in paths:
            measure(path, args.repeats, writer)
            stream.flush()


if __name__ == "__main__":
    main()

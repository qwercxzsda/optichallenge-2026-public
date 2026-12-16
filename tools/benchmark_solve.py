"""Time complete solves with matched search work on the eight released final tests."""

from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import ScheduleCompressionMode, SolverParams, solve  # noqa: E402

ITERATIONS = 2000


def measure(path: Path, repeats: int) -> list[dict[str, int | str]]:
    from utils import check_feasibility

    data = json.loads(path.read_text(encoding="utf-8"))
    rows = []
    reference = None
    for trial in range(1, repeats + 1):
        for workers in (1, 4) if trial % 2 else (4, 1):
            # A time-dependent weight update would change the work we are timing.
            params = SolverParams(
                seed=2026,
                nfp_threads=workers,
                repair_threads=workers,
                max_alns_iterations=ITERATIONS,
                update_interval=0,
                repair_noise_weight=10.0,
                schedule_compression=ScheduleCompressionMode.FINAL_ONLY,
            )
            start = time.perf_counter()
            result = solve(data, params)
            elapsed = time.perf_counter() - start
            stats = result.stats
            if stats.iterations != ITERATIONS or stats.initial_solutions != 8:
                raise RuntimeError(f"Unexpected amount of work for {path.name}")
            if stats.feasibility_fallbacks or stats.forced_placements:
                raise RuntimeError(f"Unexpected fallback for {path.name}")
            objective = result.objective.objective
            checked = check_feasibility(data, result.solution)
            if not checked["feasible"] or not math.isclose(checked["objective"], objective):
                raise RuntimeError(f"Organizer disagrees for {path.name}")
            signature = (
                result.solution,
                result.objective,
                stats.candidates_generated,
                stats.accepted,
                stats.improved,
                stats.repair_operator_iterations,
                stats.destroy_operator_iterations,
            )
            if reference is None:
                reference = signature
            elif signature != reference:
                raise RuntimeError(f"Results or work counters differ for {path.name}")
            moves = json.dumps(result.solution, sort_keys=True, separators=(",", ":")).encode()
            rows.append(
                {
                    "case": path.stem,
                    "trial": trial,
                    "workers": workers,
                    "iterations": stats.iterations,
                    "tables": stats.nfp_tables_built,
                    "slab_seconds": f"{stats.slab_creation_seconds:.9f}",
                    "nfp_seconds": f"{stats.nfp_seconds:.9f}",
                    "initial_seconds": f"{stats.initial_seconds:.9f}",
                    "search_seconds": f"{stats.alns_seconds:.9f}",
                    "solve_seconds": f"{elapsed:.9f}",
                    "objective": f"{objective:.0f}",
                    "candidates": stats.candidates_generated,
                    "accepted": stats.accepted,
                    "improvements": stats.improved,
                    "solution_sha256": hashlib.sha256(moves).hexdigest(),
                }
            )
            print(
                f"{path.stem} trial {trial}, workers={workers}, {elapsed:.3f}s, "
                f"objective {objective:,.0f}, verified",
                flush=True,
            )
    return rows


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cases", nargs="+", type=int, choices=range(1, 9), default=range(1, 9))
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--output", type=Path, default=ROOT / "output" / "solve-times.csv")
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("--repeats must be positive")
    paths = [ROOT / "stage2_test_problems" / f"prob_{i}.json" for i in args.cases]
    if not all(p.is_file() for p in paths) or not (ROOT / "ogc2026/baseline/utils.py").is_file():
        parser.error("Run 'make build data' first")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="") as out:
        for i, path in enumerate(paths):
            rows = measure(path, args.repeats)
            writer = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
            if i == 0:
                writer.writeheader()
            writer.writerows(rows)
            out.flush()


if __name__ == "__main__":
    main()

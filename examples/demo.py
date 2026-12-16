"""Solve a shipyard instance and export ordered operations and placements."""

from __future__ import annotations

import argparse
import csv
import json
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import Instance, SolverParams, solve  # noqa: E402
from src.solution.validation import serialize_feasible_solution  # noqa: E402


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("instance", type=Path, nargs="?", default=ROOT / "examples" / "harbor.json")
    parser.add_argument("--iterations", type=int, default=250, help="ALNS iterations (default 250)")
    parser.add_argument("--check", action="store_true", help="Also use the official checker")
    args = parser.parse_args()
    if args.iterations < 0:
        parser.error("--iterations must be nonnegative")
    if args.check and not (ROOT / "ogc2026" / "baseline" / "utils.py").is_file():
        parser.error("Run 'make data' to install the official checker first.")
    data = json.loads(args.instance.read_text(encoding="utf-8"))
    instance = Instance.from_dict(data)
    params = SolverParams(
        max_alns_iterations=args.iterations, seed=2026, nfp_threads=1, repair_threads=1
    )
    result = solve(instance, params)
    if result.stats.feasibility_fallbacks:
        raise RuntimeError("The native result required a serial fallback. Check the solver logs.")
    if serialize_feasible_solution(instance, result.placements) != result.solution:
        raise RuntimeError("Serialized operations do not match the verified placements")
    if args.check:
        from utils import check_feasibility

        check = check_feasibility(data, result.solution)
        if not check["feasible"] or not math.isclose(
            check["objective"], result.objective.objective
        ):
            raise RuntimeError(f"Organizer checker disagrees: {check}")
        print("Organizer check passed")
    output = ROOT / "output"
    output.mkdir(exist_ok=True)
    (output / "solution.json").write_text(
        json.dumps(result.solution, indent=2) + "\n", encoding="utf-8"
    )
    with (output / "placements.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["block_id", "bay_id", "orient_idx", "x", "y", "entry", "exit"])
        writer.writerows(p.as_key() for p in result.placements)
    print(
        f"{instance.name} | {len(result.placements)} blocks | {result.stats.iterations} iterations"
    )
    print(f"Objective: {result.stats.alns_start_objective:g} -> {result.objective.objective:g}")
    print("Verified schedule. See output/solution.json and output/placements.csv.")


if __name__ == "__main__":
    main()

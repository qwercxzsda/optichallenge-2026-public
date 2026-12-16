"""Compare the organizer's greedy solver with our eight-start constructor and ALNS."""

from __future__ import annotations

import argparse
import csv
import hashlib
import io
import json
import math
import multiprocessing
import sys
import time
from concurrent.futures import ProcessPoolExecutor, as_completed
from contextlib import redirect_stdout
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import ScheduleCompressionMode, SolverParams, solve  # noqa: E402

ITERATIONS = 2000
METHODS = ("starter", "construction", "search")
type Row = dict[str, str | int]


def one_case(case: int | None, *, verbose: bool = False) -> list[Row]:
    from baseline_greedy import greedyalgorithm
    from utils import check_feasibility

    name = f"F{case}" if case is not None else "harbor_16"
    path = (
        ROOT / "stage2_test_problems" / f"prob_{case}.json"
        if case is not None
        else ROOT / "examples/harbor.json"
    )
    source = path.read_bytes()
    rows: list[Row] = []
    for method in METHODS:
        problem = json.loads(source)
        iterations = ITERATIONS if method == "search" else 0
        params = SolverParams(
            nfp_threads=1,
            repair_threads=1,
            seed=2026,
            max_alns_iterations=iterations,
            repair_noise_weight=10.0,
            schedule_compression=ScheduleCompressionMode.FINAL_ONLY,
        )
        # Compare time to finish, without letting a deadline cut off the starter's repair.
        print(f"{name} {method} started", flush=True)
        result = None
        log = sys.stdout if verbose else io.StringIO()
        with redirect_stdout(log):
            start = time.perf_counter()
            cpu = time.process_time()
            if method == "starter":
                solution = greedyalgorithm(problem, timelimit=math.inf)
            else:
                result = solve(problem, params)
                solution = result.solution
            cpu = time.process_time() - cpu
            elapsed = time.perf_counter() - start
        # Recheck all methods against fresh inputs outside the timed call.
        checked = check_feasibility(json.loads(source), solution)
        if not checked["feasible"]:
            raise RuntimeError(f"{name} {method}: {checked['violations'][:2]}")
        if result is not None and (
            result.stats.iterations != iterations
            or result.stats.initial_solutions != 8
            or result.stats.feasibility_fallbacks
            or not math.isclose(checked["objective"], result.objective.objective)
        ):
            raise RuntimeError(f"{name} {method}: unexpected workload or objective")
        exits = {
            int(op["block_id"]): int(day)
            for day, ops in solution["operations"].items()
            for op in ops
            if op["type"] == "EXIT"
        }
        on_time = sum(exits[i] <= block["due_date"] for i, block in enumerate(problem["blocks"]))
        encoded = json.dumps(solution, separators=(",", ":"), sort_keys=True).encode()
        rows.append(
            {
                "case": name,
                "method": method,
                "blocks": len(problem["blocks"]),
                "iterations": iterations,
                "cpu_seconds": f"{cpu:.9f}",
                "wall_seconds": f"{elapsed:.9f}",
                "objective": round(checked["objective"]),
                "tardiness": round(checked["obj1"]),
                "imbalance": round(checked["obj2"]),
                "preference_loss": round(checked["obj3"]),
                "on_time": on_time,
                "solution_sha256": hashlib.sha256(encoded).hexdigest(),
            }
        )
        print(
            f"{name} {method} verified: {cpu:.3f} CPU seconds, "
            f"objective {checked['objective']:,.0f}, {on_time}/{len(exits)} on time",
            flush=True,
        )
    return rows


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    inputs = parser.add_mutually_exclusive_group()
    inputs.add_argument("--demo", action="store_true", help="Use the bundled 16-block example")
    inputs.add_argument("--cases", nargs="+", type=int, choices=range(1, 9), default=[3, 6])
    parser.add_argument(
        "--jobs",
        type=int,
        choices=(1, 2, 3),
        default=1,
        help="Concurrent independent cases. Each solve uses one worker.",
    )
    parser.add_argument("--output", type=Path)
    parser.add_argument("--verbose", action="store_true", help="Show the starter's progress log")
    args = parser.parse_args()
    if args.output is None:
        args.output = ROOT / "output" / ("baseline-demo.csv" if args.demo else "baseline.csv")
    baseline = ROOT / "ogc2026/baseline/baseline_greedy.py"
    if not baseline.is_file() or (not args.demo and not (ROOT / "stage2_test_problems").is_dir()):
        parser.error("Run 'make build data' first")
    if hashlib.sha256(baseline.read_bytes()).hexdigest() != (
        "e9cd8e3e473036a40c5dab20038006578f4af0fb301e392851d0058b81615f81"
    ):
        parser.error("The greedy baseline differs from the pinned starter kit")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with (
        ProcessPoolExecutor(
            max_workers=args.jobs,
            mp_context=multiprocessing.get_context("spawn"),
            max_tasks_per_child=1,
        ) as pool,
        args.output.open("w", encoding="utf-8", newline="") as out,
    ):
        cases = [None] if args.demo else args.cases
        jobs = [pool.submit(one_case, n, verbose=args.verbose) for n in cases]
        for i, completed in enumerate(as_completed(jobs)):
            rows = completed.result()
            writer = csv.DictWriter(out, fieldnames=list(rows[0]), lineterminator="\n")
            if i == 0:
                writer.writeheader()
            writer.writerows(rows)
            out.flush()


if __name__ == "__main__":
    main()

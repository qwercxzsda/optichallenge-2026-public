from __future__ import annotations

import json
import logging
import multiprocessing
import re
import sys
from collections.abc import Callable
from concurrent.futures import ProcessPoolExecutor, as_completed
from dataclasses import asdict
from pathlib import Path
from typing import Any

from src import Instance, SolverParams, solve
from src.core.objective import Objective, evaluate_objective
from utils import check_feasibility

logger = logging.getLogger(__name__)


def run_benchmarks(
    configs: list[tuple[str, SolverParams]],
    prob_files: list[Path],
    workers: int,
    log_level: str,
    row_callback: Callable[[dict[str, Any]], None] | None = None,
    log_dir: Path | None = None,
) -> list[dict[str, Any]]:
    jobs = [
        (config_name, params, prob_file)
        for config_name, params in configs
        for prob_file in prob_files
    ]
    if workers == 1 or len(jobs) <= 1:
        rows: list[dict[str, Any]] = []
        for config_name, params, prob_file in jobs:
            row = _run_benchmark_job(
                config_name,
                params,
                prob_file,
                log_level,
                _job_log_file(log_dir, config_name, prob_file),
            )
            rows.append(row)
            if row_callback is not None:
                row_callback(row)
                sys.stdout.flush()
        return rows

    rows = []
    spawn_context = multiprocessing.get_context("spawn")
    # Native jobs create large caches and repeatedly enter OpenMP regions. Give every job a fresh
    # process so neither allocator nor OpenMP runtime state is retained across jobs.
    with ProcessPoolExecutor(
        max_workers=workers,
        mp_context=spawn_context,
        max_tasks_per_child=1,
    ) as executor:
        futures = [
            executor.submit(
                _run_benchmark_job,
                config_name,
                params,
                prob_file,
                log_level,
                _job_log_file(log_dir, config_name, prob_file),
            )
            for config_name, params, prob_file in jobs
        ]
        for future in as_completed(futures):
            row = future.result()
            rows.append(row)
            if row_callback is not None:
                row_callback(row)
                sys.stdout.flush()

    order = {
        (config_name, prob_file.name): index
        for index, (config_name, _params, prob_file) in enumerate(jobs)
    }
    return sorted(rows, key=lambda row: order[(row["config"], row["problem"])])


def _run_benchmark_job(
    config_name: str,
    params: SolverParams,
    prob_file: Path,
    log_level: str,
    log_file: Path | None = None,
) -> dict[str, Any]:
    _configure_job_logging(log_level, log_file)
    logger.info(
        "Benchmark job start: config=%s problem=%s params=%s log_file=%s",
        config_name,
        prob_file,
        asdict(params),
        log_file,
    )
    with prob_file.open("r", encoding="utf-8") as file:
        prob_info = json.load(file)
    instance = Instance.from_dict(prob_info)
    try:
        result = solve(instance, params)
    except Exception:
        logger.exception("Benchmark job failed: config=%s problem=%s", config_name, prob_file)
        raise
    validation = check_feasibility(prob_info, result.solution)
    if validation["feasible"]:
        official_objective = Objective(
            objective=float(validation["objective"]),
            obj1=float(validation["obj1"]),
            obj2=float(validation["obj2"]),
            obj3=float(validation["obj3"]),
        )
    else:
        official_objective = evaluate_objective(instance, result.placements)
    row = {
        "config": config_name,
        "problem": prob_file.name,
        "problem_stem": prob_file.stem,
        "feasible": validation["feasible"],
        "stage": validation["stage"],
        "violations": validation["violations"][:5],
        "objective": official_objective.objective,
        "obj1": official_objective.obj1,
        "obj2": official_objective.obj2,
        "obj3": official_objective.obj3,
        "solver_objective": result.objective.objective,
        "solver_obj1": result.objective.obj1,
        "solver_obj2": result.objective.obj2,
        "solver_obj3": result.objective.obj3,
        "elapsed_seconds": result.elapsed_seconds,
        "log_file": str(log_file) if log_file is not None else None,
        "nfp_slab_scale_power": params.nfp_slab_scale_power,
        **result.stats.as_dict(),
    }
    logger.info(
        "Benchmark job complete: feasible=%s objective=%.3f elapsed=%.6fs",
        row["feasible"],
        row["objective"],
        row["elapsed_seconds"],
    )
    logger.info("Benchmark stats: %s", result.stats.as_dict())
    logger.info("Official validation: %s", validation)
    for handler in logging.getLogger().handlers:
        handler.flush()
    return row


def _job_log_file(log_dir: Path | None, config_name: str, prob_file: Path) -> Path | None:
    if log_dir is None:
        return None
    safe_config = re.sub(r"[^A-Za-z0-9_.-]+", "_", config_name)
    return log_dir / f"{safe_config}__{prob_file.stem}.log"


def _configure_job_logging(log_level: str, log_file: Path | None) -> None:
    formatter = logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s")
    console = logging.StreamHandler()
    console.setLevel(getattr(logging, log_level))
    console.setFormatter(formatter)
    handlers: list[logging.Handler] = [console]

    if log_file is not None:
        log_file.parent.mkdir(parents=True, exist_ok=True)
        full_log = logging.FileHandler(log_file, mode="w", encoding="utf-8")
        full_log.setLevel(logging.DEBUG)
        full_log.setFormatter(formatter)
        handlers.append(full_log)

    logging.basicConfig(
        level=logging.DEBUG if log_file is not None else getattr(logging, log_level),
        handlers=handlers,
        force=True,
    )


def print_row(row: dict[str, Any]) -> None:
    feasible = "yes" if row["feasible"] else f"no:{row['stage']}"
    print(
        f"{row['config']:<13} {row['problem_stem']:<14} {feasible:<5} "
        f"{row['objective']:11.1f} {row['obj1']:8.1f} "
        f"{row['obj2']:7.1f} {row['obj3']:7.1f} "
        f"{row['elapsed_seconds']:8.2f} {row['iterations']:5d} "
        f"{row['alns_seconds_per_iteration']:7.3f} "
        f"{row['alns_improvement_per_iteration']:9.1f} "
        f"{row['accepted']:7d} {row['accepted_worse']:5d} {row['masks_built']:6d} "
        f"{row['nfp_seconds']:6.2f} {row['nfp_tables_built']:8d} "
        f"{row['forced_placements']:7d}"
    )
    print(
        "  steps: "
        f"slab={row['slab_creation_seconds']:.3f}s "
        f"nfp={row['nfp_seconds']:.3f}s/{row['nfp_tables_built']}tables "
        f"initial={row['initial_seconds']:.3f}s/"
        f"{row['initial_solutions']}[{row['initial_operator']}] "
        f"phi(inclusive)={row['phi_seconds']:.3f}s "
        f"feasibility={row['feasibility_seconds']:.3f}s "
        f"bbox_scores={row['bounding_box_scores_computed']}"
    )
    print(
        "  temporal: "
        f"dense={row.get('temporal_dense_schedules', 0)} "
        f"sparse_fallback={row.get('temporal_sparse_fallback_schedules', 0)} "
        f"wide_horizon_fallback={row.get('temporal_wide_horizon_fallback_schedules', 0)}"
    )
    if row["destroy_operator_names"]:
        destroy_rank = sorted(
            zip(
                row["destroy_operator_final_weights"],
                row["destroy_operator_names"],
                row["destroy_operator_removal_counts"],
                strict=True,
            ),
            reverse=True,
        )[:3]
        print(
            "  destroy: "
            + ", ".join(f"{name}[q={count},w={weight:.2f}]" for weight, name, count in destroy_rank)
        )
    if row["repair_operator_names"]:
        repair_rank = sorted(
            zip(
                row["repair_operator_final_weights"],
                row["repair_operator_names"],
                row["repair_operator_improvements"],
                strict=True,
            ),
            reverse=True,
        )[:3]
        print(
            "  repair : "
            + ", ".join(
                f"{name}[w={weight:.2f},best={improvements}]"
                for weight, name, improvements in repair_rank
            )
        )
    if not row["feasible"]:
        for violation in row["violations"]:
            print(f"  violation: {violation}")

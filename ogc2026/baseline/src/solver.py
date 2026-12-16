from __future__ import annotations

import logging
import time
from dataclasses import dataclass
from typing import Any

from src.core.config import SolverParams
from src.core.objective import Objective, evaluate_objective
from src.core.placement import Placement
from src.core.problem import Instance
from src.core.stats import SolverStats
from src.native.solver import NativeProblem
from src.solution.finalization import finalize_solution
from src.solution.serialization import Solution

logger = logging.getLogger(__name__)


@dataclass(frozen=True, slots=True)
class SolveResult:
    placements: tuple[Placement, ...]
    solution: Solution
    objective: Objective
    elapsed_seconds: float
    stats: SolverStats


def solve(
    prob_info: dict[str, Any] | Instance,
    params: SolverParams | None = None,
) -> SolveResult:
    """Run Python preprocessing, native search, and independent validation/output."""

    params = params or SolverParams()
    instance = prob_info if isinstance(prob_info, Instance) else Instance.from_dict(prob_info)
    start = time.perf_counter()
    stats = SolverStats()
    alns_limit_description = (
        f"{params.max_alns_iterations} iterations"
        if params.max_alns_iterations is not None
        else f"{params.alns_timelimit:.2f}s"
    )
    logger.info(
        "Solving %s: blocks=%d bays=%d alns_limit=%s seed=%d",
        instance.name,
        instance.num_blocks,
        instance.num_bays,
        alns_limit_description,
        params.seed,
    )

    native_problem = NativeProblem(instance, params, stats)
    preprocessing_elapsed = time.perf_counter() - start
    # Fixed-iteration mode is deterministic and therefore ignores elapsed preprocessing time.
    # Wall-clock mode gives native ALNS only the budget left after Python slab construction.
    remaining_alns_seconds = (
        params.alns_timelimit
        if params.max_alns_iterations is not None
        else max(0.0, params.alns_timelimit - preprocessing_elapsed)
    )
    native_result = native_problem.solve(
        params,
        stats,
        alns_time_budget_seconds=remaining_alns_seconds,
    )
    logger.info(
        "Initial solution: objective=%.1f obj1=%.1f obj2=%.1f obj3=%.1f time=%.3fs",
        native_result.initial_objective.objective,
        native_result.initial_objective.obj1,
        native_result.initial_objective.obj2,
        native_result.initial_objective.obj3,
        stats.initial_seconds,
    )
    selected_placements = tuple(
        sorted(native_result.placements, key=lambda placement: placement.block_id)
    )
    feasibility_start = time.perf_counter()
    finalized_solution = finalize_solution(instance, selected_placements)
    stats.feasibility_seconds = time.perf_counter() - feasibility_start
    final_placements = finalized_solution.placements
    if finalized_solution.validation_error is not None:
        logger.error(
            "Exact final feasibility check failed; using serial fallback: %s",
            finalized_solution.validation_error,
        )
        stats.feasibility_fallbacks += 1
    final_objective = evaluate_objective(instance, final_placements)
    elapsed_seconds = time.perf_counter() - start

    logger.info(
        "Timing breakdown: slab_creation=%.6fs "
        "nfp=%.6fs initial_solution=%.6fs "
        "phi=%.6fs alns=%.6fs feasibility=%.6fs",
        stats.slab_creation_seconds,
        stats.nfp_seconds,
        stats.initial_seconds,
        stats.phi_seconds,
        stats.alns_seconds,
        stats.feasibility_seconds,
    )
    logger.info(
        "Temporal schedules: dense=%d sparse_fallback=%d wide_horizon_fallback=%d",
        stats.temporal_dense_schedules,
        stats.temporal_sparse_fallback_schedules,
        stats.temporal_wide_horizon_fallback_schedules,
    )
    logger.info(
        "Finished %s: objective=%.1f elapsed=%.3fs iterations=%d accepted=%d "
        "accepted_worse=%d improved=%d nfp_storage=%d",
        instance.name,
        final_objective.objective,
        elapsed_seconds,
        stats.iterations,
        stats.accepted,
        stats.accepted_worse,
        stats.improved,
        native_result.nfp_storage_bytes,
    )
    return SolveResult(
        placements=final_placements,
        solution=finalized_solution.solution,
        objective=final_objective,
        elapsed_seconds=elapsed_seconds,
        stats=stats,
    )

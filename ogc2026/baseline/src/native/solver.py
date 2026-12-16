from __future__ import annotations

import time
from dataclasses import dataclass
from importlib import import_module
from types import ModuleType
from typing import Any

from src.core.config import SolverParams
from src.core.objective import Objective
from src.core.placement import Placement
from src.core.problem import Instance
from src.core.stats import SolverStats
from src.geometry.slabs import build_raw_slab_orientations
from src.native.payload import (
    instance_to_native_payload,
    objective_from_native_payload,
    placements_from_native_array,
    slab_orientations_to_native_payload,
    solver_params_to_native_payload,
    update_stats_from_native_payload,
)


@dataclass(frozen=True, slots=True)
class NativeSolveResult:
    """Decoded result returned by one native solve."""

    placements: tuple[Placement, ...]
    objective: Objective
    initial_objective: Objective
    nfp_storage_bytes: int


class NativeProblem:
    """Own one immutable native problem and expose the production solve operation."""

    def __init__(
        self,
        instance: Instance,
        params: SolverParams,
        stats: SolverStats | None = None,
    ) -> None:
        start = time.perf_counter()
        raw_slabs = build_raw_slab_orientations(
            instance,
            scale_power=params.nfp_slab_scale_power,
            batch_size=params.slab_batch_size,
            workers=params.nfp_threads,
        )
        self._native_problem: Any = load_native_extension().SolverProblem(
            instance_to_native_payload(instance),
            slab_orientations_to_native_payload(raw_slabs),
            raw_slabs.scale,
        )
        if stats is not None:
            stats.slab_creation_seconds += time.perf_counter() - start

    def solve(
        self,
        params: SolverParams,
        stats: SolverStats,
        *,
        alns_time_budget_seconds: float,
    ) -> NativeSolveResult:
        native_payload = self._native_problem.solve(
            solver_params_to_native_payload(params, alns_time_budget_seconds)
        )
        update_stats_from_native_payload(stats, native_payload["stats"])
        return NativeSolveResult(
            placements=placements_from_native_array(native_payload["placements"]),
            objective=objective_from_native_payload(native_payload["objective"]),
            initial_objective=objective_from_native_payload(native_payload["initial_objective"]),
            nfp_storage_bytes=int(native_payload["nfp_storage_bytes"]),
        )


def load_native_extension() -> ModuleType:
    """Import the compiled extension with one actionable failure message."""

    try:
        return import_module("src.native._solver_cpp")
    except ImportError as error:
        raise RuntimeError("C++ solver extension is not built; see src/native/README.md") from error

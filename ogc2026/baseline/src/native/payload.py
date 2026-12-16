from __future__ import annotations

from collections.abc import Sequence
from dataclasses import fields
from typing import Any

import numpy as np

from src.core.config import SolverParams
from src.core.objective import Objective
from src.core.placement import Placement
from src.core.problem import Instance
from src.core.stats import SolverStats
from src.geometry.slabs import RawSlabBuildResult, RawSlabLayer

_FLOAT_TUPLE_STAT_FIELDS = frozenset(
    {
        "destroy_operator_repair_seconds",
        "destroy_operator_rewards",
        "destroy_operator_final_weights",
        "repair_operator_seconds",
        "repair_operator_rewards",
        "repair_operator_final_weights",
    }
)
_INT_TUPLE_STAT_FIELDS = frozenset(
    {
        "destroy_operator_iterations",
        "destroy_operator_removal_counts",
        "repair_operator_iterations",
        "repair_operator_improvements",
    }
)
_STRING_TUPLE_STAT_FIELDS = frozenset({"destroy_operator_names", "repair_operator_names"})


def placements_to_native_array(placements: Sequence[Placement]) -> np.ndarray:
    """Pack placements as native rows: block, bay, orientation, x, y, entry, exit."""

    return np.asarray(
        [placement.as_key() for placement in placements],
        dtype=np.int32,
    ).reshape((-1, 7))


def placements_from_native_array(values: object) -> tuple[Placement, ...]:
    """Unpack native seven-column placement rows."""

    rows = np.asarray(values, dtype=np.int32).reshape((-1, 7))
    return tuple(Placement(*(int(value) for value in row)) for row in rows)


def instance_to_native_payload(instance: Instance) -> dict[str, Any]:
    return {
        "bays": np.asarray(
            [(bay.width, bay.height) for bay in instance.bays],
            dtype=np.int32,
        ),
        "bay_area_weights": np.ascontiguousarray(instance.bay_area_weights, dtype=np.float64),
        "weights": np.asarray(instance.weights, dtype=np.float64),
        "blocks": [
            {
                "release_time": block.release_time,
                "due_date": block.due_date,
                "processing_time": block.processing_time,
                "duration": block.duration,
                "workload": block.workload,
                "bay_preferences": np.ascontiguousarray(
                    block.bay_preferences,
                    dtype=np.float64,
                ),
            }
            for block in instance.blocks
        ],
    }


def solver_params_to_native_payload(
    params: SolverParams,
    alns_time_budget_seconds: float,
) -> dict[str, object]:
    return {
        # Payload keys are the Python/C++ boundary contract and intentionally retain the tuning
        # names used by the README and benchmark grids.
        "alns_timelimit": max(0.0, float(alns_time_budget_seconds)),
        "max_alns_iterations": params.max_alns_iterations,
        "seed": params.seed,
        "min_destroy": params.min_destroy,
        "max_destroy": params.max_destroy,
        "phi_num": params.phi_num,
        "event_mode": int(params.event_mode),
        "kappa_mode": params.kappa_mode,
        "nfp_threads": params.nfp_threads,
        "repair_threads": params.repair_threads,
        "initial_portfolio": params.initial_portfolio,
        "schedule_compression": str(params.schedule_compression),
        "ranked_zero_wait_repair_order": params.ranked_zero_wait_repair_order,
        "include_long_full_bbox_repair": params.include_long_full_bbox_repair,
        "include_global_preference_destroy": params.include_global_preference_destroy,
        "include_target_bay_blocker_destroy": params.include_target_bay_blocker_destroy,
        "destroy_profile": params.destroy_profile,
        "objective_weight": params.objective_weight,
        "slack_weight": params.slack_weight,
        "compactness_weight": params.compactness_weight,
        "bbox_growth_scale": params.bbox_growth_scale,
        "block_area_scale": params.block_area_scale,
        "repair_noise_weight": params.repair_noise_weight,
        "temperature_fraction": params.temperature_fraction,
        "cooling": params.cooling,
        "update_interval": params.update_interval,
        "smoothing": params.smoothing,
        "operator_reaction": params.operator_reaction,
        "repair_reaction": (
            params.operator_reaction if params.repair_reaction is None else params.repair_reaction
        ),
        "reward_best": params.reward_best,
        "reward_improving": params.reward_improving,
        "reward_equal": params.reward_equal,
        "reward_worse": params.reward_worse,
    }


def slab_orientations_to_native_payload(slabs: RawSlabBuildResult) -> list[dict[str, Any]]:
    return [
        {
            "block_id": orientation.block_id,
            "orient_idx": orientation.orient_idx,
            "bbox": np.asarray(orientation.bbox, dtype=np.float64),
            "layers": [_slab_layer_to_native_payload(layer) for layer in orientation.layers],
        }
        for orientation in slabs.orientations
    ]


def _slab_layer_to_native_payload(layer: RawSlabLayer) -> dict[str, Any]:
    return {
        "slab_y": np.ascontiguousarray(layer.slab_y, dtype=np.int64),
        "x0": np.ascontiguousarray(layer.x0, dtype=np.float64),
        "x1": np.ascontiguousarray(layer.x1, dtype=np.float64),
    }


def objective_from_native_payload(payload: dict[str, Any]) -> Objective:
    return Objective(
        objective=float(payload["objective"]),
        obj1=float(payload["obj1"]),
        obj2=float(payload["obj2"]),
        obj3=float(payload["obj3"]),
    )


def update_stats_from_native_payload(stats: SolverStats, payload: dict[str, Any]) -> None:
    """Validate and normalize native statistics into the Python diagnostics object."""

    known = {field.name for field in fields(stats)}
    unknown = payload.keys() - known
    if unknown:
        raise ValueError(f"native solver returned unknown statistics: {sorted(unknown)}")
    for name, value in payload.items():
        if name in _FLOAT_TUPLE_STAT_FIELDS:
            value = tuple(float(item) for item in value)
        elif name in _INT_TUPLE_STAT_FIELDS:
            value = tuple(int(item) for item in value)
        elif name in _STRING_TUPLE_STAT_FIELDS:
            value = tuple(str(item) for item in value)
        setattr(stats, name, value)

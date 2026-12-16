from __future__ import annotations

import math
from dataclasses import dataclass

import numpy as np

from src.core.placement import Placement
from src.core.problem import Instance


@dataclass(slots=True)
class Objective:
    """Competition objective and the README components ``obj1``, ``obj2``, and ``obj3``."""

    objective: float
    obj1: float
    obj2: float
    obj3: float


def _unfloored_workload_imbalance(instance: Instance, bay_workloads: np.ndarray) -> float:
    if instance.num_bays < 2:
        return 0.0
    normalized_workloads = instance.bay_area_weights * bay_workloads
    return float(np.max(normalized_workloads) - np.min(normalized_workloads))


def workload_imbalance(instance: Instance, bay_workloads: np.ndarray) -> float:
    return float(math.floor(_unfloored_workload_imbalance(instance, bay_workloads)))


def evaluate_objective(
    instance: Instance,
    placements: list[Placement] | tuple[Placement, ...],
) -> Objective:
    obj1 = 0.0
    obj3 = 0.0
    bay_workloads = np.zeros(instance.num_bays, dtype=np.float64)

    for placement in placements:
        block = instance.blocks[placement.block_id]
        obj1 += max(0.0, float(placement.exit - block.due_date))
        bay_workloads[placement.bay_id] += block.workload
        obj3 += block.max_preference - float(block.bay_preferences[placement.bay_id])

    obj2 = workload_imbalance(instance, bay_workloads)
    tardiness_weight, imbalance_weight, preference_weight = instance.weights
    total = tardiness_weight * obj1 + imbalance_weight * obj2 + preference_weight * obj3
    return Objective(objective=total, obj1=obj1, obj2=obj2, obj3=obj3)

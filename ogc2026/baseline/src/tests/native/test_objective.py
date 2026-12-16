from __future__ import annotations

import math
import random
import unittest
from typing import Any

from src import Instance, Placement, SolverParams
from src.core.objective import Objective, evaluate_objective
from src.native.testing import NativeTestProblem


def _rectangle_block(
    block_id: int,
    bay_count: int,
    *,
    workload: float,
) -> dict[str, Any]:
    return {
        "release_time": block_id % 4,
        "due_date": 3 + block_id % 9,
        "processing_time": block_id % 5,
        "workload": workload,
        "bay_preferences": [
            float((17 * block_id + 11 * bay_id) % 23) / 2.0 for bay_id in range(bay_count)
        ],
        "shape": [
            {
                "orientation": 0,
                "layers": [[[0.0, 0.0], [1.0, 0.0], [1.0, 1.0], [0.0, 1.0]]],
            }
        ],
    }


def _objective_problem() -> dict[str, Any]:
    bays = [
        {"width": 7, "height": 11},
        {"width": 13, "height": 5},
        {"width": 4, "height": 19},
        {"width": 17, "height": 9},
    ]
    return {
        "name": "objective_differential",
        "bays": bays,
        "weights": {"w1": 1.25, "w2": 2.5, "w3": 0.75},
        "blocks": [
            _rectangle_block(block_id, len(bays), workload=(block_id % 7 + 1) / 4.0)
            for block_id in range(18)
        ],
    }


def _reference_objective(instance: Instance, placements: list[Placement]) -> Objective:
    """Direct transcription of the README equations, independent of either evaluator."""

    obj1 = 0.0
    obj3 = 0.0
    workloads = [0.0] * instance.num_bays
    for placement in placements:
        block = instance.blocks[placement.block_id]
        obj1 += max(0.0, float(placement.exit - block.due_date))
        workloads[placement.bay_id] += block.workload
        obj3 += block.max_preference - float(block.bay_preferences[placement.bay_id])

    if instance.num_bays < 2:
        obj2 = 0.0
    else:
        normalized = [
            float(instance.bay_area_weights[bay_id]) * workload
            for bay_id, workload in enumerate(workloads)
        ]
        obj2 = float(math.floor(max(normalized) - min(normalized)))
    w1, w2, w3 = instance.weights
    return Objective(w1 * obj1 + w2 * obj2 + w3 * obj3, obj1, obj2, obj3)


class NativeObjectiveTests(unittest.TestCase):
    def test_generated_placement_sets_match_readme_and_python_objectives(self) -> None:
        instance = Instance.from_dict(_objective_problem())
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1),
        )
        random_source = random.Random(20260812)

        for case_index in range(160):
            placements = []
            for _ in range(random_source.randrange(0, 36)):
                block_id = random_source.randrange(instance.num_blocks)
                entry = random_source.randrange(0, 18)
                placements.append(
                    Placement(
                        block_id,
                        random_source.randrange(instance.num_bays),
                        0,
                        0,
                        0,
                        entry,
                        entry + random_source.randrange(1, 10),
                    )
                )

            expected = _reference_objective(instance, placements)
            with self.subTest(case_index=case_index, placement_count=len(placements)):
                self.assertEqual(evaluate_objective(instance, placements), expected)
                self.assertEqual(native.evaluate_objective(placements), expected)

            # The equation is a set sum.  Exact quarter/half-valued inputs make this a strict
            # permutation-invariance check rather than a tolerance-based floating-point check.
            random_source.shuffle(placements)
            self.assertEqual(native.evaluate_objective(placements), expected)

    def test_workload_imbalance_is_floored_only_after_normalization(self) -> None:
        problem = {
            "name": "objective_floor_boundary",
            "bays": [{"width": 4, "height": 4}, {"width": 4, "height": 4}],
            "weights": {"w1": 0, "w2": 1, "w3": 0},
            "blocks": [
                _rectangle_block(0, 2, workload=0.999999),
                _rectangle_block(1, 2, workload=1.000001),
            ],
        }
        instance = Instance.from_dict(problem)
        native = NativeTestProblem(instance, SolverParams(max_alns_iterations=0, nfp_threads=1))
        below = [Placement(0, 0, 0, 0, 0, 0, 1)]
        above = [Placement(1, 0, 0, 0, 0, 0, 1)]

        self.assertEqual(native.evaluate_objective(below).obj2, 0.0)
        self.assertEqual(native.evaluate_objective(above).obj2, 1.0)
        self.assertEqual(native.evaluate_objective(below), evaluate_objective(instance, below))
        self.assertEqual(native.evaluate_objective(above), evaluate_objective(instance, above))

    def test_single_bay_has_zero_imbalance_for_every_workload(self) -> None:
        problem = {
            "name": "single_bay_objective",
            "bays": [{"width": 4, "height": 4}],
            "weights": {"w1": 0, "w2": 1, "w3": 0},
            "blocks": [_rectangle_block(0, 1, workload=123456.75)],
        }
        instance = Instance.from_dict(problem)
        native = NativeTestProblem(instance, SolverParams(max_alns_iterations=0, nfp_threads=1))
        placements = [Placement(0, 0, 0, 0, 0, 0, 1)] * 5

        self.assertEqual(native.evaluate_objective(placements).obj2, 0.0)
        self.assertEqual(
            native.evaluate_objective(placements),
            evaluate_objective(instance, placements),
        )


if __name__ == "__main__":
    unittest.main()

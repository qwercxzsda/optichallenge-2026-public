from __future__ import annotations

import unittest
from itertools import pairwise

from utils import check_feasibility

from src import Instance, Placement
from src.solution.finalization import serial_fallback_placements
from src.solution.validation import ExactFeasibilityError, serialize_feasible_solution
from src.tests.fixtures import cycle_crane_problem, p40_numerical_contact_problem, tiny_problem


class ExactFeasibilityTests(unittest.TestCase):
    def test_exit_precedes_entry_at_a_shared_half_open_boundary(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 2),
            Placement(1, 0, 0, 0, 0, 2, 4),
            Placement(2, 1, 0, 0, 0, 1, 4),
        )

        solution = serialize_feasible_solution(instance, placements)

        self.assertEqual(
            [
                (operation["type"], operation["block_id"])
                for operation in solution["operations"]["2"]
            ],
            [("EXIT", 0), ("ENTRY", 1)],
        )

    def test_touching_spatial_edges_are_feasible_during_temporal_overlap(self) -> None:
        problem = tiny_problem()
        instance = Instance.from_dict(problem)
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 2),
            Placement(1, 0, 0, 2, 0, 0, 2),
            Placement(2, 1, 0, 0, 0, 1, 4),
        )

        solution = serialize_feasible_solution(instance, placements)
        validation = check_feasibility(problem, solution)

        self.assertTrue(validation["feasible"], validation["violations"])

    def test_same_time_crane_dependencies_order_entry_and_exit_in_opposite_directions(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 2),
            Placement(1, 0, 0, 1, 0, 0, 2),
            Placement(2, 0, 0, 8, 0, 0, 2),
        )

        solution = serialize_feasible_solution(instance, placements)
        entry_ids = [int(operation["block_id"]) for operation in solution["operations"]["0"]]
        exit_ids = [int(operation["block_id"]) for operation in solution["operations"]["2"]]

        self.assertLess(entry_ids.index(0), entry_ids.index(1))
        self.assertLess(exit_ids.index(1), exit_ids.index(0))

    def test_zero_processing_time_still_requires_one_tick_of_occupancy(self) -> None:
        problem = tiny_problem()
        problem["blocks"][0]["processing_time"] = 0
        instance = Instance.from_dict(problem)
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 0),
            Placement(1, 1, 0, 0, 0, 0, 2),
            Placement(2, 0, 0, 0, 0, 2, 5),
        )

        with self.assertRaisesRegex(ExactFeasibilityError, "invalid occupancy window"):
            serialize_feasible_solution(instance, placements)

    def test_exact_check_rejects_an_overlapping_incumbent(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 2),
            Placement(1, 0, 0, 0, 0, 0, 2),
            Placement(2, 1, 0, 0, 0, 1, 4),
        )

        with self.assertRaisesRegex(ExactFeasibilityError, "spatially collide"):
            serialize_feasible_solution(instance, placements)

    def test_exact_check_rejects_a_same_time_crane_cycle(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        placements = (
            Placement(0, 0, 0, 1, 0, 0, 2),
            Placement(1, 0, 0, 2, 0, 0, 2),
            Placement(2, 0, 0, 3, 0, 0, 2),
        )

        with self.assertRaises(ExactFeasibilityError):
            serialize_feasible_solution(instance, placements)

    def test_exact_check_rejects_the_p40_numerical_contact(self) -> None:
        instance = Instance.from_dict(p40_numerical_contact_problem())
        placements = (
            Placement(0, 1, 2, 13, 16, 16, 27),
            Placement(1, 1, 0, 26, 0, 14, 23),
        )

        with self.assertRaisesRegex(ExactFeasibilityError, "spatially collide"):
            serialize_feasible_solution(instance, placements)

    def test_exact_check_accepts_occupancy_beyond_processing_time(self) -> None:
        problem = tiny_problem()
        instance = Instance.from_dict(problem)
        placements = (
            Placement(0, 0, 0, 0, 0, 0, 3),
            Placement(1, 1, 0, 0, 0, 0, 3),
            Placement(2, 0, 0, 0, 0, 3, 6),
        )

        solution = serialize_feasible_solution(instance, placements)
        validation = check_feasibility(problem, solution)

        self.assertTrue(validation["feasible"], validation["violations"])

    def test_serial_fallback_passes_official_feasibility(self) -> None:
        problem = tiny_problem()
        instance = Instance.from_dict(problem)
        placements = serial_fallback_placements(instance)
        solution = serialize_feasible_solution(instance, placements)

        validation = check_feasibility(problem, solution)
        self.assertTrue(validation["feasible"], validation["violations"])
        self.assertEqual(len(placements), instance.num_blocks)
        self.assertTrue(all(left.exit <= right.entry for left, right in pairwise(placements)))


if __name__ == "__main__":
    unittest.main()

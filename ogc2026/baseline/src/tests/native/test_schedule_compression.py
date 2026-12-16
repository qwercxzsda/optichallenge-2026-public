from __future__ import annotations

import random
import unittest
from collections.abc import Sequence
from itertools import pairwise
from typing import Any

from src import Instance, Placement, SolverParams
from src.core.objective import evaluate_objective
from src.native.testing import NativeTestProblem
from src.tests.fixtures import cycle_crane_problem


def _compression_problem() -> dict[str, Any]:
    processing_times = [0, 1, 2, 3, 5, 2, 4]
    release_times = [0, 4, 1, 7, 2, 5, 0]
    blocks = []
    for block_id, (processing_time, release_time) in enumerate(
        zip(processing_times, release_times, strict=True)
    ):
        blocks.append(
            {
                "release_time": release_time,
                "due_date": 8 + block_id,
                "processing_time": processing_time,
                "workload": block_id + 1,
                "bay_preferences": [100],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [[0.0, 0.0], [2.0, 0.0], [2.0, 2.0], [0.0, 2.0]],
                        ],
                    }
                ],
            }
        )
    return {
        "name": "schedule_compression_properties",
        "bays": [{"width": 4, "height": 4}],
        "weights": {"w1": 7, "w2": 3, "w3": 2},
        "blocks": blocks,
    }


def _placements_by_block(placements: Sequence[Placement]) -> dict[int, Placement]:
    return {placement.block_id: placement for placement in placements}


def _earliest_disjoint_schedule(
    instance: Instance,
    chronological_block_ids: Sequence[int],
) -> dict[int, tuple[int, int]]:
    expected: dict[int, tuple[int, int]] = {}
    previous_exit = 0
    for block_id in chronological_block_ids:
        block = instance.blocks[block_id]
        entry = max(block.release_time, previous_exit)
        exit_time = entry + block.duration
        expected[block_id] = (entry, exit_time)
        previous_exit = exit_time
    return expected


class NativeScheduleCompressionTests(unittest.TestCase):
    def test_generated_disjoint_schedules_compress_to_reference_earliest_times(self) -> None:
        instance = Instance.from_dict(_compression_problem())
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1, repair_threads=1),
        )
        random_source = random.Random(0xC0A1)

        for case_index in range(16):
            chronological_block_ids = list(range(instance.num_blocks))
            random_source.shuffle(chronological_block_ids)
            placements = []
            previous_exit = 0
            for block_id in chronological_block_ids:
                block = instance.blocks[block_id]
                entry = max(block.release_time, previous_exit) + random_source.randint(0, 4)
                exit_time = entry + block.duration
                placements.append(Placement(block_id, 0, 0, 0, 0, entry, exit_time))
                previous_exit = exit_time

            # Input order is deliberately unrelated to chronological order.
            random_source.shuffle(placements)
            objective_before = evaluate_objective(instance, placements).objective
            compressed = native.compress_schedule(placements)
            expected = _earliest_disjoint_schedule(instance, chronological_block_ids)
            compressed_by_block = _placements_by_block(compressed)

            with self.subTest(case=case_index, order=chronological_block_ids):
                self.assertEqual(
                    [placement.block_id for placement in compressed],
                    [placement.block_id for placement in placements],
                )
                self.assertEqual(
                    {
                        block_id: (placement.entry, placement.exit)
                        for block_id, placement in compressed_by_block.items()
                    },
                    expected,
                )
                self.assertEqual(
                    [placement.as_key()[:5] for placement in compressed],
                    [placement.as_key()[:5] for placement in placements],
                )
                self.assertLessEqual(
                    evaluate_objective(instance, compressed).objective,
                    objective_before,
                )
                self.assertEqual(native.compress_schedule(compressed), compressed)

                # Every spatially conflicting pair remains disjoint in the same order.
                for previous_id, next_id in pairwise(chronological_block_ids):
                    self.assertLessEqual(
                        compressed_by_block[previous_id].exit,
                        compressed_by_block[next_id].entry,
                    )

    def test_compression_is_independent_of_placement_storage_order(self) -> None:
        instance = Instance.from_dict(_compression_problem())
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1, repair_threads=1),
        )
        placements = tuple(
            Placement(block_id, 0, 0, 0, 0, 20 + 8 * block_id, 21 + 8 * block_id)
            for block_id in range(instance.num_blocks)
        )
        # Use the actual required duration instead of the one-tick constructor convenience above.
        placements = tuple(
            Placement(
                placement.block_id,
                placement.bay_id,
                placement.orient_idx,
                placement.x,
                placement.y,
                placement.entry,
                placement.entry + instance.blocks[placement.block_id].duration,
            )
            for placement in placements
        )

        forward = _placements_by_block(native.compress_schedule(placements))
        reverse = _placements_by_block(native.compress_schedule(tuple(reversed(placements))))

        self.assertEqual(forward, reverse)

    def test_directional_nesting_preserves_strict_entry_and_exit_order(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1, repair_threads=1),
        )
        self.assertEqual(native.nfp_relation_code(0, 0, 1, 0, 1, 0), 2)
        random_source = random.Random(0xAE57)

        for case_index in range(12):
            outer_entry = random_source.randint(8, 20)
            inner_entry = outer_entry + random_source.randint(1, 5)
            inner_exit = inner_entry + random_source.randint(2, 7)
            outer_exit = inner_exit + random_source.randint(1, 5)
            placements = (
                Placement(0, 0, 0, 0, 0, outer_entry, outer_exit),
                Placement(1, 0, 0, 1, 0, inner_entry, inner_exit),
                Placement(2, 0, 0, 8, 0, 30, 32),
            )

            compressed = _placements_by_block(native.compress_schedule(placements))
            with self.subTest(case=case_index):
                self.assertLess(compressed[0].entry, compressed[1].entry)
                self.assertLess(compressed[1].exit, compressed[0].exit)
                for placement in compressed.values():
                    block = instance.blocks[placement.block_id]
                    self.assertGreaterEqual(placement.entry, block.release_time)
                    self.assertGreaterEqual(placement.exit - placement.entry, block.duration)

    def test_rejects_incomplete_duplicate_and_spatially_infeasible_inputs(self) -> None:
        instance = Instance.from_dict(_compression_problem())
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1, repair_threads=1),
        )
        complete = [
            Placement(block_id, 0, 0, 0, 0, 4 * block_id, 4 * block_id + block.duration)
            for block_id, block in enumerate(instance.blocks)
        ]

        with self.assertRaisesRegex(ValueError, "one placement per block"):
            native.compress_schedule(complete[:-1])

        duplicate = [*complete[:-1], complete[0]]
        with self.assertRaisesRegex(ValueError, "invalid block IDs"):
            native.compress_schedule(duplicate)

        overlapping = [*complete]
        overlapping[1] = Placement(1, 0, 0, 0, 0, 0, instance.blocks[1].duration)
        with self.assertRaisesRegex(RuntimeError, "infeasible interacting incumbent"):
            native.compress_schedule(overlapping)


if __name__ == "__main__":
    unittest.main()

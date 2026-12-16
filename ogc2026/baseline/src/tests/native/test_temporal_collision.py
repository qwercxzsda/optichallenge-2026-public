from __future__ import annotations

import random
import unittest
from collections.abc import Sequence

import numpy as np
from numpy.typing import NDArray

from src import Instance, Placement, SolverParams
from src.native.testing import NativeTestProblem
from src.tests.fixtures import cycle_crane_problem, tiny_problem
from src.tests.native.temporal_oracle import collision_state, relation_is_forbidden


def _generated_placements() -> list[Placement]:
    random_source = random.Random(0xC0111DE)
    placements = []
    for source_index in range(14):
        entry = random_source.randint(-7, 13)
        placements.append(
            Placement(
                source_index % 2,
                0,
                0,
                random_source.randint(0, 9),
                random_source.randint(0, 2),
                entry,
                entry + random_source.randint(1, 9),
            )
        )
    return placements


def _relation_grids(
    native: NativeTestProblem,
    placements: Sequence[Placement],
    candidate_block_id: int,
    domain: tuple[int, int, int, int],
) -> NDArray[np.uint8]:
    x_lo, x_hi, y_lo, y_hi = domain
    relations = np.zeros(
        (len(placements), x_hi - x_lo + 1, y_hi - y_lo + 1),
        dtype=np.uint8,
    )
    for source_index, source in enumerate(placements):
        for x in range(x_lo, x_hi + 1):
            for y in range(y_lo, y_hi + 1):
                relations[source_index, x - x_lo, y - y_lo] = native.nfp_relation_code(
                    source.block_id,
                    source.orient_idx,
                    candidate_block_id,
                    0,
                    x - source.x,
                    y - source.y,
                )
    return relations


def _expected_masks(
    placements: Sequence[Placement],
    windows: Sequence[tuple[int, int]],
    relations: NDArray[np.uint8],
) -> NDArray[np.uint16]:
    expected = np.zeros((len(windows), *relations.shape[1:]), dtype=np.uint16)
    for window_index, (entry, exit_time) in enumerate(windows):
        for source_index, source in enumerate(placements):
            state = collision_state(source.entry, source.exit, entry, exit_time)
            for x_index in range(relations.shape[1]):
                for y_index in range(relations.shape[2]):
                    expected[window_index, x_index, y_index] += relation_is_forbidden(
                        int(relations[source_index, x_index, y_index]),
                        state,
                    )
    return expected


class TemporalCollisionReplayTests(unittest.TestCase):
    def test_touching_entry_and_exit_boundaries_do_not_overlap(self) -> None:
        native = NativeTestProblem(
            Instance.from_dict(tiny_problem()),
            SolverParams(max_alns_iterations=0, nfp_threads=1),
        )
        source = Placement(0, 0, 0, 0, 0, 10, 14)
        self.assertEqual(native.nfp_relation_code(0, 0, 1, 0, 0, 0), 3)

        windows = [(6, 10), (7, 11), (10, 14), (13, 17), (14, 18)]
        masks, domain = native.collision_masks([source], 1, 0, 0, windows)

        np.testing.assert_array_equal(masks[:, -domain[0], -domain[2]], [0, 1, 1, 1, 0])

    def test_replayed_events_match_independent_relation_oracle(self) -> None:
        native = NativeTestProblem(
            Instance.from_dict(cycle_crane_problem()),
            SolverParams(max_alns_iterations=0, nfp_slab_scale_power=3, nfp_threads=1),
        )
        placements = _generated_placements()

        # Dense ranges cross every state boundary; sparse tails exercise both schedule ends.
        for duration, entries in (
            (1, list(range(-12, 24))),
            (4, [-30, *range(-12, 24), 40]),
            (9, [-30, -11, -4, 0, 3, 8, 17, 40]),
        ):
            windows = [(entry, entry + duration) for entry in entries]
            masks, domain = native.collision_masks(placements, 2, 0, 0, windows)
            relations = _relation_grids(native, placements, 2, domain)

            with self.subTest(duration=duration):
                np.testing.assert_array_equal(
                    masks,
                    _expected_masks(placements, windows, relations),
                )


if __name__ == "__main__":
    unittest.main()

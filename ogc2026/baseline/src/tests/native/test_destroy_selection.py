from __future__ import annotations

import unittest
from typing import Any

from src import Instance, Placement, SolverParams
from src.native.solver import load_native_extension
from src.native.testing import DestroySelectionDebugResult, NativeTestProblem

_MIXED_WEIGHTS = (0.35, 0.05, 0.25, 0.20, 0.10, 0.05)
_ZERO_WEIGHTS = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0)


def _destroy_problem() -> dict[str, Any]:
    bays = [
        {"width": 18, "height": 10},
        {"width": 12, "height": 8},
        {"width": 20, "height": 6},
    ]
    blocks = []
    for block_id in range(15):
        width = 1 + block_id % 4
        height = 1 + block_id % 3
        blocks.append(
            {
                "release_time": (3 * block_id) % 11,
                "due_date": 6 + (7 * block_id) % 17,
                "processing_time": 1 + block_id % 6,
                "workload": float(1 + (5 * block_id) % 13),
                "bay_preferences": [
                    float((19 * block_id + 23 * bay_id) % 101) for bay_id in range(len(bays))
                ],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [
                                [0.0, 0.0],
                                [float(width), 0.0],
                                [float(width), float(height)],
                                [0.0, float(height)],
                            ]
                        ],
                    }
                ],
            }
        )
    return {
        "name": "destroy_selection",
        "bays": bays,
        "weights": {"w1": 13, "w2": 3, "w3": 7},
        "blocks": blocks,
    }


def _placements() -> tuple[Placement, ...]:
    return tuple(
        Placement(
            block_id,
            (2 * block_id + block_id // 4) % 3,
            0,
            (3 * block_id) % 9,
            block_id % 4,
            (5 * block_id) % 16,
            (5 * block_id) % 16 + 2 + block_id % 7,
        )
        for block_id in range(15)
    )


class NativeDestroySelectionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.native = NativeTestProblem(
            Instance.from_dict(_destroy_problem()),
            SolverParams(max_alns_iterations=0, nfp_threads=1),
        )
        cls.placements = _placements()

    def _select(
        self,
        criterion: int,
        *,
        destroy_count: int = 6,
        seed: int = 20260812,
        weights: tuple[float, float, float, float, float, float] = _ZERO_WEIGHTS,
        rank_bias_exponent: float = 0.0,
    ) -> DestroySelectionDebugResult:
        return self.native.select_destroy_block_ids(
            self.placements,
            criterion=criterion,
            destroy_count=destroy_count,
            seed=seed,
            weights=weights,
            rank_bias_exponent=rank_bias_exponent,
        )

    def test_each_destroy_criterion_preserves_selection_and_random_stream(self) -> None:
        # Criterion integer values are the stable native enum order in destroy.hpp.  The expected
        # next draw detects RNG-consumption changes even when the final selected set is unchanged.
        expected: dict[int, tuple[tuple[int, ...], int]] = {
            0: ((0, 5, 8, 11, 13, 14), 0x3F7C1622626E581F),
            1: ((0, 1, 3, 5, 6, 7), 0x3FD5BD02DE6AFB0E),
            2: ((0, 5, 7, 9, 10, 11), 0x3FD5BD02DE6AFB0E),
            3: ((0, 4, 7, 8, 10, 11), 0x3FE8A4893E632E9B),
            4: ((2, 6, 7, 10, 11, 14), 0x3F8EC1EEC141A004),
            5: ((3, 4, 7, 8, 11, 12), 0x3FD015840EB4716E),
            6: ((3, 4, 7, 8, 11, 12), 0x3F7B896D421A804D),
            7: ((1, 4, 5, 8, 11, 13), 0x3F7B896D421A804D),
            8: ((3, 6, 8, 9, 11, 12), 0x3FD5BD02DE6AFB0E),
            9: ((3, 4, 7, 8, 11, 12), 0x3FE80C7D97B73FFA),
            10: ((2, 3, 6, 9, 10, 14), 0x3FEEFDD07E53ABBC),
            11: ((2, 3, 6, 9, 10, 14), 0x3FEEFDD07E53ABBC),
            12: ((2, 3, 4, 5, 6, 10), 0x3F7C1622626E581F),
        }
        # The original fixtures use Apple's libc++. GNU libstdc++ combines adjacent
        # shuffle draws and maps integers differently. Pin both the selected IDs
        # and the subsequent canonical draw for each affected criterion.
        if load_native_extension()._debug_uses_libstdcpp:
            expected.update(
                {
                    0: ((0, 1, 5, 10, 11, 14), 0x3FEDB4A6F437DBA6),
                    4: ((1, 2, 6, 7, 10, 14), 0x3FD3C7BCD6C5F6AE),
                    7: ((2, 4, 9, 11, 12, 14), 0x3F7B896D421A804D),
                    10: ((0, 2, 6, 10, 11, 14), 0x3FEF0279DBB424B4),
                    11: ((0, 2, 6, 10, 11, 14), 0x3FEF0279DBB424B4),
                }
            )
        for criterion, (block_ids, next_random_bits) in expected.items():
            with self.subTest(criterion=criterion):
                weights = _MIXED_WEIGHTS if criterion == 12 else _ZERO_WEIGHTS
                rank_bias_exponent = 4.0 if criterion == 12 else 0.0
                result = self._select(
                    criterion,
                    weights=weights,
                    rank_bias_exponent=rank_bias_exponent,
                )
                self.assertEqual(result.block_ids, block_ids)
                self.assertEqual(result.next_random_bits, next_random_bits)

        self.assertEqual(set(expected), set(range(13)))

    def test_destroy_count_is_clamped_and_nonpositive_counts_consume_no_randomness(self) -> None:
        empty = self._select(0, destroy_count=0, seed=91)
        negative = self._select(12, destroy_count=-4, seed=91, weights=_MIXED_WEIGHTS)
        all_blocks = self._select(0, destroy_count=100, seed=91)

        self.assertEqual(empty, negative)
        self.assertEqual(empty.block_ids, ())
        self.assertEqual(all_blocks.block_ids, tuple(range(len(self.placements))))

    def test_mixed_rank_bias_changes_sampling_but_remains_seeded(self) -> None:
        deterministic_rank = self._select(12, weights=_MIXED_WEIGHTS)
        biased_rank = self._select(
            12,
            weights=_MIXED_WEIGHTS,
            rank_bias_exponent=4.0,
        )

        self.assertNotEqual(deterministic_rank, biased_rank)
        self.assertEqual(
            biased_rank,
            self._select(12, weights=_MIXED_WEIGHTS, rank_bias_exponent=4.0),
        )


if __name__ == "__main__":
    unittest.main()

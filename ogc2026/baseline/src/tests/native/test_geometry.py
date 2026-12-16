from __future__ import annotations

import math
import unittest
from typing import Any, Protocol, cast

import numpy as np

from src import Instance, Placement, SolverParams
from src.core.stats import SolverStats
from src.native.testing import NativeTestProblem, native_test_extension
from src.tests.fixtures import cycle_crane_problem, p40_numerical_contact_problem, tiny_problem

_DENSE_NFP_GOLDEN: dict[tuple[int, int], tuple[int, int, list[list[int]]]] = {
    (0, 1): (0, -1, [[0, 3, 0], [0, 2, 0], [0, 1, 0], [0, 3, 0]]),
    (0, 2): (0, -1, [[0, 3, 0], [0, 2, 0], [0, 1, 0], [0, 3, 0]]),
    (1, 2): (-1, -1, [[0, 1, 0], [0, 3, 0], [0, 2, 0]]),
}


class _NativeNfpEngine(Protocol):
    def _debug_nfp_table_metadata(
        self,
        first_block_id: int,
        first_orientation_index: int,
        second_block_id: int,
        second_orientation_index: int,
    ) -> dict[str, int]: ...

    def _debug_nfp_relation_code(
        self,
        first_block_id: int,
        first_orientation_index: int,
        second_block_id: int,
        second_orientation_index: int,
        dx: int,
        dy: int,
    ) -> int: ...

    def _debug_slab_layer(
        self,
        block_id: int,
        orientation_index: int,
        layer_index: int,
    ) -> dict[str, Any]: ...


def _dense_nfp_relation_at(
    values: np.ndarray,
    dx_lo: int,
    dy_lo: int,
    dx: int,
    dy: int,
) -> int:
    dx_hi = dx_lo + values.shape[0] - 1
    dy_hi = dy_lo + values.shape[1] - 1
    if dx < dx_lo or dx > dx_hi or dy < dy_lo or dy > dy_hi:
        return 0
    return int(values[dx - dx_lo, dy - dy_lo])


def _reverse_nfp_relation_code(value: int) -> int:
    if value == 1:
        return 2
    if value == 2:
        return 1
    return value


def _wide_pair_problem(second_width: int, height: int = 1) -> dict[str, Any]:
    def block(width: int) -> dict[str, Any]:
        return {
            "release_time": 0,
            "due_date": 2,
            "processing_time": 1,
            "workload": 1,
            "bay_preferences": [100],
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

    return {
        "name": f"packed_width_{second_width}",
        "bays": [{"width": second_width + 2, "height": height + 1}],
        "weights": {"w1": 1, "w2": 0, "w3": 0},
        "blocks": [block(1), block(second_width)],
    }


def _slab_layer(
    scale: int,
    slab_y: list[int],
    x0: list[float],
    x1: list[float],
) -> dict[str, Any]:
    return {
        "scale": scale,
        "slab_y": np.asarray(slab_y, dtype=np.int64),
        "x0": np.asarray(x0, dtype=np.float64),
        "x1": np.asarray(x1, dtype=np.float64),
    }


def _explicit_slab_engine(
    first_bbox: tuple[float, float, float, float],
    first_layer: dict[str, Any],
    second_bbox: tuple[float, float, float, float],
    second_layer: dict[str, Any],
) -> _NativeNfpEngine:
    return _explicit_layered_slab_engine(
        first_bbox,
        [first_layer],
        second_bbox,
        [second_layer],
    )


def _explicit_layered_slab_engine(
    first_bbox: tuple[float, float, float, float],
    first_layers: list[dict[str, Any]],
    second_bbox: tuple[float, float, float, float],
    second_layers: list[dict[str, Any]],
) -> _NativeNfpEngine:
    scales = {int(layer["scale"]) for layer in [*first_layers, *second_layers]}
    assert len(scales) == 1
    block = {
        "release_time": 0,
        "due_date": 2,
        "processing_time": 1,
        "duration": 1,
        "workload": 1.0,
        "bay_preferences": np.asarray([100.0], dtype=np.float64),
    }
    problem = {
        "bays": np.asarray([[16, 16]], dtype=np.int32),
        "bay_area_weights": np.asarray([1.0], dtype=np.float64),
        "weights": np.asarray([1.0, 0.0, 0.0], dtype=np.float64),
        "blocks": [block, block],
    }
    orientations = [
        {
            "block_id": 0,
            "orient_idx": 0,
            "bbox": np.asarray(first_bbox, dtype=np.float64),
            "layers": first_layers,
        },
        {
            "block_id": 1,
            "orient_idx": 0,
            "bbox": np.asarray(second_bbox, dtype=np.float64),
            "layers": second_layers,
        },
    ]
    return cast(
        _NativeNfpEngine,
        native_test_extension().SolverProblem(problem, orientations, scales.pop()),
    )


def _explicit_nfp_row(engine: _NativeNfpEngine, dy: int) -> list[int]:
    storage = engine._debug_nfp_table_metadata(0, 0, 1, 0)
    return [
        int(engine._debug_nfp_relation_code(0, 0, 1, 0, dx, dy))
        for dx in range(int(storage["dx_lo"]), int(storage["dx_hi"]) + 1)
    ]


def _packed_free_words(free: np.ndarray, *, set_padding: bool = False) -> list[int]:
    height, width = free.shape
    words_per_row = math.ceil(width / 64)
    words = [0] * (height * words_per_row)
    for y_idx in range(height):
        for x_idx in range(width):
            if bool(free[y_idx, x_idx]):
                words[y_idx * words_per_row + x_idx // 64] |= 1 << (x_idx % 64)
        if set_padding and width % 64:
            words[(y_idx + 1) * words_per_row - 1] |= ((1 << 64) - 1) ^ ((1 << (width % 64)) - 1)
    return words


def _position_forbidden_by_nfp_relation(
    relation: int,
    existing: Placement,
    entry: int,
    exit_time: int,
) -> bool:
    if entry >= existing.exit or existing.entry >= exit_time:
        return False
    require_above = existing.entry < entry or exit_time < existing.exit
    require_below = entry < existing.entry or existing.exit < exit_time
    if require_above and require_below:
        return relation != 0
    if require_above:
        return relation & 1 != 0
    if require_below:
        return relation & 2 != 0
    return relation == 3


def _reference_diagonal_positions(
    x_lo: int,
    x_hi: int,
    y_lo: int,
    y_hi: int,
) -> list[tuple[int, int]]:
    positions = []
    for diagonal in range(x_lo + y_lo, x_hi + y_hi + 1):
        left = max(x_lo, diagonal - y_hi)
        right = min(x_hi, diagonal - y_lo)
        while left <= right:
            left_y = diagonal - left
            right_y = diagonal - right
            left_radius = left * left + left_y * left_y
            right_radius = right * right + right_y * right_y
            if right_radius >= left_radius:
                positions.append((right, right_y))
                right -= 1
            else:
                positions.append((left, left_y))
                left += 1
    return positions


class NativePackedNfpTests(unittest.TestCase):
    def test_all_packed_cells_match_frozen_dense_oracle_forward_and_reverse(self) -> None:
        """Golden values were exhaustively captured from the final dense Python oracle."""

        seen_values: set[int] = set()
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_slab_scale_power=3,
            nfp_threads=1,
        )
        native = NativeTestProblem(instance, params)

        for (first_block, second_block), (dx_lo, dy_lo, raw_values) in _DENSE_NFP_GOLDEN.items():
            with self.subTest(pair=(first_block, second_block)):
                values = np.asarray(raw_values, dtype=np.uint8)
                dx_hi = dx_lo + values.shape[0] - 1
                dy_hi = dy_lo + values.shape[1] - 1
                storage = native.nfp_table_metadata(first_block, 0, second_block, 0)
                self.assertEqual(storage["dx_lo"], dx_lo)
                self.assertEqual(storage["dx_hi"], dx_hi)
                self.assertEqual(storage["dy_lo"], dy_lo)
                self.assertEqual(storage["dy_hi"], dy_hi)

                for dx in range(dx_lo - 1, dx_hi + 2):
                    for dy in range(dy_lo - 1, dy_hi + 2):
                        expected = _dense_nfp_relation_at(values, dx_lo, dy_lo, dx, dy)
                        actual = native.nfp_relation_code(
                            first_block,
                            0,
                            second_block,
                            0,
                            dx,
                            dy,
                        )
                        reverse = native.nfp_relation_code(
                            second_block,
                            0,
                            first_block,
                            0,
                            -dx,
                            -dy,
                        )
                        self.assertEqual(actual, expected)
                        self.assertEqual(reverse, _reverse_nfp_relation_code(expected))
                        seen_values.add(actual)

        self.assertEqual(seen_values, {0, 1, 2, 3})

    def test_p40_shapely_positive_contact_has_native_relation(self) -> None:
        problem = p40_numerical_contact_problem()
        instance = Instance.from_dict(problem)
        native = NativeTestProblem(
            instance,
            SolverParams(max_alns_iterations=0, nfp_threads=1),
        )
        self.assertEqual(native.nfp_relation_code(0, 2, 1, 0, 13, -16), 3)

    def test_storage_row_aligns_two_64_cell_bitplanes(self) -> None:
        for dx_count in (31, 32, 33, 63, 64, 65, 127, 128, 129):
            with self.subTest(dx_count=dx_count):
                # The two conservative boundary cells make the domain two cells wider.
                instance = Instance.from_dict(_wide_pair_problem(dx_count - 2))
                params = SolverParams(max_alns_iterations=0, nfp_threads=1)
                native = NativeTestProblem(instance, params)
                storage = native.nfp_table_metadata(0, 0, 1, 0)
                dy_count = storage["dy_hi"] - storage["dy_lo"] + 1

                self.assertEqual(storage["cells"], dx_count * dy_count)
                self.assertEqual(
                    storage["bytes"],
                    16 * math.ceil(dx_count / 64) * dy_count,
                )
                probe_indices = {1, dx_count - 2, min(31, dx_count - 2), min(32, dx_count - 2)}
                for dx_index in probe_indices:
                    self.assertEqual(
                        native.nfp_relation_code(
                            0,
                            0,
                            1,
                            0,
                            storage["dx_lo"] + dx_index,
                            0,
                        ),
                        3,
                    )

    def test_free_cursor_matches_scalar_order_for_rectangles_and_random_bitmaps(self) -> None:
        rng = np.random.default_rng(20260727)
        domains = [
            (x_lo, x_lo + width - 1, -2, -2 + height - 1)
            for x_lo in (-3, 0)
            for width in range(1, 7)
            for height in range(1, 6)
        ]
        domains.extend(
            (-5, -5 + width - 1, 3, 5) for width in (31, 32, 33, 63, 64, 65, 127, 128, 129)
        )
        module = native_test_extension()
        for x_lo, x_hi, y_lo, y_hi in domains:
            width = x_hi - x_lo + 1
            height = y_hi - y_lo + 1
            patterns = [
                np.zeros((height, width), dtype=np.bool_),
                np.ones((height, width), dtype=np.bool_),
                rng.random((height, width)) < 0.27,
            ]
            if height >= 2:
                patterns[-1][0, :] = False
                patterns[-1][1, :] = False
                patterns[-1][1, width // 2] = True
            for pattern_idx, free in enumerate(patterns):
                words = _packed_free_words(free, set_padding=True)
                coordinates = [
                    (x_lo + x_idx, y_lo + y_idx)
                    for y_idx in range(height)
                    for x_idx in range(width)
                    if free[y_idx, x_idx]
                ]
                for kappa_mode in (0, 1):
                    with self.subTest(
                        domain=(x_lo, x_hi, y_lo, y_hi),
                        pattern=pattern_idx,
                        kappa_mode=kappa_mode,
                    ):
                        expected = sorted(
                            coordinates,
                            key=(
                                (lambda position: (position[1], position[0]))
                                if kappa_mode == 1
                                else (
                                    lambda position: (
                                        position[0] + position[1],
                                        -(position[0] ** 2 + position[1] ** 2),
                                        position[1],
                                    )
                                )
                            ),
                        )
                        actual = [
                            (int(x), int(y))
                            for x, y in module._debug_free_positions(
                                x_lo,
                                x_hi,
                                y_lo,
                                y_hi,
                                words,
                                kappa_mode,
                            )
                        ]
                        self.assertEqual(actual, expected)
                        prefix = [
                            (int(x), int(y))
                            for x, y in module._debug_free_positions(
                                x_lo,
                                x_hi,
                                y_lo,
                                y_hi,
                                words,
                                kappa_mode,
                                3,
                            )
                        ]
                        self.assertEqual(prefix, expected[:3])

    def test_empty_collision_mask_reuses_preinitialized_free_words(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)

        masks, _free_words, domain, cache_stats = native.collision_masks_with_free_words(
            [],
            0,
            0,
            0,
            [(0, 1), (1, 2)],
        )

        expected_shape = (domain[1] - domain[0] + 1, domain[3] - domain[2] + 1)
        self.assertEqual(tuple(masks.shape[1:]), expected_shape)
        self.assertFalse(bool(masks.any()))
        self.assertEqual(cache_stats["hits"], cache_stats["requests"])
        self.assertEqual(cache_stats["derivations"], 0)

    def test_kappa_zero_cursor_matches_previous_diagonal_tie_order(self) -> None:
        module = native_test_extension()
        for x_lo in (-4, 0, 3):
            for y_lo in (-3, 0, 2):
                for width in range(1, 8):
                    for height in range(1, 8):
                        x_hi = x_lo + width - 1
                        y_hi = y_lo + height - 1
                        words = _packed_free_words(
                            np.ones((height, width), dtype=np.bool_),
                            set_padding=True,
                        )
                        actual = [
                            (int(x), int(y))
                            for x, y in module._debug_free_positions(
                                x_lo,
                                x_hi,
                                y_lo,
                                y_hi,
                                words,
                                0,
                            )
                        ]
                        self.assertEqual(
                            actual,
                            _reference_diagonal_positions(x_lo, x_hi, y_lo, y_hi),
                        )

    def test_scalar_relation_lookup_handles_int32_boundaries(self) -> None:
        instance = Instance.from_dict(_wide_pair_problem(65, height=2))
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)

        for first_block, second_block in ((0, 1), (1, 0)):
            for dx, dy in (
                (-(2**31), 0),
                (2**31 - 1, 0),
                (0, -(2**31)),
                (0, 2**31 - 1),
            ):
                self.assertEqual(
                    native.nfp_relation_code(first_block, 0, second_block, 0, dx, dy),
                    0,
                )

    def test_packed_interval_writes_handle_unaligned_rows(self) -> None:
        instance = Instance.from_dict(_wide_pair_problem(33, height=2))
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)
        storage = native.nfp_table_metadata(0, 0, 1, 0)

        self.assertEqual(storage["cells"], 175)
        self.assertEqual(storage["bytes"], 80)
        for dy in range(storage["dy_lo"], storage["dy_hi"] + 1):
            for dx in range(storage["dx_lo"], storage["dx_hi"] + 1):
                expected = int(storage["dy_lo"] < dy < storage["dy_hi"]) * 3
                self.assertEqual(native.nfp_relation_code(0, 0, 1, 0, dx, dy), expected)

    def test_cpp_sorts_merges_and_groups_raw_slab_intervals(self) -> None:
        engine = _explicit_slab_engine(
            (-1.0, 0.0, 5.0, 2.0),
            _slab_layer(
                4,
                [5, 1, -3, 1, 5, 1],
                [4.25, 2.0, -1.0, 0.0, 4.0, 0.5],
                [5.0, 3.0, 0.0, 1.0, 4.5, 2.0],
            ),
            (0.0, 0.0, 1.0, 2.0),
            _slab_layer(4, [0], [0.0], [0.25]),
        )

        layer = engine._debug_slab_layer(0, 0, 0)
        self.assertEqual(int(layer["scale"]), 4)
        np.testing.assert_array_equal(layer["slab_row"], [-1, 0, 1])
        np.testing.assert_allclose(layer["x0"], [-1.0, 0.0, 4.0])
        np.testing.assert_allclose(layer["x1"], [0.0, 3.0, 5.0])
        np.testing.assert_array_equal(layer["residue_offsets"], [0, 0, 3, 3, 3])

    def test_sweep_preserves_duplicate_slab_rows_on_both_sides(self) -> None:
        engine = _explicit_slab_engine(
            (0.0, 0.0, 5.0, 2.0),
            _slab_layer(10, [0, 0], [4.0, 0.0], [4.25, 0.25]),
            (0.0, 0.0, 3.0, 2.0),
            _slab_layer(10, [0, 0], [2.0, 0.0], [2.25, 0.25]),
        )

        self.assertEqual(_explicit_nfp_row(engine, 0), [0, 3, 0, 3, 0, 3, 0, 3, 0])

    def test_sweep_handles_negative_rows_and_displacements(self) -> None:
        engine = _explicit_slab_engine(
            (0.0, 0.0, 1.0, 3.0),
            _slab_layer(10, [-11, -21], [0.0, 0.0], [0.25, 0.25]),
            (0.0, 0.0, 1.0, 3.0),
            _slab_layer(10, [-1, -31], [0.0, 0.0], [0.25, 0.25]),
        )

        self.assertEqual(
            [int(engine._debug_nfp_relation_code(0, 0, 1, 0, 0, dy)) for dy in range(-2, 3)],
            [3, 3, 0, 3, 3],
        )

    def test_normalized_rows_preserve_all_relation_specializations(self) -> None:
        engine = _explicit_layered_slab_engine(
            (0.0, 0.0, 4.25, 1.0),
            [
                _slab_layer(10, [-9], [0.0], [0.25]),
                _slab_layer(10, [-9], [4.0], [4.25]),
            ],
            (1.0, 0.0, 7.25, 1.0),
            [
                _slab_layer(10, [-9], [1.0], [1.25]),
                _slab_layer(10, [-9], [7.0], [7.25]),
            ],
        )

        self.assertEqual(_explicit_nfp_row(engine, 0), [2, 0, 0, 0, 3, 0, 3, 0, 0, 0, 1])

    def test_duplicate_slab_geometries_preserve_physical_layer_relations(self) -> None:
        repeated = _slab_layer(10, [0], [0.0], [0.25])
        engine = _explicit_layered_slab_engine(
            (0.0, 0.0, 100.25, 1.0),
            [
                repeated,
                _slab_layer(10, [0], [100.0], [100.25]),
                repeated,
            ],
            (0.0, 0.0, 200.25, 1.0),
            [
                _slab_layer(10, [0], [200.0], [200.25]),
                _slab_layer(10, [0], [0.0], [0.25]),
            ],
        )

        self.assertEqual(
            [
                int(engine._debug_nfp_relation_code(0, 0, 1, 0, dx, 0))
                for dx in (-200, -100, 0, 100)
            ],
            [3, 1, 3, 3],
        )
        first = engine._debug_slab_layer(0, 0, 0)
        duplicate = engine._debug_slab_layer(0, 0, 2)
        np.testing.assert_array_equal(first["slab_row"], duplicate["slab_row"])
        np.testing.assert_allclose(first["x0"], duplicate["x0"])
        np.testing.assert_allclose(first["x1"], duplicate["x1"])

    def test_sweep_skips_empty_residue_groups(self) -> None:
        engine = _explicit_slab_engine(
            (0.0, 0.0, 1.0, 2.0),
            _slab_layer(8, [5, 1], [0.0, 0.0], [0.25, 0.25]),
            (0.0, 0.0, 1.0, 2.0),
            _slab_layer(8, [3, 5], [0.0, 0.0], [0.25, 0.25]),
        )

        self.assertEqual(
            [int(engine._debug_nfp_relation_code(0, 0, 1, 0, 0, dy)) for dy in range(-1, 2)],
            [0, 3, 0],
        )

    def test_sweep_handles_lo_jumping_beyond_previous_hi(self) -> None:
        engine = _explicit_slab_engine(
            (0.0, 0.0, 5.0, 2.0),
            _slab_layer(10, [100, 0], [4.0, 0.0], [4.25, 0.25]),
            (0.0, 0.0, 1.0, 2.0),
            _slab_layer(
                10,
                [100, 80, 20, 0],
                [0.0, 0.0, 0.0, 0.0],
                [0.25, 0.25, 0.25, 0.25],
            ),
        )

        self.assertEqual(_explicit_nfp_row(engine, 0), [0, 3, 0, 0, 0, 3, 0])

    def test_same_block_relation_is_empty_and_out_of_domain_is_none(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)

        self.assertEqual(native.nfp_table_metadata(0, 0, 0, 0)["cells"], 0)
        self.assertEqual(native.nfp_table_metadata(0, 0, 0, 0)["bytes"], 0)
        self.assertEqual(native.nfp_relation_code(0, 0, 0, 0, 0, 0), 0)

        storage = native.nfp_table_metadata(0, 0, 1, 0)
        self.assertEqual(
            native.nfp_relation_code(0, 0, 1, 0, storage["dx_lo"] - 1, storage["dy_lo"]),
            0,
        )
        self.assertEqual(
            native.nfp_relation_code(0, 0, 1, 0, storage["dx_hi"] + 1, storage["dy_hi"]),
            0,
        )

    def test_native_solve_reports_packed_storage_and_complete_placements(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        stats = SolverStats()
        result = NativeTestProblem(instance, params, stats).solve(
            params,
            stats,
            alns_time_budget_seconds=0.0,
        )

        self.assertGreater(result.nfp_storage_bytes, 0)
        self.assertEqual(result.nfp_storage_bytes % 8, 0)
        expected_tables = sum(
            len(first.orientations) * len(second.orientations)
            for first_id, first in enumerate(instance.blocks)
            for second in instance.blocks[first_id + 1 :]
        )
        self.assertEqual(stats.nfp_tables_built, expected_tables)
        self.assertGreater(stats.nfp_seconds, 0.0)
        self.assertGreater(stats.cursor_positions_emitted, 0)
        self.assertEqual(stats.cursor_positions_emitted, stats.cycle_candidates_tested)
        self.assertGreater(stats.cycle_fast_path_queries, 0)
        self.assertEqual(stats.cycle_fallback_queries, 0)
        self.assertGreaterEqual(
            stats.cycle_fast_path_queries + stats.cycle_fallback_queries,
            stats.cycle_candidates_tested,
        )
        self.assertLessEqual(
            stats.cycle_fast_path_queries + stats.cycle_fallback_queries,
            2 * stats.cycle_candidates_tested,
        )
        self.assertLessEqual(stats.cursor_words_visited, stats.free_word_requests)
        self.assertEqual(len(result.placements), instance.num_blocks)
        self.assertEqual(
            sorted(placement.block_id for placement in result.placements),
            list(range(instance.num_blocks)),
        )

    def test_incremental_masks_match_rebuild_oracle(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_slab_scale_power=3,
        )
        native = NativeTestProblem(instance, params)
        existing = [
            Placement(0, 0, 0, 0, 0, 2, 5),
            Placement(1, 0, 0, 1, 0, 2, 5),
        ]
        windows = [(0, 2), (2, 4), (2, 5), (2, 5), (2, 6), (3, 5), (4, 6), (5, 7)]

        incremental, free_words, domain, cache_stats = native.collision_masks_with_free_words(
            existing,
            2,
            0,
            0,
            windows,
        )
        width = domain[1] - domain[0] + 1
        height = domain[3] - domain[2] + 1
        words_per_row = math.ceil(width / 64)
        self.assertEqual(free_words.shape, (len(windows), height, words_per_row))
        for window_idx in range(len(windows)):
            for y_idx in range(height):
                for row_word in range(words_per_row):
                    expected = 0
                    for bit in range(64):
                        x_idx = row_word * 64 + bit
                        if x_idx < width and incremental[window_idx, x_idx, y_idx] == 0:
                            expected |= 1 << bit
                    self.assertEqual(int(free_words[window_idx, y_idx, row_word]), expected)
        if cache_stats["requests"] != 0:
            self.assertEqual(
                cache_stats["requests"],
                len(windows) * height * words_per_row,
            )
            self.assertEqual(
                cache_stats["hits"] + cache_stats["derivations"],
                cache_stats["requests"],
            )
            self.assertGreater(cache_stats["hits"], 0)
        rebuilt_masks = []
        for entry, exit_time in windows:
            rebuilt, rebuilt_domain = native.collision_masks(
                existing,
                2,
                0,
                0,
                [(entry, exit_time)],
            )
            self.assertEqual(rebuilt_domain, domain)
            rebuilt_masks.append(rebuilt[0].copy())

        np.testing.assert_array_equal(incremental, np.stack(rebuilt_masks))
        self.assertGreater(int(incremental.max()), 1)
        self.assertEqual(int(incremental[0].max()), 0)
        self.assertEqual(int(incremental[-1].max()), 0)

    def test_simd_collision_rows_match_scalar_nfp_oracle_in_both_directions(self) -> None:
        problem = _wide_pair_problem(129, height=8)
        problem["bays"][0] = {"width": 260, "height": 24}
        instance = Instance.from_dict(problem)
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)
        windows = [(-3, -1), (0, 4), (1, 3), (-1, 5), (-1, 3)]
        existing_entry, existing_exit = 0, 4

        for existing_block, candidate_block, aligned_x in ((0, 1, 128), (1, 0, 127)):
            for existing_x in (65, aligned_x):
                existing = Placement(
                    existing_block,
                    0,
                    0,
                    existing_x,
                    4,
                    existing_entry,
                    existing_exit,
                )
                masks, domain = native.collision_masks(
                    [existing],
                    candidate_block,
                    0,
                    0,
                    windows,
                )
                x_lo, x_hi, y_lo, y_hi = domain
                for window_idx, (entry, exit_time) in enumerate(windows):
                    for x in range(x_lo, x_hi + 1):
                        for y in range(y_lo, y_hi + 1):
                            relation = native.nfp_relation_code(
                                existing_block,
                                0,
                                candidate_block,
                                0,
                                x - existing.x,
                                y - existing.y,
                            )
                            expected = int(
                                _position_forbidden_by_nfp_relation(
                                    relation,
                                    existing,
                                    entry,
                                    exit_time,
                                )
                            )
                            self.assertEqual(
                                int(masks[window_idx, x - x_lo, y - y_lo]),
                                expected,
                                (existing_block, candidate_block, existing_x, window_idx, x, y),
                            )

    def test_collision_rows_preserve_nonuniform_planes_when_reversed(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(max_alns_iterations=0, nfp_threads=1)
        native = NativeTestProblem(instance, params)
        windows = [(0, 4), (1, 3), (-1, 5), (1, 5), (4, 6)]

        for existing_block, candidate_block in ((0, 1), (1, 0)):
            existing = Placement(existing_block, 0, 0, 4, 1, 0, 4)
            masks, domain = native.collision_masks(
                [existing],
                candidate_block,
                0,
                0,
                windows,
            )
            x_lo, x_hi, y_lo, y_hi = domain
            for window_idx, (entry, exit_time) in enumerate(windows):
                for x in range(x_lo, x_hi + 1):
                    for y in range(y_lo, y_hi + 1):
                        relation = native.nfp_relation_code(
                            existing_block,
                            0,
                            candidate_block,
                            0,
                            x - existing.x,
                            y - existing.y,
                        )
                        expected = int(
                            _position_forbidden_by_nfp_relation(
                                relation,
                                existing,
                                entry,
                                exit_time,
                            )
                        )
                        self.assertEqual(
                            int(masks[window_idx, x - x_lo, y - y_lo]),
                            expected,
                            (existing_block, candidate_block, window_idx, x, y),
                        )

    def test_temporal_boundary_schedule_matches_independent_rebuilds(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        params = SolverParams(max_alns_iterations=0, nfp_slab_scale_power=3)
        native = NativeTestProblem(instance, params)
        intervals = [(entry, entry + length) for entry in range(-6, 7, 2) for length in (1, 3, 6)]
        existing = [
            Placement(index % 2, 0, 0, index % 3, 0, entry, exit_time)
            for index, (entry, exit_time) in enumerate(intervals)
        ]
        entry_sequences = (tuple(range(-12, 21)), (-30, -12, -3, 0, 4, 20, 50))
        for duration in range(1, 11):
            for entries in entry_sequences:
                windows = [(entry, entry + duration) for entry in entries]
                replayed, replayed_domain = native.collision_masks(
                    existing,
                    2,
                    0,
                    0,
                    windows,
                )
                rebuilt = []
                for window in windows:
                    mask, domain = native.collision_masks(
                        existing,
                        2,
                        0,
                        0,
                        [window],
                    )
                    self.assertEqual(domain, replayed_domain)
                    rebuilt.append(mask[0])

                with self.subTest(duration=duration, entries=entries):
                    np.testing.assert_array_equal(replayed, np.stack(rebuilt))


if __name__ == "__main__":
    unittest.main()

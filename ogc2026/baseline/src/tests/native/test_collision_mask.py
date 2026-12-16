from __future__ import annotations

import math
import random
import unittest
from collections.abc import Sequence
from itertools import pairwise

import numpy as np
from numpy.typing import NDArray

from src import Instance, Placement, SolverParams
from src.native.testing import NativeTestProblem, native_test_extension
from src.tests.fixtures import cycle_crane_problem

_WORD_BOUNDARY_WIDTHS = (31, 32, 33, 63, 64, 65)


def _native_problem_with_domain_width(
    domain_width: int,
    candidate_block_id: int,
) -> NativeTestProblem:
    problem_data = cycle_crane_problem()
    # Block 0 has x bounds [0, 2.9], while blocks 1 and 2 have bounds [-1, 0.9].
    # These integer bay widths therefore produce exactly ``domain_width`` candidate x values.
    bay_width = domain_width + (2 if candidate_block_id == 0 else 1)
    problem_data["name"] = f"collision_mask_width_{domain_width}_block_{candidate_block_id}"
    problem_data["bays"] = [{"width": bay_width, "height": 5}]
    return NativeTestProblem(
        Instance.from_dict(problem_data),
        SolverParams(max_alns_iterations=0, nfp_threads=1),
    )


def _relation_forbids_window(
    relation: int,
    existing: Placement,
    entry: int,
    exit_time: int,
) -> bool:
    """Apply the temporal state to one scalar two-bit NFP relation."""

    if entry >= existing.exit or existing.entry >= exit_time:
        return False

    requires_above = existing.entry < entry or exit_time < existing.exit
    requires_below = entry < existing.entry or existing.exit < exit_time
    if requires_above and requires_below:
        return relation != 0
    if requires_above:
        return relation & 1 != 0
    if requires_below:
        return relation & 2 != 0
    return relation == 3


def _scalar_collision_counts(
    native: NativeTestProblem,
    existing: Sequence[Placement],
    candidate_block_id: int,
    windows: Sequence[tuple[int, int]],
    domain: tuple[int, int, int, int],
) -> NDArray[np.uint16]:
    """Recompute collision counts cell by cell without using packed mask operations."""

    x_lo, x_hi, y_lo, y_hi = domain
    result = np.zeros(
        (len(windows), x_hi - x_lo + 1, y_hi - y_lo + 1),
        dtype=np.uint16,
    )
    for window_index, (entry, exit_time) in enumerate(windows):
        for x in range(x_lo, x_hi + 1):
            for y in range(y_lo, y_hi + 1):
                count = 0
                for placed in existing:
                    relation = native.nfp_relation_code(
                        placed.block_id,
                        placed.orient_idx,
                        candidate_block_id,
                        0,
                        x - placed.x,
                        y - placed.y,
                    )
                    count += _relation_forbids_window(
                        relation,
                        placed,
                        entry,
                        exit_time,
                    )
                result[window_index, x - x_lo, y - y_lo] = count
    return result


def _pack_expected_free_words(
    collision_counts: NDArray[np.uint16],
) -> NDArray[np.uint64]:
    """Pack zero-count cells into the row-word layout exposed by the test binding."""

    window_count, width, height = collision_counts.shape
    words_per_row = math.ceil(width / 64)
    words = np.zeros((window_count, height, words_per_row), dtype=np.uint64)
    for window_index in range(window_count):
        for y_index in range(height):
            for word_index in range(words_per_row):
                value = 0
                first_x = word_index * 64
                for x_index in range(first_x, min(first_x + 64, width)):
                    if collision_counts[window_index, x_index, y_index] == 0:
                        value |= 1 << (x_index - first_x)
                words[window_index, y_index, word_index] = np.uint64(value)
    return words


def _generated_sources(
    domain_width: int,
    candidate_block_id: int,
) -> list[Placement]:
    """Return a repeatable mix of counter carries, temporal states, and NFP offsets."""

    rng = random.Random(0xC0111510 + 101 * domain_width + candidate_block_id)
    source_block_ids = (0, 1) if candidate_block_id == 2 else (1, 2)
    bay_width = domain_width + (2 if candidate_block_id == 0 else 1)

    # Eight co-located sources force the bit-sliced counter through several carry planes.
    sources = [Placement(source_block_ids[index % 2], 0, 0, 4, 1, -1, 8) for index in range(8)]
    for _ in range(10):
        entry = rng.randint(-8, 11)
        sources.append(
            Placement(
                rng.choice(source_block_ids),
                0,
                0,
                rng.randint(3, bay_width - 4),
                rng.randint(0, 3),
                entry,
                entry + rng.randint(1, 10),
            )
        )
    return sources


def _arbitrary_windows(domain_width: int) -> list[tuple[int, int]]:
    """Include disjoint, containment, crossing, repeated, and non-monotone updates."""

    rng = random.Random(0x5EED0000 + domain_width)
    windows = [
        (-14, -10),
        (-4, 0),
        (-2, 5),
        (-2, 5),  # An exact no-op update must leave mask and free-word caches unchanged.
        (-2, 9),
        (0, 8),
        (4, 6),
        (7, 12),
        (8, 13),
        (20, 23),
    ]
    for _ in range(6):
        entry = rng.randint(-10, 17)
        windows.append((entry, entry + rng.randint(1, 11)))
    return windows


def _expected_cursor_positions(
    free_words: NDArray[np.uint64],
    domain: tuple[int, int, int, int],
    kappa_mode: int,
) -> list[tuple[int, int]]:
    x_lo, x_hi, y_lo, y_hi = domain
    positions = [
        (x, y)
        for y in range(y_lo, y_hi + 1)
        for x in range(x_lo, x_hi + 1)
        if int(free_words[y - y_lo, (x - x_lo) // 64]) & (1 << ((x - x_lo) % 64))
    ]
    if kappa_mode == 1:
        return positions
    return sorted(
        positions,
        key=lambda position: (
            position[0] + position[1],
            -(position[0] ** 2 + position[1] ** 2),
            position[1],
        ),
    )


def _changed_word_count(
    previous: NDArray[np.uint16],
    current: NDArray[np.uint16],
) -> int:
    width, height = current.shape
    changed = 0
    for y_index in range(height):
        for first_x in range(0, width, 64):
            previous_word = previous[first_x : first_x + 64, y_index]
            current_word = current[first_x : first_x + 64, y_index]
            if np.any(previous_word != current_word):
                changed += 1
    return changed


class CollisionMaskReferenceTests(unittest.TestCase):
    def _assert_masks_and_free_words_match_scalar_oracle(
        self,
        native: NativeTestProblem,
        existing: Sequence[Placement],
        candidate_block_id: int,
        windows: list[tuple[int, int]],
        expected_width: int,
    ) -> None:
        debug_result = native.collision_masks_with_free_words(
            existing,
            candidate_block_id,
            0,
            0,
            windows,
        )
        domain = debug_result.domain
        self.assertEqual(domain[1] - domain[0] + 1, expected_width)

        expected_counts = _scalar_collision_counts(
            native,
            existing,
            candidate_block_id,
            windows,
            domain,
        )
        np.testing.assert_array_equal(debug_result.masks, expected_counts)
        np.testing.assert_array_equal(
            debug_result.free_words,
            _pack_expected_free_words(expected_counts),
        )

    def test_incremental_masks_match_scalar_oracle_at_word_boundaries(self) -> None:
        for width in _WORD_BOUNDARY_WIDTHS:
            with self.subTest(width=width):
                native = _native_problem_with_domain_width(width, candidate_block_id=2)
                existing = _generated_sources(width, candidate_block_id=2)
                arbitrary_windows = _arbitrary_windows(width)
                self._assert_masks_and_free_words_match_scalar_oracle(
                    native,
                    existing,
                    2,
                    arbitrary_windows,
                    width,
                )

                # Sorted, fixed-duration windows select the optimized temporal replay path.
                replay_windows = [(entry, entry + 5) for entry in range(-12, 19)]
                self._assert_masks_and_free_words_match_scalar_oracle(
                    native,
                    existing,
                    2,
                    replay_windows,
                    width,
                )

    def test_reversed_nfp_rows_match_scalar_oracle(self) -> None:
        # Existing block 2 against candidate block 0 reads the packed pair in reverse, including
        # bit reversal and ABOVE/BELOW plane exchange.
        for width in (33, 65):
            with self.subTest(width=width):
                native = _native_problem_with_domain_width(width, candidate_block_id=0)
                self._assert_masks_and_free_words_match_scalar_oracle(
                    native,
                    _generated_sources(width, candidate_block_id=0),
                    0,
                    _arbitrary_windows(width),
                    width,
                )

    def test_free_word_cache_and_cursors_follow_each_mask_transition(self) -> None:
        module = native_test_extension()
        windows = [
            (-4, 0),
            (0, 10),
            (0, 10),  # Repeated windows must not invalidate an already materialized cache word.
            (2, 6),
            (2, 6),
            (-2, 12),
            (4, 12),
            (10, 13),
            (10, 13),
        ]
        for width in _WORD_BOUNDARY_WIDTHS:
            with self.subTest(width=width):
                native = _native_problem_with_domain_width(width, candidate_block_id=2)
                existing = [Placement(0, 0, 0, 4, 1, 0, 10)]
                debug_result = native.collision_masks_with_free_words(
                    existing,
                    2,
                    0,
                    0,
                    windows,
                )
                expected_counts = _scalar_collision_counts(
                    native,
                    existing,
                    2,
                    windows,
                    debug_result.domain,
                )
                expected_words = _pack_expected_free_words(expected_counts)
                np.testing.assert_array_equal(debug_result.masks, expected_counts)
                np.testing.assert_array_equal(debug_result.free_words, expected_words)

                zero_counts = np.zeros_like(expected_counts[0])
                expected_derivations = _changed_word_count(zero_counts, expected_counts[0])
                expected_derivations += sum(
                    _changed_word_count(previous, current)
                    for previous, current in pairwise(expected_counts)
                )
                expected_requests = expected_words.size
                requests = debug_result.cache_stats["requests"]
                # Hot diagnostics are compiled out in submission builds. Developer builds expose
                # exact request/hit/derivation accounting, which this test verifies when present.
                self.assertIn(requests, (0, expected_requests))
                if requests:
                    self.assertEqual(
                        debug_result.cache_stats["derivations"],
                        expected_derivations,
                    )
                    self.assertEqual(
                        debug_result.cache_stats["hits"],
                        expected_requests - expected_derivations,
                    )

                # Feed the cache output directly into both production cursor orders. This catches
                # stale words and invalid padding bits that a count-array comparison cannot see.
                for window_index, words in enumerate(debug_result.free_words):
                    for kappa_mode in (0, 1):
                        actual = [
                            (int(x), int(y))
                            for x, y in module._debug_free_positions(
                                *debug_result.domain,
                                words.reshape(-1).tolist(),
                                kappa_mode,
                            )
                        ]
                        self.assertEqual(
                            actual,
                            _expected_cursor_positions(
                                expected_words[window_index],
                                debug_result.domain,
                                kappa_mode,
                            ),
                        )


if __name__ == "__main__":
    unittest.main()

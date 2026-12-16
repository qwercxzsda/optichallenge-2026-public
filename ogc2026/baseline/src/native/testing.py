from __future__ import annotations

from collections.abc import Sequence
from types import ModuleType
from typing import NamedTuple

import numpy as np

from src.core.objective import Objective
from src.core.placement import Placement
from src.native.payload import (
    objective_from_native_payload,
    placements_from_native_array,
    placements_to_native_array,
)
from src.native.solver import NativeProblem, load_native_extension


class CollisionMaskDebugResult(NamedTuple):
    """Collision planes, cached free words, inclusive domain, and cache counters."""

    masks: np.ndarray
    free_words: np.ndarray
    domain: tuple[int, int, int, int]
    cache_stats: dict[str, int]


class DestroySelectionDebugResult(NamedTuple):
    """Selected block IDs and the random draw immediately after selection."""

    block_ids: tuple[int, ...]
    next_random_bits: int


class NativeTestProblem(NativeProblem):
    """Native problem facade exposing bindings used only by native tests."""

    def nfp_relation_code(
        self,
        first_block_id: int,
        first_orientation_index: int,
        second_block_id: int,
        second_orientation_index: int,
        dx: int,
        dy: int,
    ) -> int:
        """Return the two-bit NFP relation at the second-to-first displacement ``(dx, dy)``."""

        return int(
            self._native_problem._debug_nfp_relation_code(
                first_block_id,
                first_orientation_index,
                second_block_id,
                second_orientation_index,
                dx,
                dy,
            )
        )

    def nfp_table_metadata(
        self,
        first_block_id: int,
        first_orientation_index: int,
        second_block_id: int,
        second_orientation_index: int,
    ) -> dict[str, int]:
        """Return cell/byte counts and inclusive displacement bounds for one NFP table."""

        return {
            str(key): int(value)
            for key, value in self._native_problem._debug_nfp_table_metadata(
                first_block_id,
                first_orientation_index,
                second_block_id,
                second_orientation_index,
            ).items()
        }

    def collision_masks(
        self,
        existing: Sequence[Placement],
        block_id: int,
        bay_id: int,
        orientation_index: int,
        windows: list[tuple[int, int]],
    ) -> tuple[np.ndarray, tuple[int, int, int, int]]:
        """Return collision planes and inclusive ``(x_lo, x_hi, y_lo, y_hi)`` bounds."""

        debug_result = self.collision_masks_with_free_words(
            existing,
            block_id,
            bay_id,
            orientation_index,
            windows,
        )
        return debug_result.masks, debug_result.domain

    def collision_masks_with_free_words(
        self,
        existing: Sequence[Placement],
        block_id: int,
        bay_id: int,
        orientation_index: int,
        windows: list[tuple[int, int]],
    ) -> CollisionMaskDebugResult:
        """Return native collision data for half-open occupancy ``windows``."""

        masks, free_words, domain, cache_stats = self._native_problem._debug_collision_masks(
            placements_to_native_array(existing),
            block_id,
            bay_id,
            orientation_index,
            np.asarray(windows, dtype=np.int32).reshape((-1, 2)),
        )
        x_lo, x_hi, y_lo, y_hi = (int(value) for value in domain)
        return CollisionMaskDebugResult(
            np.asarray(masks, dtype=np.uint16),
            np.asarray(free_words, dtype=np.uint64),
            (x_lo, x_hi, y_lo, y_hi),
            {str(key): int(value) for key, value in cache_stats.items()},
        )

    def compress_schedule(self, placements: Sequence[Placement]) -> tuple[Placement, ...]:
        """Run native relation-preserving schedule compression."""

        return placements_from_native_array(
            self._native_problem._debug_compress_schedule(placements_to_native_array(placements))
        )

    def evaluate_objective(self, placements: Sequence[Placement]) -> Objective:
        """Evaluate placements with the native official-objective implementation."""

        return objective_from_native_payload(
            self._native_problem._debug_evaluate_objective(placements_to_native_array(placements))
        )

    def select_destroy_block_ids(
        self,
        placements: Sequence[Placement],
        *,
        criterion: int,
        destroy_count: int,
        seed: int,
        weights: tuple[float, float, float, float, float, float],
        rank_bias_exponent: float,
    ) -> DestroySelectionDebugResult:
        """Run one native destroy selector with an isolated random stream."""

        block_ids, next_random_bits = self._native_problem._debug_select_destroy_block_ids(
            placements_to_native_array(placements),
            criterion,
            destroy_count,
            seed,
            weights,
            rank_bias_exponent,
        )
        return DestroySelectionDebugResult(
            tuple(int(block_id) for block_id in block_ids),
            int(next_random_bits),
        )


def native_test_extension() -> ModuleType:
    """Return the extension module for direct debug-binding tests."""

    return load_native_extension()

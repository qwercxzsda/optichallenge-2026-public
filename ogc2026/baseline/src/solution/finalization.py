from __future__ import annotations

import math
from collections.abc import Iterable
from dataclasses import dataclass

from src.core.placement import Placement
from src.core.problem import Instance
from src.solution import validation
from src.solution.serialization import Solution


@dataclass(frozen=True, slots=True)
class FinalizedSolution:
    """Validated placements and output, plus the rejection reason when fallback was needed."""

    placements: tuple[Placement, ...]
    solution: Solution
    validation_error: validation.ExactFeasibilityError | None = None


@dataclass(frozen=True, order=True, slots=True)
class _FallbackPlacementChoice:
    """Lexicographically ordered placement choice for the serial fallback."""

    negative_preference: float
    bounding_box_area: float
    bay_id: int
    orientation_index: int
    x: int
    y: int


def finalize_solution(
    instance: Instance,
    placements: Iterable[Placement],
) -> FinalizedSolution:
    """Validate an incumbent and replace it with a checked serial schedule when necessary."""

    candidate_placements = tuple(placements)
    try:
        return FinalizedSolution(
            candidate_placements,
            validation.serialize_feasible_solution(instance, candidate_placements),
        )
    except validation.ExactFeasibilityError as error:
        fallback = serial_fallback_placements(instance)
        return FinalizedSolution(
            fallback,
            validation.serialize_feasible_solution(instance, fallback),
            validation_error=error,
        )


def serial_fallback_placements(instance: Instance) -> tuple[Placement, ...]:
    """Build a guaranteed nonoverlapping schedule when a selected incumbent is invalid."""

    placements: list[Placement] = []
    next_available_time = 0
    for block_id, block in enumerate(instance.blocks):
        choices: list[_FallbackPlacementChoice] = []
        for bay_id, bay in enumerate(instance.bays):
            for orientation_index, orientation in enumerate(block.orientations):
                x_lo = math.ceil(-orientation.bbox[0])
                x_hi = math.floor(bay.width - orientation.bbox[2])
                y_lo = math.ceil(-orientation.bbox[1])
                y_hi = math.floor(bay.height - orientation.bbox[3])
                if x_lo > x_hi or y_lo > y_hi:
                    continue
                bbox_area = max(0.0, orientation.bbox[2] - orientation.bbox[0]) * max(
                    0.0, orientation.bbox[3] - orientation.bbox[1]
                )
                choices.append(
                    _FallbackPlacementChoice(
                        negative_preference=-float(block.bay_preferences[bay_id]),
                        bounding_box_area=bbox_area,
                        bay_id=bay_id,
                        orientation_index=orientation_index,
                        x=x_lo,
                        y=y_lo,
                    )
                )
        if not choices:
            raise validation.ExactFeasibilityError(
                f"block {block_id} does not fit any bay/orientation"
            )
        # Prefer the highest bay score, then the smallest bounding box; IDs and coordinates make
        # the remaining ties deterministic.
        choice = min(choices)
        entry = max(block.release_time, next_available_time)
        exit_time = entry + block.duration
        placements.append(
            Placement(
                block_id,
                choice.bay_id,
                choice.orientation_index,
                choice.x,
                choice.y,
                entry,
                exit_time,
            )
        )
        next_available_time = exit_time
    return tuple(placements)

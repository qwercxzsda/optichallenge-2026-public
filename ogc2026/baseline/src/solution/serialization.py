from __future__ import annotations

from collections.abc import Iterable
from dataclasses import dataclass
from typing import Literal

from src.core.placement import Placement

type Operation = dict[str, int | str]
type Solution = dict[str, dict[str, list[Operation]]]
type OperationType = Literal["EXIT", "ENTRY"]


@dataclass(frozen=True, slots=True)
class ScheduledOperation:
    """One ordered block event awaiting output serialization."""

    time: int
    operation_type: OperationType
    placement: Placement


def serialize_solution(schedule: Iterable[ScheduledOperation]) -> Solution:
    """Convert an ordered schedule to the competition output format."""

    buckets: dict[int, list[Operation]] = {}
    for scheduled in schedule:
        placement = scheduled.placement
        if scheduled.operation_type == "EXIT":
            operation: Operation = {
                "type": "EXIT",
                "block_id": placement.block_id,
                "bay_id": placement.bay_id,
            }
        else:
            operation = {
                "type": "ENTRY",
                "block_id": placement.block_id,
                "bay_id": placement.bay_id,
                "x": placement.x,
                "y": placement.y,
                "orient_idx": placement.orient_idx,
            }
        buckets.setdefault(scheduled.time, []).append(operation)

    return {"operations": {str(time): operations for time, operations in sorted(buckets.items())}}

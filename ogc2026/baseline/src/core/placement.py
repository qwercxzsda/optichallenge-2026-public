from __future__ import annotations

from dataclasses import dataclass

type PlacementKey = tuple[int, int, int, int, int, int, int]


@dataclass(frozen=True, slots=True)
class Placement:
    """Complete placement and time-window decision for one block."""

    block_id: int
    bay_id: int
    orient_idx: int
    x: int
    y: int
    entry: int
    exit: int

    def as_key(self) -> PlacementKey:
        return (
            self.block_id,
            self.bay_id,
            self.orient_idx,
            self.x,
            self.y,
            self.entry,
            self.exit,
        )

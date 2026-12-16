from __future__ import annotations

from dataclasses import dataclass
from typing import Any

import numpy as np
from numpy.typing import NDArray
from shapely.geometry import MultiPoint

type FloatArray = NDArray[np.float64]
type BoundingBox = tuple[float, float, float, float]


@dataclass(frozen=True, slots=True)
class BaySpec:
    """Bay dimensions."""

    width: int
    height: int

    @property
    def area(self) -> float:
        return float(self.width * self.height)


@dataclass(frozen=True, slots=True)
class OrientationSpec:
    """Layer polygons and bounding box for one allowed orientation."""

    layers: tuple[FloatArray, ...]
    bbox: BoundingBox


@dataclass(frozen=True, slots=True)
class BlockSpec:
    """Scheduling and geometry data for one block."""

    release_time: int
    due_date: int
    processing_time: int
    workload: float
    bay_preferences: FloatArray
    orientations: tuple[OrientationSpec, ...]

    @property
    def duration(self) -> int:
        """Return the occupancy duration, clamped to the solver's one-tick minimum."""

        return max(1, int(self.processing_time))

    @property
    def max_preference(self) -> float:
        return float(np.max(self.bay_preferences))


@dataclass(frozen=True, slots=True)
class Instance:
    """Parsed problem data."""

    name: str
    bays: tuple[BaySpec, ...]
    blocks: tuple[BlockSpec, ...]
    weights: tuple[float, float, float]
    bay_area_weights: FloatArray

    @classmethod
    def from_dict(cls, problem_data: dict[str, Any]) -> Instance:
        bays = tuple(
            BaySpec(width=int(bay_data["width"]), height=int(bay_data["height"]))
            for bay_data in problem_data["bays"]
        )
        if not bays:
            raise ValueError("instance has no bays")

        bay_areas = np.array([bay.area for bay in bays], dtype=np.float64)
        bay_area_weights = float(np.mean(bay_areas)) / bay_areas

        blocks: list[BlockSpec] = []
        for block_data in problem_data["blocks"]:
            orientations: list[OrientationSpec] = []
            for orientation_data in block_data["shape"]:
                layers = tuple(
                    np.asarray(layer, dtype=np.float64)
                    for layer in orientation_data.get("layers", [])
                    if layer
                )
                orientations.append(
                    OrientationSpec(
                        layers=layers,
                        bbox=_bounding_box_from_layers(layers),
                    )
                )
            blocks.append(
                BlockSpec(
                    release_time=int(block_data["release_time"]),
                    due_date=int(block_data["due_date"]),
                    processing_time=int(block_data["processing_time"]),
                    workload=float(block_data["workload"]),
                    bay_preferences=np.asarray(block_data["bay_preferences"], dtype=np.float64),
                    orientations=tuple(orientations),
                )
            )

        weights_data = problem_data.get("weights", {})
        return cls(
            name=str(problem_data.get("name", "?")),
            bays=bays,
            blocks=tuple(blocks),
            weights=(
                float(weights_data.get("w1", 1.0)),
                float(weights_data.get("w2", 1.0)),
                float(weights_data.get("w3", 1.0)),
            ),
            bay_area_weights=bay_area_weights,
        )

    @property
    def num_blocks(self) -> int:
        return len(self.blocks)

    @property
    def num_bays(self) -> int:
        return len(self.bays)


def _bounding_box_from_layers(layers: tuple[FloatArray, ...]) -> BoundingBox:
    if not layers:
        # Invalid empty geometry is rejected during exact finalization.  A finite placeholder keeps
        # preprocessing deterministic and lets the fallback report a block-specific error.
        return (0.0, 0.0, 1.0, 1.0)
    min_x, min_y, max_x, max_y = MultiPoint(np.vstack(layers)).bounds
    return (float(min_x), float(min_y), float(max_x), float(max_y))

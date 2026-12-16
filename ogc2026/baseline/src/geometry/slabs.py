from __future__ import annotations

import math
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass

import numpy as np
import shapely
from numpy.typing import NDArray
from shapely.geometry import Polygon
from shapely.geometry.base import BaseGeometry

from src.core.problem import Instance

GEOMETRY_EPS = 1e-9

type BBox = tuple[float, float, float, float]
type IntArray = NDArray[np.int64]
type FloatArray = NDArray[np.float64]


@dataclass(frozen=True, slots=True)
class RawSlabLayer:
    slab_y: IntArray
    x0: FloatArray
    x1: FloatArray


@dataclass(frozen=True, slots=True)
class RawSlabOrientation:
    block_id: int
    orient_idx: int
    bbox: BBox
    layers: tuple[RawSlabLayer, ...]


@dataclass(frozen=True, slots=True)
class RawSlabBuildResult:
    scale: int
    orientations: tuple[RawSlabOrientation, ...]


def build_raw_slab_orientations(
    instance: Instance,
    *,
    scale_power: int,
    batch_size: int = 4096,
    workers: int = 1,
) -> RawSlabBuildResult:
    """Calculate raw Shapely strip-intersection bounds for every orientation layer."""

    orientation_layout: list[tuple[int, int, BBox, int]] = []
    polygons: list[BaseGeometry] = []
    normalized_scale_power = max(0, int(scale_power))
    scale = 1 << normalized_scale_power
    for block_id, block in enumerate(instance.blocks):
        for orientation_index, orientation in enumerate(block.orientations):
            orientation_layout.append(
                (
                    block_id,
                    orientation_index,
                    orientation.bbox,
                    len(orientation.layers),
                )
            )
            polygons.extend(_valid_polygon(layer) for layer in orientation.layers)

    worker_count = max(1, min(4, int(workers)))
    if worker_count == 1 or len(polygons) <= 1:
        slab_layers = [
            _polygon_to_raw_slab_layer(polygon, scale=scale, batch_size=batch_size)
            for polygon in polygons
        ]
    else:
        with ThreadPoolExecutor(max_workers=worker_count) as executor:
            slab_layers = list(
                executor.map(
                    lambda polygon: _polygon_to_raw_slab_layer(
                        polygon,
                        scale=scale,
                        batch_size=batch_size,
                    ),
                    polygons,
                )
            )

    orientations: list[RawSlabOrientation] = []
    # Polygon layers are processed as one flat batch.  The recorded counts restore the original
    # block/orientation grouping without copying geometry through each worker task.
    next_layer_index = 0
    for block_id, orientation_index, bounding_box, layer_count in orientation_layout:
        layers = tuple(slab_layers[next_layer_index : next_layer_index + layer_count])
        next_layer_index += layer_count
        orientations.append(
            RawSlabOrientation(
                block_id=block_id,
                orient_idx=orientation_index,
                bbox=bounding_box,
                layers=layers,
            )
        )
    return RawSlabBuildResult(scale=scale, orientations=tuple(orientations))


def _polygon_to_raw_slab_layer(
    polygon: BaseGeometry,
    *,
    scale: int,
    batch_size: int,
) -> RawSlabLayer:
    min_x, min_y, max_x, max_y = polygon.bounds
    first_scaled_row = math.floor(min_y * scale)
    row_after_last = math.ceil(max_y * scale)
    if row_after_last <= first_scaled_row:
        row_after_last = first_scaled_row + 1
    slab_rows = np.arange(first_scaled_row, row_after_last, dtype=np.int64)

    raw_y_parts: list[IntArray] = []
    raw_x0_parts: list[FloatArray] = []
    raw_x1_parts: list[FloatArray] = []
    # Conservative epsilon expansion prevents floating-point contact from becoming a false gap in
    # the packed NFP.  Exact Shapely validation remains the final feasibility authority.
    clip_min_x = min_x - GEOMETRY_EPS
    clip_max_x = max_x + GEOMETRY_EPS

    for batch_start in range(0, slab_rows.size, batch_size):
        batch_rows = slab_rows[batch_start : batch_start + batch_size]
        strip_min_y = batch_rows.astype(np.float64) / scale - GEOMETRY_EPS
        strip_max_y = (batch_rows.astype(np.float64) + 1.0) / scale + GEOMETRY_EPS
        # Shapely's vectorized runtime accepts coordinate arrays although its scalar overload is
        # what static type checkers currently expose.
        strips = shapely.box(  # pyright: ignore[reportCallIssue]
            clip_min_x,
            strip_min_y,  # pyright: ignore[reportArgumentType]
            clip_max_x,
            strip_max_y,  # pyright: ignore[reportArgumentType]
        )
        clipped = shapely.intersection(polygon, strips)
        geometry_parts, source_strip_indices = shapely.get_parts(clipped, return_index=True)
        bounds = shapely.bounds(geometry_parts)
        if bounds.size == 0:
            continue
        finite_interval_mask = (
            np.isfinite(bounds[:, 0]) & np.isfinite(bounds[:, 2]) & (bounds[:, 2] >= bounds[:, 0])
        )
        if not np.any(finite_interval_mask):
            continue
        valid_strip_indices = np.asarray(source_strip_indices, dtype=np.int64)[finite_interval_mask]
        raw_y_parts.append(np.ascontiguousarray(batch_rows[valid_strip_indices]))
        raw_x0_parts.append(np.ascontiguousarray(bounds[finite_interval_mask, 0] - GEOMETRY_EPS))
        raw_x1_parts.append(np.ascontiguousarray(bounds[finite_interval_mask, 2] + GEOMETRY_EPS))

    if raw_y_parts:
        raw_y = np.ascontiguousarray(np.concatenate(raw_y_parts), dtype=np.int64)
        raw_x0 = np.ascontiguousarray(np.concatenate(raw_x0_parts), dtype=np.float64)
        raw_x1 = np.ascontiguousarray(np.concatenate(raw_x1_parts), dtype=np.float64)
    else:
        raw_y = np.empty(0, dtype=np.int64)
        raw_x0 = np.empty(0, dtype=np.float64)
        raw_x1 = np.empty(0, dtype=np.float64)

    return RawSlabLayer(slab_y=raw_y, x0=raw_x0, x1=raw_x1)


def _valid_polygon(points: FloatArray) -> BaseGeometry:
    polygon = Polygon((float(x), float(y)) for x, y in points)
    if not polygon.is_valid:
        polygon = polygon.buffer(0)
    if polygon.is_empty:
        raise ValueError("empty polygon layer is not supported")
    return polygon

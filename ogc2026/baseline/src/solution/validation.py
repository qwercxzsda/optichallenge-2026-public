from __future__ import annotations

import heapq
import math
from collections import defaultdict
from collections.abc import Iterable
from dataclasses import dataclass
from enum import IntFlag

from shapely import affinity
from shapely.geometry import Polygon
from shapely.geometry.base import BaseGeometry

from src.core.placement import Placement
from src.core.problem import Instance
from src.solution.serialization import ScheduledOperation, Solution, serialize_solution


class ExactFeasibilityError(ValueError):
    """A selected placement set cannot produce an exactly feasible operation schedule."""


class _CraneRelation(IntFlag):
    """Two-bit relation matching the native packed-NFP encoding."""

    NONE = 0
    LEFT_ABOVE_RIGHT = 1
    LEFT_BELOW_RIGHT = 2
    SPATIAL_COLLISION = LEFT_ABOVE_RIGHT | LEFT_BELOW_RIGHT


@dataclass(frozen=True, slots=True)
class _PlacedGeometry:
    placement: Placement
    bbox: tuple[float, float, float, float]
    layers: tuple[BaseGeometry, ...]


type EventKey = tuple[int, int]
type EventEdges = dict[EventKey, dict[int, set[int]]]


def serialize_feasible_solution(
    instance: Instance,
    placements: Iterable[Placement],
) -> Solution:
    """Validate selected placements with exact polygons and serialize a safe event order."""

    geometries = _placed_geometries(instance, placements)
    placements_by_block = {
        geometry.placement.block_id: geometry.placement for geometry in geometries
    }
    entry_nodes: dict[EventKey, set[int]] = defaultdict(set)
    exit_nodes: dict[EventKey, set[int]] = defaultdict(set)
    entry_edges: EventEdges = defaultdict(lambda: defaultdict(set))
    exit_edges: EventEdges = defaultdict(lambda: defaultdict(set))
    for geometry in geometries:
        placement = geometry.placement
        entry_nodes[(placement.bay_id, placement.entry)].add(placement.block_id)
        exit_nodes[(placement.bay_id, placement.exit)].add(placement.block_id)

    geometries_by_bay: dict[int, list[_PlacedGeometry]] = defaultdict(list)
    for geometry in geometries:
        geometries_by_bay[geometry.placement.bay_id].append(geometry)
    for bay_geometries in geometries_by_bay.values():
        for left_index, left in enumerate(bay_geometries):
            for right in bay_geometries[left_index + 1 :]:
                if not _intervals_overlap(left.placement, right.placement):
                    continue
                if not _bboxes_overlap(left.bbox, right.bbox):
                    continue
                relation = _exact_crane_relation(left.layers, right.layers)
                if relation == _CraneRelation.NONE:
                    continue
                _validate_crane_relation(left.placement, right.placement, relation)
                _add_same_time_precedence_edges(
                    left.placement,
                    right.placement,
                    relation,
                    entry_edges,
                    exit_edges,
                )

    operations: list[ScheduledOperation] = []
    times = sorted({time for _bay, time in entry_nodes} | {time for _bay, time in exit_nodes})
    for time in times:
        for key in sorted(key for key in exit_nodes if key[1] == time):
            operations.extend(
                ScheduledOperation(time, "EXIT", placements_by_block[block_id])
                for block_id in _topological_order(exit_nodes[key], exit_edges[key], key, "exit")
            )
        for key in sorted(key for key in entry_nodes if key[1] == time):
            operations.extend(
                ScheduledOperation(time, "ENTRY", placements_by_block[block_id])
                for block_id in _topological_order(entry_nodes[key], entry_edges[key], key, "entry")
            )
    return serialize_solution(operations)


def _placed_geometries(
    instance: Instance,
    placements: Iterable[Placement],
) -> tuple[_PlacedGeometry, ...]:
    selected = tuple(placements)
    if len(selected) != instance.num_blocks:
        raise ExactFeasibilityError("selected placements must contain every block exactly once")
    placements_by_block = {placement.block_id: placement for placement in selected}
    if sorted(placements_by_block) != list(range(instance.num_blocks)) or len(
        placements_by_block
    ) != len(selected):
        raise ExactFeasibilityError("selected placements must contain every block exactly once")

    result: list[_PlacedGeometry] = []
    for block_id in range(instance.num_blocks):
        placement = placements_by_block[block_id]
        block = instance.blocks[block_id]
        if placement.bay_id < 0 or placement.bay_id >= instance.num_bays:
            raise ExactFeasibilityError(f"block {block_id} has an invalid bay")
        if placement.orient_idx < 0 or placement.orient_idx >= len(block.orientations):
            raise ExactFeasibilityError(f"block {block_id} has an invalid orientation")
        if (
            placement.entry < block.release_time
            or placement.exit - placement.entry < block.duration
        ):
            raise ExactFeasibilityError(f"block {block_id} has an invalid occupancy window")

        bay = instance.bays[placement.bay_id]
        orientation = block.orientations[placement.orient_idx]
        bbox = (
            orientation.bbox[0] + placement.x,
            orientation.bbox[1] + placement.y,
            orientation.bbox[2] + placement.x,
            orientation.bbox[3] + placement.y,
        )
        if not all(math.isfinite(coordinate) for coordinate in bbox):
            raise ExactFeasibilityError(f"block {block_id} has non-finite geometry")
        if bbox[0] < 0.0 or bbox[1] < 0.0 or bbox[2] > bay.width or bbox[3] > bay.height:
            raise ExactFeasibilityError(f"block {block_id} exceeds its bay boundary")
        if not orientation.layers:
            raise ExactFeasibilityError(f"block {block_id} has no geometry layers")
        layers: list[BaseGeometry] = []
        try:
            for points in orientation.layers:
                polygon: BaseGeometry = Polygon((float(x), float(y)) for x, y in points)
                if not polygon.is_valid:
                    polygon = polygon.buffer(0)
                if polygon.is_empty:
                    raise ExactFeasibilityError(f"block {block_id} has an empty geometry layer")
                layers.append(affinity.translate(polygon, xoff=placement.x, yoff=placement.y))
        except ExactFeasibilityError:
            raise
        except Exception as error:
            raise ExactFeasibilityError(f"block {block_id} geometry construction failed") from error
        result.append(_PlacedGeometry(placement, bbox, tuple(layers)))
    return tuple(result)


def _exact_crane_relation(
    left_layers: tuple[BaseGeometry, ...],
    right_layers: tuple[BaseGeometry, ...],
) -> _CraneRelation:
    relation = _CraneRelation.NONE
    try:
        for left_index, left in enumerate(left_layers):
            for right_index, right in enumerate(right_layers):
                intersection = left.intersection(right)
                if intersection.is_empty or intersection.area <= 0.0:
                    continue
                if left_index >= right_index:
                    relation |= _CraneRelation.LEFT_ABOVE_RIGHT
                if left_index <= right_index:
                    relation |= _CraneRelation.LEFT_BELOW_RIGHT
    except Exception as error:
        raise ExactFeasibilityError("exact polygon intersection failed") from error
    return relation


def _validate_crane_relation(
    left: Placement,
    right: Placement,
    relation: _CraneRelation,
) -> None:
    if relation == _CraneRelation.SPATIAL_COLLISION:
        raise ExactFeasibilityError(
            f"blocks {left.block_id} and {right.block_id} spatially collide"
        )
    if relation == _CraneRelation.LEFT_ABOVE_RIGHT and (
        left.entry < right.entry or right.exit < left.exit
    ):
        raise ExactFeasibilityError(f"block {left.block_id} obstructs block {right.block_id}")
    if relation == _CraneRelation.LEFT_BELOW_RIGHT and (
        right.entry < left.entry or left.exit < right.exit
    ):
        raise ExactFeasibilityError(f"block {right.block_id} obstructs block {left.block_id}")


def _add_same_time_precedence_edges(
    left: Placement,
    right: Placement,
    relation: _CraneRelation,
    entry_edges: EventEdges,
    exit_edges: EventEdges,
) -> None:
    if left.entry == right.entry:
        key = (left.bay_id, left.entry)
        # An edge source -> target means the source operation must be emitted first.
        if relation == _CraneRelation.LEFT_ABOVE_RIGHT:
            entry_edges[key][right.block_id].add(left.block_id)
        elif relation == _CraneRelation.LEFT_BELOW_RIGHT:
            entry_edges[key][left.block_id].add(right.block_id)
    if left.exit == right.exit:
        key = (left.bay_id, left.exit)
        if relation == _CraneRelation.LEFT_ABOVE_RIGHT:
            exit_edges[key][left.block_id].add(right.block_id)
        elif relation == _CraneRelation.LEFT_BELOW_RIGHT:
            exit_edges[key][right.block_id].add(left.block_id)


def _topological_order(
    nodes: set[int],
    edges: dict[int, set[int]],
    key: EventKey,
    event_name: str,
) -> tuple[int, ...]:
    indegree = dict.fromkeys(nodes, 0)
    for source in nodes:
        for target in edges.get(source, ()):
            indegree[target] += 1
    queue = [node for node, degree in indegree.items() if degree == 0]
    heapq.heapify(queue)
    order: list[int] = []
    while queue:
        source = heapq.heappop(queue)
        order.append(source)
        for target in sorted(edges.get(source, ())):
            indegree[target] -= 1
            if indegree[target] == 0:
                heapq.heappush(queue, target)
    if len(order) != len(nodes):
        raise ExactFeasibilityError(f"{event_name} crane cycle at bay={key[0]} time={key[1]}")
    return tuple(order)


def _intervals_overlap(left: Placement, right: Placement) -> bool:
    return left.entry < right.exit and right.entry < left.exit


def _bboxes_overlap(
    left: tuple[float, float, float, float],
    right: tuple[float, float, float, float],
) -> bool:
    return (
        left[0] <= right[2] and right[0] <= left[2] and left[1] <= right[3] and right[1] <= left[3]
    )

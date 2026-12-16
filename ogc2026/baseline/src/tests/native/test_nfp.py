from __future__ import annotations

import math
import unittest
from typing import Any

from shapely.geometry import Polygon

from src import Instance, SolverParams
from src.native.testing import NativeTestProblem

type Rectangle = tuple[int, int, int, int]
type Point = tuple[float, float]
type PolygonLayer = tuple[Point, ...]
type RectangleOrientation = tuple[Rectangle, ...]
type PolygonOrientation = tuple[PolygonLayer, ...]


def _rectangle_points(rectangle: Rectangle) -> PolygonLayer:
    x_lo, y_lo, x_hi, y_hi = rectangle
    return (
        (float(x_lo), float(y_lo)),
        (float(x_hi), float(y_lo)),
        (float(x_hi), float(y_hi)),
        (float(x_lo), float(y_hi)),
    )


def _problem(
    first_orientations: tuple[PolygonOrientation, ...],
    second_orientations: tuple[PolygonOrientation, ...],
) -> dict[str, Any]:
    def block(orientations: tuple[PolygonOrientation, ...]) -> dict[str, Any]:
        return {
            "release_time": 0,
            "due_date": 10,
            "processing_time": 1,
            "workload": 1,
            "bay_preferences": [100],
            "shape": [
                {
                    "orientation": orientation_index,
                    "layers": [list(layer) for layer in layers],
                }
                for orientation_index, layers in enumerate(orientations)
            ],
        }

    return {
        "name": "nfp_oracle",
        "bays": [{"width": 512, "height": 64}],
        "weights": {"w1": 1, "w2": 0, "w3": 0},
        "blocks": [block(first_orientations), block(second_orientations)],
    }


def _rectangle_problem(
    first_orientations: tuple[RectangleOrientation, ...],
    second_orientations: tuple[RectangleOrientation, ...],
) -> dict[str, Any]:
    return _problem(
        tuple(
            tuple(_rectangle_points(rectangle) for rectangle in orientation)
            for orientation in first_orientations
        ),
        tuple(
            tuple(_rectangle_points(rectangle) for rectangle in orientation)
            for orientation in second_orientations
        ),
    )


def _layer_relation(first_layer_index: int, second_layer_index: int) -> int:
    relation = 0
    if first_layer_index >= second_layer_index:
        relation |= 1
    if first_layer_index <= second_layer_index:
        relation |= 2
    return relation


def _rectangle_relation(
    first_layers: RectangleOrientation,
    second_layers: RectangleOrientation,
    dx: int,
    dy: int,
) -> int:
    """Evaluate the conservative slab relation for integer-coordinate rectangles.

    Native slabs use epsilon-expanded closed x intervals.  Their scaled y rows remain half-open,
    so horizontal edge contact is conservative while pure vertical edge contact stays empty.
    """

    relation = 0
    for first_index, first in enumerate(first_layers):
        first_x_lo, first_y_lo, first_x_hi, first_y_hi = first
        for second_index, second in enumerate(second_layers):
            second_x_lo, second_y_lo, second_x_hi, second_y_hi = second
            overlaps_x = max(first_x_lo, second_x_lo + dx) <= min(
                first_x_hi,
                second_x_hi + dx,
            )
            overlaps_y = max(first_y_lo, second_y_lo + dy) < min(
                first_y_hi,
                second_y_hi + dy,
            )
            if overlaps_x and overlaps_y:
                relation |= _layer_relation(first_index, second_index)
    return relation


def _reverse_relation(relation: int) -> int:
    return ((relation & 1) << 1) | ((relation & 2) >> 1)


def _orientation_bounds(orientation: RectangleOrientation) -> Rectangle:
    return (
        min(layer[0] for layer in orientation),
        min(layer[1] for layer in orientation),
        max(layer[2] for layer in orientation),
        max(layer[3] for layer in orientation),
    )


def _integer_nfp_domain(
    first: RectangleOrientation,
    second: RectangleOrientation,
) -> Rectangle:
    first_x_lo, first_y_lo, first_x_hi, first_y_hi = _orientation_bounds(first)
    second_x_lo, second_y_lo, second_x_hi, second_y_hi = _orientation_bounds(second)
    # Epsilon padding retains exact integer AABB contact on both sides of each axis.
    return (
        first_x_lo - second_x_hi,
        first_y_lo - second_y_hi,
        first_x_hi - second_x_lo,
        first_y_hi - second_y_lo,
    )


def _exact_polygon_relation(
    first_layers: PolygonOrientation,
    second_layers: PolygonOrientation,
    dx: int,
    dy: int,
) -> int:
    """Return the exact positive-area relation, independently of slab rasterization."""

    relation = 0
    first_polygons = [Polygon(layer) for layer in first_layers]
    shifted_second_polygons = [
        Polygon((x + dx, y + dy) for x, y in layer) for layer in second_layers
    ]
    for first_index, first_polygon in enumerate(first_polygons):
        for second_index, second_polygon in enumerate(shifted_second_polygons):
            if first_polygon.intersection(second_polygon).area > 1e-9:
                relation |= _layer_relation(first_index, second_index)
    return relation


class PackedNfpOracleTests(unittest.TestCase):
    def test_rectangle_tables_match_independent_oracle_for_every_cell(self) -> None:
        first_orientations: tuple[RectangleOrientation, ...] = (
            ((0, 0, 3, 2),),
            ((0, 0, 2, 3), (5, -1, 8, 1)),
            ((-2, 1, 1, 4), (4, 0, 6, 2), (-2, 1, 1, 4)),
        )
        second_orientations: tuple[RectangleOrientation, ...] = (
            ((0, 0, 2, 1),),
            ((4, 0, 7, 2), (0, -2, 2, 1)),
            ((-1, 1, 2, 3), (5, -1, 6, 2), (-1, 1, 2, 3)),
        )

        seen_relations: set[int] = set()
        for scale_power in (0, 3):
            native = NativeTestProblem(
                Instance.from_dict(_rectangle_problem(first_orientations, second_orientations)),
                SolverParams(
                    max_alns_iterations=0,
                    nfp_slab_scale_power=scale_power,
                    nfp_threads=1,
                ),
            )
            for first_orientation_index, first_layers in enumerate(first_orientations):
                for second_orientation_index, second_layers in enumerate(second_orientations):
                    expected_domain = _integer_nfp_domain(first_layers, second_layers)
                    x_lo, y_lo, x_hi, y_hi = expected_domain
                    metadata = native.nfp_table_metadata(
                        0,
                        first_orientation_index,
                        1,
                        second_orientation_index,
                    )
                    self.assertEqual(
                        (
                            metadata["dx_lo"],
                            metadata["dy_lo"],
                            metadata["dx_hi"],
                            metadata["dy_hi"],
                        ),
                        expected_domain,
                    )

                    # The one-cell halo also proves that table lookups clamp safely to NFP_NONE.
                    for dx in range(x_lo - 1, x_hi + 2):
                        for dy in range(y_lo - 1, y_hi + 2):
                            expected = _rectangle_relation(first_layers, second_layers, dx, dy)
                            forward = native.nfp_relation_code(
                                0,
                                first_orientation_index,
                                1,
                                second_orientation_index,
                                dx,
                                dy,
                            )
                            reverse = native.nfp_relation_code(
                                1,
                                second_orientation_index,
                                0,
                                first_orientation_index,
                                -dx,
                                -dy,
                            )
                            with self.subTest(
                                scale_power=scale_power,
                                orientations=(first_orientation_index, second_orientation_index),
                                displacement=(dx, dy),
                            ):
                                self.assertEqual(forward, expected)
                                self.assertEqual(reverse, _reverse_relation(expected))
                            seen_relations.add(forward)

        self.assertEqual(seen_relations, {0, 1, 2, 3})

    def test_edge_contact_conservatism_is_axis_specific_and_has_no_false_negative(self) -> None:
        first = ((0, 0, 3, 2),)
        second = ((0, 0, 2, 1),)
        native = NativeTestProblem(
            Instance.from_dict(_rectangle_problem((first,), (second,))),
            SolverParams(max_alns_iterations=0, nfp_threads=1),
        )

        expected = {
            (-2, 0): 3,  # second right edge touches the first left edge
            (3, 0): 3,  # second left edge touches the first right edge
            (0, -1): 0,  # second top edge touches the first bottom edge
            (0, 2): 0,  # second bottom edge touches the first top edge
            (2, 1): 3,  # positive-area overlap on both axes
            (4, 0): 0,  # one full integer beyond horizontal contact
        }
        for displacement, relation in expected.items():
            with self.subTest(displacement=displacement):
                self.assertEqual(
                    native.nfp_relation_code(0, 0, 1, 0, *displacement),
                    relation,
                )

    def test_nonrectangular_slabs_never_omit_exact_positive_area_relations(self) -> None:
        first: PolygonOrientation = (
            ((0, 0), (4, 0), (4, 1), (1, 1), (1, 4), (0, 4)),
            ((5, 0), (8, 0), (5, 3)),
        )
        second: PolygonOrientation = (
            ((0, 0), (3, 0), (1, 3)),
            ((4, -1), (7, -1), (7, 2), (4, 2)),
        )
        native = NativeTestProblem(
            Instance.from_dict(_problem((first,), (second,))),
            SolverParams(
                max_alns_iterations=0,
                nfp_slab_scale_power=2,
                nfp_threads=1,
            ),
        )
        metadata = native.nfp_table_metadata(0, 0, 1, 0)
        exact_relations: set[int] = set()
        for dx in range(metadata["dx_lo"] - 1, metadata["dx_hi"] + 2):
            for dy in range(metadata["dy_lo"] - 1, metadata["dy_hi"] + 2):
                exact = _exact_polygon_relation(first, second, dx, dy)
                forward = native.nfp_relation_code(0, 0, 1, 0, dx, dy)
                reverse = native.nfp_relation_code(1, 0, 0, 0, -dx, -dy)
                with self.subTest(displacement=(dx, dy)):
                    # A conservative slab may add bits near a boundary, but must retain every bit
                    # required by an exact positive-area polygon intersection.
                    self.assertEqual(forward & exact, exact)
                    self.assertEqual(reverse, _reverse_relation(forward))
                exact_relations.add(exact)

        self.assertEqual(exact_relations, {0, 1, 2, 3})

    def test_packed_words_preserve_all_rectangle_cells_at_64_bit_boundaries(self) -> None:
        for dx_count in (63, 64, 65, 127, 128, 129):
            first = ((0, 0, 1, 2),)
            second = ((0, 0, dx_count - 2, 2),)
            native = NativeTestProblem(
                Instance.from_dict(_rectangle_problem((first,), (second,))),
                SolverParams(max_alns_iterations=0, nfp_threads=1),
            )
            metadata = native.nfp_table_metadata(0, 0, 1, 0)
            dy_count = metadata["dy_hi"] - metadata["dy_lo"] + 1
            with self.subTest(dx_count=dx_count):
                self.assertEqual(metadata["dx_hi"] - metadata["dx_lo"] + 1, dx_count)
                self.assertEqual(metadata["cells"], dx_count * dy_count)
                self.assertEqual(
                    metadata["bytes"],
                    16 * math.ceil(dx_count / 64) * dy_count,
                )

            for dx in range(metadata["dx_lo"] - 1, metadata["dx_hi"] + 2):
                expected = int(metadata["dx_lo"] <= dx <= metadata["dx_hi"]) * 3
                self.assertEqual(native.nfp_relation_code(0, 0, 1, 0, dx, 0), expected)
                self.assertEqual(native.nfp_relation_code(1, 0, 0, 0, -dx, 0), expected)
                # The retained AABB boundary rows are empty for pure vertical edge contact.
                self.assertEqual(
                    native.nfp_relation_code(0, 0, 1, 0, dx, metadata["dy_lo"]),
                    0,
                )
                self.assertEqual(
                    native.nfp_relation_code(0, 0, 1, 0, dx, metadata["dy_hi"]),
                    0,
                )


if __name__ == "__main__":
    unittest.main()

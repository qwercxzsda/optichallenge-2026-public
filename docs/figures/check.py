"""Read the PowerPoint drawings and test their geometry against the compiled solver."""

from __future__ import annotations

import sys
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path
from xml.etree import ElementTree as ET
from zipfile import ZipFile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import Instance, SolverParams  # noqa: E402
from src.native.testing import NativeTestProblem  # noqa: E402


@dataclass(frozen=True)
class Bar:
    text: str
    x: float
    y: float
    right: float
    red: bool


def label(element: ET.Element) -> str:
    return "".join(node.text or "" for node in element.findall(".//{*}t"))


def shapes(
    tree: ET.Element, x: float = 0, y: float = 0, sx: float = 1, sy: float = 1
) -> Iterator[Bar]:
    """Resolve nested PowerPoint groups to slide coordinates for unrotated bars."""
    for group in tree.findall("{*}grpSp"):
        transform = group.find("{*}grpSpPr/{*}xfrm")
        assert transform is not None
        offset, extent, local, size = transform
        mx = sx * int(extent.attrib["cx"]) / int(size.attrib["cx"])
        my = sy * int(extent.attrib["cy"]) / int(size.attrib["cy"])
        yield from shapes(
            group,
            x + sx * int(offset.attrib["x"]) - mx * int(local.attrib["x"]),
            y + sy * int(offset.attrib["y"]) - my * int(local.attrib["y"]),
            mx,
            my,
        )
    for shape in tree.findall("{*}sp"):
        transform = shape.find("{*}spPr/{*}xfrm")
        if transform is None:
            continue
        offset, extent = transform[:2]
        left = x + sx * int(offset.attrib["x"])
        top = y + sy * int(offset.attrib["y"])
        red = shape.find('{*}spPr/{*}solidFill/{*}srgbClr[@val="FF0000"]') is not None
        yield Bar(label(shape), left, top, left + sx * int(extent.attrib["cx"]), red)


def cross_section(panel: list[Bar], expected: tuple[int, int]) -> None:
    """Extrude each illustrated layer to unit depth without altering horizontal overlaps."""
    layers = [
        sorted((b for b in panel if b.text == f"Layer {i}"), key=lambda b: b.x) for i in range(4)
    ]
    assert list(map(len, layers)) == [2, 2, 2, 1]
    # Uniformly rescale the entire drawing so the reference points are 50 grid units apart.
    dx = 50
    scale = dx / (layers[0][1].x - layers[0][0].x)
    blocks = []
    for side, base in enumerate(layers[0]):
        polygons = []
        for pair in layers:
            if len(pair) <= side:
                continue
            left = (pair[side].x - base.x) * scale
            right = (pair[side].right - base.x) * scale
            polygons.append([(left, 0), (right, 0), (right, 1), (left, 1)])
        blocks.append(
            {
                "release_time": 0,
                "due_date": 5,
                "processing_time": 2,
                "workload": 1,
                "bay_preferences": [100],
                "shape": [{"orientation": 0, "layers": polygons}],
            }
        )
    instance = Instance.from_dict({"blocks": blocks, "bays": [{"width": 100, "height": 3}]})
    native = NativeTestProblem(instance, SolverParams(nfp_threads=1))
    lookup = native.nfp_relation_code
    actual = (lookup(0, 0, 1, 0, dx, 0), lookup(1, 0, 0, 0, -dx, 0))
    assert actual == expected, (actual, expected)
    if expected == (3, 3):
        (highlight,) = [b for b in panel if b.red]
        np.testing.assert_allclose(
            [highlight.x, highlight.right], [layers[2][1].x, layers[2][0].right], atol=1
        )


def main() -> None:
    with ZipFile(ROOT / "reports/algorithm-figures.pptx") as deck:
        slides = [ET.fromstring(deck.read(f"ppt/slides/slide{i}.xml")) for i in range(1, 19)]
        size = ET.fromstring(deck.read("ppt/presentation.xml")).find("{*}sldSz")
        assert size is not None
        midpoint = int(size.attrib["cy"]) / 2
    for page in (6, 7, 8, 9):
        tree = slides[page - 1].find(".//{*}spTree")
        assert tree is not None
        bars = list(shapes(tree))
        if page in (6, 7):
            cross_section([b for b in bars if b.y > midpoint], (3, 3) if page == 6 else (1, 2))
        cross_section([b for b in bars if b.y < midpoint], (1, 2))
    # The right-hand diagram on slide 13 shows the counts, then the bit planes from low to high.
    grids = [
        np.array(
            [[int(label(cell)) for cell in row.findall("{*}tc")] for row in table.findall("{*}tr")]
        )
        for table in slides[12].findall(".//{*}tbl")
        if len(table.findall("{*}tr")) == 4
    ]
    counts, low, middle, high = grids
    np.testing.assert_array_equal(counts, low + 2 * middle + 4 * high)
    print("PowerPoint check passed for six cross-sections, reversed lookups and counter planes.")


if __name__ == "__main__":
    main()

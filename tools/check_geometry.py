"""Compare both published sets of NFP samples to direct polygon intersections."""

from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

import numpy as np
import shapely
from numpy.typing import NDArray

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import Instance, SolverParams  # noqa: E402
from src.core.problem import OrientationSpec  # noqa: E402
from src.native.testing import NativeTestProblem  # noqa: E402

DATA = ROOT / "reports/benchmarks"
SAMPLES = (
    DATA / "01_slab_nfp/benchmark_results.csv",
    DATA / "07_stage2_training/pairs.csv",
)


def polygon_codes(
    a: OrientationSpec, b: OrientationSpec, offsets: NDArray[np.int64]
) -> NDArray[np.uint8]:
    """Set both comparison bits independently, using the original polygon vertices."""
    codes = np.zeros(len(offsets), dtype=np.uint8)
    for j, points_b in enumerate(b.layers):
        moving = np.asarray(shapely.polygons(points_b + offsets[:, None, :]), dtype=object)
        invalid = ~shapely.is_valid(moving)
        if invalid.any():
            moving[invalid] = shapely.buffer(moving[invalid], 0)
        for i, points_a in enumerate(a.layers):
            fixed = shapely.Polygon(points_a)
            if not fixed.is_valid:
                fixed = fixed.buffer(0)
            hit = shapely.area(shapely.intersection(fixed, moving)) > 0
            codes[hit] |= int(i >= j) + 2 * int(i <= j)
    return codes


def check_pair(stage: int, row: dict[str, str]) -> NDArray[np.int64]:
    name = row["problem"]
    source = ROOT / f"stage{stage}_problems" / f"{name}.json"
    data = json.loads(source.read_text(encoding="utf-8"))
    blocks = [data["blocks"][int(row[f"{side}_block"])] for side in ("first", "second")]
    for block, side in zip(blocks, ("first", "second"), strict=True):
        block["shape"] = [block["shape"][int(row[f"{side}_orient"])]]
    data["blocks"] = blocks
    instance = Instance.from_dict(data)
    native = NativeTestProblem(instance, SolverParams(nfp_threads=1))
    meta = native.nfp_table_metadata(0, 0, 1, 0)
    offsets = [
        (dx, dy)
        for dy in range(meta["dy_lo"], meta["dy_hi"] + 1)
        for dx in range(meta["dx_lo"], meta["dx_hi"] + 1)
    ]
    if len(offsets) != int(row["cells"]):
        raise AssertionError(f"{name}: unexpected table size")
    a, b = (block.orientations[0] for block in instance.blocks)
    exact = polygon_codes(a, b, np.asarray(offsets, dtype=np.int64))
    # The debug API rebuilds a table per query. Never use this loop for timings.
    lookup = native.nfp_relation_code
    forward = np.array([lookup(0, 0, 1, 0, x, y) for x, y in offsets], dtype=np.uint8)
    reverse = np.array([lookup(1, 0, 0, 0, -x, -y) for x, y in offsets], dtype=np.uint8)
    np.testing.assert_array_equal(reverse, np.array([0, 2, 1, 3], dtype=np.uint8)[forward])
    np.testing.assert_array_equal(exact & forward, exact, err_msg=f"{name}: missing direction")
    counts = np.zeros((4, 4), dtype=np.int64)
    np.add.at(counts, (exact, forward), 1)
    if counts[0, 1:].sum() != int(row["false_collision_cells"]):
        raise AssertionError(f"{name}: conservative extras differ from the published sample")
    return counts


def main() -> None:
    output = ROOT / "output" / "relations.csv"
    output.parent.mkdir(exist_ok=True)
    with output.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["stage", "training_case", "exact_code", "packed_code", "offsets"])
        for stage, sample in enumerate(SAMPLES, 1):
            counts = np.zeros((4, 4), dtype=np.int64)
            with sample.open(encoding="utf-8", newline="") as inputs:
                for row in csv.DictReader(inputs):
                    pair = check_pair(stage, row)
                    counts += pair
                    for i, j in np.argwhere(pair):
                        writer.writerow([stage, row["problem"], i, j, pair[i, j]])
            print(f"Stage {stage}: {counts.sum():,} offsets. Rows = exact, columns = packed.")
            print(counts)
    print("All reverse lookups matched. No missing direction bits. See output/relations.csv.")


if __name__ == "__main__":
    main()

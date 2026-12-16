from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any


def _require_list(data: dict[str, Any], key: str) -> list[Any]:
    value = data.get(key)
    if not isinstance(value, list):
        raise ValueError(f"problem JSON must contain a list field: {key}")
    return value


def load_problem(path: Path) -> dict[str, Any]:
    with path.open(encoding="utf-8") as file:
        data = json.load(file)

    if not isinstance(data, dict):
        raise ValueError("problem JSON root must be an object")
    return data


def orientation_counts(blocks: list[Any]) -> list[int]:
    counts: list[int] = []
    for block_index, block in enumerate(blocks):
        if not isinstance(block, dict):
            raise ValueError(f"block {block_index} must be an object")

        shapes = block.get("shape")
        if not isinstance(shapes, list):
            raise ValueError(f'block {block_index} must contain a list field: "shape"')

        counts.append(len(shapes))
    return counts


def due_dates(blocks: list[Any]) -> list[float]:
    dates: list[float] = []
    for block_index, block in enumerate(blocks):
        if not isinstance(block, dict):
            raise ValueError(f"block {block_index} must be an object")

        due_date = block.get("due_date")
        if not isinstance(due_date, int | float):
            raise ValueError(f'block {block_index} must contain a numeric field: "due_date"')

        dates.append(float(due_date))
    return dates


def layer_counts(blocks: list[Any]) -> list[int]:
    counts: list[int] = []
    for block_index, block in enumerate(blocks):
        if not isinstance(block, dict):
            raise ValueError(f"block {block_index} must be an object")

        shapes = block.get("shape")
        if not isinstance(shapes, list):
            raise ValueError(f'block {block_index} must contain a list field: "shape"')

        for orientation_index, shape in enumerate(shapes):
            if not isinstance(shape, dict):
                raise ValueError(
                    f"block {block_index} orientation {orientation_index} must be an object"
                )

            layers = shape.get("layers")
            if not isinstance(layers, list):
                raise ValueError(
                    f'block {block_index} orientation {orientation_index} must contain '
                    f'a list field: "layers"'
                )

            counts.append(len(layers))
    return counts


def print_metadata(problem_path: Path, problem: dict[str, Any]) -> None:
    bays = _require_list(problem, "bays")
    blocks = _require_list(problem, "blocks")
    orientation_count_values = orientation_counts(blocks)
    dates = due_dates(blocks)
    layer_count_values = layer_counts(blocks)

    min_count = min(orientation_count_values) if orientation_count_values else 0
    max_count = max(orientation_count_values) if orientation_count_values else 0
    mean_count = (
        sum(orientation_count_values) / len(orientation_count_values)
        if orientation_count_values
        else 0.0
    )
    min_due_date = min(dates) if dates else 0.0
    max_due_date = max(dates) if dates else 0.0
    mean_due_date = sum(dates) / len(dates) if dates else 0.0
    min_layers = min(layer_count_values) if layer_count_values else 0
    max_layers = max(layer_count_values) if layer_count_values else 0
    mean_layers = sum(layer_count_values) / len(layer_count_values) if layer_count_values else 0.0

    print(f"problem: {problem.get('name', problem_path.stem)}")
    print(f"# of bays: {len(bays)}")
    print(f"# of blocks: {len(blocks)}")
    print(f"min orientations per block: {min_count}")
    print(f"max orientations per block: {max_count}")
    print(f"mean orientations per block: {mean_count:.2f}")
    print(f"min due date: {min_due_date:g}")
    print(f"max due date: {max_due_date:g}")
    print(f"mean due date: {mean_due_date:.2f}")
    print(f"min layers per orientation: {min_layers}")
    print(f"max layers per orientation: {max_layers}")
    print(f"mean layers per orientation: {mean_layers:.2f}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Print metadata for an OGC 2026 problem JSON.")
    parser.add_argument("problem", type=Path, help="Path to a problem JSON file")
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    problem = load_problem(args.problem)
    print_metadata(args.problem, problem)


if __name__ == "__main__":
    main()

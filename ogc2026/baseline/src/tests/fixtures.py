from __future__ import annotations

import json
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[4]


def tiny_problem() -> dict[str, Any]:
    """Small deterministic instance for solver unit tests."""

    return {
        "name": "tiny",
        "bays": [{"width": 10, "height": 10}, {"width": 12, "height": 10}],
        "weights": {"w1": 10, "w2": 1, "w3": 5},
        "blocks": [
            rect_block(release=0, due=5, proc=2, workload=10, prefs=[100, 0]),
            rect_block(release=0, due=6, proc=2, workload=12, prefs=[0, 100]),
            rect_block(release=1, due=8, proc=3, workload=8, prefs=[100, 0]),
        ],
    }


def p40_numerical_contact_problem() -> dict[str, Any]:
    """Problem-40 blocks whose nominal boundary contact produces Shapely slivers."""

    source = json.loads(
        (REPO_ROOT / "stage2_problems" / "prob_40.json").read_text(encoding="utf-8")
    )
    return {
        "name": "p40_blocks_84_270",
        "bays": source["bays"],
        "weights": source["weights"],
        "blocks": [source["blocks"][84], source["blocks"][270]],
    }


def cycle_crane_problem() -> dict[str, Any]:
    """Instance with a same-time crane cycle and no same-layer overlap."""

    return {
        "name": "cycle_crane",
        "bays": [{"width": 12, "height": 4}],
        "weights": {"w1": 10, "w2": 0, "w3": 0},
        "blocks": [
            two_layer_block(
                lower_square=[[0.0, 0.0], [0.9, 0.0], [0.9, 1.0], [0.0, 1.0]],
                upper_square=[[2.0, 0.0], [2.9, 0.0], [2.9, 1.0], [2.0, 1.0]],
            ),
            two_layer_block(
                lower_square=[[0.0, 0.0], [0.9, 0.0], [0.9, 1.0], [0.0, 1.0]],
                upper_square=[[-1.0, 0.0], [-0.1, 0.0], [-0.1, 1.0], [-1.0, 1.0]],
            ),
            two_layer_block(
                lower_square=[[0.0, 0.0], [0.9, 0.0], [0.9, 1.0], [0.0, 1.0]],
                upper_square=[[-1.0, 0.0], [-0.1, 0.0], [-0.1, 1.0], [-1.0, 1.0]],
            ),
        ],
    }


def ordering_resolution_problem() -> dict[str, Any]:
    """Two blocks whose crane relation differs between slab resolutions."""

    return {
        "name": "ordering_resolution",
        "bays": [
            {"width": 85, "height": 15},
            {"width": 150, "height": 21},
            {"width": 162, "height": 24},
        ],
        "weights": {"w1": 26667, "w2": 1, "w3": 300},
        "blocks": [
            {
                "release_time": 28,
                "due_date": 44,
                "processing_time": 15,
                "workload": 307,
                "bay_preferences": [17, 11, 72],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [
                                [0.0, 0.0],
                                [-7.4842, -0.3063],
                                [-14.1871, -0.1609],
                                [-22.7885, 7.7585],
                                [-15.112, 7.7954],
                                [-8.5144, 7.4991],
                                [-1.2213, 7.5903],
                            ],
                            [
                                [5.9483, 7.7092],
                                [0.0, 0.0],
                                [-7.4842, -0.3063],
                                [-14.1871, -0.1609],
                                [-22.7885, 7.7585],
                                [-15.112, 7.7954],
                                [-8.5144, 7.4991],
                                [-1.2213, 7.5903],
                            ],
                        ],
                    }
                ],
            },
            {
                "release_time": 32,
                "due_date": 47,
                "processing_time": 15,
                "workload": 191,
                "bay_preferences": [8, 1, 91],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [
                                [0.0, 0.0],
                                [6.815, 0.3154],
                                [7.2566, 8.7103],
                                [7.1541, 12.8156],
                                [0.999, 12.3787],
                                [0.9528, 8.2948],
                            ],
                            [
                                [0.0, 0.0],
                                [6.815, 0.3154],
                                [7.2566, 8.7103],
                                [0.9528, 8.2948],
                            ],
                        ],
                    }
                ],
            },
        ],
    }


def exit_ordering_resolution_problem() -> dict[str, Any]:
    """Two blocks whose fine NFP relation reverses their exit order."""

    return {
        "name": "exit_ordering_resolution",
        "bays": [
            {"width": 68, "height": 16},
            {"width": 104, "height": 24},
            {"width": 109, "height": 27},
        ],
        "weights": {"w1": 13333, "w2": 2, "w3": 300},
        "blocks": [
            {
                "release_time": 33,
                "due_date": 60,
                "processing_time": 27,
                "workload": 192,
                "bay_preferences": [1, 96, 3],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [
                                [0.0, 0.0],
                                [-6.9059, -0.5571],
                                [-7.5717, 9.3162],
                                [-0.1699, 10.0548],
                            ]
                        ],
                    }
                ],
            },
            {
                "release_time": 18,
                "due_date": 52,
                "processing_time": 27,
                "workload": 60,
                "bay_preferences": [0, 97, 3],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [
                                [0.0, 0.0],
                                [7.5571, -0.3591],
                                [11.1511, -0.1216],
                                [12.0002, 10.5322],
                                [8.4475, 10.4255],
                                [1.1593, 10.5871],
                            ],
                            [
                                [-6.5505, -0.2211],
                                [0.0, 0.0],
                                [7.5571, -0.3591],
                                [11.1511, -0.1216],
                                [12.0002, 10.5322],
                                [8.4475, 10.4255],
                                [1.1593, 10.5871],
                                [-5.7398, 10.327],
                            ],
                        ],
                    }
                ],
            },
        ],
    }


def phi_compactness_problem() -> dict[str, Any]:
    """One block where compactness selects a strictly worse tilde candidate."""

    return {
        "name": "phi_compactness",
        "bays": [
            {"width": 5, "height": 1},
            {"width": 1, "height": 4},
        ],
        "weights": {"w1": 0, "w2": 1, "w3": 1},
        "blocks": [
            {
                "release_time": 0,
                "due_date": 10,
                "processing_time": 1,
                "workload": 1,
                "bay_preferences": [0, 100],
                "shape": [
                    {
                        "orientation": 0,
                        "layers": [
                            [[0.0, 0.0], [4.0, 0.0], [4.0, 1.0], [0.0, 1.0]],
                        ],
                    },
                    {
                        "orientation": 1,
                        "layers": [
                            [[0.0, 0.0], [1.0, 0.0], [1.0, 4.0], [0.0, 4.0]],
                        ],
                    },
                ],
            }
        ],
    }


def rect_block(
    *,
    release: int,
    due: int,
    proc: int,
    workload: int,
    prefs: list[int],
) -> dict[str, Any]:
    return {
        "release_time": release,
        "due_date": due,
        "processing_time": proc,
        "workload": workload,
        "bay_preferences": prefs,
        "shape": [
            {
                "orientation": 0,
                "layers": [
                    [[0.0, 0.0], [2.0, 0.0], [2.0, 2.0], [0.0, 2.0]],
                ],
            },
            {
                "orientation": 1,
                "layers": [
                    [[0.0, 0.0], [3.0, 0.0], [3.0, 1.0], [0.0, 1.0]],
                ],
            },
        ],
    }


def two_layer_block(
    *,
    lower_square: list[list[float]],
    upper_square: list[list[float]],
) -> dict[str, Any]:
    return {
        "release_time": 0,
        "due_date": 2,
        "processing_time": 2,
        "workload": 1,
        "bay_preferences": [100],
        "shape": [
            {
                "orientation": 0,
                "layers": [lower_square, upper_square],
            }
        ],
    }

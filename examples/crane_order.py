"""Exercise two-bit geometry, blocking counts and tied crane moves on five tiny layouts."""

from __future__ import annotations

import argparse
import sys
from itertools import permutations
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ogc2026" / "baseline"))

from src import Instance, Placement, SolverParams  # noqa: E402
from src.native.testing import NativeTestProblem, native_test_extension  # noqa: E402
from src.solution.serialization import ScheduledOperation, serialize_solution  # noqa: E402
from src.solution.validation import ExactFeasibilityError, serialize_feasible_solution  # noqa: E402
from src.tests.fixtures import cycle_crane_problem  # noqa: E402

type Rectangle = list[tuple[int, int]]
type Block = dict[str, Any]


def rect(x: int, y: int, width: int, height: int) -> Rectangle:
    return [(x, y), (x + width, y), (x + width, y + height), (x, y + height)]


def block(*layers: Rectangle) -> Block:
    return {
        "release_time": 0,
        "due_date": 20,
        "processing_time": 1,
        "workload": 1,
        "bay_preferences": [100],
        "shape": [{"orientation": 0, "layers": list(layers)}],
    }


# A always stays [4, 9). Each row gives B's stay and the codes that allow it.
# With just two blocks there is no third block to complete a precedence cycle.
WINDOWS = {
    (0, 3): {0, 1, 2, 3},  # B leaves before A arrives
    (0, 4): {0, 1, 2, 3},  # A can reuse B's position on day 4
    (2, 6): {0},  # crossing
    (2, 9): {0, 1},  # B contains A, same exit
    (2, 11): {0, 1},  # B contains A
    (4, 7): {0, 2},  # A contains B, same entry
    (4, 9): {0, 1, 2},  # both operations tied
    (4, 11): {0, 1},  # B contains A, same entry
    (5, 8): {0, 2},  # A contains B
    (5, 9): {0, 2},  # A contains B, same exit
    (7, 12): {0},  # crossing
    (9, 12): {0, 1, 2, 3},  # B can reuse A's position on day 9
    (10, 12): {0, 1, 2, 3},  # disjoint
}


def demonstrate(
    name: str, expected: int, a: Block, b: Block, dx: int, dy: int, *, check: bool
) -> None:
    data = {
        "name": name,
        "weights": {"w1": 1, "w2": 1, "w3": 1},
        "bays": [{"width": 16, "height": 12}],
        "blocks": [a, b],
    }
    instance = Instance.from_dict(data)
    native = NativeTestProblem(instance, SolverParams(nfp_threads=1))
    code = native.nfp_relation_code(0, 0, 1, 0, dx, dy)
    reverse = native.nfp_relation_code(1, 0, 0, 0, -dx, -dy)
    if code != expected or reverse != (0, 2, 1, 3)[expected]:
        raise AssertionError(f"{name}: unexpected relation {code} / {reverse}")

    first = Placement(0, 0, 0, max(0, -dx), 0, 4, 9)
    x, y = first.x + dx, first.y + dy
    masks, (x0, _, y0, _) = native.collision_masks([first], 1, 0, 0, list(WINDOWS))
    tied = "cannot coexist"
    for i, (window, allowed) in enumerate(WINDOWS.items()):
        second = Placement(1, 0, 0, x, y, *window)
        count = int(masks[i, x - x0, y - y0])
        if count != int(code not in allowed):
            raise AssertionError(f"{name} {window}: unexpected count {count}")
        try:
            solution = serialize_feasible_solution(instance, (first, second))
        except ExactFeasibilityError:
            if count == 0:
                raise
            continue
        if count:
            raise AssertionError(f"{name} {window}: expected rejection")
        if check:
            from utils import check_feasibility

            if not check_feasibility(data, solution)["feasible"]:
                raise AssertionError(f"{name} {window}: organizer rejected the schedule")
        events = solution["operations"]
        if window == (4, 9):
            orders = ["".join("AB"[int(op["block_id"])] for op in events[t]) for t in ("4", "9")]
            if code in (1, 2) and orders != (["BA", "AB"] if code == 1 else ["AB", "BA"]):
                raise AssertionError(f"{name}: unexpected tied order {orders}")
            tied = f"enter {orders[0]}, exit {orders[1]}" if code else "either order"
        if window in ((0, 4), (9, 12)):
            shared = events["4" if window == (0, 4) else "9"]
            if [op["type"] for op in shared] != ["EXIT", "ENTRY"]:
                raise AssertionError(f"{name}: departure must precede arrival")
    print(f"{code}  {name:<22} | equal stays: {tied}")


def demonstrate_cycle(*, check: bool) -> None:
    """The three columns in the slide are BA, CB and AC, read from top to bottom."""
    data = cycle_crane_problem()
    instance = Instance.from_dict(data)
    native = NativeTestProblem(instance, SolverParams(nfp_threads=1))
    blocks = [Placement(i, 0, 0, i + 1, 0, 0, 2) for i in range(3)]
    for lower, upper in ((0, 1), (1, 2), (2, 0)):
        dx = blocks[upper].x - blocks[lower].x
        if native.nfp_relation_code(lower, 0, upper, 0, dx, 0) != 2:
            raise AssertionError("Expected a one-way obstruction")
    masks, (x0, _, y0, _) = native.collision_masks(blocks[:2], 2, 0, 0, [(0, 2)])
    if masks[0, blocks[2].x - x0, -y0] != 0:
        raise AssertionError("The pairwise mask should allow this position")
    # The old graph is A -> B. The candidate adds B -> C and C -> A.
    valid, _, cycle = native_test_extension()._debug_cycle_query(2, [(0, 1)], [1], [0])
    if not valid or not cycle:
        raise AssertionError("Expected the insertion to close a cycle")
    try:
        serialize_feasible_solution(instance, blocks)
    except ExactFeasibilityError as error:
        if "entry crane cycle" not in str(error):
            raise
    else:
        raise AssertionError("Unexpected feasible order")
    if check:
        from utils import check_feasibility

        for order in permutations(blocks):
            moves = [ScheduledOperation(0, "ENTRY", p) for p in order]
            moves.extend(ScheduledOperation(2, "EXIT", p) for p in reversed(order))
            if check_feasibility(data, serialize_solution(moves))["feasible"]:
                raise AssertionError("Organizer accepted a cyclic entry order")
    print("Zero pairwise blockers, but A -> B -> C -> A has no legal first move.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Also run the organizer's checker")
    args = parser.parse_args()
    if args.check and not (ROOT / "ogc2026/baseline/utils.py").is_file():
        parser.error("Run 'make data' first")
    base = rect(0, 0, 2, 2)
    short = block(base)
    overhang = block(base, rect(0, 0, 6, 2))
    # The two L-shaped blocks cross in top view. Their lower layers never
    # meet each other, and neither do their upper layers.
    left = block(rect(0, 0, 8, 2), rect(0, 0, 2, 8))
    right = block(rect(0, 0, 8, 2), rect(6, -6, 2, 8))
    layouts = [
        ("Clear", 0, overhang, short, 8, 0),
        ("A above B", 1, overhang, short, 4, 0),
        ("B above A", 2, short, overhang, -4, 0),
        ("Same layer", 3, overhang, short, 1, 0),
        ("Opposite obstructions", 3, left, right, 0, 6),
    ]
    for layout in layouts:
        demonstrate(*layout, check=args.check)
    demonstrate_cycle(check=args.check)
    print(f"Verified {len(layouts) * len(WINDOWS)} two-block cases and a three-block cycle.")


if __name__ == "__main__":
    main()

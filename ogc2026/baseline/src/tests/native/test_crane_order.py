from __future__ import annotations

import random
import unittest

from src.native.testing import native_test_extension


def _candidate_creates_cycle(
    size: int,
    edges: list[tuple[int, int]],
    incoming: list[int],
    outgoing: list[int],
) -> bool:
    adjacency = [[] for _ in range(size)]
    for source, target in edges:
        adjacency[source].append(target)
    incoming_set = set(incoming)
    stack = list(outgoing)
    visited: set[int] = set()
    while stack:
        vertex = stack.pop()
        if vertex in incoming_set:
            return True
        if vertex not in visited:
            visited.add(vertex)
            stack.extend(adjacency[vertex])
    return False


class CraneOrderReachabilityTests(unittest.TestCase):
    def test_entry_and_exit_candidate_edge_tables(self) -> None:
        module = native_test_extension()

        self.assertEqual(
            [
                int(module._debug_classify_candidate_precedence(True, relation))
                for relation in range(4)
            ],
            [0, 2, 1, 3],
        )
        self.assertEqual(
            [
                int(module._debug_classify_candidate_precedence(False, relation))
                for relation in range(4)
            ],
            [0, 1, 2, 3],
        )

    def test_boundary_sizes_match_fresh_dfs_oracle_on_random_dags(self) -> None:
        module = native_test_extension()
        random_source = random.Random(20260727)
        for size in (0, 1, 63, 64, 65, 127, 128):
            repetitions = 1 if size == 0 else 12
            for repetition in range(repetitions):
                edges = [
                    (source, target)
                    for source in range(size)
                    for target in range(source + 1, size)
                    if random_source.random() < min(0.12, 4.0 / max(size, 1))
                ]
                incoming = [vertex for vertex in range(size) if random_source.random() < 0.16]
                outgoing = [vertex for vertex in range(size) if random_source.random() < 0.16]

                valid, one_word, creates_cycle = module._debug_cycle_query(
                    size,
                    edges,
                    incoming,
                    outgoing,
                )

                with self.subTest(size=size, repetition=repetition):
                    self.assertTrue(valid)
                    self.assertEqual(bool(one_word), size <= 64)
                    self.assertEqual(
                        bool(creates_cycle),
                        _candidate_creates_cycle(size, edges, incoming, outgoing),
                    )

    def test_direct_and_long_cycles_use_self_inclusive_reachability(self) -> None:
        module = native_test_extension()

        self.assertEqual(
            tuple(module._debug_cycle_query(2, [(0, 1)], [1], [0])),
            (True, True, True),
        )
        self.assertEqual(
            tuple(module._debug_cycle_query(7, [(idx, idx + 1) for idx in range(6)], [6], [0])),
            (True, True, True),
        )
        self.assertEqual(
            tuple(module._debug_cycle_query(65, [(idx, idx + 1) for idx in range(64)], [64], [0])),
            (True, False, True),
        )
        self.assertEqual(
            tuple(module._debug_cycle_query(1, [], [0], [0])),
            (True, True, True),
        )

    def test_only_incoming_or_only_outgoing_edges_cannot_create_cycle(self) -> None:
        module = native_test_extension()
        edges = [(0, 1), (1, 2)]

        self.assertFalse(module._debug_cycle_query(3, edges, [2], [])[2])
        self.assertFalse(module._debug_cycle_query(3, edges, [], [0])[2])

    def test_invalid_existing_graph_is_reported(self) -> None:
        valid, one_word, creates_cycle = native_test_extension()._debug_cycle_query(
            3,
            [(0, 1), (1, 2), (2, 0)],
            [],
            [],
        )

        self.assertFalse(valid)
        self.assertTrue(one_word)
        self.assertFalse(creates_cycle)


if __name__ == "__main__":
    unittest.main()

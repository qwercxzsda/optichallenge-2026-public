from __future__ import annotations

import random
import unittest
from itertools import pairwise
from typing import Any

from src import EntryEventMode
from src.native.testing import native_test_extension
from src.tests.native.temporal_oracle import temporal_schedule

Interval = tuple[int, int]
NativeSchedule = tuple[bool, list[int], list[int], list[list[int]]]


def _native_schedule(
    release_time: int,
    duration: int,
    intervals: list[Interval],
    mode: EntryEventMode,
) -> NativeSchedule:
    return native_test_extension()._debug_candidate_temporal_schedule(
        release_time,
        duration,
        intervals,
        int(mode),
    )


def _assert_schedule_matches_oracle(
    testcase: unittest.TestCase,
    actual: NativeSchedule,
    release_time: int,
    duration: int,
    intervals: list[Interval],
    mode: EntryEventMode,
) -> None:
    _dense, entries, offsets, actions = actual
    expected_entries, expected_offsets, expected_actions = temporal_schedule(
        release_time,
        duration,
        intervals,
        mode,
    )
    testcase.assertEqual(entries, expected_entries)
    testcase.assertEqual(offsets, expected_offsets)
    testcase.assertEqual([tuple(action) for action in actions], expected_actions)


class TemporalScheduleTests(unittest.TestCase):
    def test_randomized_dense_schedules_match_action_oracle(self) -> None:
        random_source = random.Random(0xD3E5E)

        for case_index in range(80):
            release_time = random_source.randint(-20, 10)
            duration = random_source.randint(1, 12)
            intervals = []
            for _ in range(random_source.randint(24, 48)):
                source_entry = release_time + random_source.randint(-5, 30)
                intervals.append((source_entry, source_entry + random_source.randint(1, 10)))

            for mode in EntryEventMode:
                actual = _native_schedule(release_time, duration, intervals, mode)
                with self.subTest(case=case_index, mode=mode):
                    self.assertTrue(actual[0])
                    _assert_schedule_matches_oracle(
                        self,
                        actual,
                        release_time,
                        duration,
                        intervals,
                        mode,
                    )

    def test_randomized_sparse_schedules_use_exact_fallback(self) -> None:
        random_source = random.Random(0xFA11BAC)

        for case_index in range(30):
            release_time = random_source.randint(-100, 100)
            duration = random_source.randint(1, 20)
            intervals = []
            for _ in range(random_source.randint(1, 8)):
                source_entry = release_time + random_source.randint(10_000, 20_000)
                intervals.append((source_entry, source_entry + random_source.randint(1, 20)))

            for mode in EntryEventMode:
                actual = _native_schedule(release_time, duration, intervals, mode)
                with self.subTest(case=case_index, mode=mode):
                    self.assertFalse(actual[0])
                    _assert_schedule_matches_oracle(
                        self,
                        actual,
                        release_time,
                        duration,
                        intervals,
                        mode,
                    )

    def test_dense_selection_includes_exact_density_threshold(self) -> None:
        dense_intervals = [(78, 79)] * 9
        sparse_intervals = dense_intervals[:-1]

        dense = _native_schedule(0, 1, dense_intervals, EntryEventMode.EXITS_ONLY)
        sparse = _native_schedule(0, 1, sparse_intervals, EntryEventMode.EXITS_ONLY)

        self.assertTrue(dense[0])  # Horizon 80 == 8 * 10 raw events.
        self.assertFalse(sparse[0])  # Horizon 80 > 8 * 9 raw events.
        _assert_schedule_matches_oracle(
            self,
            dense,
            0,
            1,
            dense_intervals,
            EntryEventMode.EXITS_ONLY,
        )
        _assert_schedule_matches_oracle(
            self,
            sparse,
            0,
            1,
            sparse_intervals,
            EntryEventMode.EXITS_ONLY,
        )

    def test_dense_selection_includes_exact_horizon_limit(self) -> None:
        at_limit = [(65_534, 65_535)] * 8_191
        beyond_limit = [(65_535, 65_536)] * 8_192

        dense = _native_schedule(0, 1, at_limit, EntryEventMode.EXITS_ONLY)
        sparse = _native_schedule(0, 1, beyond_limit, EntryEventMode.EXITS_ONLY)

        self.assertTrue(dense[0])
        self.assertFalse(sparse[0])
        _assert_schedule_matches_oracle(
            self,
            dense,
            0,
            1,
            at_limit,
            EntryEventMode.EXITS_ONLY,
        )
        _assert_schedule_matches_oracle(
            self,
            sparse,
            0,
            1,
            beyond_limit,
            EntryEventMode.EXITS_ONLY,
        )

    def test_dense_successor_indices_reach_horizon_limit(self) -> None:
        intervals = [(entry, entry + 1) for entry in range(65_535)]

        dense, entries, offsets, actions = _native_schedule(
            0,
            1,
            intervals,
            EntryEventMode.EXITS_ONLY,
        )

        self.assertTrue(dense)
        self.assertEqual(len(entries), 65_536)
        self.assertEqual(entries[0], 0)
        self.assertEqual(entries[-1], 65_535)
        self.assertEqual(offsets[-2:], [131_069, 131_070])
        self.assertEqual(actions[offsets[-2] : offsets[-1]], [[65_534, 4, 0]])

    def test_int32_boundaries_are_checked_without_overflow(self) -> None:
        int32_min = -(1 << 31)
        int32_max = (1 << 31) - 1
        intervals = [(int32_min, int32_min + 5)] * 8
        intervals += [(int32_min + 2, int32_min + 30)] * 8

        actual = _native_schedule(int32_min, 17, intervals, EntryEventMode.EXPANDED)
        self.assertTrue(actual[0])
        _assert_schedule_matches_oracle(
            self,
            actual,
            int32_min,
            17,
            intervals,
            EntryEventMode.EXPANDED,
        )

        with self.assertRaisesRegex(OverflowError, "candidate occupancy"):
            _native_schedule(
                int32_max - 2,
                4,
                [(int32_max - 1, int32_max)],
                EntryEventMode.EXPANDED,
            )

    def test_full_int32_horizon_uses_fallback_without_overflow(self) -> None:
        int32_min = -(1 << 31)
        int32_max = (1 << 31) - 1
        release_time = int32_min + 100
        intervals = [
            (int32_min + 120, int32_min + 130),
            (-4, 5),
            (int32_max - 130, int32_max - 100),
        ]

        for mode in EntryEventMode:
            actual = _native_schedule(release_time, 7, intervals, mode)
            with self.subTest(mode=mode):
                self.assertFalse(actual[0])
                _assert_schedule_matches_oracle(
                    self,
                    actual,
                    release_time,
                    7,
                    intervals,
                    mode,
                )

    def test_actions_preserve_source_order_within_each_event(self) -> None:
        intervals = [(2, 6)] * 5
        actual = _native_schedule(0, 4, intervals, EntryEventMode.EXPANDED)
        dense, entries, offsets, actions = actual

        self.assertTrue(dense)
        self.assertEqual(entries, [0, 2, 6])
        self.assertEqual(offsets, [0, 5, 10, 15])
        for begin, end in pairwise(offsets):
            self.assertEqual([action[0] for action in actions[begin:end]], list(range(5)))
        _assert_schedule_matches_oracle(
            self,
            actual,
            0,
            4,
            intervals,
            EntryEventMode.EXPANDED,
        )

    def test_batch_builder_reuses_workspace_across_dense_and_fallback_builds(self) -> None:
        cases = [
            (0, 4, EntryEventMode.EXPANDED, [(2, 6)] * 12),
            (-50, 7, EntryEventMode.SPARSIFYING, [(20_000, 20_010)]),
            (-8, 3, EntryEventMode.EXITS_ONLY, [(-7, -3)] * 8),
            (11, 2, EntryEventMode.EXPANDED, []),
        ]
        parameters = [(release, duration, int(mode)) for release, duration, mode, _ in cases]
        interval_sets = [intervals for _, _, _, intervals in cases]

        actual_schedules: list[NativeSchedule] = (
            native_test_extension()._debug_candidate_temporal_schedules(parameters, interval_sets)
        )

        self.assertEqual([schedule[0] for schedule in actual_schedules], [True, False, True, True])
        for case, actual in zip(cases, actual_schedules, strict=True):
            release_time, duration, mode, intervals = case
            _assert_schedule_matches_oracle(
                self,
                actual,
                release_time,
                duration,
                intervals,
                mode,
            )

    def test_batch_builder_rejects_nonparallel_inputs(self) -> None:
        with self.assertRaisesRegex(ValueError, "length"):
            native_test_extension()._debug_candidate_temporal_schedules(
                [(0, 1, int(EntryEventMode.EXITS_ONLY))],
                [],
            )

    def test_debug_api_rejects_invalid_synthetic_inputs(self) -> None:
        invalid_calls: tuple[tuple[Any, ...], ...] = (
            (0, 0, [], int(EntryEventMode.EXITS_ONLY)),
            (0, 1, [], 3),
            (0, 1, [(2, 2)], int(EntryEventMode.EXITS_ONLY)),
        )
        for arguments in invalid_calls:
            with self.subTest(arguments=arguments), self.assertRaises(ValueError):
                native_test_extension()._debug_candidate_temporal_schedule(*arguments)


if __name__ == "__main__":
    unittest.main()

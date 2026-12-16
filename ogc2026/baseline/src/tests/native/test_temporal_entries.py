from __future__ import annotations

import random
import unittest
from itertools import product

from src import EntryEventMode
from src.native.testing import native_test_extension
from src.tests.native.temporal_oracle import candidate_entries, forbidden_relation_codes


class CandidateEntryTests(unittest.TestCase):
    def test_event_modes_retain_the_documented_boundaries(self) -> None:
        candidate_entry_times = native_test_extension()._debug_candidate_entry_times
        intervals = [(10, 20), (30, 32)]
        expected_by_mode = {
            EntryEventMode.EXITS_ONLY: [0, 20, 32],
            EntryEventMode.EXPANDED: [0, 10, 16, 20, 28, 30, 32],
            EntryEventMode.SPARSIFYING: [0, 10, 20, 28, 32],
        }

        for mode, expected in expected_by_mode.items():
            with self.subTest(mode=mode):
                self.assertEqual(
                    candidate_entry_times(0, 4, intervals, int(mode)),
                    expected,
                )

    def test_generated_entries_match_reference_rules(self) -> None:
        candidate_entry_times = native_test_extension()._debug_candidate_entry_times
        random_source = random.Random(0xE17E)

        for case_index in range(80):
            release_time = random_source.randint(-4, 12)
            duration = random_source.randint(1, 9)
            intervals = []
            for _ in range(random_source.randint(0, 12)):
                source_entry = random_source.randint(-8, 24)
                intervals.append((source_entry, source_entry + random_source.randint(1, 10)))

            for mode in EntryEventMode:
                with self.subTest(case=case_index, mode=mode):
                    self.assertEqual(
                        candidate_entry_times(release_time, duration, intervals, int(mode)),
                        candidate_entries(release_time, duration, intervals, mode),
                    )

    def test_sparsifying_entries_cover_every_relaxing_transition(self) -> None:
        candidate_entry_times = native_test_extension()._debug_candidate_entry_times
        for start, source_duration, candidate_duration in product(
            range(2, 8),
            range(1, 7),
            range(1, 9),
        ):
            stop = start + source_duration
            expected = {0}
            previous = forbidden_relation_codes(0, candidate_duration, start, stop)
            for entry in range(1, stop + 1):
                current = forbidden_relation_codes(
                    entry,
                    entry + candidate_duration,
                    start,
                    stop,
                )
                if previous - current:
                    expected.add(entry)
                previous = current

            with self.subTest(
                start=start,
                source_duration=source_duration,
                candidate_duration=candidate_duration,
            ):
                self.assertEqual(
                    candidate_entry_times(
                        0,
                        candidate_duration,
                        [(start, stop)],
                        int(EntryEventMode.SPARSIFYING),
                    ),
                    sorted(expected),
                )


if __name__ == "__main__":
    unittest.main()

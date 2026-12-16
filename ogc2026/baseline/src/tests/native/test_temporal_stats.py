from __future__ import annotations

import unittest

from src import EntryEventMode, Instance, SolverParams
from src.core.stats import SolverStats
from src.native.testing import NativeTestProblem
from src.tests.fixtures import tiny_problem


def _two_block_temporal_problem(source_duration: int) -> Instance:
    problem = tiny_problem()
    problem["name"] = "temporal_builder_choice"
    problem["bays"] = problem["bays"][:1]
    problem["blocks"] = problem["blocks"][:2]
    first, second = problem["blocks"]
    first["processing_time"] = source_duration
    first["due_date"] = source_duration + 1
    first["bay_preferences"] = [100]
    second["processing_time"] = 1
    second["due_date"] = source_duration + 2
    second["bay_preferences"] = [100]
    return Instance.from_dict(problem)


class TemporalBuilderStatisticsTests(unittest.TestCase):
    def test_solver_statistics_distinguish_every_builder_choice(self) -> None:
        expected_by_source_duration = {
            7: (2, 0, 0),
            1_000: (1, 1, 0),
            65_536: (1, 0, 1),
        }

        for source_duration, expected in expected_by_source_duration.items():
            with self.subTest(source_duration=source_duration):
                params = SolverParams(
                    max_alns_iterations=0,
                    initial_portfolio="single",
                    event_mode=EntryEventMode.EXITS_ONLY,
                    nfp_threads=1,
                    repair_threads=1,
                )
                stats = SolverStats()
                native_problem = NativeTestProblem(
                    _two_block_temporal_problem(source_duration),
                    params,
                    stats,
                )
                native_problem.solve(params, stats, alns_time_budget_seconds=0.0)

                self.assertEqual(
                    (
                        stats.temporal_dense_schedules,
                        stats.temporal_sparse_fallback_schedules,
                        stats.temporal_wide_horizon_fallback_schedules,
                    ),
                    expected,
                )


if __name__ == "__main__":
    unittest.main()

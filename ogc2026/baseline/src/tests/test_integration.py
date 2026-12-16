from __future__ import annotations

import json
import math
import unittest
from collections.abc import Iterable
from unittest.mock import patch

import numpy as np
from myalgorithm import RETURN_MARGIN_SECONDS, _solver_timelimit
from utils import check_feasibility

from src import (
    EntryEventMode,
    Instance,
    Placement,
    ScheduleCompressionMode,
    SolverParams,
    solve,
)
from src.core.objective import evaluate_objective
from src.core.problem import BaySpec, OrientationSpec
from src.core.stats import SolverStats
from src.native.solver import NativeProblem
from src.runtime_policy import solver_params
from src.solution.finalization import finalize_solution
from src.solution.serialization import Solution
from src.solution.validation import ExactFeasibilityError, serialize_feasible_solution
from src.tests.fixtures import (
    REPO_ROOT,
    cycle_crane_problem,
    exit_ordering_resolution_problem,
    ordering_resolution_problem,
    phi_compactness_problem,
    tiny_problem,
)


def _orientation_domain(
    bay: BaySpec,
    orient: OrientationSpec,
) -> tuple[int, int, int, int] | None:
    x0, y0, x1, y1 = orient.bbox
    x_lo = math.ceil(-x0)
    x_hi = math.floor(bay.width - x1)
    y_lo = math.ceil(-y0)
    y_hi = math.floor(bay.height - y1)
    if x_lo > x_hi or y_lo > y_hi:
        return None
    return (int(x_lo), int(x_hi), int(y_lo), int(y_hi))


class NativeEndToEndTests(unittest.TestCase):
    def test_entrypoint_reserves_five_seconds_before_runtime_policy(self) -> None:
        self.assertEqual(RETURN_MARGIN_SECONDS, 5.0)
        self.assertEqual(_solver_timelimit(60.0), 55.0)
        self.assertEqual(_solver_timelimit(3.0), 0.0)

    def test_runtime_policy_uses_instance_features_and_supplied_budget(self) -> None:
        problems = {}
        for number in (21, 22, 24, 37):
            with (REPO_ROOT / f"stage1_problems/prob_{number}.json").open(encoding="utf-8") as file:
                problems[number] = json.load(file)
            problems[number]["name"] = "renamed-hidden-instance"
        repair_problems = {}
        for number in (2, 5, 10, 15, 19, 24):
            with (REPO_ROOT / f"stage2_problems/prob_{number}.json").open(encoding="utf-8") as file:
                repair_problems[number] = json.load(file)
            repair_problems[number]["name"] = "renamed-hidden-instance"

        easy = solver_params(problems[22], 330.0)
        dense = solver_params(problems[21], 330.0)
        slack_dense = solver_params(problems[24], 330.0)
        short_dense = solver_params(problems[21], 100.0)
        extreme = solver_params(problems[37], 330.0)
        short_extreme = solver_params(problems[37], 180.0)
        long_extreme = solver_params(problems[37], 660.0)

        self.assertEqual(
            (easy.destroy_profile, easy.initial_portfolio),
            ("standard", "diverse"),
        )
        self.assertEqual((dense.destroy_profile, dense.initial_portfolio), ("dense", "diverse"))
        self.assertEqual(slack_dense.destroy_profile, "dense")
        self.assertEqual(dense.update_interval, 50)
        self.assertEqual(short_dense.destroy_profile, "dense_compact")
        self.assertEqual(
            (extreme.destroy_profile, extreme.initial_portfolio),
            ("extreme_compact", "diverse"),
        )
        self.assertEqual(extreme.update_interval, 20)
        self.assertEqual(short_extreme.destroy_profile, "extreme_compact")
        self.assertEqual(long_extreme.destroy_profile, "extreme")
        self.assertEqual(easy.alns_timelimit, 330.0)

        default_repair = solver_params(repair_problems[5], 480.0)
        geometry_repair = solver_params(repair_problems[10], 480.0)
        multi_bay_repair = solver_params(repair_problems[24], 480.0)
        dense_multi_bay_repair = solver_params(repair_problems[19], 480.0)
        large_repair = solver_params(repair_problems[2], 480.0)
        large_preference_repair = solver_params(repair_problems[15], 480.0)
        self.assertFalse(default_repair.include_long_full_bbox_repair)
        self.assertFalse(geometry_repair.include_long_full_bbox_repair)
        self.assertTrue(multi_bay_repair.include_long_full_bbox_repair)
        self.assertTrue(dense_multi_bay_repair.include_long_full_bbox_repair)
        self.assertTrue(multi_bay_repair.include_global_preference_destroy)
        self.assertFalse(dense_multi_bay_repair.include_global_preference_destroy)
        self.assertTrue(multi_bay_repair.include_target_bay_blocker_destroy)
        self.assertFalse(dense_multi_bay_repair.include_target_bay_blocker_destroy)
        self.assertFalse(large_repair.include_long_full_bbox_repair)
        for params in (default_repair, geometry_repair, multi_bay_repair, large_repair):
            self.assertEqual(params.initial_portfolio, "diverse")
            self.assertEqual(params.repair_noise_weight, 10.0)
        for params in (default_repair, geometry_repair, large_repair):
            self.assertIsNone(params.repair_reaction)
        self.assertEqual(multi_bay_repair.repair_reaction, 0.1)
        self.assertEqual(dense_multi_bay_repair.repair_reaction, 0.1)
        self.assertEqual(geometry_repair.cooling, 0.01)
        self.assertEqual(geometry_repair.event_mode, EntryEventMode.SPARSIFYING)
        self.assertTrue(geometry_repair.ranked_zero_wait_repair_order)
        for params in (default_repair, multi_bay_repair, large_repair):
            self.assertEqual(params.event_mode, EntryEventMode.EXPANDED)
            self.assertFalse(params.ranked_zero_wait_repair_order)
        self.assertEqual(default_repair.cooling, SolverParams().cooling)
        self.assertEqual(
            large_repair.schedule_compression,
            ScheduleCompressionMode.STRICT_BESTS_AND_FINAL,
        )
        self.assertEqual(
            large_preference_repair.schedule_compression,
            ScheduleCompressionMode.FINAL_ONLY,
        )
        for params in (default_repair, geometry_repair, multi_bay_repair):
            self.assertEqual(
                params.schedule_compression,
                ScheduleCompressionMode.FINAL_ONLY,
            )

    def test_solver_parameter_defaults_and_instance_domains(self) -> None:
        params = SolverParams()
        instance = Instance.from_dict(tiny_problem())

        self.assertEqual(params.alns_timelimit, 90.0)
        self.assertEqual(params.nfp_threads, 4)
        self.assertEqual(params.nfp_slab_scale_power, 3)
        self.assertEqual(params.slab_batch_size, 8192)
        self.assertEqual(params.temperature_fraction, 0.01)
        self.assertEqual(params.cooling, 0.001)
        self.assertEqual(params.destroy_profile, "standard")
        self.assertEqual(params.min_destroy, 12)
        self.assertEqual(params.max_destroy, 20)
        self.assertEqual(params.initial_portfolio, "diverse")
        self.assertEqual(params.schedule_compression, ScheduleCompressionMode.DISABLED)
        self.assertFalse(params.ranked_zero_wait_repair_order)
        self.assertFalse(params.include_long_full_bbox_repair)
        self.assertEqual(params.bbox_growth_scale, 200.0)
        self.assertEqual(params.block_area_scale, 160.0)
        self.assertEqual(params.repair_noise_weight, 0.0)
        self.assertIsNone(params.repair_reaction)
        self.assertEqual(params.update_interval, 20)
        self.assertEqual(params.smoothing, 0.12)
        self.assertEqual(instance.num_bays, 2)
        self.assertEqual(instance.num_blocks, 3)
        self.assertTrue(np.all(instance.bay_area_weights > 0.0))
        self.assertEqual(
            _orientation_domain(instance.bays[0], instance.blocks[0].orientations[0]),
            (0, 8, 0, 8),
        )

    def test_native_direct_placements_and_objectives_match_python(self) -> None:
        problem = tiny_problem()
        instance = Instance.from_dict(problem)
        params = SolverParams(
            max_alns_iterations=4,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
        )
        stats = SolverStats()
        native = NativeProblem(instance, params, stats).solve(
            params,
            stats,
            alns_time_budget_seconds=0.0,
        )
        incumbent = tuple(sorted(native.placements, key=lambda placement: placement.block_id))

        self.assertEqual(len(incumbent), instance.num_blocks)
        self.assertEqual(
            sorted(placement.block_id for placement in incumbent),
            list(range(instance.num_blocks)),
        )
        incumbent_objective = evaluate_objective(instance, incumbent)
        final_result = finalize_solution(instance, incumbent)
        final_objective = evaluate_objective(instance, final_result.placements)

        self.assertIsNone(final_result.validation_error)
        self.assertEqual(final_result.placements, incumbent)
        self.assertEqual(native.objective, incumbent_objective)
        self.assertEqual(native.objective, final_objective)
        self.assertEqual(stats.alns_best_objective, incumbent_objective.objective)
        self.assertEqual(stats.alns_start_objective, native.initial_objective.objective)
        validation = check_feasibility(
            problem,
            serialize_feasible_solution(instance, incumbent),
        )
        self.assertTrue(validation["feasible"], validation["violations"])

    def test_phi_limit_preserves_candidate_cap_and_compactness_choice(self) -> None:
        instance = Instance.from_dict(phi_compactness_problem())
        for phi_num, expected_candidates in ((1, 2), (4, 3)):
            with self.subTest(phi_num=phi_num):
                params = SolverParams(
                    max_alns_iterations=0,
                    nfp_threads=1,
                    initial_portfolio="single",
                    compactness_weight=100.0,
                    objective_weight=1.0,
                    slack_weight=0.0,
                    phi_num=phi_num,
                )
                stats = SolverStats()

                native = NativeProblem(instance, params).solve(
                    params,
                    stats,
                    alns_time_budget_seconds=0.0,
                )

                self.assertEqual(len(native.placements), 1)
                self.assertEqual(native.placements[0].bay_id, 0)
                self.assertEqual(stats.candidates_generated, expected_candidates)

    def test_nonpositive_phi_limit_is_rejected(self) -> None:
        instance = Instance.from_dict(phi_compactness_problem())
        params = SolverParams(max_alns_iterations=0, nfp_threads=1, phi_num=0)
        native = NativeProblem(instance, params)

        with self.assertRaisesRegex(ValueError, "phi_num must be positive"):
            native.solve(params, SolverStats(), alns_time_budget_seconds=0.0)

    def test_tiny_cycle_and_resolution_fixtures_pass_official_validation(self) -> None:
        fixtures = (
            (tiny_problem, 3),
            (cycle_crane_problem, 3),
            (ordering_resolution_problem, 3),
            (exit_ordering_resolution_problem, 4),
        )
        for problem_factory, scale_power in fixtures:
            with self.subTest(problem=problem_factory.__name__):
                problem = problem_factory()
                result = solve(
                    problem,
                    SolverParams(
                        max_alns_iterations=0,
                        nfp_slab_scale_power=scale_power,
                        nfp_threads=4,
                    ),
                )
                validation = check_feasibility(problem, result.solution)

                self.assertTrue(validation["feasible"], validation["violations"])
                self.assertEqual(validation["stage"], 5)
                self.assertEqual(len(result.placements), len(problem["blocks"]))
                self.assertEqual(
                    [placement.block_id for placement in result.placements],
                    list(range(len(problem["blocks"]))),
                )
                self.assertEqual(result.stats.feasibility_fallbacks, 0)

    def test_solver_returns_a_feasible_serial_fallback_after_exact_rejection(self) -> None:
        problem = tiny_problem()
        calls = 0

        def reject_once(instance: Instance, placements: Iterable[Placement]) -> Solution:
            nonlocal calls
            calls += 1
            if calls == 1:
                raise ExactFeasibilityError("injected invalid incumbent")
            return serialize_feasible_solution(instance, placements)

        with patch(
            "src.solution.validation.serialize_feasible_solution",
            side_effect=reject_once,
        ):
            result = solve(
                problem,
                SolverParams(max_alns_iterations=0, nfp_threads=1),
            )

        validation = check_feasibility(problem, result.solution)
        self.assertTrue(validation["feasible"], validation["violations"])
        self.assertEqual(result.stats.feasibility_fallbacks, 1)
        self.assertGreater(result.stats.feasibility_seconds, 0.0)
        self.assertEqual(calls, 2)

    def test_one_and_four_nfp_thread_settings_are_bit_deterministic_on_real_problem(self) -> None:
        problem_path = REPO_ROOT / "stage1_problems" / "prob_1.json"
        with problem_path.open(encoding="utf-8") as file:
            problem = json.load(file)
        results = []
        for threads in (1, 4):
            results.append(
                solve(
                    problem,
                    SolverParams(
                        max_alns_iterations=2,
                        nfp_slab_scale_power=1,
                        nfp_threads=threads,
                        phi_num=2,
                        min_destroy=2,
                        max_destroy=2,
                        seed=2026,
                    ),
                )
            )

        self.assertEqual(results[0].placements, results[1].placements)
        self.assertEqual(results[0].solution, results[1].solution)
        self.assertEqual(results[0].objective, results[1].objective)
        expected_tables = sum(
            len(first["shape"]) * len(second["shape"])
            for first_id, first in enumerate(problem["blocks"])
            for second in problem["blocks"][first_id + 1 :]
        )
        for result in results:
            validation = check_feasibility(problem, result.solution)
            self.assertTrue(validation["feasible"], validation["violations"])
            self.assertEqual(result.stats.iterations, 2)
            self.assertEqual(result.stats.nfp_tables_built, expected_tables)
            self.assertGreater(result.stats.nfp_seconds, 0.0)

    def test_strict_best_compression_does_not_repeat_the_final_pass(self) -> None:
        problem_path = REPO_ROOT / "stage1_problems" / "prob_1.json"
        with problem_path.open(encoding="utf-8") as file:
            instance = Instance.from_dict(json.load(file))
        params = SolverParams(
            max_alns_iterations=20,
            min_destroy=2,
            max_destroy=2,
            nfp_slab_scale_power=1,
            nfp_threads=4,
            repair_threads=4,
            initial_portfolio="single",
            update_interval=0,
            schedule_compression=ScheduleCompressionMode.STRICT_BESTS_AND_FINAL,
        )
        stats = SolverStats()

        NativeProblem(instance, params, stats).solve(
            params,
            stats,
            alns_time_budget_seconds=0.0,
        )

        self.assertGreater(stats.improved, 0)
        self.assertEqual(stats.schedule_compression_calls, stats.improved)

    def test_production_native_facade_has_no_debug_adapters(self) -> None:
        self.assertFalse(hasattr(NativeProblem, "nfp_relation_code"))
        self.assertFalse(hasattr(NativeProblem, "collision_masks"))


if __name__ == "__main__":
    unittest.main()

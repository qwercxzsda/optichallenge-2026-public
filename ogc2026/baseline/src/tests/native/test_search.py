from __future__ import annotations

import unittest
from dataclasses import replace
from typing import Literal

from src import Instance, Placement, ScheduleCompressionMode, SolverParams
from src.core.objective import evaluate_objective
from src.core.stats import SolverStats
from src.native.payload import (
    solver_params_to_native_payload,
    update_stats_from_native_payload,
)
from src.native.solver import NativeSolveResult
from src.native.testing import NativeTestProblem, native_test_extension
from src.tests.fixtures import cycle_crane_problem, tiny_problem


def _native_solve(
    instance: Instance,
    params: SolverParams,
    *,
    alns_timelimit: float,
) -> tuple[NativeSolveResult, SolverStats]:
    stats = SolverStats()
    result = NativeTestProblem(instance, params, stats).solve(
        params,
        stats,
        alns_time_budget_seconds=alns_timelimit,
    )
    return result, stats


class NativeSearchBehaviorTests(unittest.TestCase):
    def test_relation_preserving_schedule_compression_finds_earliest_times(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(nfp_threads=1, repair_threads=1)
        native = NativeTestProblem(instance, params)
        placements = [
            Placement(0, 0, 0, 0, 0, 10, 12),
            Placement(1, 0, 0, 0, 0, 20, 22),
            Placement(2, 1, 0, 0, 0, 10, 13),
        ]

        compressed = native.compress_schedule(placements)

        self.assertEqual(
            [(placement.entry, placement.exit) for placement in compressed],
            [(0, 2), (2, 4), (1, 4)],
        )
        self.assertEqual(
            [placement.as_key()[:5] for placement in compressed],
            [placement.as_key()[:5] for placement in placements],
        )
        self.assertEqual(native.compress_schedule(compressed), compressed)

    def test_schedule_compression_preserves_nested_crane_order(self) -> None:
        instance = Instance.from_dict(cycle_crane_problem())
        native = NativeTestProblem(instance, SolverParams(nfp_threads=1, repair_threads=1))
        placements = [
            Placement(0, 0, 0, 0, 0, 10, 20),
            Placement(1, 0, 0, 1, 0, 12, 18),
            Placement(2, 0, 0, 8, 0, 10, 12),
        ]
        self.assertEqual(native.nfp_relation_code(0, 0, 1, 0, 1, 0), 2)

        compressed = native.compress_schedule(placements)

        self.assertEqual(
            [(placement.entry, placement.exit) for placement in compressed],
            [(0, 4), (1, 3), (0, 2)],
        )
        self.assertEqual(native.compress_schedule(compressed), compressed)

    def test_schedule_compression_modes_control_the_final_pass(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        expected_calls = {
            ScheduleCompressionMode.DISABLED: 0,
            ScheduleCompressionMode.FINAL_ONLY: 1,
            ScheduleCompressionMode.STRICT_BESTS_AND_FINAL: 1,
        }
        for mode, calls in expected_calls.items():
            with self.subTest(mode=mode):
                params = SolverParams(
                    max_alns_iterations=0,
                    nfp_threads=1,
                    repair_threads=1,
                    schedule_compression=mode,
                )
                result, stats = _native_solve(instance, params, alns_timelimit=0.0)

                self.assertEqual(stats.schedule_compression_calls, calls)
                self.assertGreaterEqual(stats.schedule_compression_objective_reduction, 0.0)
                self.assertLessEqual(
                    evaluate_objective(instance, result.placements).objective,
                    stats.alns_best_objective,
                )

    def test_sequential_initial_portfolio_matches_across_candidate_thread_counts(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        portfolios: tuple[tuple[Literal["single", "diverse"], int], ...] = (
            ("single", 1),
            ("diverse", 8),
        )
        for portfolio, expected_starts in portfolios:
            with self.subTest(portfolio=portfolio):
                base = SolverParams(
                    alns_timelimit=0.0,
                    max_alns_iterations=None,
                    nfp_threads=1,
                    repair_threads=1,
                    initial_portfolio=portfolio,
                )
                single_result, single_stats = _native_solve(
                    instance,
                    base,
                    alns_timelimit=0.0,
                )
                multi_result, multi_stats = _native_solve(
                    instance,
                    replace(base, repair_threads=4),
                    alns_timelimit=0.0,
                )

                self.assertEqual(single_result.placements, multi_result.placements)
                self.assertEqual(
                    single_result.initial_objective,
                    multi_result.initial_objective,
                )
                self.assertEqual(single_stats.initial_solutions, expected_starts)
                self.assertEqual(multi_stats.initial_solutions, expected_starts)
                self.assertEqual(single_stats.initial_operator, multi_stats.initial_operator)
                for field in (
                    "masks_built",
                    "masks_updated",
                    "candidates_generated",
                    "forced_placements",
                    "candidate_tasks",
                    "candidate_tasks_started",
                    "candidate_tasks_skipped",
                    "temporal_dense_schedules",
                    "temporal_sparse_fallback_schedules",
                    "temporal_wide_horizon_fallback_schedules",
                    "bounding_box_scores_computed",
                ):
                    self.assertEqual(
                        getattr(single_stats, field),
                        getattr(multi_stats, field),
                        field,
                    )

    def test_parallel_candidate_engine_matches_single_worker_ordered_merge(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        single_params = SolverParams(
            max_alns_iterations=20,
            update_interval=0,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
            repair_threads=1,
        )

        single_result, single_stats = _native_solve(
            instance,
            single_params,
            alns_timelimit=0.0,
        )
        parallel_result, parallel_stats = _native_solve(
            instance,
            replace(single_params, repair_threads=4),
            alns_timelimit=0.0,
        )

        self.assertEqual(single_result.placements, parallel_result.placements)
        self.assertEqual(single_stats.forced_placements, 0)
        self.assertEqual(parallel_stats.forced_placements, 0)
        self.assertGreater(parallel_stats.candidate_tasks, 0)
        self.assertEqual(
            parallel_stats.candidate_tasks,
            parallel_stats.candidate_tasks_started + parallel_stats.candidate_tasks_skipped,
        )
        self.assertGreater(parallel_stats.crane_cache_builds, 0)
        self.assertGreater(parallel_stats.temporal_dense_schedules, 0)
        self.assertEqual(parallel_stats.temporal_sparse_fallback_schedules, 0)
        self.assertEqual(parallel_stats.temporal_wide_horizon_fallback_schedules, 0)
        self.assertEqual(
            (
                single_stats.temporal_dense_schedules,
                single_stats.temporal_sparse_fallback_schedules,
                single_stats.temporal_wide_horizon_fallback_schedules,
            ),
            (
                parallel_stats.temporal_dense_schedules,
                parallel_stats.temporal_sparse_fallback_schedules,
                parallel_stats.temporal_wide_horizon_fallback_schedules,
            ),
        )
        self.assertGreater(
            parallel_stats.crane_cache_requests,
            parallel_stats.crane_cache_builds,
        )

    def test_candidate_noise_is_reproducible_across_worker_counts(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=20,
            update_interval=0,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
            repair_threads=1,
            repair_noise_weight=1.0,
        )

        single_result, _ = _native_solve(instance, params, alns_timelimit=0.0)
        parallel_result, _ = _native_solve(
            instance,
            replace(params, repair_threads=4),
            alns_timelimit=0.0,
        )

        self.assertEqual(single_result.placements, parallel_result.placements)

        noisy_initial, _ = _native_solve(
            instance,
            replace(params, max_alns_iterations=0),
            alns_timelimit=0.0,
        )
        plain_initial, _ = _native_solve(
            instance,
            replace(params, max_alns_iterations=0, repair_noise_weight=0.0),
            alns_timelimit=0.0,
        )
        self.assertEqual(noisy_initial.placements, plain_initial.placements)

    def test_fixed_iteration_limit_is_exact(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=7,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
        )

        result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(stats.iterations, 7)
        self.assertLessEqual(stats.improved, stats.accepted)
        self.assertLessEqual(stats.accepted_worse, stats.accepted)
        self.assertLessEqual(stats.accepted, stats.iterations)
        destroy_stats = (
            stats.destroy_operator_repair_seconds,
            stats.destroy_operator_iterations,
            stats.destroy_operator_rewards,
            stats.destroy_operator_final_weights,
            stats.destroy_operator_removal_counts,
        )
        repair_stats = (
            stats.repair_operator_seconds,
            stats.repair_operator_iterations,
            stats.repair_operator_rewards,
            stats.repair_operator_improvements,
            stats.repair_operator_final_weights,
        )
        self.assertTrue(
            all(len(values) == len(stats.destroy_operator_names) for values in destroy_stats)
        )
        self.assertTrue(
            all(len(values) == len(stats.repair_operator_names) for values in repair_stats)
        )
        self.assertGreater(len(stats.destroy_operator_names), 1)
        self.assertGreater(len(stats.repair_operator_names), 1)
        self.assertEqual(sum(stats.destroy_operator_iterations), stats.iterations)
        self.assertEqual(sum(stats.repair_operator_iterations), stats.iterations)
        self.assertEqual(sum(stats.repair_operator_improvements), stats.improved)
        self.assertAlmostEqual(
            sum(stats.repair_operator_rewards),
            sum(stats.destroy_operator_rewards),
            places=9,
        )
        self.assertAlmostEqual(
            sum(stats.destroy_operator_repair_seconds),
            stats.repair_seconds,
            places=9,
        )
        self.assertAlmostEqual(sum(stats.repair_operator_seconds), stats.repair_seconds, places=9)
        self.assertAlmostEqual(
            stats.alns_final_temperature,
            stats.alns_initial_temperature * params.cooling,
        )
        self.assertTrue(
            all(
                params.min_destroy <= count <= params.max_destroy
                for count in stats.destroy_operator_removal_counts
            )
        )
        self.assertEqual(len(result.placements), instance.num_blocks)

    def test_zero_deadline_is_checked_only_after_initial_construction(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            alns_timelimit=0.0,
            max_alns_iterations=None,
            nfp_threads=1,
        )

        result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(stats.iterations, 0)
        self.assertEqual(stats.initial_solutions, 8)
        self.assertEqual(len(result.placements), instance.num_blocks)
        self.assertEqual(stats.forced_placements, 0)

    def test_iteration_limit_overrides_zero_time_budget(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            alns_timelimit=0.0,
            max_alns_iterations=1,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(stats.iterations, 1)

    def test_iteration_limit_does_not_change_initial_construction(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        initial_only_params = SolverParams(
            max_alns_iterations=0,
            min_destroy=1,
            max_destroy=1,
            nfp_threads=1,
            initial_portfolio="diverse",
        )

        initial_only_result, initial_only_stats = _native_solve(
            instance,
            initial_only_params,
            alns_timelimit=0.0,
        )
        alns_result, alns_stats = _native_solve(
            instance,
            replace(initial_only_params, max_alns_iterations=2),
            alns_timelimit=0.0,
        )

        self.assertEqual(initial_only_result.initial_objective, alns_result.initial_objective)
        self.assertEqual(initial_only_stats.initial_solutions, 8)
        self.assertEqual(alns_stats.initial_solutions, 8)
        self.assertEqual(initial_only_stats.initial_operator, alns_stats.initial_operator)

    def test_cost_controls_update_weights_and_fixed_destroy_size_portfolio(self) -> None:
        problem = tiny_problem()
        problem["blocks"] *= 4
        instance = Instance.from_dict(problem)
        params = SolverParams(
            max_alns_iterations=80,
            min_destroy=1,
            max_destroy=3,
            update_interval=1,
            operator_reaction=1.0,
            temperature_fraction=0.0,
            nfp_threads=1,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(sum(stats.destroy_operator_iterations), stats.iterations)
        self.assertEqual(stats.accepted_worse, 0)
        self.assertTrue(
            any(count > params.min_destroy for count in stats.destroy_operator_removal_counts)
        )
        self.assertTrue(any(weight != 1.0 for weight in stats.destroy_operator_final_weights))

    def test_explicit_negative_iteration_limit_is_clamped_to_zero(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=-1,
            nfp_threads=1,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.02)

        self.assertEqual(stats.iterations, 0)

    def test_bbox_initial_starts_record_compactness_score_work(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=1,
            nfp_threads=1,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertGreater(stats.bounding_box_scores_computed, 0)

    def test_initial_portfolios_build_the_expected_number_of_starts(self) -> None:
        instance = Instance.from_dict(tiny_problem())

        starts_by_portfolio = {}
        for portfolio in ("single", "diverse"):
            params = SolverParams(
                max_alns_iterations=0,
                nfp_threads=1,
                initial_portfolio=portfolio,
            )
            _result, stats = _native_solve(instance, params, alns_timelimit=0.0)
            starts_by_portfolio[portfolio] = stats.initial_solutions
            self.assertEqual(stats.iterations, 0)
            if portfolio == "single":
                self.assertEqual(stats.initial_operator, "initial_release_official")

        self.assertEqual(
            starts_by_portfolio,
            {"single": 1, "diverse": 8},
        )

    def test_standard_destroy_profile_keeps_selected_mixtures(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            destroy_profile="standard",
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertIn("slack_related_q04", stats.destroy_operator_names)
        self.assertIn("mix_objective_r4_q06", stats.destroy_operator_names)
        self.assertIn("mix_schedule_r2_q06", stats.destroy_operator_names)
        self.assertIn("mix_space_r2_q06", stats.destroy_operator_names)
        self.assertNotIn("slack_related_q16", stats.destroy_operator_names)
        self.assertEqual(len(stats.destroy_operator_names), 14)

    def test_global_preference_destroy_is_opt_in(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            include_global_preference_destroy=True,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertIn("preference_global_q08", stats.destroy_operator_names)

    def test_target_bay_blocker_destroy_is_opt_in(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            include_target_bay_blocker_destroy=True,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertIn("target_bay_blockers_q08", stats.destroy_operator_names)

    def test_ranked_zero_wait_repair_order_is_seeded_and_materialized(self) -> None:
        ranked_order = native_test_extension()._debug_ranked_window_order
        block_ids = list(range(10))
        self.assertEqual(
            ranked_order(block_ids, 3, 0.7, 2026),
            [0, 2, 3, 4, 1, 6, 5, 9, 7, 8],
        )
        self.assertEqual(ranked_order(block_ids, 1, 0.7, 2026), block_ids)

        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            ranked_zero_wait_repair_order=True,
        )
        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(len(stats.repair_operator_names), 13)
        self.assertEqual(
            len([name for name in stats.repair_operator_names if "_ranked_window3" in name]),
            5,
        )

    def test_compact_destroy_profiles_keep_only_budget_effective_operators(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        names_by_profile = {}
        for profile in ("dense_compact", "extreme_compact"):
            params = SolverParams(
                max_alns_iterations=0,
                nfp_threads=1,
                destroy_profile=profile,
            )
            _result, stats = _native_solve(instance, params, alns_timelimit=0.0)
            names_by_profile[profile] = stats.destroy_operator_names

        self.assertEqual(len(names_by_profile["dense_compact"]), 12)
        self.assertIn("preference_related_q08", names_by_profile["dense_compact"])
        self.assertEqual(len(names_by_profile["extreme_compact"]), 8)
        self.assertNotIn("waiting_q06", names_by_profile["extreme_compact"])

    def test_dense_destroy_profile_adds_objective_and_preference_neighborhoods(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            destroy_profile="dense",
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertIn("objective_related_q04", stats.destroy_operator_names)
        self.assertIn("preference_related_q08", stats.destroy_operator_names)

    def test_extreme_destroy_profile_omits_preference_neighborhood(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            destroy_profile="extreme",
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertIn("objective_related_q04", stats.destroy_operator_names)
        self.assertNotIn("preference_related_q08", stats.destroy_operator_names)

    def test_repair_portfolio_keeps_tuned_search_mix_and_one_bbox_operator(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
        )

        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(
            stats.repair_operator_names,
            (
                "constrained_medium",
                "long_bbox",
                "preference_fast",
                "urgent_fast",
                "random_fast",
                "constrained_fast",
                "release_medium",
                "large_full",
                "release_pref_area_greedy",
                "release_obj_height_greedy",
                "large_obj_height_greedy",
                "hybrid_obj_area_greedy",
                "preference_pref_height_greedy",
            ),
        )

    def test_optional_long_full_bbox_keeps_the_diverse_repair_portfolio(self) -> None:
        instance = Instance.from_dict(tiny_problem())
        params = SolverParams(
            max_alns_iterations=0,
            nfp_threads=1,
            include_long_full_bbox_repair=True,
        )
        _result, stats = _native_solve(instance, params, alns_timelimit=0.0)

        self.assertEqual(
            stats.repair_operator_names,
            (
                "constrained_medium",
                "long_bbox",
                "preference_fast",
                "urgent_fast",
                "random_fast",
                "constrained_fast",
                "release_medium",
                "long_full_bbox",
                "large_full",
                "release_pref_area_greedy",
                "release_obj_height_greedy",
                "large_obj_height_greedy",
                "hybrid_obj_area_greedy",
                "preference_pref_height_greedy",
            ),
        )


class NativeAlnsPolicyTests(unittest.TestCase):
    def test_elapsed_temperature_uses_terminal_ratio_and_supports_no_annealing(self) -> None:
        temperature = native_test_extension()._debug_alns_temperature

        self.assertAlmostEqual(temperature(10_000.0, 0.01, 0.01, 0.0), 100.0)
        self.assertAlmostEqual(temperature(10_000.0, 0.01, 0.01, 0.5), 10.0)
        self.assertAlmostEqual(temperature(10_000.0, 0.01, 0.01, 1.0), 1.0)
        self.assertAlmostEqual(temperature(10_000.0, 0.01, 0.01, -1.0), 100.0)
        self.assertAlmostEqual(temperature(10_000.0, 0.01, 0.01, 2.0), 1.0)
        self.assertEqual(temperature(10_000.0, 0.0, 0.01, 0.5), 0.0)

    def test_operator_weight_uses_reward_per_positive_repair_second(self) -> None:
        update_weight = native_test_extension()._debug_alns_weight

        self.assertAlmostEqual(update_weight(1.0, 1.0, 2.0, 1.0), 0.5)
        self.assertAlmostEqual(update_weight(1.0, 1.0, 0.25, 1.0), 4.0)
        self.assertEqual(update_weight(2.0, 100.0, 1e-12, 1.0), 2.0)
        self.assertEqual(update_weight(3.0, 1.0, 1.0, 0.0), 3.0)

    def test_python_native_payload_contains_operator_portfolio_parameters(self) -> None:
        params = SolverParams(
            repair_threads=2,
            include_long_full_bbox_repair=True,
            include_global_preference_destroy=True,
            include_target_bay_blocker_destroy=True,
            temperature_fraction=0.2,
            cooling=0.03,
            destroy_profile="dense",
            ranked_zero_wait_repair_order=True,
            initial_portfolio="single",
            schedule_compression=ScheduleCompressionMode.STRICT_BESTS_AND_FINAL,
            bbox_growth_scale=700.0,
            block_area_scale=30.0,
            repair_noise_weight=10.0,
            update_interval=50,
            smoothing=0.2,
            repair_reaction=0.1,
            reward_best=11.0,
        )

        payload = solver_params_to_native_payload(params, alns_time_budget_seconds=17.0)

        self.assertEqual(payload["repair_threads"], 2)
        self.assertTrue(payload["include_long_full_bbox_repair"])
        self.assertTrue(payload["include_global_preference_destroy"])
        self.assertTrue(payload["include_target_bay_blocker_destroy"])
        self.assertEqual(payload["temperature_fraction"], 0.2)
        self.assertEqual(payload["cooling"], 0.03)
        self.assertEqual(payload["destroy_profile"], "dense")
        self.assertTrue(payload["ranked_zero_wait_repair_order"])
        self.assertEqual(payload["initial_portfolio"], "single")
        self.assertEqual(payload["schedule_compression"], "strict_bests_and_final")
        self.assertEqual(payload["bbox_growth_scale"], 700.0)
        self.assertEqual(payload["block_area_scale"], 30.0)
        self.assertEqual(payload["repair_noise_weight"], 10.0)
        self.assertEqual(payload["update_interval"], 50)
        self.assertEqual(payload["smoothing"], 0.2)
        self.assertEqual(payload["repair_reaction"], 0.1)
        self.assertEqual(payload["reward_best"], 11.0)

        inherited_reaction = solver_params_to_native_payload(
            SolverParams(operator_reaction=0.4), alns_time_budget_seconds=17.0
        )
        self.assertEqual(inherited_reaction["repair_reaction"], 0.4)

    def test_native_operator_statistics_are_normalized_to_tuples(self) -> None:
        stats = SolverStats()

        update_stats_from_native_payload(
            stats,
            {
                "accepted_worse": 2,
                "alns_initial_temperature": 100.0,
                "alns_final_temperature": 1.0,
                "alns_budget_seconds": 30.0,
                "temporal_dense_schedules": 12,
                "temporal_sparse_fallback_schedules": 2,
                "temporal_wide_horizon_fallback_schedules": 1,
                "destroy_operator_names": ["small", "large"],
                "destroy_operator_repair_seconds": [1, 2],
                "destroy_operator_iterations": [6, 5],
                "destroy_operator_rewards": [0, 1],
                "destroy_operator_final_weights": [0.5, 1],
                "destroy_operator_removal_counts": [2, 7],
                "repair_operator_names": ["fast", "bbox"],
                "repair_operator_seconds": [2, 1],
                "repair_operator_iterations": [5, 6],
                "repair_operator_rewards": [1, 0],
                "repair_operator_improvements": [2, 1],
                "repair_operator_final_weights": [1, 0.5],
            },
        )

        self.assertEqual(stats.accepted_worse, 2)
        self.assertEqual(stats.alns_initial_temperature, 100.0)
        self.assertEqual(stats.alns_final_temperature, 1.0)
        self.assertEqual(stats.alns_budget_seconds, 30.0)
        self.assertEqual(stats.temporal_dense_schedules, 12)
        self.assertEqual(stats.temporal_sparse_fallback_schedules, 2)
        self.assertEqual(stats.temporal_wide_horizon_fallback_schedules, 1)
        self.assertEqual(stats.destroy_operator_names, ("small", "large"))
        self.assertEqual(stats.destroy_operator_repair_seconds, (1.0, 2.0))
        self.assertEqual(stats.destroy_operator_iterations, (6, 5))
        self.assertEqual(stats.destroy_operator_rewards, (0.0, 1.0))
        self.assertEqual(stats.destroy_operator_final_weights, (0.5, 1.0))
        self.assertEqual(stats.destroy_operator_removal_counts, (2, 7))
        self.assertEqual(stats.repair_operator_names, ("fast", "bbox"))
        self.assertEqual(stats.repair_operator_seconds, (2.0, 1.0))
        self.assertEqual(stats.repair_operator_iterations, (5, 6))
        self.assertEqual(stats.repair_operator_rewards, (1.0, 0.0))
        self.assertEqual(stats.repair_operator_improvements, (2, 1))
        self.assertEqual(stats.repair_operator_final_weights, (1.0, 0.5))


if __name__ == "__main__":
    unittest.main()

#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace ogc {

using Clock = std::chrono::steady_clock;

/// Timings, counters, and adaptive-search diagnostics returned to Python.
struct SolverStats {
    double initial_seconds = 0.0;
    std::int32_t initial_solutions = 0;
    std::string initial_operator;
    double alns_seconds = 0.0;
    double destroy_seconds = 0.0;
    double repair_seconds = 0.0;
    double phi_seconds = 0.0;
    double nfp_seconds = 0.0;
    std::int64_t iterations = 0;
    std::int64_t accepted = 0;
    std::int64_t accepted_worse = 0;
    std::int64_t improved = 0;
    std::int64_t masks_built = 0;
    std::int64_t masks_updated = 0;
    std::int64_t relation_words = 0;
    std::int64_t nfp_plane_words_loaded = 0;
    std::int64_t mask_words_added = 0;
    std::int64_t mask_words_subtracted = 0;
    std::int64_t free_word_requests = 0;
    std::int64_t free_word_hits = 0;
    std::int64_t free_word_derivations = 0;
    std::int64_t cursor_domain_cells = 0;
    std::int64_t cursor_words_visited = 0;
    std::int64_t cursor_positions_emitted = 0;
    std::int64_t cycle_candidates_tested = 0;
    std::int64_t crane_cache_requests = 0;
    std::int64_t crane_cache_builds = 0;
    std::int64_t reachability_nfp_lookups = 0;
    std::int64_t cycle_nfp_lookups = 0;
    std::int64_t cycle_fast_path_queries = 0;
    std::int64_t cycle_fallback_queries = 0;
    std::int64_t cycle_rejects = 0;
    std::int64_t nfp_tables_built = 0;
    std::int64_t candidates_generated = 0;
    std::int64_t forced_placements = 0;
    std::int64_t candidate_tasks = 0;
    std::int64_t candidate_tasks_started = 0;
    std::int64_t candidate_tasks_skipped = 0;
    std::int64_t temporal_dense_schedules = 0;
    std::int64_t temporal_sparse_fallback_schedules = 0;
    std::int64_t temporal_wide_horizon_fallback_schedules = 0;
    double schedule_compression_seconds = 0.0;
    double schedule_compression_objective_reduction = 0.0;
    std::int64_t schedule_compression_calls = 0;
    double alns_start_objective = 0.0;
    double alns_best_objective = 0.0;
    double alns_total_improvement = 0.0;
    double alns_initial_temperature = 0.0;
    double alns_final_temperature = 0.0;
    double alns_budget_seconds = 0.0;
    double alns_seconds_per_iteration = 0.0;
    double alns_improvement_per_iteration = 0.0;
    std::int64_t bounding_box_scores_computed = 0;
    std::vector<std::string> destroy_operator_names;
    std::vector<double> destroy_operator_repair_seconds;
    std::vector<std::int64_t> destroy_operator_iterations;
    std::vector<double> destroy_operator_rewards;
    std::vector<double> destroy_operator_final_weights;
    std::vector<std::int32_t> destroy_operator_removal_counts;
    std::vector<std::string> repair_operator_names;
    std::vector<double> repair_operator_seconds;
    std::vector<std::int64_t> repair_operator_iterations;
    std::vector<double> repair_operator_rewards;
    std::vector<std::int64_t> repair_operator_improvements;
    std::vector<double> repair_operator_final_weights;

    /// Add worker-local counters emitted by one candidate-search workspace.
    void add_candidate_counters(const SolverStats& local) noexcept {
        masks_built += local.masks_built;
        masks_updated += local.masks_updated;
        relation_words += local.relation_words;
        nfp_plane_words_loaded += local.nfp_plane_words_loaded;
        mask_words_added += local.mask_words_added;
        mask_words_subtracted += local.mask_words_subtracted;
        free_word_requests += local.free_word_requests;
        free_word_hits += local.free_word_hits;
        free_word_derivations += local.free_word_derivations;
        cursor_domain_cells += local.cursor_domain_cells;
        cursor_words_visited += local.cursor_words_visited;
        cursor_positions_emitted += local.cursor_positions_emitted;
        cycle_candidates_tested += local.cycle_candidates_tested;
        crane_cache_requests += local.crane_cache_requests;
        crane_cache_builds += local.crane_cache_builds;
        reachability_nfp_lookups += local.reachability_nfp_lookups;
        cycle_nfp_lookups += local.cycle_nfp_lookups;
        cycle_fast_path_queries += local.cycle_fast_path_queries;
        cycle_fallback_queries += local.cycle_fallback_queries;
        cycle_rejects += local.cycle_rejects;
        bounding_box_scores_computed += local.bounding_box_scores_computed;
        candidate_tasks_started += local.candidate_tasks_started;
        candidate_tasks_skipped += local.candidate_tasks_skipped;
    }
};

/// Return monotonic wall-clock seconds elapsed since `start`.
[[nodiscard]] inline double elapsed_seconds(Clock::time_point start) noexcept {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

} // namespace ogc

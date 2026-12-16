#include "python/output.hpp"

#include "core/diagnostics.hpp"
#include "core/solution.hpp"
#include "native_solver.hpp"

#include <cstddef>
#include <cstdint>
#include <pybind11/detail/common.h>
#include <pybind11/numpy.h>
#include <pybind11/pytypes.h>
#include <vector>

namespace py = pybind11;

namespace ogc::pyio {

py::array_t<std::int32_t> placement_array(const std::vector<Placement>& placements) {
    // One contiguous row is the complete seven-field Placement key used at the Python boundary.
    py::array_t<std::int32_t> array({
        static_cast<py::ssize_t>(placements.size()),
        static_cast<py::ssize_t>(7),
    });
    auto view = array.mutable_unchecked<2>();
    for (py::ssize_t idx = 0; idx < static_cast<py::ssize_t>(placements.size()); ++idx) {
        const auto& placement = placements[static_cast<std::size_t>(idx)];
        view(idx, 0) = placement.block_id;
        view(idx, 1) = placement.bay_id;
        view(idx, 2) = placement.orient_idx;
        view(idx, 3) = placement.x;
        view(idx, 4) = placement.y;
        view(idx, 5) = placement.entry;
        view(idx, 6) = placement.exit;
    }
    return array;
}

namespace {

template <typename T> [[nodiscard]] py::tuple vector_tuple(const std::vector<T>& values) {
    py::tuple result(values.size());
    for (std::size_t idx = 0; idx < values.size(); ++idx) {
        result[idx] = values[idx];
    }
    return result;
}

[[nodiscard]] py::dict objective_dict(const Objective& objective) {
    py::dict result;
    result["objective"] = objective.objective;
    result["obj1"] = objective.obj1;
    result["obj2"] = objective.obj2;
    result["obj3"] = objective.obj3;
    return result;
}

[[nodiscard]] py::dict stats_dict(const SolverStats& stats) {
    py::dict result;
#define OGC_STAT(name) result[#name] = stats.name
    OGC_STAT(initial_seconds);
    OGC_STAT(initial_solutions);
    OGC_STAT(initial_operator);
    OGC_STAT(alns_seconds);
    OGC_STAT(destroy_seconds);
    OGC_STAT(repair_seconds);
    OGC_STAT(phi_seconds);
    OGC_STAT(nfp_seconds);
    OGC_STAT(iterations);
    OGC_STAT(accepted);
    OGC_STAT(accepted_worse);
    OGC_STAT(improved);
    OGC_STAT(masks_built);
    OGC_STAT(masks_updated);
    OGC_STAT(relation_words);
    OGC_STAT(nfp_plane_words_loaded);
    OGC_STAT(mask_words_added);
    OGC_STAT(mask_words_subtracted);
    OGC_STAT(free_word_requests);
    OGC_STAT(free_word_hits);
    OGC_STAT(free_word_derivations);
    OGC_STAT(cursor_domain_cells);
    OGC_STAT(cursor_words_visited);
    OGC_STAT(cursor_positions_emitted);
    OGC_STAT(cycle_candidates_tested);
    OGC_STAT(crane_cache_requests);
    OGC_STAT(crane_cache_builds);
    OGC_STAT(reachability_nfp_lookups);
    OGC_STAT(cycle_nfp_lookups);
    OGC_STAT(cycle_fast_path_queries);
    OGC_STAT(cycle_fallback_queries);
    OGC_STAT(cycle_rejects);
    OGC_STAT(nfp_tables_built);
    OGC_STAT(candidates_generated);
    OGC_STAT(forced_placements);
    OGC_STAT(candidate_tasks);
    OGC_STAT(candidate_tasks_started);
    OGC_STAT(candidate_tasks_skipped);
    OGC_STAT(temporal_dense_schedules);
    OGC_STAT(temporal_sparse_fallback_schedules);
    OGC_STAT(temporal_wide_horizon_fallback_schedules);
    OGC_STAT(schedule_compression_seconds);
    OGC_STAT(schedule_compression_objective_reduction);
    OGC_STAT(schedule_compression_calls);
    OGC_STAT(alns_start_objective);
    OGC_STAT(alns_best_objective);
    OGC_STAT(alns_total_improvement);
    OGC_STAT(alns_initial_temperature);
    OGC_STAT(alns_final_temperature);
    OGC_STAT(alns_budget_seconds);
    OGC_STAT(alns_seconds_per_iteration);
    OGC_STAT(alns_improvement_per_iteration);
    OGC_STAT(bounding_box_scores_computed);
#undef OGC_STAT
    result["destroy_operator_names"] = vector_tuple(stats.destroy_operator_names);
    result["destroy_operator_repair_seconds"] = vector_tuple(stats.destroy_operator_repair_seconds);
    result["destroy_operator_iterations"] = vector_tuple(stats.destroy_operator_iterations);
    result["destroy_operator_rewards"] = vector_tuple(stats.destroy_operator_rewards);
    result["destroy_operator_final_weights"] = vector_tuple(stats.destroy_operator_final_weights);
    result["destroy_operator_removal_counts"] = vector_tuple(stats.destroy_operator_removal_counts);
    result["repair_operator_names"] = vector_tuple(stats.repair_operator_names);
    result["repair_operator_seconds"] = vector_tuple(stats.repair_operator_seconds);
    result["repair_operator_iterations"] = vector_tuple(stats.repair_operator_iterations);
    result["repair_operator_rewards"] = vector_tuple(stats.repair_operator_rewards);
    result["repair_operator_improvements"] = vector_tuple(stats.repair_operator_improvements);
    result["repair_operator_final_weights"] = vector_tuple(stats.repair_operator_final_weights);
    return result;
}

} // namespace

py::dict solve_output_dict(const NativeSolveOutput& output) {
    py::dict result;
    result["placements"] = placement_array(output.placements);
    result["objective"] = objective_dict(output.objective);
    result["initial_objective"] = objective_dict(output.initial_objective);
    result["stats"] = stats_dict(output.stats);
    result["nfp_storage_bytes"] = output.nfp_storage_bytes;
    return result;
}

} // namespace ogc::pyio

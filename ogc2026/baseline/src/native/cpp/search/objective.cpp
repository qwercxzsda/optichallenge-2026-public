#include "search/objective.hpp"

#include "core/problem.hpp"
#include "core/solution.hpp"
#include "search/operators/search_operator.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace ogc {
namespace {

// Share the max/min scan without leaving a workload-change branch in the common path.
template <bool ApplyWorkloadChange>
[[nodiscard]] double compute_unfloored_workload_imbalance(
    const Problem& problem, const std::vector<double>& bay_workloads,
    std::int32_t changed_bay_id = 0, double workload_change = 0.0
) {
    assert(bay_workloads.size() == problem.bays.size());
    if (problem.bays.size() < 2) {
        return 0.0;
    }
    auto minimum_normalized_workload = std::numeric_limits<double>::infinity();
    auto maximum_normalized_workload = -std::numeric_limits<double>::infinity();
    const auto bay_count = static_cast<std::int32_t>(problem.bays.size());
    for (std::int32_t bay_id = 0; bay_id < bay_count; ++bay_id) {
        const auto index = static_cast<std::size_t>(bay_id);
        auto workload = bay_workloads[index];
        if constexpr (ApplyWorkloadChange) {
            if (bay_id == changed_bay_id) {
                workload += workload_change;
            }
        }
        const auto normalized_workload = problem.bays[index].area_weight * workload;
        minimum_normalized_workload = std::min(minimum_normalized_workload, normalized_workload);
        maximum_normalized_workload = std::max(maximum_normalized_workload, normalized_workload);
    }
    return maximum_normalized_workload - minimum_normalized_workload;
}

} // namespace

std::vector<double>
bay_workloads(const Problem& problem, const std::vector<Placement>& placements) {
    std::vector<double> workloads(problem.bays.size(), 0.0);
    for (const auto& placement : placements) {
        workloads[static_cast<std::size_t>(placement.bay_id)] +=
            problem.blocks[static_cast<std::size_t>(placement.block_id)].workload;
    }
    return workloads;
}

double
unfloored_workload_imbalance(const Problem& problem, const std::vector<double>& bay_workloads) {
    // The maximum pairwise absolute difference is the normalized-workload range.
    return compute_unfloored_workload_imbalance<false>(problem, bay_workloads);
}

double unfloored_workload_imbalance_with_workload_change(
    const Problem& problem, const std::vector<double>& bay_workloads, std::int32_t bay_id,
    double workload_change
) {
    assert(bay_id >= 0 && bay_id < static_cast<std::int32_t>(problem.bays.size()));
    return compute_unfloored_workload_imbalance<true>(
        problem, bay_workloads, bay_id, workload_change
    );
}

Objective evaluate_objective(const Problem& problem, const std::vector<Placement>& placements) {
    Objective result;
    std::vector<double> bay_workloads(problem.bays.size(), 0.0);
    for (const auto& placement : placements) {
        const auto& block = problem.blocks[static_cast<std::size_t>(placement.block_id)];
        result.obj1 += std::max(0.0, static_cast<double>(placement.exit - block.due_date));
        bay_workloads[static_cast<std::size_t>(placement.bay_id)] += block.workload;
        result.obj3 += block.max_preference -
                       block.bay_preferences[static_cast<std::size_t>(placement.bay_id)];
    }
    result.obj2 = std::floor(unfloored_workload_imbalance(problem, bay_workloads));
    result.objective = problem.weights[0] * result.obj1 + problem.weights[1] * result.obj2 +
                       problem.weights[2] * result.obj3;
    return result;
}

EvaluatedSolution evaluate_solution(const Problem& problem, std::vector<Placement> placements) {
    const auto objective = evaluate_objective(problem, placements);
    return {.placements = std::move(placements), .objective = objective};
}

CandidateScoreComponents candidate_score_components(
    const Problem& problem, const Placement& placement,
    const std::vector<double>& current_bay_workloads, double current_unfloored_imbalance,
    const std::vector<Placement>& bay_placements, bool include_bbox_components
) {
    const auto& block = problem.blocks[static_cast<std::size_t>(placement.block_id)];
    CandidateScoreComponents components;
    components.tardiness = std::max(0.0, static_cast<double>(placement.exit - block.due_date));
    components.unfloored_workload_imbalance_change =
        unfloored_workload_imbalance_with_workload_change(
            problem, current_bay_workloads, placement.bay_id, block.workload
        ) -
        current_unfloored_imbalance;
    components.preference_penalty =
        block.max_preference - block.bay_preferences[static_cast<std::size_t>(placement.bay_id)];
    components.waiting_time =
        std::max(0.0, static_cast<double>(placement.entry - block.release_time));
    const auto candidate_bbox = placement_bbox(problem, placement);
    components.top_edge = candidate_bbox[3];
    if (!include_bbox_components) {
        return components;
    }

    auto min_x = std::numeric_limits<double>::infinity();
    auto min_y = std::numeric_limits<double>::infinity();
    auto max_x = -std::numeric_limits<double>::infinity();
    auto max_y = -std::numeric_limits<double>::infinity();
    auto has_temporal_overlap = false;
    // Bounding-box compactness is intentionally paid only by operators that request it because it
    // scans every temporally overlapping placement for each candidate.
    for (const auto& existing : bay_placements) {
        if (!intervals_overlap(existing.entry, existing.exit, placement.entry, placement.exit)) {
            continue;
        }
        const auto bbox = placement_bbox(problem, existing);
        min_x = std::min(min_x, bbox[0]);
        min_y = std::min(min_y, bbox[1]);
        max_x = std::max(max_x, bbox[2]);
        max_y = std::max(max_y, bbox[3]);
        has_temporal_overlap = true;
    }
    const auto before_area = has_temporal_overlap ? bbox_area({min_x, min_y, max_x, max_y}) : 0.0;
    min_x = std::min(min_x, candidate_bbox[0]);
    min_y = std::min(min_y, candidate_bbox[1]);
    max_x = std::max(max_x, candidate_bbox[2]);
    max_y = std::max(max_y, candidate_bbox[3]);
    const auto after_area = bbox_area({min_x, min_y, max_x, max_y});
    const auto& bay = problem.bays[static_cast<std::size_t>(placement.bay_id)];
    const auto bay_area = std::max(1.0, static_cast<double>(bay.width) * bay.height);
    components.bbox_growth_ratio = std::max(0.0, after_area - before_area) / bay_area;
    components.block_area_ratio = bbox_area(candidate_bbox) / bay_area;
    return components;
}

double candidate_score(
    const Problem& problem, const CandidateScoreComponents& components,
    const SearchOperator& search_operator
) {
    // Use unfloored imbalance for candidate discrimination; flooring is reserved for complete
    // official-objective comparisons.
    const auto objective_delta =
        search_operator.tardiness_weight * problem.weights[0] * components.tardiness +
        search_operator.imbalance_weight * problem.weights[1] *
            components.unfloored_workload_imbalance_change +
        search_operator.preference_weight * problem.weights[2] * components.preference_penalty;
    auto score = search_operator.objective_weight * objective_delta +
                 search_operator.waiting_time_weight * components.waiting_time +
                 search_operator.top_edge_weight * components.top_edge;
    score += search_operator.bbox_growth_weight * components.bbox_growth_ratio +
             search_operator.block_area_weight * components.block_area_ratio;
    return score;
}

} // namespace ogc

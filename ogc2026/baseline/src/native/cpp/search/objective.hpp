#pragma once

#include "core/problem.hpp"
#include "core/solution.hpp"
#include "search/operators/search_operator.hpp"

#include <vector>

namespace ogc {

/// Deterministic components needed to score one placement under a search operator.
struct CandidateScoreComponents {
    double tardiness = 0.0;
    double unfloored_workload_imbalance_change = 0.0;
    double preference_penalty = 0.0;
    double waiting_time = 0.0;
    double top_edge = 0.0;
    double bbox_growth_ratio = 0.0;
    double block_area_ratio = 0.0;
};

/// Sum block workload assigned to each bay.
[[nodiscard]] std::vector<double>
bay_workloads(const Problem& problem, const std::vector<Placement>& placements);

/// Evaluate workload imbalance before applying the official floor.
[[nodiscard]] double
unfloored_workload_imbalance(const Problem& problem, const std::vector<double>& bay_workloads);

/// Evaluate unfloored imbalance with one bay's workload changed, without copying all workloads.
[[nodiscard]] double unfloored_workload_imbalance_with_workload_change(
    const Problem& problem, const std::vector<double>& bay_workloads, std::int32_t bay_id,
    double workload_change
);

/// Evaluate the complete weighted objective and its unweighted components.
[[nodiscard]] Objective
evaluate_objective(const Problem& problem, const std::vector<Placement>& placements);

/// Attach the official objective to an owned complete solution.
[[nodiscard]] EvaluatedSolution
evaluate_solution(const Problem& problem, std::vector<Placement> placements);

/// Compute deterministic placement-score components, including optional bounding-box components.
[[nodiscard]] CandidateScoreComponents candidate_score_components(
    const Problem& problem, const Placement& placement,
    const std::vector<double>& current_bay_workloads, double current_unfloored_imbalance,
    const std::vector<Placement>& bay_placements, bool include_bbox_components
);

/// Combine precomputed components under one construction/repair operator; lower is better.
[[nodiscard]] double candidate_score(
    const Problem& problem, const CandidateScoreComponents& components,
    const SearchOperator& search_operator
);

} // namespace ogc

#include "search/operators/configuration.hpp"

#include "core/solver_params.hpp"
#include "search/operators/search_operator.hpp"

#include <algorithm>
#include <utility>

namespace ogc {

SearchOperator configure_search_operator(const SolverParams& params, SearchOperatorSpec spec) {
    SearchOperator search_operator;
    search_operator.name = std::move(spec.name);
    search_operator.block_order = spec.block_order;
    search_operator.bay_order = spec.bay_order;
    search_operator.orientation_order = spec.orientation_order;
    search_operator.objective_weight = params.objective_weight;
    search_operator.tardiness_weight = std::max(0.0, spec.tardiness_weight);
    search_operator.imbalance_weight = std::max(0.0, spec.imbalance_weight);
    search_operator.preference_weight = std::max(0.0, spec.preference_weight);
    search_operator.waiting_time_weight = params.slack_weight;
    search_operator.top_edge_weight = params.compactness_weight;
    search_operator.bay_limit = spec.bay_limit;
    search_operator.orientation_limit = spec.orientation_limit;
    search_operator.stop_on_zero_wait = spec.stop_on_zero_wait;
    if (spec.use_bounding_box_score) {
        search_operator.top_edge_weight *= 0.2;
        search_operator.bbox_growth_weight = params.bbox_growth_scale * params.compactness_weight;
        search_operator.block_area_weight = params.block_area_scale * params.compactness_weight;
    }
    return search_operator;
}

} // namespace ogc

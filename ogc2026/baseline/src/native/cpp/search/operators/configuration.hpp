#pragma once

#include "core/solver_params.hpp"
#include "search/operators/search_operator.hpp"

#include <cstdint>
#include <string>

namespace ogc {

/// Readable inputs for configuring one greedy construction or repair operator.
struct SearchOperatorSpec {
    std::string name;
    double tardiness_weight = 1.0;
    double imbalance_weight = 1.0;
    double preference_weight = 1.0;
    std::int32_t bay_limit = -1;
    std::int32_t orientation_limit = -1;
    BlockOrder block_order = BlockOrder::release_time;
    BayOrder bay_order = BayOrder::preference;
    OrientationOrder orientation_order = OrientationOrder::area;
    bool use_bounding_box_score = false;
    bool stop_on_zero_wait = false;
};

/// Combine tuned solver-wide weights with one explicit operator specification.
[[nodiscard]] SearchOperator
configure_search_operator(const SolverParams& params, SearchOperatorSpec spec);

} // namespace ogc

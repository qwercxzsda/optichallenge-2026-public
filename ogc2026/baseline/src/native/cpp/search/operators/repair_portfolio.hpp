#pragma once

#include "core/solver_params.hpp"
#include "search/operators/search_operator.hpp"

#include <vector>

namespace ogc {

/// Return the tuned ALNS repair portfolio in stable sampling order.
[[nodiscard]] std::vector<SearchOperator> repair_operator_portfolio(const SolverParams& params);

} // namespace ogc

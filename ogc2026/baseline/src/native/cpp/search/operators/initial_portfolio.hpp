#pragma once

#include "core/solver_params.hpp"
#include "search/operators/search_operator.hpp"

#include <vector>

namespace ogc {

/// Return the configured one- or eight-start initial portfolio in execution order.
[[nodiscard]] std::vector<SearchOperator> initial_operator_portfolio(const SolverParams& params);

} // namespace ogc

#pragma once

#include "core/solver_params.hpp"
#include "search/operators/destroy.hpp"

#include <vector>

namespace ogc {

/// Materialize the runtime-selected destroy profile in stable sampling order.
[[nodiscard]] std::vector<DestroyOperator> destroy_operator_portfolio(const SolverParams& params);

} // namespace ogc

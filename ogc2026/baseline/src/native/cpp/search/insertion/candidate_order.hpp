#pragma once

#include "core/problem.hpp"
#include "search/operators/search_operator.hpp"

#include <cstdint>
#include <vector>

namespace ogc {

/// Rank every bay for one block according to a search operator.
[[nodiscard]] std::vector<std::int32_t> ordered_bay_ids(
    const Problem& problem, const Block& block, const std::vector<double>& bay_workloads,
    double current_unfloored_imbalance, const SearchOperator& search_operator
);

/// Rank all of a block's orientation indices according to a search operator.
[[nodiscard]] std::vector<std::int32_t> ordered_orientation_indices(
    const Problem& problem, const Block& block, const SearchOperator& search_operator
);

} // namespace ogc

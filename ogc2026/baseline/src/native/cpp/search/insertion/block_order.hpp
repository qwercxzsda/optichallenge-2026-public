#pragma once

#include "core/problem.hpp"
#include "search/operators/search_operator.hpp"

#include <cstdint>
#include <vector>

namespace ogc {

class Random;

/// Return block IDs in one deterministic construction/repair order.
[[nodiscard]] std::vector<std::int32_t> ordered_block_ids(
    const Problem& problem, std::vector<std::int32_t> ids, BlockOrder order, Random& random
);

/// Partially shuffle an ordered block list by rank-weighted swaps inside a rolling window.
void apply_ranked_window_order(
    std::vector<std::int32_t>& block_ids, std::int32_t window_size, double rank_decay,
    Random& random
);

} // namespace ogc

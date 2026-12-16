#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"

#include <cstdint>
#include <vector>

namespace ogc {

/// Place a block in a nonoverlapping empty-bay interval when normal candidate search fails.
[[nodiscard]] Placement force_empty_bay_placement(
    const Problem& problem, SolverStats& stats, const std::vector<std::vector<Placement>>& by_bay,
    std::int32_t block_id
);

} // namespace ogc

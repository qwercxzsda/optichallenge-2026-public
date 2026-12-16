#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"

namespace ogc {

/// Move a complete solution componentwise earlier while preserving every interacting pair's
/// current temporal relation.
[[nodiscard]] EvaluatedSolution compress_schedule(
    const Problem& problem, const NfpCache& nfp_cache, EvaluatedSolution solution,
    SolverStats& stats
);

} // namespace ogc

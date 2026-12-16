#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"

#include <cstddef>
#include <vector>

namespace ogc {

/// Native search result consumed by the Python boundary.
struct NativeSolveOutput {
    std::vector<Placement> placements;
    Objective objective;
    Objective initial_objective;
    SolverStats stats;
    std::size_t nfp_storage_bytes = 0;
};

/// Run greedy construction and ALNS.
[[nodiscard]] NativeSolveOutput solve_native(const Problem& problem, const SolverParams& params);

} // namespace ogc

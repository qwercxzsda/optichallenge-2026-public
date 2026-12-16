#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/greedy_search.hpp"
#include "search/random.hpp"

namespace ogc {

/// Evaluate the geometric temperature schedule at a normalized budget position.
[[nodiscard]] double alns_temperature(
    double initial_objective, double temperature_fraction, double cooling, double progress
) noexcept;

/// Blend an operator's current weight with its observed reward per repair second.
[[nodiscard]] double updated_operator_weight(
    double current_weight, double reward, double repair_seconds, double reaction
) noexcept;

/// Improve a complete initial solution with independently adaptive destroy and repair operators.
[[nodiscard]] EvaluatedSolution run_alns(
    const Problem& problem, const SolverParams& params, SolverStats& stats,
    const NfpCache& nfp_cache, Random& random, GreedySearch& search, EvaluatedSolution initial,
    Clock::time_point deadline
);

} // namespace ogc

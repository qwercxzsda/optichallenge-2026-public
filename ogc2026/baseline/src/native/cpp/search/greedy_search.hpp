#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/random.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace ogc {

/// Builds greedy multi-start solutions and repairs ALNS neighborhoods.
class GreedySearch {
  public:
    /// Bind one search to shared problem data, NFP cache, RNG, and statistics.
    GreedySearch(
        const Problem& problem, const SolverParams& params, SolverStats& stats,
        const NfpCache& nfp_cache, Random& random
    );
    ~GreedySearch();

    GreedySearch(const GreedySearch&) = delete;
    GreedySearch& operator=(const GreedySearch&) = delete;

    /// Build all permitted deterministic starts and return the cheapest evaluated solution.
    [[nodiscard]] EvaluatedSolution build_initial();
    /// Reinsert the destroyed block IDs with the selected repair strategy.
    [[nodiscard]] std::vector<Placement> repair(
        const std::vector<Placement>& kept, std::vector<std::int32_t> destroyed,
        std::int32_t repair_operator
    );
    /// Return repair names in the exact order used by adaptive weights.
    [[nodiscard]] std::vector<std::string> repair_operator_names() const;

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ogc

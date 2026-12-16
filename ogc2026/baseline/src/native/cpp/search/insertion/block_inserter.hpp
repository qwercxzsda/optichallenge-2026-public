#pragma once

#include "core/solution.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace ogc {

class NfpCache;
class Random;
struct SolverParams;
struct Problem;
struct SearchOperator;
struct SolverStats;

/// Reusable block-insertion engine with an explicitly sized candidate-workspace pool.
class BlockInserter {
  public:
    BlockInserter(
        const Problem& problem, const SolverParams& params, SolverStats& stats,
        const NfpCache& nfp_cache, Random& random, std::int32_t candidate_threads
    );
    ~BlockInserter();

    BlockInserter(const BlockInserter&) = delete;
    BlockInserter& operator=(const BlockInserter&) = delete;

    /// Order and insert the requested blocks onto an existing partial solution.
    [[nodiscard]] std::vector<Placement> insert_blocks(
        const std::vector<Placement>& existing_placements, std::vector<std::int32_t> block_ids,
        const SearchOperator& search_operator
    );

  private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ogc

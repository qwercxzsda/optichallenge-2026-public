#include "search/greedy_search.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/insertion/block_inserter.hpp"
#include "search/objective.hpp"
#include "search/operators/initial_portfolio.hpp"
#include "search/operators/repair_portfolio.hpp"
#include "search/operators/search_operator.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace ogc {

class GreedySearch::Impl {
  public:
    Impl(
        const Problem& problem, const SolverParams& params, SolverStats& stats,
        const NfpCache& nfp_cache, Random& random
    )
        : problem_(problem), stats_(stats), initial_operators_(initial_operator_portfolio(params)),
          repair_operators_(repair_operator_portfolio(params)),
          block_inserter_(problem, params, stats, nfp_cache, random, params.repair_threads) {}

    [[nodiscard]] EvaluatedSolution build_initial() {
        std::vector<std::int32_t> ids(problem_.blocks.size());
        std::iota(ids.begin(), ids.end(), 0);

        EvaluatedSolution best;
        auto has_best = false;
        for (const auto& initial_operator : initial_operators_) {
            auto candidate = evaluate_solution(
                problem_, block_inserter_.insert_blocks({}, ids, initial_operator)
            );
            ++stats_.initial_solutions;
            // Operators run in tuned order, and the first start wins objective ties.
            if (!has_best || candidate.objective.objective < best.objective.objective) {
                best = std::move(candidate);
                has_best = true;
                stats_.initial_operator = initial_operator.name;
            }
        }
        assert(has_best);
        return best;
    }

    [[nodiscard]] std::vector<Placement> repair(
        const std::vector<Placement>& kept, std::vector<std::int32_t> destroyed,
        std::int32_t repair_operator
    ) {
        assert(
            repair_operator >= 0 &&
            repair_operator < static_cast<std::int32_t>(repair_operators_.size())
        );
        return block_inserter_.insert_blocks(
            kept, std::move(destroyed), repair_operators_[static_cast<std::size_t>(repair_operator)]
        );
    }

    [[nodiscard]] std::vector<std::string> repair_operator_names() const {
        std::vector<std::string> names;
        names.reserve(repair_operators_.size());
        for (const auto& repair_operator : repair_operators_) {
            names.push_back(repair_operator.name);
        }
        return names;
    }

  private:
    const Problem& problem_;
    SolverStats& stats_;
    std::vector<SearchOperator> initial_operators_;
    std::vector<SearchOperator> repair_operators_;
    BlockInserter block_inserter_;
};

GreedySearch::GreedySearch(
    const Problem& problem, const SolverParams& params, SolverStats& stats,
    const NfpCache& nfp_cache, Random& random
)
    : impl_(std::make_unique<Impl>(problem, params, stats, nfp_cache, random)) {}

GreedySearch::~GreedySearch() = default;

EvaluatedSolution GreedySearch::build_initial() {
    return impl_->build_initial();
}

std::vector<Placement> GreedySearch::repair(
    const std::vector<Placement>& kept, std::vector<std::int32_t> destroyed,
    std::int32_t repair_operator
) {
    return impl_->repair(kept, std::move(destroyed), repair_operator);
}

std::vector<std::string> GreedySearch::repair_operator_names() const {
    return impl_->repair_operator_names();
}

} // namespace ogc

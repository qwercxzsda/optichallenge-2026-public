#include "native_solver.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solver_params.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/alns.hpp"
#include "search/greedy_search.hpp"
#include "search/random.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace ogc {

NativeSolveOutput solve_native(const Problem& problem, const SolverParams& params) {
    NativeSolveOutput output;
    auto& stats = output.stats;
    Random random(params.seed);
    const auto start = Clock::now();
    // Fixed-iteration mode exists for deterministic tests. Production checks this deadline only
    // before each ALNS iteration; NFP and initial construction always finish.
    const auto deadline =
        start + std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>(std::max(0.0, params.alns_timelimit))
                );
    NfpCache nfp_cache(problem, stats, params.nfp_threads);
    GreedySearch search(problem, params, stats, nfp_cache, random);

    const auto initial_start = Clock::now();
    auto initial = search.build_initial();
    stats.initial_seconds = elapsed_seconds(initial_start);
    output.initial_objective = initial.objective;
    auto best =
        run_alns(problem, params, stats, nfp_cache, random, search, std::move(initial), deadline);
    output.objective = best.objective;
    output.placements = std::move(best.placements);
    output.nfp_storage_bytes = nfp_cache.storage_bytes();
    return output;
}

} // namespace ogc

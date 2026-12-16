#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "search/random.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace ogc {

/// Neighborhood criteria available to the tuned destroy portfolios.
enum class DestroyCriterion : std::uint8_t {
    random,
    tardiness,
    preference,
    target_bay_blockers,
    overload,
    temporal,
    related,
    schedule_cluster,
    waiting,
    slack_related,
    objective_related,
    preference_related,
    mixed,
};

/// Coefficients for the six normalized mixed-destroy features.
struct DestroyScoreWeights {
    double tardiness = 0.0;
    double waiting = 0.0;
    double imbalance = 0.0;
    double preference = 0.0;
    double congestion = 0.0;
    double geometry = 0.0;
};

/// A named destroy criterion with fixed fractional size and optional rank bias.
struct DestroyOperator {
    std::string name;
    DestroyCriterion criterion = DestroyCriterion::random;
    double removal_fraction = 0.1;
    DestroyScoreWeights weights;
    double rank_bias_exponent = 0.0;
};

/// Select unique block IDs to remove according to one destroy operator.
[[nodiscard]] std::vector<std::int32_t> select_destroy_block_ids(
    const Problem& problem, const std::vector<Placement>& placements, Random& random,
    const DestroyOperator& destroy_operator, std::int32_t destroy_count, SolverStats& stats
);

} // namespace ogc

#include "search/operators/destroy_portfolio.hpp"

#include "core/solver_params.hpp"
#include "search/operators/destroy.hpp"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

namespace ogc {
namespace {

void add_sizes(
    std::vector<DestroyOperator>& operators, DestroyCriterion criterion, const std::string& name,
    std::initializer_list<double> fractions
) {
    for (const auto removal_fraction : fractions) {
        const auto percent = static_cast<std::int32_t>(std::lround(100.0 * removal_fraction));
        operators.push_back({
            .name = name + "_q" + (percent < 10 ? "0" : "") + std::to_string(percent),
            .criterion = criterion,
            .removal_fraction = removal_fraction,
        });
    }
}

void add_mixed_sizes(
    std::vector<DestroyOperator>& operators, const std::string& name,
    std::initializer_list<double> fractions, const DestroyScoreWeights& weights,
    double rank_bias_exponent = 0.0
) {
    for (const auto removal_fraction : fractions) {
        const auto percent = static_cast<std::int32_t>(std::lround(100.0 * removal_fraction));
        const auto rank_suffix =
            rank_bias_exponent > 0.0
                ? "_r" + std::to_string(static_cast<std::int32_t>(std::lround(rank_bias_exponent)))
                : "";
        operators.push_back({
            .name = name + rank_suffix + "_q" + (percent < 10 ? "0" : "") + std::to_string(percent),
            .criterion = DestroyCriterion::mixed,
            .removal_fraction = removal_fraction,
            .weights = weights,
            .rank_bias_exponent = rank_bias_exponent,
        });
    }
}

} // namespace

std::vector<DestroyOperator> destroy_operator_portfolio(const SolverParams& params) {
    std::vector<DestroyOperator> operators;
    const auto dense = params.destroy_profile == "dense";
    const auto dense_compact = params.destroy_profile == "dense_compact";
    const auto extreme = params.destroy_profile == "extreme";
    const auto extreme_compact = params.destroy_profile == "extreme_compact";

    // Stable insertion order is observable through seeded weighted sampling and diagnostics.
    add_sizes(operators, DestroyCriterion::random, "random", {0.03, 0.12, 0.40});
    add_sizes(operators, DestroyCriterion::schedule_cluster, "schedule_cluster", {0.06});
    if (!dense_compact && !extreme_compact) {
        add_sizes(operators, DestroyCriterion::related, "related", {0.06});
    }
    if (!extreme_compact) {
        add_sizes(operators, DestroyCriterion::slack_related, "slack_related", {0.04});
        if (!dense_compact) {
            add_sizes(operators, DestroyCriterion::slack_related, "slack_related", {0.08});
        }
        add_sizes(operators, DestroyCriterion::waiting, "waiting", {0.06});
        add_sizes(operators, DestroyCriterion::tardiness, "tardy", {0.08});
    }
    if (params.include_global_preference_destroy) {
        add_sizes(operators, DestroyCriterion::preference, "preference_global", {0.08});
    }
    if (params.include_target_bay_blocker_destroy) {
        add_sizes(operators, DestroyCriterion::target_bay_blockers, "target_bay_blockers", {0.08});
    }
    if (!dense_compact && !extreme_compact) {
        add_sizes(operators, DestroyCriterion::temporal, "temporal", {0.08});
        add_sizes(operators, DestroyCriterion::overload, "overload", {0.08});
    }
    add_mixed_sizes(
        operators, "mix_objective", {0.06},
        {.tardiness = 0.35,
         .waiting = 0.05,
         .imbalance = 0.25,
         .preference = 0.20,
         .congestion = 0.10,
         .geometry = 0.05},
        4.0
    );
    add_mixed_sizes(
        operators, "mix_schedule", {0.06},
        {.tardiness = 0.30,
         .waiting = 0.25,
         .imbalance = 0.05,
         .preference = 0.05,
         .congestion = 0.25,
         .geometry = 0.10},
        2.0
    );
    add_mixed_sizes(
        operators, "mix_space", {0.06},
        {.tardiness = 0.10,
         .waiting = 0.10,
         .imbalance = 0.10,
         .preference = 0.05,
         .congestion = 0.40,
         .geometry = 0.25},
        2.0
    );
    if (dense || dense_compact || extreme || extreme_compact) {
        add_sizes(operators, DestroyCriterion::objective_related, "objective_related", {0.04});
    }
    if (dense || dense_compact) {
        add_sizes(operators, DestroyCriterion::preference_related, "preference_related", {0.08});
    }
    return operators;
}

} // namespace ogc

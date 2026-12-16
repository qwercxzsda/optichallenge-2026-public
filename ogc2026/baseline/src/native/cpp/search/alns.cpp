#include "search/alns.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/greedy_search.hpp"
#include "search/objective.hpp"
#include "search/operators/destroy.hpp"
#include "search/operators/destroy_portfolio.hpp"
#include "search/random.hpp"
#include "search/schedule_compression.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ogc {
namespace {

constexpr double kMinimumOperatorWeight = 0.05;
constexpr double kMinimumCooling = 1e-12;
constexpr double kMinimumRepairSeconds = 1e-9;

[[nodiscard]] std::vector<double>
probabilities(const std::vector<double>& weights, double smoothing) {
    if (weights.empty()) {
        return {};
    }
    const auto uniform_mixture = std::clamp(smoothing, 0.0, 1.0);
    const auto total = std::accumulate(weights.begin(), weights.end(), 0.0);
    std::vector<double> result(weights.size());
    if (total <= 0.0) {
        std::fill(result.begin(), result.end(), 1.0 / static_cast<double>(weights.size()));
        return result;
    }
    // `smoothing` is total uniform exploration mass, not a floor applied to every operator.
    for (std::size_t idx = 0; idx < weights.size(); ++idx) {
        result[idx] = uniform_mixture / static_cast<double>(weights.size()) +
                      (1.0 - uniform_mixture) * weights[idx] / total;
    }
    return result;
}

} // namespace

double alns_temperature(
    double initial_objective, double temperature_fraction, double cooling, double progress
) noexcept {
    if (temperature_fraction <= 0.0) {
        return 0.0;
    }
    const auto initial = std::max(1.0, std::max(0.0, initial_objective) * temperature_fraction);
    const auto terminal_ratio = std::clamp(cooling, kMinimumCooling, 1.0);
    return initial * std::pow(terminal_ratio, std::clamp(progress, 0.0, 1.0));
}

double updated_operator_weight(
    double current_weight, double reward, double repair_seconds, double reaction
) noexcept {
    if (repair_seconds <= kMinimumRepairSeconds) {
        return std::max(kMinimumOperatorWeight, current_weight);
    }
    const auto observed_rate =
        std::max(kMinimumOperatorWeight, std::max(0.0, reward) / repair_seconds);
    const auto bounded_reaction = std::clamp(reaction, 0.0, 1.0);
    return (1.0 - bounded_reaction) * std::max(kMinimumOperatorWeight, current_weight) +
           bounded_reaction * observed_rate;
}

EvaluatedSolution run_alns(
    const Problem& problem, const SolverParams& params, SolverStats& stats,
    const NfpCache& nfp_cache, Random& random, GreedySearch& search, EvaluatedSolution initial,
    Clock::time_point deadline
) {
    const auto start = Clock::now();
    const auto initial_objective = initial.objective.objective;
    auto current = std::move(initial);
    auto best = current;
    auto best_is_compressed = false;
    stats.alns_start_objective = initial_objective;

    const auto block_count = static_cast<std::int32_t>(problem.blocks.size());
    const auto destroy_operators = destroy_operator_portfolio(params);
    const auto repair_operator_names = search.repair_operator_names();
    if (destroy_operators.empty() || repair_operator_names.empty()) {
        throw std::invalid_argument("ALNS operator portfolio must not be empty");
    }
    std::vector<std::int32_t> destroy_removal_counts;
    destroy_removal_counts.reserve(destroy_operators.size());
    stats.destroy_operator_names.clear();
    stats.destroy_operator_names.reserve(destroy_operators.size());
    for (const auto& destroy_operator : destroy_operators) {
        stats.destroy_operator_names.push_back(destroy_operator.name);
        destroy_removal_counts.push_back(
            params.destroy_count(block_count, destroy_operator.removal_fraction)
        );
    }
    stats.repair_operator_names = repair_operator_names;
    stats.destroy_operator_repair_seconds.assign(destroy_operators.size(), 0.0);
    stats.destroy_operator_iterations.assign(destroy_operators.size(), 0);
    stats.destroy_operator_rewards.assign(destroy_operators.size(), 0.0);
    stats.destroy_operator_final_weights.assign(destroy_operators.size(), 1.0);
    stats.destroy_operator_removal_counts = destroy_removal_counts;
    stats.repair_operator_seconds.assign(repair_operator_names.size(), 0.0);
    stats.repair_operator_iterations.assign(repair_operator_names.size(), 0);
    stats.repair_operator_rewards.assign(repair_operator_names.size(), 0.0);
    stats.repair_operator_improvements.assign(repair_operator_names.size(), 0);
    stats.repair_operator_final_weights.assign(repair_operator_names.size(), 1.0);

    std::vector<double> destroy_weights(destroy_operators.size(), 1.0);
    std::vector<double> destroy_rewards(destroy_operators.size(), 0.0);
    std::vector<double> destroy_window_repair_seconds(destroy_operators.size(), 0.0);
    auto destroy_probabilities = probabilities(destroy_weights, params.smoothing);
    std::vector<double> repair_weights(repair_operator_names.size(), 1.0);
    std::vector<double> repair_scores(repair_operator_names.size(), 0.0);
    std::vector<double> repair_window_seconds(repair_operator_names.size(), 0.0);
    auto repair_probabilities = probabilities(repair_weights, params.smoothing);
    // Freeze the usable budget denominator so construction throughput cannot distort cooling.
    const auto uses_wall_clock = params.max_alns_iterations < 0;
    const auto wall_clock_budget =
        uses_wall_clock ? std::max(0.0, std::chrono::duration<double>(deadline - start).count())
                        : 0.0;
    stats.alns_budget_seconds = wall_clock_budget;
    stats.alns_initial_temperature = alns_temperature(
        current.objective.objective, params.temperature_fraction, params.cooling, 0.0
    );

    const auto budget_progress = [&](std::int64_t iteration) {
        if (uses_wall_clock) {
            if (wall_clock_budget <= 0.0) {
                return 1.0;
            }
            return std::clamp(elapsed_seconds(start) / wall_clock_budget, 0.0, 1.0);
        }
        // Fixed-iteration mode has no wall-clock budget and is only a deterministic test mode.
        if (params.max_alns_iterations <= 1) {
            return 0.0;
        }
        return std::clamp(
            static_cast<double>(iteration) / static_cast<double>(params.max_alns_iterations - 1),
            0.0, 1.0
        );
    };

    const auto should_continue = [&]() {
        if (params.max_alns_iterations >= 0) {
            return stats.iterations < params.max_alns_iterations;
        }
        // Check the deadline only before admitting an iteration. Repair completes every admitted
        // iteration without polling the clock.
        return Clock::now() < deadline;
    };
    while (should_continue()) {
        const auto iteration = stats.iterations;
        // Sample the two families independently; adaptive state never materializes their Cartesian
        // product, so every repair remains available to every destroy neighborhood.
        const auto destroy_operator_index = random.weighted_index(destroy_probabilities);
        const auto destroy_index = static_cast<std::size_t>(destroy_operator_index);
        const auto repair_operator_index = random.weighted_index(repair_probabilities);
        const auto repair_index = static_cast<std::size_t>(repair_operator_index);
        const auto removed_block_ids = select_destroy_block_ids(
            problem, current.placements, random, destroy_operators[destroy_index],
            destroy_removal_counts[destroy_index], stats
        );
        if (removed_block_ids.empty()) {
            break;
        }
        std::unordered_set<std::int32_t> removed_block_id_set;
        removed_block_id_set.reserve(removed_block_ids.size());
        removed_block_id_set.insert(removed_block_ids.begin(), removed_block_ids.end());
        std::vector<Placement> retained_placements;
        retained_placements.reserve(current.placements.size() - removed_block_ids.size());
        for (const auto& placement : current.placements) {
            if (!removed_block_id_set.contains(placement.block_id)) {
                retained_placements.push_back(placement);
            }
        }
        const auto repair_start = Clock::now();
        auto repaired_placements =
            search.repair(retained_placements, removed_block_ids, repair_operator_index);
        const auto repair_seconds = elapsed_seconds(repair_start);
        if (repaired_placements.size() != problem.blocks.size()) {
            break;
        }
        stats.repair_seconds += repair_seconds;
        stats.destroy_operator_repair_seconds[destroy_index] += repair_seconds;
        destroy_window_repair_seconds[destroy_index] += repair_seconds;
        stats.repair_operator_seconds[repair_index] += repair_seconds;
        repair_window_seconds[repair_index] += repair_seconds;
        auto repaired = evaluate_solution(problem, std::move(repaired_placements));
        const auto objective_delta = repaired.objective.objective - current.objective.objective;
        const auto progress = budget_progress(iteration);
        const auto temperature = alns_temperature(
            initial_objective, params.temperature_fraction, params.cooling, progress
        );
        // Keep the random stream aligned across temperature ablations until acceptance diverges.
        const auto acceptance_draw = objective_delta > 0.0 ? random.unit() : 0.0;
        const auto accepted =
            objective_delta <= 0.0 ||
            (temperature > 1e-9 && acceptance_draw < std::exp(-objective_delta / temperature));
        auto operator_reward = 0.0;
        if (accepted) {
            const auto strict_best_before_compression =
                repaired.objective.objective < best.objective.objective;
            const auto compressed_strict_best =
                strict_best_before_compression &&
                params.schedule_compression == ScheduleCompressionMode::strict_bests_and_final;
            if (compressed_strict_best) {
                repaired = compress_schedule(problem, nfp_cache, std::move(repaired), stats);
            }
            current = std::move(repaired);
            ++stats.accepted;
            if (objective_delta > 0.0) {
                ++stats.accepted_worse;
            }
            if (objective_delta < 0.0) {
                operator_reward = params.reward_improving;
            } else if (objective_delta == 0.0) {
                operator_reward = params.reward_equal;
            } else {
                operator_reward = params.reward_worse;
            }
            if (current.objective.objective < best.objective.objective) {
                best = current;
                best_is_compressed = compressed_strict_best;
                ++stats.improved;
                ++stats.repair_operator_improvements[repair_index];
                operator_reward = params.reward_best;
            }
        }
        destroy_rewards[destroy_index] += operator_reward;
        stats.destroy_operator_rewards[destroy_index] += operator_reward;
        ++stats.destroy_operator_iterations[destroy_index];
        repair_scores[repair_index] += operator_reward;
        stats.repair_operator_rewards[repair_index] += operator_reward;
        ++stats.repair_operator_iterations[repair_index];
        ++stats.iterations;
        // Convert reward and repair-time totals into reward-per-second observations for both
        // independently sampled operator families.
        if (params.update_interval > 0 && (iteration + 1) % params.update_interval == 0) {
            for (std::size_t index = 0; index < destroy_weights.size(); ++index) {
                if (destroy_window_repair_seconds[index] <= kMinimumRepairSeconds) {
                    continue;
                }
                destroy_weights[index] = updated_operator_weight(
                    destroy_weights[index], destroy_rewards[index],
                    destroy_window_repair_seconds[index], params.operator_reaction
                );
            }
            destroy_probabilities = probabilities(destroy_weights, params.smoothing);
            std::fill(destroy_rewards.begin(), destroy_rewards.end(), 0.0);
            std::fill(
                destroy_window_repair_seconds.begin(), destroy_window_repair_seconds.end(), 0.0
            );
            for (std::size_t index = 0; index < repair_weights.size(); ++index) {
                if (repair_window_seconds[index] <= kMinimumRepairSeconds) {
                    continue;
                }
                repair_weights[index] = updated_operator_weight(
                    repair_weights[index], repair_scores[index], repair_window_seconds[index],
                    params.repair_reaction
                );
            }
            repair_probabilities = probabilities(repair_weights, params.smoothing);
            std::fill(repair_scores.begin(), repair_scores.end(), 0.0);
            std::fill(repair_window_seconds.begin(), repair_window_seconds.end(), 0.0);
        }
    }
    stats.alns_seconds = elapsed_seconds(start);
    stats.alns_best_objective = best.objective.objective;
    stats.alns_total_improvement =
        std::max(0.0, stats.alns_start_objective - stats.alns_best_objective);
    const auto final_iteration = stats.iterations > 0 ? stats.iterations - 1 : 0;
    stats.alns_final_temperature = alns_temperature(
        initial_objective, params.temperature_fraction, params.cooling,
        budget_progress(final_iteration)
    );
    stats.destroy_operator_final_weights = destroy_weights;
    stats.repair_operator_final_weights = repair_weights;
    if (stats.iterations > 0) {
        const auto iteration_count = static_cast<double>(stats.iterations);
        stats.alns_seconds_per_iteration = stats.alns_seconds / iteration_count;
        stats.alns_improvement_per_iteration = stats.alns_total_improvement / iteration_count;
    }
    // Final compression is postprocessing with its own diagnostics, so keep it outside ALNS timing
    // and improvement metrics. A retained strict best has already been compressed.
    if (params.schedule_compression != ScheduleCompressionMode::disabled && !best_is_compressed) {
        best = compress_schedule(problem, nfp_cache, std::move(best), stats);
    }
    return best;
}

} // namespace ogc

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "search/objective.hpp"
#include "search/operators/destroy.hpp"
#include "search/random.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace ogc {
namespace {

using RankedIndex = std::pair<double, std::int32_t>;

struct DestroySelectionContext {
    const Problem& problem;
    const std::vector<Placement>& placements;
    Random& random;
    std::int32_t placement_count;
    std::int32_t removal_count;
};

[[nodiscard]] std::vector<RankedIndex>
ranked_indices_with_noise(const std::vector<double>& values, bool largest, Random& random) {
    std::vector<RankedIndex> ranked;
    ranked.reserve(values.size());
    for (std::int32_t value_index = 0; value_index < static_cast<std::int32_t>(values.size());
         ++value_index) {
        // Seeded sub-nanoscopic noise randomizes exact ties without changing meaningful ranks.
        ranked.emplace_back(
            values[static_cast<std::size_t>(value_index)] + random.unit() * 1e-9, value_index
        );
    }
    std::sort(ranked.begin(), ranked.end(), [&](const auto& left, const auto& right) {
        return largest ? left.first > right.first : left.first < right.first;
    });
    return ranked;
}

[[nodiscard]] std::vector<std::int32_t>
rank_indices(const std::vector<double>& values, std::int32_t count, bool largest, Random& random) {
    const auto ranked = ranked_indices_with_noise(values, largest, random);
    count = std::min(count, static_cast<std::int32_t>(ranked.size()));
    std::vector<std::int32_t> result;
    result.reserve(static_cast<std::size_t>(count));
    for (std::int32_t rank = 0; rank < count; ++rank) {
        result.push_back(ranked[static_cast<std::size_t>(rank)].second);
    }
    return result;
}

[[nodiscard]] std::vector<std::int32_t> randomized_rank_indices(
    const std::vector<double>& values, std::int32_t count, bool largest, double exponent,
    Random& random
) {
    auto ranked = ranked_indices_with_noise(values, largest, random);
    count = std::min(count, static_cast<std::int32_t>(ranked.size()));
    std::vector<std::int32_t> result;
    result.reserve(static_cast<std::size_t>(count));
    // U^bias favors the head of the sorted list but samples without replacement from all ranks.
    const auto bias = std::max(1.0, exponent);
    while (static_cast<std::int32_t>(result.size()) < count) {
        const auto position = std::min(
            ranked.size() - 1,
            static_cast<std::size_t>(
                std::pow(random.unit(), bias) * static_cast<double>(ranked.size())
            )
        );
        result.push_back(ranked[position].second);
        ranked.erase(ranked.begin() + static_cast<std::ptrdiff_t>(position));
    }
    return result;
}

void fill_with_random_placement_indices(
    std::vector<std::int32_t>& selected_placement_indices, std::int32_t placement_count,
    std::int32_t target_count, Random& random
) {
    if (static_cast<std::int32_t>(selected_placement_indices.size()) >= target_count) {
        selected_placement_indices.resize(static_cast<std::size_t>(target_count));
        return;
    }
    selected_placement_indices.reserve(static_cast<std::size_t>(target_count));
    std::vector<bool> is_selected(static_cast<std::size_t>(placement_count), false);
    for (const auto placement_index : selected_placement_indices) {
        is_selected[static_cast<std::size_t>(placement_index)] = true;
    }
    std::vector<std::int32_t> pool;
    pool.reserve(static_cast<std::size_t>(placement_count) - selected_placement_indices.size());
    for (std::int32_t placement_index = 0; placement_index < placement_count; ++placement_index) {
        if (!is_selected[static_cast<std::size_t>(placement_index)]) {
            pool.push_back(placement_index);
        }
    }
    random.shuffle(pool.begin(), pool.end());
    const auto missing_count = std::min(
        target_count - static_cast<std::int32_t>(selected_placement_indices.size()),
        static_cast<std::int32_t>(pool.size())
    );
    selected_placement_indices.insert(
        selected_placement_indices.end(), pool.begin(), pool.begin() + missing_count
    );
}

void normalize_values(std::vector<double>& values) {
    if (values.empty()) {
        return;
    }
    const auto [minimum, maximum] = std::minmax_element(values.begin(), values.end());
    const auto range = *maximum - *minimum;
    if (range <= 1e-12) {
        std::fill(values.begin(), values.end(), 0.0);
        return;
    }
    for (auto& value : values) {
        value = (value - *minimum) / range;
    }
}

void compute_spatial_density_features(
    const Problem& problem, const std::vector<Placement>& placements,
    std::vector<double>& spatial_usage, std::vector<double>& overlap_congestion
) {
    std::vector<std::vector<std::int32_t>> starts(problem.bays.size());
    std::vector<std::vector<std::int32_t>> ends(problem.bays.size());
    for (auto& values : starts) {
        values.reserve(placements.size());
    }
    for (auto& values : ends) {
        values.reserve(placements.size());
    }
    for (const auto& placement : placements) {
        starts[static_cast<std::size_t>(placement.bay_id)].push_back(placement.entry);
        ends[static_cast<std::size_t>(placement.bay_id)].push_back(placement.exit);
    }
    for (auto& values : starts) {
        std::sort(values.begin(), values.end());
    }
    for (auto& values : ends) {
        std::sort(values.begin(), values.end());
    }
    spatial_usage.reserve(placements.size());
    overlap_congestion.reserve(placements.size());
    for (const auto& placement : placements) {
        const auto bay_idx = static_cast<std::size_t>(placement.bay_id);
        const auto begins_before_exit = static_cast<std::int32_t>(
            std::lower_bound(starts[bay_idx].begin(), starts[bay_idx].end(), placement.exit) -
            starts[bay_idx].begin()
        );
        const auto ends_before_entry = static_cast<std::int32_t>(
            std::upper_bound(ends[bay_idx].begin(), ends[bay_idx].end(), placement.entry) -
            ends[bay_idx].begin()
        );
        const auto overlap_count = std::max(0, begins_before_exit - ends_before_entry - 1);
        const auto& bay = problem.bays[bay_idx];
        const auto duration = std::max(1, placement.exit - placement.entry);
        const auto usage = bbox_area(placement_bbox(problem, placement)) * duration /
                           std::max(1.0, static_cast<double>(bay.width) * bay.height);
        spatial_usage.push_back(usage);
        overlap_congestion.push_back(static_cast<double>(overlap_count) * usage);
    }
}

[[nodiscard]] double
related_distance(const Problem& problem, const Placement& seed, const Placement& other) {
    if (seed.bay_id != other.bay_id) {
        return std::numeric_limits<double>::infinity();
    }
    const auto& bay = problem.bays[static_cast<std::size_t>(seed.bay_id)];
    const auto seed_bbox = placement_bbox(problem, seed);
    const auto other_bbox = placement_bbox(problem, other);
    const auto dx = (seed_bbox[0] + seed_bbox[2] - other_bbox[0] - other_bbox[2]) /
                    std::max(2.0, 2.0 * static_cast<double>(bay.width));
    const auto dy = (seed_bbox[1] + seed_bbox[3] - other_bbox[1] - other_bbox[3]) /
                    std::max(2.0, 2.0 * static_cast<double>(bay.height));
    const auto seed_mid = 0.5 * static_cast<double>(seed.entry + seed.exit);
    const auto other_mid = 0.5 * static_cast<double>(other.entry + other.exit);
    const auto duration_scale = std::max(
        1.0, 0.5 * static_cast<double>((seed.exit - seed.entry) + (other.exit - other.entry))
    );
    const auto temporal = std::abs(seed_mid - other_mid) / duration_scale;
    const auto& seed_block = problem.blocks[static_cast<std::size_t>(seed.block_id)];
    const auto& other_block = problem.blocks[static_cast<std::size_t>(other.block_id)];
    const auto due_scale =
        std::max(1.0, static_cast<double>(seed_block.duration + other_block.duration));
    const auto due =
        std::abs(static_cast<double>(seed_block.due_date - other_block.due_date)) / due_scale;
    return 0.45 * (dx * dx + dy * dy) + 0.45 * temporal + 0.10 * due;
}

template <typename ValueFunction>
[[nodiscard]] std::vector<std::int32_t> select_ranked_placements(
    const DestroySelectionContext& context, bool largest, const ValueFunction& value_for
) {
    std::vector<double> values;
    values.reserve(context.placements.size());
    for (const auto& placement : context.placements) {
        values.push_back(value_for(placement));
    }
    return rank_indices(values, context.removal_count, largest, context.random);
}

void append_ranked_placement_indices(
    std::vector<std::int32_t>& selected_placement_indices,
    const std::vector<std::int32_t>& candidate_placement_indices,
    const std::vector<std::int32_t>& ranked_candidate_indices
) {
    selected_placement_indices.reserve(
        selected_placement_indices.size() + ranked_candidate_indices.size()
    );
    for (const auto candidate_index : ranked_candidate_indices) {
        selected_placement_indices.push_back(
            candidate_placement_indices[static_cast<std::size_t>(candidate_index)]
        );
    }
}

[[nodiscard]] std::vector<std::int32_t>
select_random_placements(const DestroySelectionContext& context) {
    std::vector<std::int32_t> selected_placement_indices(
        static_cast<std::size_t>(context.placement_count)
    );
    std::iota(selected_placement_indices.begin(), selected_placement_indices.end(), 0);
    context.random.shuffle(selected_placement_indices.begin(), selected_placement_indices.end());
    selected_placement_indices.resize(static_cast<std::size_t>(context.removal_count));
    return selected_placement_indices;
}

[[nodiscard]] std::vector<std::int32_t>
select_tardiest_placements(const DestroySelectionContext& context) {
    return select_ranked_placements(context, true, [&](const Placement& placement) {
        return std::max(
            0.0, static_cast<double>(
                     placement.exit -
                     context.problem.blocks[static_cast<std::size_t>(placement.block_id)].due_date
                 )
        );
    });
}

[[nodiscard]] std::vector<std::int32_t>
select_high_preference_regret_placements(const DestroySelectionContext& context) {
    return select_ranked_placements(context, true, [&](const Placement& placement) {
        const auto& block = context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
        return block.max_preference -
               block.bay_preferences[static_cast<std::size_t>(placement.bay_id)];
    });
}

[[nodiscard]] std::vector<std::int32_t>
select_target_bay_blockers(const DestroySelectionContext& context) {
    std::vector<double> preference_regret;
    preference_regret.reserve(context.placements.size());
    for (const auto& placement : context.placements) {
        const auto& block = context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
        preference_regret.push_back(
            block.max_preference - block.bay_preferences[static_cast<std::size_t>(placement.bay_id)]
        );
    }
    const auto ranked_seeds = rank_indices(
        preference_regret, std::min(context.placement_count, std::max(4, context.removal_count)),
        true, context.random
    );
    const auto seed_placement_index = ranked_seeds[static_cast<std::size_t>(
        context.random.integer(std::min(4, static_cast<std::int32_t>(ranked_seeds.size())))
    )];
    const auto& seed_placement = context.placements[static_cast<std::size_t>(seed_placement_index)];
    const auto& seed_block =
        context.problem.blocks[static_cast<std::size_t>(seed_placement.block_id)];
    auto target_bay = std::int32_t{0};
    for (std::int32_t bay_id = 1;
         bay_id < static_cast<std::int32_t>(seed_block.bay_preferences.size()); ++bay_id) {
        if (seed_block.bay_preferences[static_cast<std::size_t>(bay_id)] >
            seed_block.bay_preferences[static_cast<std::size_t>(target_bay)]) {
            target_bay = bay_id;
        }
    }

    std::vector<std::int32_t> selected_placement_indices{seed_placement_index};
    selected_placement_indices.reserve(static_cast<std::size_t>(context.removal_count));
    std::vector<std::int32_t> candidate_placement_indices;
    std::vector<double> distances;
    candidate_placement_indices.reserve(context.placements.size());
    distances.reserve(context.placements.size());
    const auto seed_mid = 0.5 * static_cast<double>(seed_placement.entry + seed_placement.exit);
    for (std::int32_t placement_index = 0; placement_index < context.placement_count;
         ++placement_index) {
        if (placement_index == seed_placement_index ||
            context.placements[static_cast<std::size_t>(placement_index)].bay_id != target_bay) {
            continue;
        }
        const auto& placement = context.placements[static_cast<std::size_t>(placement_index)];
        const auto overlap = intervals_overlap(
            seed_placement.entry, seed_placement.exit, placement.entry, placement.exit
        );
        const auto mid = 0.5 * static_cast<double>(placement.entry + placement.exit);
        candidate_placement_indices.push_back(placement_index);
        distances.push_back((overlap ? 0.0 : 1e6) + std::abs(mid - seed_mid));
    }
    const auto ranked_candidate_indices = rank_indices(
        distances,
        std::min(
            context.removal_count - 1, static_cast<std::int32_t>(candidate_placement_indices.size())
        ),
        false, context.random
    );
    append_ranked_placement_indices(
        selected_placement_indices, candidate_placement_indices, ranked_candidate_indices
    );
    fill_with_random_placement_indices(
        selected_placement_indices, context.placement_count, context.removal_count, context.random
    );
    return selected_placement_indices;
}

[[nodiscard]] std::vector<std::int32_t>
select_overloaded_bay_placements(const DestroySelectionContext& context) {
    const auto current_bay_workloads = bay_workloads(context.problem, context.placements);
    auto most_loaded_bay_id = std::int32_t{0};
    auto largest_normalized_workload = -std::numeric_limits<double>::infinity();
    for (std::int32_t bay_id = 0; bay_id < static_cast<std::int32_t>(context.problem.bays.size());
         ++bay_id) {
        const auto normalized_workload =
            context.problem.bays[static_cast<std::size_t>(bay_id)].area_weight *
            current_bay_workloads[static_cast<std::size_t>(bay_id)];
        if (normalized_workload > largest_normalized_workload) {
            largest_normalized_workload = normalized_workload;
            most_loaded_bay_id = bay_id;
        }
    }

    std::vector<std::int32_t> candidate_placement_indices;
    std::vector<double> candidate_values;
    candidate_placement_indices.reserve(context.placements.size());
    candidate_values.reserve(context.placements.size());
    for (std::int32_t placement_index = 0; placement_index < context.placement_count;
         ++placement_index) {
        const auto& placement = context.placements[static_cast<std::size_t>(placement_index)];
        if (placement.bay_id == most_loaded_bay_id) {
            candidate_placement_indices.push_back(placement_index);
            candidate_values.push_back(
                context.problem.blocks[static_cast<std::size_t>(placement.block_id)].workload
            );
        }
    }
    if (static_cast<std::int32_t>(candidate_placement_indices.size()) >= context.removal_count) {
        const auto ranked_candidate_indices =
            rank_indices(candidate_values, context.removal_count, true, context.random);
        std::vector<std::int32_t> selected_placement_indices;
        append_ranked_placement_indices(
            selected_placement_indices, candidate_placement_indices, ranked_candidate_indices
        );
        return selected_placement_indices;
    }

    auto selected_placement_indices = std::move(candidate_placement_indices);
    fill_with_random_placement_indices(
        selected_placement_indices, context.placement_count, context.removal_count, context.random
    );
    return selected_placement_indices;
}

[[nodiscard]] std::vector<std::int32_t>
select_temporally_near_placements(const DestroySelectionContext& context) {
    const auto seed_placement_index = context.random.integer(context.placement_count);
    const auto& seed_placement = context.placements[static_cast<std::size_t>(seed_placement_index)];
    const auto seed_bay = seed_placement.bay_id;
    const auto seed_mid = 0.5 * (seed_placement.entry + seed_placement.exit);
    std::vector<std::int32_t> candidate_placement_indices;
    std::vector<double> distances;
    candidate_placement_indices.reserve(context.placements.size());
    distances.reserve(context.placements.size());
    for (std::int32_t placement_index = 0; placement_index < context.placement_count;
         ++placement_index) {
        const auto& placement = context.placements[static_cast<std::size_t>(placement_index)];
        if (placement.bay_id == seed_bay) {
            candidate_placement_indices.push_back(placement_index);
            distances.push_back(std::abs(0.5 * (placement.entry + placement.exit) - seed_mid));
        }
    }
    const auto ranked_candidate_indices = rank_indices(
        distances,
        std::min(
            context.removal_count, static_cast<std::int32_t>(candidate_placement_indices.size())
        ),
        false, context.random
    );
    std::vector<std::int32_t> selected_placement_indices;
    selected_placement_indices.reserve(static_cast<std::size_t>(context.removal_count));
    append_ranked_placement_indices(
        selected_placement_indices, candidate_placement_indices, ranked_candidate_indices
    );
    fill_with_random_placement_indices(
        selected_placement_indices, context.placement_count, context.removal_count, context.random
    );
    return selected_placement_indices;
}

[[nodiscard]] std::vector<std::int32_t>
select_related_placements(const DestroySelectionContext& context) {
    const auto seed_placement_index = context.random.integer(context.placement_count);
    const auto& seed_placement = context.placements[static_cast<std::size_t>(seed_placement_index)];
    return select_ranked_placements(context, false, [&](const Placement& placement) {
        return related_distance(context.problem, seed_placement, placement);
    });
}

[[nodiscard]] std::vector<double>
related_seed_ranking_values(const DestroySelectionContext& context, DestroyCriterion criterion) {
    // Keep these shared objective inputs together with the three seed-ranking formulas.  The
    // criterion switch occurs once, outside the placement loop.
    const auto current_bay_workloads = bay_workloads(context.problem, context.placements);
    const auto current_unfloored_imbalance =
        unfloored_workload_imbalance(context.problem, current_bay_workloads);
    std::vector<double> values;
    values.reserve(context.placements.size());
    switch (criterion) {
    case DestroyCriterion::slack_related:
        for (const auto& placement : context.placements) {
            const auto& block =
                context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
            values.push_back(static_cast<double>(block.due_date - placement.exit));
        }
        break;
    case DestroyCriterion::objective_related:
        for (const auto& placement : context.placements) {
            const auto& block =
                context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
            const auto unfloored_imbalance_reduction = std::max(
                0.0,
                current_unfloored_imbalance -
                    unfloored_workload_imbalance_with_workload_change(
                        context.problem, current_bay_workloads, placement.bay_id, -block.workload
                    )
            );
            const auto tardiness =
                std::max(0.0, static_cast<double>(placement.exit - block.due_date));
            const auto preference =
                block.max_preference -
                block.bay_preferences[static_cast<std::size_t>(placement.bay_id)];
            values.push_back(
                -(context.problem.weights[0] * tardiness +
                  context.problem.weights[1] * unfloored_imbalance_reduction +
                  context.problem.weights[2] * preference)
            );
        }
        break;
    case DestroyCriterion::preference_related:
        for (const auto& placement : context.placements) {
            const auto& block =
                context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
            values.push_back(
                -(block.max_preference -
                  block.bay_preferences[static_cast<std::size_t>(placement.bay_id)])
            );
        }
        break;
    default:
        break;
    }
    return values;
}

[[nodiscard]] std::vector<std::int32_t> select_seeded_bay_related_placements(
    const DestroySelectionContext& context, DestroyCriterion criterion
) {
    const auto seed_ranking_values = related_seed_ranking_values(context, criterion);
    const auto seed_placement_index =
        rank_indices(seed_ranking_values, 1, false, context.random).front();
    const auto& seed_placement = context.placements[static_cast<std::size_t>(seed_placement_index)];
    std::vector<std::int32_t> candidate_placement_indices;
    std::vector<double> distances;
    candidate_placement_indices.reserve(context.placements.size());
    distances.reserve(context.placements.size());
    for (std::int32_t placement_index = 0; placement_index < context.placement_count;
         ++placement_index) {
        const auto& placement = context.placements[static_cast<std::size_t>(placement_index)];
        if (placement.bay_id != seed_placement.bay_id) {
            continue;
        }
        candidate_placement_indices.push_back(placement_index);
        distances.push_back(related_distance(context.problem, seed_placement, placement));
    }
    const auto ranked_candidate_indices = rank_indices(
        distances,
        std::min(
            context.removal_count, static_cast<std::int32_t>(candidate_placement_indices.size())
        ),
        false, context.random
    );
    std::vector<std::int32_t> selected_placement_indices;
    selected_placement_indices.reserve(static_cast<std::size_t>(context.removal_count));
    append_ranked_placement_indices(
        selected_placement_indices, candidate_placement_indices, ranked_candidate_indices
    );
    fill_with_random_placement_indices(
        selected_placement_indices, context.placement_count, context.removal_count, context.random
    );
    return selected_placement_indices;
}

[[nodiscard]] std::vector<std::int32_t>
select_schedule_cluster(const DestroySelectionContext& context) {
    const auto& seed_placement =
        context
            .placements[static_cast<std::size_t>(context.random.integer(context.placement_count))];
    const auto& seed = context.problem.blocks[static_cast<std::size_t>(seed_placement.block_id)];
    return select_ranked_placements(context, false, [&](const Placement& placement) {
        const auto& block = context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
        const auto scale = std::max(1.0, static_cast<double>(seed.duration + block.duration));
        const auto release =
            std::abs(static_cast<double>(seed.release_time - block.release_time)) / scale;
        const auto due = std::abs(static_cast<double>(seed.due_date - block.due_date)) / scale;
        const auto duration = std::abs(static_cast<double>(seed.duration - block.duration)) / scale;
        return 0.45 * release + 0.45 * due + 0.10 * duration;
    });
}

[[nodiscard]] std::vector<std::int32_t>
select_longest_waiting_placements(const DestroySelectionContext& context) {
    return select_ranked_placements(context, true, [&](const Placement& placement) {
        const auto& block = context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
        return std::max(0.0, static_cast<double>(placement.entry - block.release_time));
    });
}

[[nodiscard]] std::vector<std::int32_t> select_mixed_score_placements(
    const DestroySelectionContext& context, const DestroyOperator& destroy_operator
) {
    const auto current_bay_workloads = bay_workloads(context.problem, context.placements);
    const auto current_unfloored_imbalance =
        unfloored_workload_imbalance(context.problem, current_bay_workloads);
    std::vector<double> tardiness;
    std::vector<double> waiting;
    std::vector<double> unfloored_imbalance_reductions;
    std::vector<double> preference;
    std::vector<double> overlap_congestion;
    std::vector<double> spatial_usage;
    tardiness.reserve(context.placements.size());
    waiting.reserve(context.placements.size());
    unfloored_imbalance_reductions.reserve(context.placements.size());
    preference.reserve(context.placements.size());
    compute_spatial_density_features(
        context.problem, context.placements, spatial_usage, overlap_congestion
    );
    for (const auto& placement : context.placements) {
        const auto& block = context.problem.blocks[static_cast<std::size_t>(placement.block_id)];
        tardiness.push_back(std::max(0.0, static_cast<double>(placement.exit - block.due_date)));
        waiting.push_back(std::max(0.0, static_cast<double>(placement.entry - block.release_time)));
        unfloored_imbalance_reductions.push_back(
            std::max(
                0.0,
                current_unfloored_imbalance -
                    unfloored_workload_imbalance_with_workload_change(
                        context.problem, current_bay_workloads, placement.bay_id, -block.workload
                    )
            )
        );
        preference.push_back(
            block.max_preference - block.bay_preferences[static_cast<std::size_t>(placement.bay_id)]
        );
    }
    normalize_values(tardiness);
    normalize_values(waiting);
    normalize_values(unfloored_imbalance_reductions);
    normalize_values(preference);
    normalize_values(overlap_congestion);
    normalize_values(spatial_usage);

    std::vector<double> values(context.placements.size());
    const auto& weights = destroy_operator.weights;
    for (std::size_t idx = 0; idx < values.size(); ++idx) {
        values[idx] = weights.tardiness * tardiness[idx] + weights.waiting * waiting[idx] +
                      weights.imbalance * unfloored_imbalance_reductions[idx] +
                      weights.preference * preference[idx] +
                      weights.congestion * overlap_congestion[idx] +
                      weights.geometry * spatial_usage[idx];
    }
    // Every feature is normalized within the current complete solution before applying the
    // operator-specific mixture, keeping heterogeneous objective units comparable.
    return destroy_operator.rank_bias_exponent > 0.0
               ? randomized_rank_indices(
                     values, context.removal_count, true, destroy_operator.rank_bias_exponent,
                     context.random
                 )
               : rank_indices(values, context.removal_count, true, context.random);
}

[[nodiscard]] std::vector<std::int32_t> select_placement_indices(
    const DestroySelectionContext& context, const DestroyOperator& destroy_operator
) {
    // Dispatch once per ALNS iteration.  The criterion-specific loops remain statically bound in
    // the helpers above, and omitting a default lets compiler warnings catch future enum values.
    switch (destroy_operator.criterion) {
    case DestroyCriterion::random:
        return select_random_placements(context);
    case DestroyCriterion::tardiness:
        return select_tardiest_placements(context);
    case DestroyCriterion::preference:
        return select_high_preference_regret_placements(context);
    case DestroyCriterion::target_bay_blockers:
        return select_target_bay_blockers(context);
    case DestroyCriterion::overload:
        return select_overloaded_bay_placements(context);
    case DestroyCriterion::temporal:
        return select_temporally_near_placements(context);
    case DestroyCriterion::related:
        return select_related_placements(context);
    case DestroyCriterion::schedule_cluster:
        return select_schedule_cluster(context);
    case DestroyCriterion::waiting:
        return select_longest_waiting_placements(context);
    case DestroyCriterion::slack_related:
    case DestroyCriterion::objective_related:
    case DestroyCriterion::preference_related:
        return select_seeded_bay_related_placements(context, destroy_operator.criterion);
    case DestroyCriterion::mixed:
        return select_mixed_score_placements(context, destroy_operator);
    }
    return {};
}

[[nodiscard]] std::vector<std::int32_t> block_ids_from_selected_placements(
    const std::vector<Placement>& placements,
    const std::vector<std::int32_t>& selected_placement_indices
) {
    std::vector<std::int32_t> block_ids;
    block_ids.reserve(selected_placement_indices.size());
    for (const auto placement_index : selected_placement_indices) {
        block_ids.push_back(placements[static_cast<std::size_t>(placement_index)].block_id);
    }
    std::sort(block_ids.begin(), block_ids.end());
    block_ids.erase(std::unique(block_ids.begin(), block_ids.end()), block_ids.end());
    return block_ids;
}

} // namespace

std::vector<std::int32_t> select_destroy_block_ids(
    const Problem& problem, const std::vector<Placement>& placements, Random& random,
    const DestroyOperator& destroy_operator, std::int32_t destroy_count, SolverStats& stats
) {
    const auto start = Clock::now();
    const auto placement_count = static_cast<std::int32_t>(placements.size());
    const auto removal_count = std::min(destroy_count, placement_count);
    if (removal_count <= 0) {
        return {};
    }
    const DestroySelectionContext context{
        problem, placements, random, placement_count, removal_count,
    };
    auto block_ids = block_ids_from_selected_placements(
        placements, select_placement_indices(context, destroy_operator)
    );
    stats.destroy_seconds += elapsed_seconds(start);
    return block_ids;
}

} // namespace ogc

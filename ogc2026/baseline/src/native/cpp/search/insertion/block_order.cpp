#include "search/insertion/block_order.hpp"

#include "core/problem.hpp"
#include "search/operators/search_operator.hpp"
#include "search/random.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace ogc {
namespace {

struct Bounds {
    double minimum = std::numeric_limits<double>::infinity();
    double maximum = -std::numeric_limits<double>::infinity();

    void add(double value) noexcept {
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
    }
};

[[nodiscard]] std::int32_t feasible_option_count(const Problem& problem, std::int32_t block_id) {
    const auto& block = problem.blocks[static_cast<std::size_t>(block_id)];
    auto count = std::int32_t{0};
    for (const auto& bay : problem.bays) {
        for (const auto global_orientation_id : block.global_orientation_ids) {
            count += !orientation_domain(
                          bay, problem.orientations[static_cast<std::size_t>(global_orientation_id)]
            )
                          .empty();
        }
    }
    return count;
}

[[nodiscard]] double preference_regret(const Block& block) noexcept {
    auto best = -std::numeric_limits<double>::infinity();
    auto second = -std::numeric_limits<double>::infinity();
    for (const auto preference : block.bay_preferences) {
        if (preference > best) {
            second = best;
            best = preference;
        } else if (preference > second) {
            second = preference;
        }
    }
    return std::isfinite(second) ? best - second : 0.0;
}

[[nodiscard]] double
normalized_priority(double value, const Bounds& bounds, bool smaller_is_better) noexcept {
    const auto range = bounds.maximum - bounds.minimum;
    if (range <= 1e-12) {
        return 0.0;
    }
    const auto normalized = (value - bounds.minimum) / range;
    return smaller_is_better ? 1.0 - normalized : normalized;
}

} // namespace

std::vector<std::int32_t> ordered_block_ids(
    const Problem& problem, std::vector<std::int32_t> ids, BlockOrder order, Random& random
) {
    // Stable sorts keep input order as the final tie-break unless a mode has an explicit ID key.
    if (order == BlockOrder::randomized) {
        random.shuffle(ids.begin(), ids.end());
        return ids;
    }
    if (order == BlockOrder::release_time) {
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            return problem.blocks[static_cast<std::size_t>(left)].release_time <
                   problem.blocks[static_cast<std::size_t>(right)].release_time;
        });
        return ids;
    }
    if (order == BlockOrder::largest_area) {
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            return problem.blocks[static_cast<std::size_t>(left)].largest_bbox_area >
                   problem.blocks[static_cast<std::size_t>(right)].largest_bbox_area;
        });
        return ids;
    }
    if (order == BlockOrder::longest_area_time) {
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            const auto& a = problem.blocks[static_cast<std::size_t>(left)];
            const auto& b = problem.blocks[static_cast<std::size_t>(right)];
            return std::tuple{-a.duration * a.largest_bbox_area, a.slack(), a.due_date} <
                   std::tuple{-b.duration * b.largest_bbox_area, b.slack(), b.due_date};
        });
        return ids;
    }
    if (order == BlockOrder::fewest_options) {
        std::vector<std::int32_t> option_counts(problem.blocks.size());
        for (const auto id : ids) {
            option_counts[static_cast<std::size_t>(id)] = feasible_option_count(problem, id);
        }
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            const auto& a = problem.blocks[static_cast<std::size_t>(left)];
            const auto& b = problem.blocks[static_cast<std::size_t>(right)];
            return std::tuple{
                       option_counts[static_cast<std::size_t>(left)], a.slack(),
                       -a.largest_bbox_area
                   } < std::tuple{
                           option_counts[static_cast<std::size_t>(right)], b.slack(),
                           -b.largest_bbox_area
                       };
        });
        return ids;
    }
    if (order == BlockOrder::preference_regret) {
        std::vector<double> regrets(problem.blocks.size());
        for (const auto id : ids) {
            regrets[static_cast<std::size_t>(id)] =
                preference_regret(problem.blocks[static_cast<std::size_t>(id)]);
        }
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            const auto& a = problem.blocks[static_cast<std::size_t>(left)];
            const auto& b = problem.blocks[static_cast<std::size_t>(right)];
            return std::tuple{-regrets[static_cast<std::size_t>(left)], a.due_date, a.slack()} <
                   std::tuple{-regrets[static_cast<std::size_t>(right)], b.due_date, b.slack()};
        });
        return ids;
    }
    if (order == BlockOrder::criticality) {
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            const auto& a = problem.blocks[static_cast<std::size_t>(left)];
            const auto& b = problem.blocks[static_cast<std::size_t>(right)];
            return std::tuple{a.slack(), -a.duration, -a.largest_bbox_area, a.due_date} <
                   std::tuple{b.slack(), -b.duration, -b.largest_bbox_area, b.due_date};
        });
        return ids;
    }
    if (order == BlockOrder::hybrid_priority) {
        std::vector<double> slacks(problem.blocks.size());
        std::vector<double> impacts(problem.blocks.size());
        std::vector<double> options(problem.blocks.size());
        std::vector<double> regrets(problem.blocks.size());
        Bounds slack_bounds;
        Bounds impact_bounds;
        Bounds option_bounds;
        Bounds regret_bounds;
        for (const auto id : ids) {
            const auto& block = problem.blocks[static_cast<std::size_t>(id)];
            const auto index = static_cast<std::size_t>(id);
            slacks[index] = static_cast<double>(block.slack());
            impacts[index] = static_cast<double>(block.duration) * block.largest_bbox_area;
            options[index] = static_cast<double>(feasible_option_count(problem, id));
            regrets[index] = preference_regret(block);
            slack_bounds.add(slacks[index]);
            impact_bounds.add(impacts[index]);
            option_bounds.add(options[index]);
            regret_bounds.add(regrets[index]);
        }
        const auto priority = [&](std::int32_t id) {
            const auto index = static_cast<std::size_t>(id);
            return 0.35 * normalized_priority(slacks[index], slack_bounds, true) +
                   0.30 * normalized_priority(impacts[index], impact_bounds, false) +
                   0.20 * normalized_priority(options[index], option_bounds, true) +
                   0.15 * normalized_priority(regrets[index], regret_bounds, false);
        };
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            return std::tuple{
                       -priority(left), problem.blocks[static_cast<std::size_t>(left)].slack(), left
                   } < std::tuple{
                           -priority(right),
                           problem.blocks[static_cast<std::size_t>(right)].slack(), right
                       };
        });
        return ids;
    }
    if (order == BlockOrder::earliest_due_date) {
        std::stable_sort(ids.begin(), ids.end(), [&](auto left, auto right) {
            const auto& a = problem.blocks[static_cast<std::size_t>(left)];
            const auto& b = problem.blocks[static_cast<std::size_t>(right)];
            return std::tuple{a.due_date, a.processing_time, a.release_time} <
                   std::tuple{b.due_date, b.processing_time, b.release_time};
        });
        return ids;
    }
    throw std::invalid_argument("unknown block order");
}

void apply_ranked_window_order(
    std::vector<std::int32_t>& block_ids, std::int32_t window_size, double rank_decay,
    Random& random
) {
    const auto bounded_window_size = std::max(1, window_size);
    if (bounded_window_size == 1) {
        return;
    }

    const auto bounded_rank_decay = std::clamp(rank_decay, 1e-9, 1.0);
    const auto maximum_window_size =
        std::min(static_cast<std::size_t>(bounded_window_size), block_ids.size());
    std::vector<double> rank_weights(maximum_window_size, 1.0);
    for (std::size_t rank = 1; rank < maximum_window_size; ++rank) {
        rank_weights[rank] = rank_weights[rank - 1U] * bounded_rank_decay;
    }

    for (std::size_t position = 0; position + 1U < block_ids.size(); ++position) {
        const auto current_window_size =
            std::min(static_cast<std::size_t>(bounded_window_size), block_ids.size() - position);
        auto total_weight = 0.0;
        for (std::size_t rank = 0; rank < current_window_size; ++rank) {
            total_weight += rank_weights[rank];
        }

        auto draw = random.unit() * total_weight;
        auto selected_rank = std::size_t{0};
        while (selected_rank + 1U < current_window_size && draw >= rank_weights[selected_rank]) {
            draw -= rank_weights[selected_rank];
            ++selected_rank;
        }
        std::swap(block_ids[position], block_ids[position + selected_rank]);
    }
}

} // namespace ogc

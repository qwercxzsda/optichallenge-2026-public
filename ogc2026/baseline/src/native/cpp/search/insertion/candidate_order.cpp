#include "search/insertion/candidate_order.hpp"

#include "core/problem.hpp"
#include "search/objective.hpp"
#include "search/operators/search_operator.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <tuple>
#include <vector>

namespace ogc {

std::vector<std::int32_t> ordered_bay_ids(
    const Problem& problem, const Block& block, const std::vector<double>& bay_workloads,
    double current_unfloored_imbalance, const SearchOperator& search_operator
) {
    std::vector<std::int32_t> order(problem.bays.size());
    std::iota(order.begin(), order.end(), 0);

    if (search_operator.bay_order == BayOrder::preference) {
        std::stable_sort(order.begin(), order.end(), [&](auto left, auto right) {
            return block.bay_preferences[static_cast<std::size_t>(left)] >
                   block.bay_preferences[static_cast<std::size_t>(right)];
        });
    } else {
        // Imbalance evaluation scans every bay, so compute each key once outside the comparator.
        std::vector<double> scores(problem.bays.size());
        for (const auto bay_id : order) {
            const auto unfloored_imbalance_change =
                unfloored_workload_imbalance_with_workload_change(
                    problem, bay_workloads, bay_id, block.workload
                ) -
                current_unfloored_imbalance;
            const auto preference =
                block.max_preference - block.bay_preferences[static_cast<std::size_t>(bay_id)];
            scores[static_cast<std::size_t>(bay_id)] =
                search_operator.imbalance_weight * problem.weights[1] * unfloored_imbalance_change +
                search_operator.preference_weight * problem.weights[2] * preference;
        }
        std::stable_sort(order.begin(), order.end(), [&](auto left, auto right) {
            return scores[static_cast<std::size_t>(left)] < scores[static_cast<std::size_t>(right)];
        });
    }

    return order;
}

std::vector<std::int32_t> ordered_orientation_indices(
    const Problem& problem, const Block& block, const SearchOperator& search_operator
) {
    std::vector<std::int32_t> order(block.global_orientation_ids.size());
    std::iota(order.begin(), order.end(), 0);

    const auto height_first = search_operator.orientation_order == OrientationOrder::height;
    // Cache geometry keys so stable sorting performs only tuple comparisons.
    std::vector<std::tuple<double, double, double>> keys(block.global_orientation_ids.size());
    for (const auto orient_idx : order) {
        const auto global_orientation_id =
            block.global_orientation_ids[static_cast<std::size_t>(orient_idx)];
        const auto& bbox =
            problem.orientations[static_cast<std::size_t>(global_orientation_id)].bbox;
        const auto width = std::max(0.0, bbox[2] - bbox[0]);
        const auto height = std::max(0.0, bbox[3] - bbox[1]);
        const auto area = width * height;
        keys[static_cast<std::size_t>(orient_idx)] =
            height_first ? std::tuple{height, width, area} : std::tuple{area, height, width};
    }
    std::stable_sort(order.begin(), order.end(), [&](auto left, auto right) {
        return keys[static_cast<std::size_t>(left)] < keys[static_cast<std::size_t>(right)];
    });

    return order;
}

} // namespace ogc

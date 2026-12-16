#include "search/insertion/forced_placement.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace ogc {

Placement force_empty_bay_placement(
    const Problem& problem, SolverStats& stats, const std::vector<std::vector<Placement>>& by_bay,
    std::int32_t block_id
) {
    const auto& block = problem.blocks[static_cast<std::size_t>(block_id)];
    std::vector<std::int32_t> bay_order(problem.bays.size());
    std::iota(bay_order.begin(), bay_order.end(), 0);
    std::stable_sort(bay_order.begin(), bay_order.end(), [&](auto left, auto right) {
        return block.bay_preferences[static_cast<std::size_t>(left)] >
               block.bay_preferences[static_cast<std::size_t>(right)];
    });
    for (const auto bay_id : bay_order) {
        std::vector<std::int32_t> orientation_order(block.global_orientation_ids.size());
        std::iota(orientation_order.begin(), orientation_order.end(), 0);
        std::stable_sort(
            orientation_order.begin(), orientation_order.end(), [&](auto left, auto right) {
                const auto left_global_orientation_id =
                    block.global_orientation_ids[static_cast<std::size_t>(left)];
                const auto right_global_orientation_id =
                    block.global_orientation_ids[static_cast<std::size_t>(right)];
                return problem.orientations[static_cast<std::size_t>(left_global_orientation_id)]
                           .bbox_area() <
                       problem.orientations[static_cast<std::size_t>(right_global_orientation_id)]
                           .bbox_area();
            }
        );
        for (const auto orient_idx : orientation_order) {
            const auto global_orientation_id =
                block.global_orientation_ids[static_cast<std::size_t>(orient_idx)];
            const auto domain = orientation_domain(
                problem.bays[static_cast<std::size_t>(bay_id)],
                problem.orientations[static_cast<std::size_t>(global_orientation_id)]
            );
            if (domain.empty()) {
                continue;
            }
            // Advance to the latest exit among current overlaps until the interval is empty. The
            // position then needs no NFP/crane test because no other block occupies the bay.
            auto entry = block.release_time;
            while (true) {
                auto next_entry = entry;
                const auto exit = entry + block.duration;
                for (const auto& placement : by_bay[static_cast<std::size_t>(bay_id)]) {
                    if (intervals_overlap(entry, exit, placement.entry, placement.exit)) {
                        next_entry = std::max(next_entry, placement.exit);
                    }
                }
                if (next_entry == entry) {
                    ++stats.forced_placements;
                    return {
                        block_id,
                        bay_id,
                        orient_idx,
                        domain.x_lo,
                        domain.y_lo,
                        entry,
                        entry + block.duration,
                    };
                }
                entry = next_entry;
            }
        }
    }
    throw std::runtime_error("block does not fit in any bay/orientation");
}

} // namespace ogc

#pragma once

#include "core/problem.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

namespace ogc {

/// A complete spatial and temporal decision for one block.
struct Placement {
    std::int32_t block_id = -1;
    std::int32_t bay_id = -1;
    std::int32_t orient_idx = -1;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t entry = 0;
    std::int32_t exit = 1;

    [[nodiscard]] auto key() const noexcept {
        return std::tie(block_id, bay_id, orient_idx, x, y, entry, exit);
    }

    friend bool operator==(const Placement& left, const Placement& right) noexcept {
        return left.key() == right.key();
    }
};

/// Stable hash for deduplicating exact placement decisions.
struct PlacementHash {
    [[nodiscard]] std::size_t operator()(const Placement& placement) const noexcept {
        std::size_t seed = 0xcbf29ce484222325ULL;
        const std::array<std::int32_t, 7> values{
            placement.block_id, placement.bay_id, placement.orient_idx, placement.x,
            placement.y,        placement.entry,  placement.exit,
        };
        for (const auto value : values) {
            seed ^= static_cast<std::uint32_t>(value);
            seed *= 0x100000001b3ULL;
        }
        return seed;
    }
};

/// Official objective value and its three unweighted components.
struct Objective {
    double objective = 0.0;
    double obj1 = 0.0;
    double obj2 = 0.0;
    double obj3 = 0.0;
};

/// Complete placements kept together with their matching official objective.
struct EvaluatedSolution {
    std::vector<Placement> placements;
    Objective objective;
};

/// Return whether two half-open occupancy intervals intersect.
[[nodiscard]] inline bool intervals_overlap(
    std::int32_t entry_a, std::int32_t exit_a, std::int32_t entry_b, std::int32_t exit_b
) noexcept {
    return entry_a < exit_b && entry_b < exit_a;
}

/// Translate a placement's orientation AABB to its selected integer position.
[[nodiscard]] inline BoundingBox
placement_bbox(const Problem& problem, const Placement& placement) noexcept {
    const auto global_orientation_id =
        problem.blocks[static_cast<std::size_t>(placement.block_id)]
            .global_orientation_ids[static_cast<std::size_t>(placement.orient_idx)];
    const auto& bbox = problem.orientations[static_cast<std::size_t>(global_orientation_id)].bbox;
    return {
        bbox[0] + placement.x,
        bbox[1] + placement.y,
        bbox[2] + placement.x,
        bbox[3] + placement.y,
    };
}

/// Return whether two open AABB interiors overlap; touching edges are feasible.
[[nodiscard]] inline bool bbox_overlap(const BoundingBox& left, const BoundingBox& right) noexcept {
    return left[0] < right[2] && right[0] < left[2] && left[1] < right[3] && right[1] < left[3];
}

} // namespace ogc

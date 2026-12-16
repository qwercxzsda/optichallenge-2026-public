#pragma once

#include "geometry/slab.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ogc {

using BoundingBox = std::array<double, 4>;

[[nodiscard]] inline double bbox_area(const BoundingBox& bbox) noexcept {
    return std::max(0.0, bbox[2] - bbox[0]) * std::max(0.0, bbox[3] - bbox[1]);
}

/// Integer bay dimensions and the official workload-normalization coefficient.
struct Bay {
    std::int32_t width = 0;
    std::int32_t height = 0;
    double area_weight = 0.0;
};

/// Preprocessed geometry for one allowed block orientation.
struct Orientation {
    BoundingBox bbox{};
    std::vector<SlabLayer> layers;
    std::vector<SlabGeometryGroup> layer_groups;

    [[nodiscard]] double bbox_area() const noexcept {
        return ogc::bbox_area(bbox);
    }
};

/// Scheduling, preference, and orientation data for one block.
struct Block {
    std::int32_t release_time = 0;
    std::int32_t due_date = 0;
    // Preserve the input value for diagnostics; duration is the positive occupancy interval used
    // by every scheduling constraint.
    std::int32_t processing_time = 0;
    std::int32_t duration = 1;
    double workload = 0.0;
    std::vector<double> bay_preferences;
    std::vector<std::int32_t> global_orientation_ids;
    double max_preference = 0.0;
    double largest_bbox_area = 0.0;

    [[nodiscard]] std::int32_t slack() const noexcept {
        return due_date - release_time - duration;
    }
};

/// Native representation of one competition instance, treated as read-only after parsing.
struct Problem {
    std::vector<Bay> bays;
    std::vector<Block> blocks;
    std::vector<Orientation> orientations;
    /// README objective weights in (w1 tardiness, w2 imbalance, w3 preference) order.
    std::array<double, 3> weights{1.0, 1.0, 1.0};
    std::int32_t slab_scale = 1;
};

/// Inclusive integer translation bounds.
struct Domain {
    std::int32_t x_lo = 0;
    std::int32_t x_hi = -1;
    std::int32_t y_lo = 0;
    std::int32_t y_hi = -1;

    [[nodiscard]] bool empty() const noexcept {
        return x_lo > x_hi || y_lo > y_hi;
    }
    [[nodiscard]] std::int32_t width() const noexcept {
        return x_hi - x_lo + 1;
    }
    [[nodiscard]] std::int32_t height() const noexcept {
        return y_hi - y_lo + 1;
    }
};

/// Compute all integer translations that keep an orientation AABB inside a bay.
[[nodiscard]] inline Domain
orientation_domain(const Bay& bay, const Orientation& orientation) noexcept {
    return {
        static_cast<std::int32_t>(std::ceil(-orientation.bbox[0])),
        static_cast<std::int32_t>(std::floor(bay.width - orientation.bbox[2])),
        static_cast<std::int32_t>(std::ceil(-orientation.bbox[1])),
        static_cast<std::int32_t>(std::floor(bay.height - orientation.bbox[3])),
    };
}

} // namespace ogc

#pragma once

#include <cstdint>
#include <string>

namespace ogc {

/// Priority rule used to order blocks before greedy insertion.
enum class BlockOrder : std::uint8_t {
    release_time,
    earliest_due_date,
    largest_area,
    longest_area_time,
    fewest_options,
    preference_regret,
    criticality,
    hybrid_priority,
    randomized,
};

/// Priority rule used to order candidate bays.
enum class BayOrder : std::uint8_t {
    preference,
    objective_gain,
};

/// Geometry key used to order candidate orientations.
enum class OrientationOrder : std::uint8_t {
    area,
    height,
};

/// Complete configuration of one greedy construction or ALNS repair strategy.
struct SearchOperator {
    std::string name;
    double objective_weight = 1.0;
    double tardiness_weight = 1.0;
    double imbalance_weight = 1.0;
    double preference_weight = 1.0;
    double waiting_time_weight = 0.0;
    double top_edge_weight = 0.001;
    double bbox_growth_weight = 0.0;
    double block_area_weight = 0.0;
    double candidate_noise_weight = 0.0;
    double block_order_rank_decay = 1.0;
    std::int32_t bay_limit = -1;
    std::int32_t orientation_limit = -1;
    std::int32_t block_order_window_size = 1;
    BlockOrder block_order = BlockOrder::release_time;
    BayOrder bay_order = BayOrder::preference;
    OrientationOrder orientation_order = OrientationOrder::area;
    bool stop_on_zero_wait = false;

    [[nodiscard]] bool requires_bounding_box_scores() const noexcept {
        return bbox_growth_weight != 0.0 || block_area_weight != 0.0;
    }
};

} // namespace ogc

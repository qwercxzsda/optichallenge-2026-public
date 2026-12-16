#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace ogc {

/// Candidate entry-time boundaries retained by block insertion.
enum class EntryEventMode : std::int32_t {
    exits_only = 0,
    expanded = 1,
    sparsifying = 2,
};

/// Points at which relation-preserving schedule compression runs.
enum class ScheduleCompressionMode : std::uint8_t {
    disabled,
    final_only,
    strict_bests_and_final,
};

/// Native solver parameters copied from the Python configuration payload.
struct SolverParams {
    double alns_timelimit = 90.0;
    std::int64_t max_alns_iterations = -1;
    std::uint64_t seed = 2026;
    double objective_weight = 1.0;
    double slack_weight = 0.01;
    double compactness_weight = 0.001;
    double bbox_growth_scale = 200.0;
    double block_area_scale = 160.0;
    double repair_noise_weight = 0.0;
    double temperature_fraction = 0.01;
    double cooling = 0.001;
    double smoothing = 0.12;
    double operator_reaction = 0.25;
    double repair_reaction = 0.25;
    double reward_best = 8.0;
    double reward_improving = 3.0;
    double reward_equal = 0.25;
    double reward_worse = 0.1;
    std::string initial_portfolio = "diverse";
    std::string destroy_profile = "standard";
    std::int32_t min_destroy = 12;
    std::int32_t max_destroy = 20;
    std::int32_t phi_num = 3;
    EntryEventMode event_mode = EntryEventMode::expanded;
    std::int32_t kappa_mode = 0;
    std::int32_t nfp_threads = 4;
    std::int32_t repair_threads = 4;
    std::int32_t update_interval = 20;
    ScheduleCompressionMode schedule_compression = ScheduleCompressionMode::disabled;
    bool ranked_zero_wait_repair_order = false;
    bool include_long_full_bbox_repair = false;
    bool include_global_preference_destroy = false;
    bool include_target_bay_blocker_destroy = false;

    /// Convert a fractional destroy size to a valid number of removed blocks.
    [[nodiscard]] std::int32_t
    destroy_count(std::int32_t num_blocks, double fraction) const noexcept {
        // Python round() uses ties-to-even. nearbyint follows the active IEEE rounding mode,
        // which is ties-to-even in the supported environments.
        const auto raw = static_cast<std::int32_t>(
            std::nearbyint(static_cast<double>(num_blocks) * std::max(0.0, fraction))
        );
        const auto upper = std::max(1, std::min(max_destroy, std::max(1, num_blocks)));
        const auto lower = std::min(std::max(1, min_destroy), upper);
        return std::clamp(raw, lower, upper);
    }
};

} // namespace ogc

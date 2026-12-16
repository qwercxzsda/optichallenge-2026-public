#include "search/operators/repair_portfolio.hpp"

#include "core/solver_params.hpp"
#include "search/operators/configuration.hpp"
#include "search/operators/search_operator.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace ogc {

std::vector<SearchOperator> repair_operator_portfolio(const SolverParams& params) {
    constexpr auto kFastBayLimit = std::int32_t{2};
    constexpr auto kFastOrientationLimit = std::int32_t{2};
    constexpr auto kMediumOrientationLimit = std::int32_t{4};

    // Keep this order stable: ALNS weights, statistics, and seeded sampling use vector indices.
    std::vector<SearchOperatorSpec> specs{
        {
            .name = "constrained_medium",
            .orientation_limit = kMediumOrientationLimit,
            .block_order = BlockOrder::fewest_options,
        },
        {
            .name = "long_bbox",
            .orientation_limit = kMediumOrientationLimit,
            .block_order = BlockOrder::longest_area_time,
            .use_bounding_box_score = true,
        },
        {
            .name = "preference_fast",
            .tardiness_weight = 0.95,
            .imbalance_weight = 0.9,
            .preference_weight = 1.2,
            .bay_limit = kFastBayLimit,
            .orientation_limit = kMediumOrientationLimit,
            .block_order = BlockOrder::preference_regret,
        },
        {
            .name = "urgent_fast",
            .tardiness_weight = 1.15,
            .imbalance_weight = 0.9,
            .preference_weight = 0.9,
            .bay_limit = kFastBayLimit,
            .orientation_limit = kMediumOrientationLimit,
            .block_order = BlockOrder::criticality,
        },
        {
            .name = "random_fast",
            .bay_limit = kFastBayLimit,
            .orientation_limit = kFastOrientationLimit,
            .block_order = BlockOrder::randomized,
        },
        {
            .name = "constrained_fast",
            .tardiness_weight = 1.05,
            .imbalance_weight = 0.95,
            .preference_weight = 0.95,
            .bay_limit = kFastBayLimit,
            .orientation_limit = kFastOrientationLimit,
            .block_order = BlockOrder::fewest_options,
        },
        {
            .name = "release_medium",
            .orientation_limit = kMediumOrientationLimit,
            .block_order = BlockOrder::release_time,
        },
    };
    if (params.include_long_full_bbox_repair) {
        specs.push_back({
            .name = "long_full_bbox",
            .block_order = BlockOrder::longest_area_time,
            .use_bounding_box_score = true,
        });
    }
    specs.insert(
        specs.end(), {
                         {
                             .name = "large_full",
                             .block_order = BlockOrder::largest_area,
                         },
                         {
                             .name = "release_pref_area_greedy",
                             .block_order = BlockOrder::release_time,
                             .bay_order = BayOrder::preference,
                             .orientation_order = OrientationOrder::area,
                             .stop_on_zero_wait = true,
                         },
                         {
                             .name = "release_obj_height_greedy",
                             .block_order = BlockOrder::release_time,
                             .bay_order = BayOrder::objective_gain,
                             .orientation_order = OrientationOrder::height,
                             .stop_on_zero_wait = true,
                         },
                         {
                             .name = "large_obj_height_greedy",
                             .orientation_limit = kMediumOrientationLimit,
                             .block_order = BlockOrder::largest_area,
                             .bay_order = BayOrder::objective_gain,
                             .orientation_order = OrientationOrder::height,
                             .stop_on_zero_wait = true,
                         },
                         {
                             .name = "hybrid_obj_area_greedy",
                             .bay_limit = kFastBayLimit,
                             .orientation_limit = kFastOrientationLimit,
                             .block_order = BlockOrder::hybrid_priority,
                             .bay_order = BayOrder::objective_gain,
                             .orientation_order = OrientationOrder::area,
                             .stop_on_zero_wait = true,
                         },
                         {
                             .name = "preference_pref_height_greedy",
                             .tardiness_weight = 0.95,
                             .imbalance_weight = 0.9,
                             .preference_weight = 1.2,
                             .bay_limit = kFastBayLimit,
                             .orientation_limit = kMediumOrientationLimit,
                             .block_order = BlockOrder::preference_regret,
                             .bay_order = BayOrder::preference,
                             .orientation_order = OrientationOrder::height,
                             .stop_on_zero_wait = true,
                         },
                     }
    );

    std::vector<SearchOperator> operators;
    operators.reserve(specs.size());
    for (auto& spec : specs) {
        auto search_operator = configure_search_operator(params, std::move(spec));
        search_operator.candidate_noise_weight = std::max(0.0, params.repair_noise_weight);
        if (params.ranked_zero_wait_repair_order && search_operator.stop_on_zero_wait) {
            search_operator.block_order_window_size = 3;
            search_operator.block_order_rank_decay = 0.7;
            search_operator.name += "_ranked_window3_decay07";
        }
        operators.push_back(std::move(search_operator));
    }
    return operators;
}

} // namespace ogc

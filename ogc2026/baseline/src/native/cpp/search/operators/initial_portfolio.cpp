#include "search/operators/initial_portfolio.hpp"

#include "core/solver_params.hpp"
#include "search/operators/configuration.hpp"
#include "search/operators/search_operator.hpp"

#include <utility>
#include <vector>

namespace ogc {

std::vector<SearchOperator> initial_operator_portfolio(const SolverParams& params) {
    // Portfolio order is part of deterministic tie-breaking and seeded runtime behavior.
    std::vector<SearchOperatorSpec> specs{
        {
            .name = "initial_release_official",
            .block_order = BlockOrder::release_time,
        },
    };
    if (params.initial_portfolio == "diverse") {
        specs.insert(
            specs.end(), {
                             {
                                 .name = "initial_release_bbox_o6",
                                 .orientation_limit = 6,
                                 .block_order = BlockOrder::release_time,
                                 .use_bounding_box_score = true,
                             },
                             {
                                 .name = "initial_preference_bbox_o4",
                                 .orientation_limit = 4,
                                 .block_order = BlockOrder::preference_regret,
                                 .use_bounding_box_score = true,
                             },
                             {
                                 .name = "initial_release_preference_o6",
                                 .tardiness_weight = 0.95,
                                 .imbalance_weight = 0.9,
                                 .preference_weight = 1.2,
                                 .orientation_limit = 6,
                                 .block_order = BlockOrder::release_time,
                             },
                             {
                                 .name = "initial_release_bbox_oall",
                                 .block_order = BlockOrder::release_time,
                                 .use_bounding_box_score = true,
                             },
                             {
                                 .name = "initial_preference_bbox_oall",
                                 .block_order = BlockOrder::preference_regret,
                                 .use_bounding_box_score = true,
                             },
                             {
                                 .name = "initial_release_preference_o4",
                                 .tardiness_weight = 0.95,
                                 .imbalance_weight = 0.9,
                                 .preference_weight = 1.2,
                                 .orientation_limit = 4,
                                 .block_order = BlockOrder::release_time,
                             },
                             {
                                 .name = "initial_edd_bbox_o4",
                                 .orientation_limit = 4,
                                 .block_order = BlockOrder::earliest_due_date,
                                 .use_bounding_box_score = true,
                             },
                         }
        );
    }

    std::vector<SearchOperator> operators;
    operators.reserve(specs.size());
    for (auto& spec : specs) {
        operators.push_back(configure_search_operator(params, std::move(spec)));
    }
    return operators;
}

} // namespace ogc

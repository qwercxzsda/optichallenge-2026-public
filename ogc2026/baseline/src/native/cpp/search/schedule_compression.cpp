#include "search/schedule_compression.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/objective.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace ogc {
namespace {

struct LowerBoundEdge {
    std::size_t target = 0;
    std::int32_t minimum_gap = 0;
};

using ConstraintGraph = std::vector<std::vector<LowerBoundEdge>>;

[[nodiscard]] std::size_t entry_node(std::int32_t block_id) noexcept {
    return 2U * static_cast<std::size_t>(block_id);
}

[[nodiscard]] std::size_t exit_node(std::int32_t block_id) noexcept {
    return entry_node(block_id) + 1U;
}

void add_witnessed_constraint(
    ConstraintGraph& constraints, const std::vector<std::int32_t>& original_event_times,
    std::size_t source, std::size_t target, std::int32_t minimum_gap
) {
    if (source >= constraints.size() || target >= constraints.size() || minimum_gap < 0 ||
        original_event_times[target] < original_event_times[source] + minimum_gap) {
        throw std::logic_error("invalid witnessed schedule-compression constraint");
    }
    constraints[source].push_back({target, minimum_gap});
}

void propagate_lower_bounds(
    const ConstraintGraph& constraints, const std::vector<std::int32_t>& original_event_times,
    std::vector<std::int32_t>& compressed_event_times
) {
    std::vector<std::size_t> nodes_by_original_time(constraints.size());
    std::iota(nodes_by_original_time.begin(), nodes_by_original_time.end(), 0U);
    std::ranges::stable_sort(nodes_by_original_time, [&](std::size_t left, std::size_t right) {
        return original_event_times[left] < original_event_times[right];
    });

    std::deque<std::size_t> queue;
    std::vector<bool> is_queued(nodes_by_original_time.size(), false);
    // Witnessed edges never point backward in original time. Close zero-gap edges within each
    // equal-time group to a fixed point before relaxing edges into later groups.
    for (std::size_t group_begin = 0; group_begin < nodes_by_original_time.size();) {
        auto group_end = group_begin + 1U;
        const auto original_time = original_event_times[nodes_by_original_time[group_begin]];
        while (group_end < nodes_by_original_time.size() &&
               original_event_times[nodes_by_original_time[group_end]] == original_time) {
            ++group_end;
        }

        for (auto index = group_begin; index < group_end; ++index) {
            const auto node = nodes_by_original_time[index];
            queue.push_back(node);
            is_queued[node] = true;
        }
        while (!queue.empty()) {
            const auto source = queue.front();
            queue.pop_front();
            is_queued[source] = false;
            for (const auto& edge : constraints[source]) {
                if (original_event_times[edge.target] != original_time) {
                    continue;
                }
                assert(edge.minimum_gap == 0);
                if (compressed_event_times[edge.target] < compressed_event_times[source]) {
                    compressed_event_times[edge.target] = compressed_event_times[source];
                    if (!is_queued[edge.target]) {
                        is_queued[edge.target] = true;
                        queue.push_back(edge.target);
                    }
                }
            }
        }

        for (auto index = group_begin; index < group_end; ++index) {
            const auto source = nodes_by_original_time[index];
            for (const auto& edge : constraints[source]) {
                if (original_event_times[edge.target] > original_time) {
                    compressed_event_times[edge.target] = std::max(
                        compressed_event_times[edge.target],
                        compressed_event_times[source] + edge.minimum_gap
                    );
                }
            }
        }
        group_begin = group_end;
    }
}

void compress_event_times(
    const Problem& problem, const NfpCache& nfp_cache, std::vector<Placement>& placements
) {
    const auto block_count = problem.blocks.size();
    if (placements.size() != block_count) {
        throw std::invalid_argument("schedule compression requires one placement per block");
    }

    std::vector<const Placement*> placement_by_block(block_count, nullptr);
    std::vector<BoundingBox> bbox_by_block(block_count);
    std::vector<std::int32_t> original_event_times(2U * block_count, 0);
    for (const auto& placement : placements) {
        if (placement.block_id < 0 ||
            placement.block_id >= static_cast<std::int32_t>(block_count) ||
            placement_by_block[static_cast<std::size_t>(placement.block_id)] != nullptr) {
            throw std::invalid_argument("schedule compression received invalid block IDs");
        }
        const auto block_idx = static_cast<std::size_t>(placement.block_id);
        placement_by_block[block_idx] = &placement;
        bbox_by_block[block_idx] = placement_bbox(problem, placement);
        original_event_times[entry_node(placement.block_id)] = placement.entry;
        original_event_times[exit_node(placement.block_id)] = placement.exit;
    }
    if (std::ranges::any_of(placement_by_block, [](const Placement* placement) {
            return placement == nullptr;
        })) {
        throw std::invalid_argument("schedule compression received an incomplete solution");
    }

    ConstraintGraph constraints(2U * block_count);
    std::vector<std::int32_t> compressed_event_times(2U * block_count, 0);
    for (std::size_t block_idx = 0; block_idx < block_count; ++block_idx) {
        const auto block_id = static_cast<std::int32_t>(block_idx);
        compressed_event_times[entry_node(block_id)] = problem.blocks[block_idx].release_time;
        add_witnessed_constraint(
            constraints, original_event_times, entry_node(block_id), exit_node(block_id),
            problem.blocks[block_idx].duration
        );
    }

    for (std::size_t left_idx = 0; left_idx < block_count; ++left_idx) {
        const auto& left = *placement_by_block[left_idx];
        for (std::size_t right_idx = left_idx + 1U; right_idx < block_count; ++right_idx) {
            const auto& right = *placement_by_block[right_idx];
            if (left.bay_id != right.bay_id ||
                !bbox_overlap(bbox_by_block[left_idx], bbox_by_block[right_idx])) {
                continue;
            }
            const auto relation = nfp_cache.value(left, right);
            if (relation == NFP_NONE) {
                continue;
            }
            if (left.exit <= right.entry) {
                add_witnessed_constraint(
                    constraints, original_event_times, exit_node(left.block_id),
                    entry_node(right.block_id), 0
                );
                continue;
            }
            if (right.exit <= left.entry) {
                add_witnessed_constraint(
                    constraints, original_event_times, exit_node(right.block_id),
                    entry_node(left.block_id), 0
                );
                continue;
            }
            if (relation == NFP_SPATIAL) {
                throw std::logic_error("infeasible interacting incumbent cannot be compressed");
            }

            const auto* enclosing = relation == NFP_FIRST_BELOW ? &left : &right;
            const auto* enclosed = relation == NFP_FIRST_BELOW ? &right : &left;
            add_witnessed_constraint(
                constraints, original_event_times, entry_node(enclosing->block_id),
                entry_node(enclosed->block_id), enclosed->entry > enclosing->entry ? 1 : 0
            );
            add_witnessed_constraint(
                constraints, original_event_times, exit_node(enclosed->block_id),
                exit_node(enclosing->block_id), enclosing->exit > enclosed->exit ? 1 : 0
            );
        }
    }

    propagate_lower_bounds(constraints, original_event_times, compressed_event_times);
    for (auto& placement : placements) {
        placement.entry = compressed_event_times[entry_node(placement.block_id)];
        placement.exit = compressed_event_times[exit_node(placement.block_id)];
        if (placement.entry > original_event_times[entry_node(placement.block_id)] ||
            placement.exit > original_event_times[exit_node(placement.block_id)]) {
            throw std::logic_error("schedule compression moved an operation later");
        }
    }
}

} // namespace

EvaluatedSolution compress_schedule(
    const Problem& problem, const NfpCache& nfp_cache, EvaluatedSolution solution,
    SolverStats& stats
) {
    const auto start = Clock::now();
    const auto objective_before = solution.objective.objective;
    compress_event_times(problem, nfp_cache, solution.placements);
    solution.objective = evaluate_objective(problem, solution.placements);
    if (solution.objective.objective > objective_before) {
        throw std::logic_error("schedule compression worsened the official objective");
    }
    stats.schedule_compression_seconds += elapsed_seconds(start);
    stats.schedule_compression_objective_reduction +=
        objective_before - solution.objective.objective;
    ++stats.schedule_compression_calls;
    return solution;
}

} // namespace ogc

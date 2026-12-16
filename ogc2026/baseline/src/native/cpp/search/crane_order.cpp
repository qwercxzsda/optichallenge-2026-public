#include "search/crane_order.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "graph/directed_graph.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ogc {

CandidateCraneRelation classify_crane_precedence(CraneEvent event, std::uint8_t relation) noexcept {
    if (relation == NFP_SPATIAL) {
        return CandidateCraneRelation::spatial_conflict;
    }
    if (relation == (event == CraneEvent::entry ? NFP_FIRST_BELOW : NFP_FIRST_ABOVE)) {
        return CandidateCraneRelation::first_precedes_second;
    }
    if (relation == (event == CraneEvent::entry ? NFP_FIRST_ABOVE : NFP_FIRST_BELOW)) {
        return CandidateCraneRelation::second_precedes_first;
    }
    return CandidateCraneRelation::unrelated;
}

[[nodiscard]] EventReachability build_event_reachability(
    const Problem& problem, const NfpCache& nfp_cache, const std::vector<Placement>& placements,
    std::int32_t bay_id, std::int32_t time, CraneEvent event_type, SolverStats& stats
) {
    EventReachability event;
    event.event = event_type;
    for (const auto& placement : placements) {
        if (placement.bay_id == bay_id &&
            (event_type == CraneEvent::entry ? placement.entry == time : placement.exit == time)) {
            event.placements.push_back(placement);
            event.bboxes.push_back(placement_bbox(problem, placement));
        }
    }
    const auto size = event.placements.size();
    std::vector<std::vector<std::size_t>> adjacency(size);
    std::int64_t nfp_lookups = 0;
    const auto finish = [&]() {
        stats.reachability_nfp_lookups += nfp_lookups;
        return std::move(event);
    };
    for (std::size_t left = 0; left < size; ++left) {
        for (std::size_t right = left + 1; right < size; ++right) {
            if (!bbox_overlap(event.bboxes[left], event.bboxes[right])) {
                continue;
            }
            ++nfp_lookups;
            const auto relation = nfp_cache.value(event.placements[left], event.placements[right]);
            const auto precedence = classify_crane_precedence(event_type, relation);
            if (precedence == CandidateCraneRelation::spatial_conflict) {
                event.spatially_valid = false;
                return finish();
            }
            if (precedence == CandidateCraneRelation::first_precedes_second) {
                adjacency[left].push_back(right);
            } else if (precedence == CandidateCraneRelation::second_precedes_first) {
                adjacency[right].push_back(left);
            }
        }
    }

    event.reachability = build_reachability(adjacency);
    return finish();
}

[[nodiscard]] bool candidate_preserves_event_order(
    const NfpCache& nfp_cache, const EventReachability& event, const Placement& candidate,
    const BoundingBox& candidate_bbox, SolverStats& stats
) {
    if (event.reachability.single_word()) {
        ++stats.cycle_fast_path_queries;
    } else {
        ++stats.cycle_fallback_queries;
    }
    std::int64_t nfp_lookups = 0;
    const auto finish = [&](bool feasible) {
        stats.cycle_nfp_lookups += nfp_lookups;
        if (!feasible) {
            ++stats.cycle_rejects;
        }
        return feasible;
    };
    if (!event.valid()) {
        return finish(false);
    }
    if (event.reachability.single_word()) {
        std::uint64_t candidate_predecessors = 0;
        std::uint64_t candidate_successor_reachability = 0;
        for (std::size_t index = 0; index < event.placements.size(); ++index) {
            if (!bbox_overlap(event.bboxes[index], candidate_bbox)) {
                continue;
            }
            ++nfp_lookups;
            const auto precedence = classify_crane_precedence(
                event.event, nfp_cache.value(event.placements[index], candidate)
            );
            if (precedence == CandidateCraneRelation::spatial_conflict) {
                return finish(false);
            }
            if (precedence == CandidateCraneRelation::first_precedes_second) {
                candidate_predecessors |= std::uint64_t{1} << index;
            } else if (precedence == CandidateCraneRelation::second_precedes_first) {
                candidate_successor_reachability |= event.reachability.words[index];
            }
        }
        // Adding the candidate creates a cycle exactly when one of its predecessors is reachable
        // from one of its successors.
        return finish((candidate_predecessors & candidate_successor_reachability) == 0);
    }

    std::vector<std::uint64_t> candidate_predecessors(event.reachability.words_per_row, 0);
    std::vector<std::uint64_t> candidate_successor_reachability(
        event.reachability.words_per_row, 0
    );
    for (std::size_t index = 0; index < event.placements.size(); ++index) {
        if (!bbox_overlap(event.bboxes[index], candidate_bbox)) {
            continue;
        }
        ++nfp_lookups;
        const auto precedence = classify_crane_precedence(
            event.event, nfp_cache.value(event.placements[index], candidate)
        );
        if (precedence == CandidateCraneRelation::spatial_conflict) {
            return finish(false);
        }
        if (precedence == CandidateCraneRelation::first_precedes_second) {
            candidate_predecessors[index >> 6U] |= std::uint64_t{1} << (index & 63U);
        } else if (precedence == CandidateCraneRelation::second_precedes_first) {
            const auto* source = event.reachability.row(index);
            for (std::size_t word = 0; word < event.reachability.words_per_row; ++word) {
                candidate_successor_reachability[word] |= source[word];
            }
        }
    }
    for (std::size_t word = 0; word < event.reachability.words_per_row; ++word) {
        if ((candidate_predecessors[word] & candidate_successor_reachability[word]) != 0) {
            return finish(false);
        }
    }
    return finish(true);
}

} // namespace ogc

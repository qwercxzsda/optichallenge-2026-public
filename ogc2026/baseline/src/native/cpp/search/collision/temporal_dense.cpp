#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/collision/temporal.hpp"
#include "search/collision/temporal_assembly.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ogc {

TemporalCollisionSchedule TemporalCollisionScheduleBuilder::build_dense_schedule(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode,
    std::size_t horizon_size, std::size_t candidate_entry_reserve
) {
    const auto release_time = static_cast<std::int64_t>(block.release_time);
    const auto latest_source_exit = release_time + static_cast<std::int64_t>(horizon_size) - 1;
    candidate_time_markers_.assign(horizon_size, 0);
    temporal_assembly::visit_candidate_entry_times(
        block, placements, event_mode, [&](std::int64_t time) {
            candidate_time_markers_[static_cast<std::size_t>(time - release_time)] = 1;
        }
    );

    std::vector<std::int32_t> candidate_entries;
    candidate_entries.reserve(candidate_entry_reserve);
    for (std::size_t time_offset = 0; time_offset < horizon_size; ++time_offset) {
        if (candidate_time_markers_[time_offset] != 0) {
            candidate_entries.push_back(
                static_cast<std::int32_t>(release_time + static_cast<std::int64_t>(time_offset))
            );
        }
    }

    next_event_indices_.resize(horizon_size);
    auto next_event_index = static_cast<std::uint32_t>(candidate_entries.size());
    for (auto time_offset = horizon_size; time_offset-- > 0;) {
        if (candidate_time_markers_[time_offset] != 0) {
            --next_event_index;
        }
        assert(next_event_index < DENSE_HORIZON_LIMIT);
        next_event_indices_[time_offset] = static_cast<DenseSuccessorIndex>(next_event_index);
    }
    assert(next_event_index == 0);

    const auto find_successor_event = [&](const std::vector<std::int32_t>& retained_entries,
                                          std::int64_t transition_time) {
        if (transition_time <= release_time) {
            return std::size_t{0};
        }
        if (transition_time > latest_source_exit) {
            return retained_entries.size();
        }
        return static_cast<std::size_t>(
            next_event_indices_[static_cast<std::size_t>(transition_time - release_time)]
        );
    };
    return temporal_assembly::assemble_schedule(
        placements, block.duration, std::move(candidate_entries), find_successor_event
    );
}

} // namespace ogc

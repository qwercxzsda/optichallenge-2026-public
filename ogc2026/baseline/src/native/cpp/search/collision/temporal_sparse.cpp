#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/collision/temporal.hpp"
#include "search/collision/temporal_assembly.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace ogc {

std::vector<std::int32_t> candidate_entry_times(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode
) {
    std::vector<std::int32_t> times;
    times.reserve(1U + 3U * placements.size());
    temporal_assembly::visit_candidate_entry_times(
        block, placements, event_mode,
        [&](std::int64_t time) { times.push_back(static_cast<std::int32_t>(time)); }
    );

    std::ranges::sort(times);
    const auto duplicates = std::ranges::unique(times);
    times.erase(duplicates.begin(), duplicates.end());
    return times;
}

TemporalCollisionSchedule build_temporal_collision_events(
    const std::vector<Placement>& placements, std::int32_t duration,
    std::vector<std::int32_t> entries
) {
    const auto find_successor_event = [search_offset = std::size_t{0}](
                                          const std::vector<std::int32_t>& retained_entries,
                                          std::int64_t transition_time
                                      ) mutable {
        const auto event = std::lower_bound(
            retained_entries.begin() + static_cast<std::ptrdiff_t>(search_offset),
            retained_entries.end(), transition_time,
            [](std::int32_t entry, std::int64_t threshold) {
                return static_cast<std::int64_t>(entry) < threshold;
            }
        );
        search_offset = static_cast<std::size_t>(event - retained_entries.begin());
        return search_offset;
    };
    return temporal_assembly::assemble_schedule(
        placements, duration, std::move(entries), find_successor_event
    );
}

TemporalCollisionSchedule TemporalCollisionScheduleBuilder::build_sparse_schedule(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode
) {
    return build_temporal_collision_events(
        placements, block.duration, candidate_entry_times(block, placements, event_mode)
    );
}

} // namespace ogc

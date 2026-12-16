#pragma once

#include <array>
#include <cstdint>
#include <tuple>
#include <vector>

namespace ogc {

using DebugTemporalSchedule = std::tuple<
    bool, std::vector<std::int32_t>, std::vector<std::uint32_t>,
    std::vector<std::array<std::uint32_t, 3>>>;
using DebugTemporalCaseParameters = std::array<std::int32_t, 3>;

/// Return the production candidate entry-time set for synthetic occupancy intervals.
[[nodiscard]] std::vector<std::int32_t> debug_candidate_entry_times(
    std::int32_t release_time, std::int32_t duration,
    const std::vector<std::array<std::int32_t, 2>>& intervals, std::int32_t event_mode
);

/// Return dense-path use, entries, offsets, and flattened source/old/new actions.
[[nodiscard]] DebugTemporalSchedule debug_candidate_temporal_schedule(
    std::int32_t release_time, std::int32_t duration,
    const std::vector<std::array<std::int32_t, 2>>& intervals, std::int32_t event_mode
);

/// Build every corresponding synthetic batch case with one reusable builder.
[[nodiscard]] std::vector<DebugTemporalSchedule> debug_candidate_temporal_schedules(
    const std::vector<DebugTemporalCaseParameters>& case_parameters,
    const std::vector<std::vector<std::array<std::int32_t, 2>>>& occupied_interval_sets
);

} // namespace ogc

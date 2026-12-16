#include "testing/temporal.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/collision/temporal.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ogc {
namespace {

struct SyntheticTemporalCase {
    Block block;
    std::vector<Placement> placements;
    EntryEventMode event_mode;
};

[[nodiscard]] SyntheticTemporalCase make_synthetic_temporal_case(
    std::int32_t release_time, std::int32_t duration,
    const std::vector<std::array<std::int32_t, 2>>& intervals, std::int32_t event_mode
) {
    if (duration <= 0 || event_mode < 0 || event_mode > 2) {
        throw std::invalid_argument("synthetic temporal parameters are out of range");
    }
    SyntheticTemporalCase test_case{
        .block = {.release_time = release_time, .duration = duration},
        .event_mode = static_cast<EntryEventMode>(event_mode),
    };
    test_case.placements.reserve(intervals.size());
    for (const auto& interval : intervals) {
        if (interval[0] >= interval[1]) {
            throw std::invalid_argument("synthetic occupancy interval is empty");
        }
        test_case.placements.push_back({.entry = interval[0], .exit = interval[1]});
    }
    return test_case;
}

[[nodiscard]] DebugTemporalSchedule build_debug_schedule(
    TemporalCollisionScheduleBuilder& builder, const SyntheticTemporalCase& test_case
) {
    auto schedule = builder.build(test_case.block, test_case.placements, test_case.event_mode);
    std::vector<std::array<std::uint32_t, 3>> actions;
    actions.reserve(schedule.actions.size());
    for (const auto& action : schedule.actions) {
        actions.push_back({
            action.source_index,
            static_cast<std::uint32_t>(action.old_state),
            static_cast<std::uint32_t>(action.new_state),
        });
    }
    return {
        builder.used_dense_path(),
        std::move(schedule.entries),
        std::move(schedule.offsets),
        std::move(actions),
    };
}

} // namespace

std::vector<std::int32_t> debug_candidate_entry_times(
    std::int32_t release_time, std::int32_t duration,
    const std::vector<std::array<std::int32_t, 2>>& intervals, std::int32_t event_mode
) {
    const auto test_case =
        make_synthetic_temporal_case(release_time, duration, intervals, event_mode);
    return candidate_entry_times(test_case.block, test_case.placements, test_case.event_mode);
}

DebugTemporalSchedule debug_candidate_temporal_schedule(
    std::int32_t release_time, std::int32_t duration,
    const std::vector<std::array<std::int32_t, 2>>& intervals, std::int32_t event_mode
) {
    const auto test_case =
        make_synthetic_temporal_case(release_time, duration, intervals, event_mode);
    SolverStats stats;
    TemporalCollisionScheduleBuilder builder(stats);
    return build_debug_schedule(builder, test_case);
}

std::vector<DebugTemporalSchedule> debug_candidate_temporal_schedules(
    const std::vector<DebugTemporalCaseParameters>& case_parameters,
    const std::vector<std::vector<std::array<std::int32_t, 2>>>& occupied_interval_sets
) {
    if (case_parameters.size() != occupied_interval_sets.size()) {
        throw std::invalid_argument("synthetic temporal batch lengths do not match");
    }
    SolverStats stats;
    TemporalCollisionScheduleBuilder builder(stats);
    std::vector<DebugTemporalSchedule> schedules;
    schedules.reserve(case_parameters.size());
    for (std::size_t index = 0; index < case_parameters.size(); ++index) {
        const auto& [release_time, duration, event_mode] = case_parameters[index];
        const auto test_case = make_synthetic_temporal_case(
            release_time, duration, occupied_interval_sets[index], event_mode
        );
        schedules.push_back(build_debug_schedule(builder, test_case));
    }
    return schedules;
}

} // namespace ogc

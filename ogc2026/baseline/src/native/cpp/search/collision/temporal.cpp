#include "search/collision/temporal.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/collision/temporal_assembly.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ogc {
namespace {

inline constexpr std::size_t MAX_TIME_SLOTS_PER_RAW_EVENT = 8;

} // namespace

std::size_t TemporalCollisionSchedule::size() const noexcept {
    return entries.size();
}

TemporalCollisionEvent TemporalCollisionSchedule::operator[](std::size_t index) const noexcept {
    assert(index < entries.size());
    assert(offsets.size() == entries.size() + 1U);
    const auto first = static_cast<std::size_t>(offsets[index]);
    const auto last = static_cast<std::size_t>(offsets[index + 1U]);
    return {
        entries[index],
        entries[index] + duration,
        std::span<const TemporalCollisionAction>(actions).subspan(first, last - first),
    };
}

TemporalCollisionScheduleBuilder::TemporalCollisionScheduleBuilder(SolverStats& stats) noexcept
    : stats_(stats) {}

TemporalCollisionSchedule TemporalCollisionScheduleBuilder::build(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode
) {
    const auto release_time = static_cast<std::int64_t>(block.release_time);
    auto latest_source_exit = release_time;
    for (const auto& placement : placements) {
        latest_source_exit =
            std::max(latest_source_exit, static_cast<std::int64_t>(placement.exit));
    }

    const auto horizon_size = latest_source_exit - release_time + 1;
    if (horizon_size > static_cast<std::int64_t>(DENSE_HORIZON_LIMIT)) {
        auto schedule = build_sparse_schedule(block, placements, event_mode);
        last_build_method_ = TemporalScheduleBuildMethod::wide_horizon_fallback;
        ++stats_.temporal_wide_horizon_fallback_schedules;
        return schedule;
    }

    const auto dense_slot_count = static_cast<std::size_t>(horizon_size);
    auto capped_raw_candidate_time_count = std::size_t{0};
    temporal_assembly::visit_candidate_entry_times(
        block, placements, event_mode, [&](std::int64_t) {
            if (capped_raw_candidate_time_count < dense_slot_count) {
                ++capped_raw_candidate_time_count;
            }
        }
    );
    const auto minimum_raw_time_count = (dense_slot_count - 1U) / MAX_TIME_SLOTS_PER_RAW_EVENT + 1U;
    if (capped_raw_candidate_time_count < minimum_raw_time_count) {
        auto schedule = build_sparse_schedule(block, placements, event_mode);
        last_build_method_ = TemporalScheduleBuildMethod::sparse_fallback;
        ++stats_.temporal_sparse_fallback_schedules;
        return schedule;
    }

    auto schedule = build_dense_schedule(
        block, placements, event_mode, dense_slot_count, capped_raw_candidate_time_count
    );
    last_build_method_ = TemporalScheduleBuildMethod::dense_successor;
    ++stats_.temporal_dense_schedules;
    return schedule;
}

} // namespace ogc

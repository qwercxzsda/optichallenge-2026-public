#pragma once

#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "search/collision/temporal.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ogc::temporal_assembly {

template <typename Visitor>
void visit_candidate_entry_times(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode,
    const Visitor& visitor
) {
    const auto release_time = static_cast<std::int64_t>(block.release_time);
    const auto duration = static_cast<std::int64_t>(block.duration);
    const auto visit_if_released = [&](std::int64_t time) {
        if (time >= release_time) {
            visitor(time);
        }
    };

    visitor(release_time);
    for (const auto& placement : placements) {
        const auto entry = static_cast<std::int64_t>(placement.entry);
        const auto exit = static_cast<std::int64_t>(placement.exit);
        visit_if_released(exit);
        switch (event_mode) {
        case EntryEventMode::exits_only:
            break;
        case EntryEventMode::expanded:
            visit_if_released(entry);
            visit_if_released(exit - duration);
            break;
        case EntryEventMode::sparsifying:
            if (duration > 1 && exit - entry > 1) {
                visit_if_released(std::min(entry, exit - duration));
            }
            break;
        }
    }
}

template <typename SuccessorLookup, typename Visitor>
void visit_temporal_transitions(
    const Placement& existing, std::int32_t duration, const std::vector<std::int32_t>& entries,
    SuccessorLookup find_successor_event, const Visitor& visitor
) {
    assert(!entries.empty());
    const auto source_entry = static_cast<std::int64_t>(existing.entry);
    const auto source_exit = static_cast<std::int64_t>(existing.exit);
    const auto candidate_duration = static_cast<std::int64_t>(duration);
    const auto source_duration = source_exit - source_entry;

    // These four sorted boundaries cover overlap start/stop and the two directional-state changes.
    const auto containment_start =
        candidate_duration <= source_duration ? source_entry : source_exit - candidate_duration;
    const auto containment_stop = candidate_duration < source_duration
                                      ? source_exit - candidate_duration + 1
                                      : source_entry + 1;
    const std::array boundaries{
        source_entry - candidate_duration + 1,
        containment_start,
        containment_stop,
        source_exit,
    };

    // Event zero establishes the initial state when the first requested entry is inside a source.
    std::array<std::size_t, 5> event_indices{};
    auto event_count = std::size_t{1};
    for (const auto boundary : boundaries) {
        const auto event_index = find_successor_event(entries, boundary);
        if (event_index == entries.size()) {
            break;
        }
        if (event_index != event_indices[event_count - 1U]) {
            event_indices[event_count++] = event_index;
        }
    }

    auto previous = temporal::DISJOINT;
    for (std::size_t index = 0; index < event_count; ++index) {
        const auto event_index = event_indices[index];
        const auto entry = static_cast<std::int64_t>(entries[event_index]);
        const auto state = temporal::collision_state(existing, entry, entry + candidate_duration);
        if (state != previous) {
            visitor(event_index, previous, state);
            previous = state;
        }
    }
}

template <typename SuccessorLookup>
[[nodiscard]] TemporalCollisionSchedule assemble_schedule(
    const std::vector<Placement>& placements, std::int32_t duration,
    std::vector<std::int32_t> entries, const SuccessorLookup& find_successor_event
) {
    assert(duration > 0);
    assert(!entries.empty());
    assert(std::is_sorted(entries.begin(), entries.end()));
    assert(std::adjacent_find(entries.begin(), entries.end()) == entries.end());
    assert(static_cast<std::size_t>(static_cast<std::uint32_t>(entries.size())) == entries.size());
    if (static_cast<std::int64_t>(entries.back()) + duration >
        std::numeric_limits<std::int32_t>::max()) {
        throw std::overflow_error("candidate occupancy exceeds the supported time range");
    }

    TemporalCollisionSchedule schedule;
    schedule.duration = duration;
    schedule.entries = std::move(entries);
    schedule.offsets.assign(schedule.entries.size() + 1U, 0);

    struct IndexedAction {
        std::uint32_t event_index;
        TemporalCollisionAction action;
    };
    std::vector<IndexedAction> indexed_actions;
    indexed_actions.reserve(placements.size() * 4U);
    for (std::size_t source_index = 0; source_index < placements.size(); ++source_index) {
        const auto compact_source_index = static_cast<std::uint32_t>(source_index);
        assert(static_cast<std::size_t>(compact_source_index) == source_index);
        visit_temporal_transitions(
            placements[source_index], duration, schedule.entries, find_successor_event,
            [&](std::size_t event_index, temporal::CollisionState old_state,
                temporal::CollisionState new_state) {
                auto& count = schedule.offsets[event_index + 1U];
                ++count;
                indexed_actions.push_back({
                    static_cast<std::uint32_t>(event_index),
                    {compact_source_index, old_state, new_state},
                });
            }
        );
    }

    for (std::size_t event_index = 0; event_index < schedule.entries.size(); ++event_index) {
        const auto cumulative = static_cast<std::size_t>(schedule.offsets[event_index]) +
                                schedule.offsets[event_index + 1U];
        const auto compact_cumulative = static_cast<std::uint32_t>(cumulative);
        assert(static_cast<std::size_t>(compact_cumulative) == cumulative);
        schedule.offsets[event_index + 1U] = compact_cumulative;
    }
    schedule.actions.resize(schedule.offsets.back());
    auto cursors = schedule.offsets;
    // Source-major generation plus counting scatter keeps source order stable within every event.
    for (const auto& indexed : indexed_actions) {
        schedule.actions[cursors[indexed.event_index]++] = indexed.action;
    }
    return schedule;
}

} // namespace ogc::temporal_assembly

#pragma once

#include "core/problem.hpp"
#include "core/solution.hpp"
#include "core/solver_params.hpp"
#include "geometry/packed_nfp.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace ogc {

struct SolverStats;

namespace temporal {

using CollisionState = std::uint8_t;

inline constexpr CollisionState DISJOINT = 0;
inline constexpr CollisionState OVERLAP = 1U << 2U;

[[nodiscard]] inline CollisionState
collision_state(const Placement& existing, std::int64_t entry, std::int64_t exit) noexcept {
    const auto existing_entry = static_cast<std::int64_t>(existing.entry);
    const auto existing_exit = static_cast<std::int64_t>(existing.exit);
    if (entry >= existing_exit || existing_entry >= exit) {
        return DISJOINT;
    }
    return static_cast<CollisionState>(
        OVERLAP | (existing_entry < entry || exit < existing_exit ? NFP_FIRST_ABOVE : NFP_NONE) |
        (entry < existing_entry || existing_exit < exit ? NFP_FIRST_BELOW : NFP_NONE)
    );
}

} // namespace temporal

/// One source transition between consecutive candidate occupancy windows.
struct TemporalCollisionAction {
    std::uint32_t source_index;
    temporal::CollisionState old_state;
    temporal::CollisionState new_state;
};

/// Non-owning view of the exact temporal changes at one candidate entry time.
struct TemporalCollisionEvent {
    std::int32_t entry;
    std::int32_t exit;
    std::span<const TemporalCollisionAction> actions;
};

/// Flat event-major action storage shared by every orientation in one bay.
struct TemporalCollisionSchedule {
    std::int32_t duration = 1;
    std::vector<std::int32_t> entries;
    std::vector<std::uint32_t> offsets;
    std::vector<TemporalCollisionAction> actions;

    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] TemporalCollisionEvent operator[](std::size_t index) const noexcept;
};

/// Algorithm selected for the most recent temporal schedule build.
enum class TemporalScheduleBuildMethod : std::uint8_t {
    dense_successor,
    sparse_fallback,
    wide_horizon_fallback,
};

/// Reusable scratch storage for adaptive temporal-schedule construction.
class TemporalCollisionScheduleBuilder final {
  public:
    explicit TemporalCollisionScheduleBuilder(SolverStats& stats) noexcept;

    /// Build the production candidate-entry set and its replay schedule in one operation.
    [[nodiscard]] TemporalCollisionSchedule
    build(const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode);

    /// Return whether the most recent build selected direct dense-time indexing.
    [[nodiscard]] bool used_dense_path() const noexcept {
        return last_build_method_ == TemporalScheduleBuildMethod::dense_successor;
    }

    /// Return the algorithm selected for the most recent build.
    [[nodiscard]] TemporalScheduleBuildMethod last_build_method() const noexcept {
        return last_build_method_;
    }

  private:
    using DenseSuccessorIndex = std::uint16_t;
    static constexpr std::size_t DENSE_HORIZON_LIMIT =
        static_cast<std::size_t>(std::numeric_limits<DenseSuccessorIndex>::max()) + 1U;

    [[nodiscard]] TemporalCollisionSchedule build_dense_schedule(
        const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode,
        std::size_t horizon_size, std::size_t candidate_entry_reserve
    );
    [[nodiscard]] static TemporalCollisionSchedule build_sparse_schedule(
        const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode
    );

    std::vector<std::uint8_t> candidate_time_markers_;
    std::vector<DenseSuccessorIndex> next_event_indices_;
    SolverStats& stats_;
    TemporalScheduleBuildMethod last_build_method_ =
        TemporalScheduleBuildMethod::wide_horizon_fallback;
};

/// Enumerate sorted candidate entry times for the configured boundary set.
[[nodiscard]] std::vector<std::int32_t> candidate_entry_times(
    const Block& block, const std::vector<Placement>& placements, EntryEventMode event_mode
);

/// Bucket each source's four state boundaries into a replayable event-major schedule.
[[nodiscard]] TemporalCollisionSchedule build_temporal_collision_events(
    const std::vector<Placement>& placements, std::int32_t duration,
    std::vector<std::int32_t> entries
);

} // namespace ogc

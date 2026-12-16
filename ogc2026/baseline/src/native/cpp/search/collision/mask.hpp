#pragma once

#include "core/column_major_array.hpp"
#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/collision/temporal.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

class DiagonalFreePositionCursor;
class RowMajorFreePositionCursor;
class CollisionMaskTestAccess;

/// Counts forbidden candidate translations for one orientation and occupancy window.
class CollisionMask {
  public:
    /// Create a reusable mask workspace and report diagnostics to `stats`.
    explicit CollisionMask(SolverStats& stats);

    /// Reset to `domain` and build collision counts by replaying the first shared temporal event.
    /// `placements` must remain unchanged and outlive this mask.
    void build(
        Domain domain, const NfpCache& nfp_cache, const std::vector<Placement>& placements,
        std::int32_t block_id, std::int32_t orient_idx, TemporalCollisionEvent event
    );
    /// Incrementally update only the sources changed by a shared temporal event.
    void update(TemporalCollisionEvent event);

    /// Return the inclusive translation domain represented by the mask.
    [[nodiscard]] const Domain& domain() const noexcept;

  private:
    friend class DiagonalFreePositionCursor;
    friend class RowMajorFreePositionCursor;
    friend class CollisionMaskTestAccess;

    /// One source whose forbidden word changes between the old and new temporal windows.
    struct Contribution {
        std::int32_t prepared_index;
        temporal::CollisionState old_state;
        temporal::CollisionState new_state;
        std::uint8_t required_planes;
    };
    /// Source geometry and NFP bounds that remain invariant across temporal updates.
    struct PreparedSource {
        std::int32_t source_y{};
        std::int32_t relative_y_lo{};
        std::int32_t relative_y_hi{};
        std::int32_t first_mask_word{};
        std::int32_t last_mask_word{};
        NfpWordReader word_reader;
    };

    [[nodiscard]] bool
    next_free_x(std::int32_t y, std::int32_t start_x, std::int32_t& x) const noexcept;
    [[nodiscard]] std::uint64_t free_word(std::int32_t y, std::size_t row_word) const noexcept;
    [[nodiscard]] std::uint64_t valid_word_mask(std::size_t row_word) const noexcept;
    [[nodiscard]] bool dirty(std::size_t y_idx, std::size_t row_word) const noexcept;
    void clear_dirty(std::size_t y_idx, std::size_t row_word) const noexcept;
    void allocate(std::size_t contribution_bound);
    void append_contribution(
        std::size_t source_index, temporal::CollisionState old_state,
        temporal::CollisionState new_state
    );
    [[nodiscard]] std::int32_t prepare_source(std::size_t source_index);
    void apply_word_rows(
        NfpWordRows source_rows, std::size_t first_y_idx, std::size_t mask_word,
        std::size_t row_count, temporal::CollisionState old_state,
        temporal::CollisionState new_state, std::uint64_t valid_output_bits,
        std::int64_t* words_added, std::int64_t* words_subtracted
    ) noexcept;
    void apply();

    Domain domain_;
    std::int32_t width_ = 0;
    std::int32_t height_ = 0;
    std::size_t words_per_row_ = 0;
    std::size_t word_count_ = 0;
    std::size_t dirty_column_count_ = 0;
    std::size_t counter_bits_ = 0;
    // Columns are (counter plane, x word); rows are consecutive candidate y values.
    ColumnMajorArray2D<std::uint64_t> counter_planes_;
    mutable std::vector<std::uint64_t> free_words_;
    // Columns are dirty x-word groups; rows are consecutive candidate y values.
    mutable ColumnMajorArray2D<std::uint64_t> dirty_words_;
    SolverStats& stats_;
    const NfpCache* nfp_cache_ = nullptr;
    std::int32_t block_id_ = -1;
    std::int32_t orient_idx_ = -1;
    const std::vector<Placement>* sources_ = nullptr;
    // Each entry is an index into `prepared_sources_` or an internal negative sentinel.
    std::vector<std::int32_t> prepared_indices_;
    std::vector<PreparedSource> prepared_sources_;
    std::vector<Contribution> contributions_;
};

} // namespace ogc

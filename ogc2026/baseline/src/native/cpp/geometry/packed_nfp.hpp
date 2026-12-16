#pragma once

#include "core/column_major_array.hpp"
#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

namespace ogc {

/// Packed NFP relation codes. Values fit in two bits and are symmetric under reversal.
inline constexpr std::uint8_t NFP_NONE = 0;
inline constexpr std::uint8_t NFP_FIRST_ABOVE = 1;
inline constexpr std::uint8_t NFP_FIRST_BELOW = 2;
inline constexpr std::uint8_t NFP_SPATIAL = 3;

inline constexpr std::size_t NFP_FIRST_ABOVE_PLANE = 0;
inline constexpr std::size_t NFP_FIRST_BELOW_PLANE = 1;
inline constexpr std::size_t NFP_PLANE_COUNT = 2;

/// Swap ABOVE/BELOW bits when viewing a canonical NFP relation in reverse block order.
[[nodiscard]] inline constexpr std::uint8_t reverse_nfp_relation(std::uint8_t relation) noexcept {
    return static_cast<std::uint8_t>(
        ((relation & NFP_FIRST_ABOVE) << 1U) | ((relation & NFP_FIRST_BELOW) >> 1U)
    );
}

/// Up to 64 logical cells from each requested NFP relation plane.
struct NfpPlaneWords {
    std::uint64_t above = 0;
    std::uint64_t below = 0;
};

[[nodiscard]] inline std::uint64_t reverse_word_bits(std::uint64_t value) noexcept {
    value = ((value >> 1U) & 0x5555555555555555ULL) | ((value & 0x5555555555555555ULL) << 1U);
    value = ((value >> 2U) & 0x3333333333333333ULL) | ((value & 0x3333333333333333ULL) << 2U);
    value = ((value >> 4U) & 0x0F0F0F0F0F0F0F0FULL) | ((value & 0x0F0F0F0F0F0F0F0FULL) << 4U);
    value = ((value >> 8U) & 0x00FF00FF00FF00FFULL) | ((value & 0x00FF00FF00FF00FFULL) << 8U);
    value = ((value >> 16U) & 0x0000FFFF0000FFFFULL) | ((value & 0x0000FFFF0000FFFFULL) << 16U);
    return (value >> 32U) | (value << 32U);
}

/// Prepared column views for one output word across consecutive logical y rows.
struct NfpWordRows {
    // Primary and spill pointers are always dereferenceable. The masks below suppress columns that
    // are physically present only to keep clamped edge reads branch-free.
    std::array<const std::uint64_t*, NFP_PLANE_COUNT> primary_columns{};
    std::array<const std::uint64_t*, NFP_PLANE_COUNT> spill_columns{};
    std::ptrdiff_t stored_row_stride = 1;
    std::size_t bit_shift = 0;
    std::uint64_t primary_mask = 0;
    std::uint64_t spill_mask = 0;
    std::uint64_t valid_output_bits = 0;
    std::uint8_t stored_plane_mask = NFP_NONE;
    bool reverse_output = false;

    [[nodiscard]] NfpPlaneWords word(std::size_t output_row_offset) const noexcept {
        const auto stored_row_offset =
            stored_row_stride * static_cast<std::ptrdiff_t>(output_row_offset);
        const auto read_stored_plane = [&](std::size_t plane, std::uint8_t relation) {
            if ((stored_plane_mask & relation) == 0U) {
                return std::uint64_t{0};
            }
            auto value = primary_columns[plane][stored_row_offset] & primary_mask;
            if (bit_shift != 0U) {
                value =
                    (value >> bit_shift) |
                    ((spill_columns[plane][stored_row_offset] & spill_mask) << (64U - bit_shift));
            }
            return value;
        };
        const auto stored_above = read_stored_plane(NFP_FIRST_ABOVE_PLANE, NFP_FIRST_ABOVE);
        const auto stored_below = read_stored_plane(NFP_FIRST_BELOW_PLANE, NFP_FIRST_BELOW);
        return {
            .above = (reverse_output ? reverse_word_bits(stored_below) : stored_above) &
                     valid_output_bits,
            .below = (reverse_output ? reverse_word_bits(stored_above) : stored_below) &
                     valid_output_bits,
        };
    }
};

/// Dense no-fit-polygon lookup table stored as two logical relation bitplanes.
struct PackedNfpTable {
    std::int32_t dx_lo = 0;
    std::int32_t dy_lo = 0;
    std::int32_t dx_count = 0;
    std::int32_t dy_count = 0;
    // Each packed x-word is a column whose consecutive entries are displacement y rows.
    std::array<ColumnMajorArray2D<std::uint64_t>, NFP_PLANE_COUNT> planes;

    [[nodiscard]] std::int32_t dx_hi() const noexcept {
        return dx_lo + dx_count - 1;
    }
    [[nodiscard]] std::int32_t dy_hi() const noexcept {
        return dy_lo + dy_count - 1;
    }
    [[nodiscard]] std::size_t words_per_row() const noexcept {
        return (static_cast<std::size_t>(dx_count) + 63U) / 64U;
    }
    [[nodiscard]] std::size_t storage_bytes() const noexcept {
        return NFP_PLANE_COUNT * words_per_row() * static_cast<std::size_t>(dy_count) *
               sizeof(std::uint64_t);
    }

    [[nodiscard]] std::uint8_t value_at(std::int64_t dx, std::int64_t dy) const noexcept {
        const auto dx_idx = dx - dx_lo;
        const auto dy_idx = dy - dy_lo;
        if (dx_idx < 0 || dx_idx >= dx_count || dy_idx < 0 || dy_idx >= dy_count) {
            return NFP_NONE;
        }
        const auto word_column = static_cast<std::size_t>(dx_idx) / 64U;
        const auto row = static_cast<std::size_t>(dy_idx);
        const auto bit = std::uint64_t{1} << (static_cast<std::size_t>(dx_idx) & 63U);
        return static_cast<std::uint8_t>(
            ((planes[NFP_FIRST_ABOVE_PLANE](word_column, row) & bit) != 0 ? NFP_FIRST_ABOVE
                                                                          : NFP_NONE) |
            ((planes[NFP_FIRST_BELOW_PLANE](word_column, row) & bit) != 0 ? NFP_FIRST_BELOW
                                                                          : NFP_NONE)
        );
    }
};

/// Build one packed table; the eager cache batches this primitive across orientation pairs.
[[nodiscard]] std::unique_ptr<PackedNfpTable>
build_packed_nfp_table(const Problem& problem, const Orientation& first, const Orientation& second);

class NfpRelation;

/// Cached storage alignment for repeated 64-cell reads across consecutive NFP rows.
/// The cache-owned relation table must outlive this non-owning reader.
class NfpWordReader {
  public:
    /// Prepare logical words beginning at displacement `first_dx`.
    [[nodiscard]] static NfpWordReader
    create(const NfpRelation& relation, std::int64_t first_dx) noexcept;

    /// Prepare unit-stride source columns for one word across consecutive output rows.
    [[nodiscard]] NfpWordRows word_rows(
        std::uint8_t required_planes, std::int64_t first_output_dy, std::int32_t output_word_offset,
        std::int32_t output_row_count, std::int64_t* source_words = nullptr
    ) const noexcept;

  private:
    NfpWordReader() = default;

    [[nodiscard]] std::uint64_t valid_word_mask(std::int32_t word_offset) const noexcept;

    const PackedNfpTable* table_ = nullptr;
    std::size_t bit_shift_ = 0;
    std::int32_t initial_stored_column_ = 0;
    std::int32_t stored_column_stride_ = 1;
    std::int64_t first_output_dx_ = 0;
    std::int32_t output_dx_lo_ = 0;
    std::int32_t output_dx_hi_ = -1;
    bool reverse_output_ = false;
};

/// A view of a canonical NFP table in direct or reversed block order.
class NfpRelation {
  public:
    NfpRelation() = default;
    NfpRelation(const PackedNfpTable* table, bool reverse) : table_(table), reverse_(reverse) {}

    [[nodiscard]] std::uint8_t value_at(std::int64_t dx, std::int64_t dy) const noexcept {
        if (table_ == nullptr) {
            return NFP_NONE;
        }
        if (!reverse_) {
            return table_->value_at(dx, dy);
        }
        if (dx == std::numeric_limits<std::int64_t>::min() ||
            dy == std::numeric_limits<std::int64_t>::min()) {
            return NFP_NONE;
        }
        return reverse_nfp_relation(table_->value_at(-dx, -dy));
    }
    /// Return the relation displacement domain in the requested block order.
    [[nodiscard]] Domain domain() const noexcept;
    [[nodiscard]] const PackedNfpTable* table() const noexcept {
        return table_;
    }
    [[nodiscard]] bool reverse() const noexcept {
        return reverse_;
    }

  private:
    const PackedNfpTable* table_ = nullptr;
    bool reverse_ = false;
};

/// Eagerly builds and owns every canonical cross-block orientation-pair NFP table.
class NfpCache {
  public:
    NfpCache(const Problem& problem, SolverStats& stats, std::int32_t thread_count);

    /// Return the relation for the requested block/orientation order.
    [[nodiscard]] NfpRelation relation(
        std::int32_t first_block_id, std::int32_t first_orient_idx, std::int32_t second_block_id,
        std::int32_t second_orient_idx
    ) const;
    /// Return the relation code for two fully positioned placements.
    [[nodiscard]] std::uint8_t value(const Placement& first, const Placement& second) const;

    /// Return the bytes occupied by all packed relation words.
    [[nodiscard]] std::size_t storage_bytes() const noexcept;

  private:
    [[nodiscard]] static std::size_t table_slot_count(std::size_t orientation_count) noexcept;
    [[nodiscard]] std::size_t table_slot_index(
        std::int32_t first_global_orientation_id, std::int32_t second_global_orientation_id
    ) const noexcept;

    const Problem& problem_;
    std::vector<std::unique_ptr<PackedNfpTable>> table_slots_;
    std::size_t storage_bytes_ = 0;
};

/// Compute the integer relative-displacement domain where two AABBs may overlap internally.
[[nodiscard]] Domain
nfp_domain(const std::array<double, 4>& first, const std::array<double, 4>& second) noexcept;

} // namespace ogc

#include "geometry/packed_nfp.hpp"
#include "search/collision/mask.hpp"
#include "search/collision/temporal.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>

#if OGC2026_ENABLE_HOT_DIAGNOSTICS
#include <algorithm>
#endif

#if defined(__AVX512BW__)
#include <bit>
#include <immintrin.h>
#endif

namespace ogc {
namespace {

using CollisionState = temporal::CollisionState;

enum class ForbiddenMode : std::uint8_t {
    None,
    Above,
    Below,
    Intersection,
    Union,
};

[[nodiscard]] ForbiddenMode forbidden_mode(CollisionState state) noexcept {
    if (state == temporal::DISJOINT) {
        return ForbiddenMode::None;
    }
    switch (state & NFP_SPATIAL) {
    case NFP_NONE:
        // Equal Entry/Exit times leave crane order unspecified, so only relation 3 is forbidden.
        return ForbiddenMode::Intersection;
    case NFP_FIRST_ABOVE:
        return ForbiddenMode::Above;
    case NFP_FIRST_BELOW:
        return ForbiddenMode::Below;
    default:
        return ForbiddenMode::Union;
    }
}

class ForbiddenWordSelector {
  public:
    explicit ForbiddenWordSelector(CollisionState state) noexcept : mode_(forbidden_mode(state)) {}

    [[nodiscard]] std::uint64_t operator()(NfpPlaneWords words) const noexcept {
        switch (mode_) {
        case ForbiddenMode::None:
            return 0;
        case ForbiddenMode::Above:
            return words.above;
        case ForbiddenMode::Below:
            return words.below;
        case ForbiddenMode::Intersection:
            return words.above & words.below;
        case ForbiddenMode::Union:
            return words.above | words.below;
        }
        return 0;
    }

    [[nodiscard]] ForbiddenMode mode() const noexcept {
        return mode_;
    }

  private:
    ForbiddenMode mode_;
};

#if !defined(OGC2026_COLLISION_SIMD_ROWS)
#if defined(__AVX512F__)
#define OGC2026_COLLISION_SIMD_ROWS 8
#elif defined(__AVX2__) || defined(__ARM_NEON) || defined(__ARM_NEON__)
#define OGC2026_COLLISION_SIMD_ROWS 4
#else
#define OGC2026_COLLISION_SIMD_ROWS 0
#endif
#endif

static_assert(
    OGC2026_COLLISION_SIMD_ROWS == 0 || OGC2026_COLLISION_SIMD_ROWS == 4 ||
    OGC2026_COLLISION_SIMD_ROWS == 8
);

#if OGC2026_COLLISION_SIMD_ROWS > 0
inline constexpr std::size_t COLLISION_SIMD_ROWS = OGC2026_COLLISION_SIMD_ROWS;
using CollisionWordVector =
    std::uint64_t __attribute__((vector_size(OGC2026_COLLISION_SIMD_ROWS * sizeof(std::uint64_t))));

struct RelationVectors {
    CollisionWordVector above;
    CollisionWordVector below;
};

[[nodiscard]] CollisionWordVector splat_word(std::uint64_t value) noexcept {
#if OGC2026_COLLISION_SIMD_ROWS == 4
    return CollisionWordVector{value, value, value, value};
#else
    return CollisionWordVector{value, value, value, value, value, value, value, value};
#endif
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector
load_words(const std::uint64_t* values) noexcept {
    CollisionWordVector result;
    std::memcpy(&result, values, sizeof(result));
    return result;
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector load_strided_words(
    const std::uint64_t* values, std::ptrdiff_t stride, std::size_t offset
) noexcept {
    if (stride == 1) {
        return load_words(values + offset);
    }
    std::array<std::uint64_t, COLLISION_SIMD_ROWS> lanes{};
    for (std::size_t lane = 0; lane < COLLISION_SIMD_ROWS; ++lane) {
        lanes[lane] = values[stride * static_cast<std::ptrdiff_t>(offset + lane)];
    }
    return load_words(lanes.data());
}

[[gnu::always_inline]] inline void
store_words(std::uint64_t* values, CollisionWordVector words) noexcept {
    std::memcpy(values, &words, sizeof(words));
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector
reverse_word_bits(CollisionWordVector value) noexcept {
    value = ((value >> 1U) & splat_word(0x5555555555555555ULL)) |
            ((value & splat_word(0x5555555555555555ULL)) << 1U);
    value = ((value >> 2U) & splat_word(0x3333333333333333ULL)) |
            ((value & splat_word(0x3333333333333333ULL)) << 2U);
    value = ((value >> 4U) & splat_word(0x0F0F0F0F0F0F0F0FULL)) |
            ((value & splat_word(0x0F0F0F0F0F0F0F0FULL)) << 4U);
#if defined(__AVX512BW__) && OGC2026_COLLISION_SIMD_ROWS == 8
    const auto byte_reverse = _mm512_set_epi64(
        0x08090A0B0C0D0E0FULL, 0x0001020304050607ULL, 0x08090A0B0C0D0E0FULL, 0x0001020304050607ULL,
        0x08090A0B0C0D0E0FULL, 0x0001020304050607ULL, 0x08090A0B0C0D0E0FULL, 0x0001020304050607ULL
    );
    return std::bit_cast<CollisionWordVector>(
        _mm512_shuffle_epi8(std::bit_cast<__m512i>(value), byte_reverse)
    );
#else
    value = ((value >> 8U) & splat_word(0x00FF00FF00FF00FFULL)) |
            ((value & splat_word(0x00FF00FF00FF00FFULL)) << 8U);
    value = ((value >> 16U) & splat_word(0x0000FFFF0000FFFFULL)) |
            ((value & splat_word(0x0000FFFF0000FFFFULL)) << 16U);
    return (value >> 32U) | (value << 32U);
#endif
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector read_stored_plane_rows(
    const NfpWordRows& rows, std::size_t plane, std::uint8_t relation, std::size_t offset
) noexcept {
    if ((rows.stored_plane_mask & relation) == 0U) {
        return CollisionWordVector{};
    }
    auto values = load_strided_words(rows.primary_columns[plane], rows.stored_row_stride, offset) &
                  splat_word(rows.primary_mask);
    if (rows.bit_shift != 0U) {
        const auto spill =
            load_strided_words(rows.spill_columns[plane], rows.stored_row_stride, offset) &
            splat_word(rows.spill_mask);
        values = (values >> rows.bit_shift) | (spill << (64U - rows.bit_shift));
    }
    return values;
}

[[gnu::always_inline]] [[nodiscard]] inline RelationVectors
read_relation_rows(const NfpWordRows& rows, std::size_t offset) noexcept {
    const auto stored_above =
        read_stored_plane_rows(rows, NFP_FIRST_ABOVE_PLANE, NFP_FIRST_ABOVE, offset);
    const auto stored_below =
        read_stored_plane_rows(rows, NFP_FIRST_BELOW_PLANE, NFP_FIRST_BELOW, offset);
    const auto valid = splat_word(rows.valid_output_bits);
    if (rows.reverse_output) {
        return {
            .above = reverse_word_bits(stored_below) & valid,
            .below = reverse_word_bits(stored_above) & valid,
        };
    }
    return {.above = stored_above & valid, .below = stored_below & valid};
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector
select_forbidden(ForbiddenMode mode, RelationVectors words) noexcept {
    switch (mode) {
    case ForbiddenMode::None:
        return CollisionWordVector{};
    case ForbiddenMode::Above:
        return words.above;
    case ForbiddenMode::Below:
        return words.below;
    case ForbiddenMode::Intersection:
        return words.above & words.below;
    case ForbiddenMode::Union:
        return words.above | words.below;
    }
    return CollisionWordVector{};
}

[[gnu::always_inline]] [[nodiscard]] inline bool any_words(CollisionWordVector words) noexcept {
    std::array<std::uint64_t, COLLISION_SIMD_ROWS> lanes{};
    store_words(lanes.data(), words);
    std::uint64_t combined = 0;
    for (const auto lane : lanes) {
        combined |= lane;
    }
    return combined != 0;
}

[[gnu::always_inline]] [[nodiscard]] inline CollisionWordVector
nonzero_lane_mask(CollisionWordVector words) noexcept {
    const auto zero = CollisionWordVector{};
    return zero - ((words | (zero - words)) >> 63U);
}

#if OGC2026_ENABLE_HOT_DIAGNOSTICS
[[nodiscard]] std::int64_t count_nonzero_words(CollisionWordVector words) noexcept {
    std::array<std::uint64_t, COLLISION_SIMD_ROWS> lanes{};
    store_words(lanes.data(), words);
    return static_cast<std::int64_t>(
        std::count_if(lanes.begin(), lanes.end(), [](std::uint64_t word) { return word != 0; })
    );
}
#endif
#endif

} // namespace

void CollisionMask::apply_word_rows(
    NfpWordRows source_rows, std::size_t first_y_idx, std::size_t mask_word, std::size_t row_count,
    CollisionState old_state, CollisionState new_state, std::uint64_t valid_output_bits,
    std::int64_t* words_added, std::int64_t* words_subtracted
) noexcept {
    assert(row_count > 0);
#if !OGC2026_ENABLE_HOT_DIAGNOSTICS
    static_cast<void>(words_added);
    static_cast<void>(words_subtracted);
#endif
    const auto old_forbidden = ForbiddenWordSelector{old_state};
    const auto new_forbidden = ForbiddenWordSelector{new_state};
    auto* const dirty_column = dirty_words_.column_data(mask_word / 64U) + first_y_idx;
    const auto dirty_bit = std::uint64_t{1} << (mask_word & 63U);
    const auto counter_plane_stride = words_per_row_ * static_cast<std::size_t>(height_);
    auto offset = std::size_t{0};
#if OGC2026_COLLISION_SIMD_ROWS > 0
    const auto valid = splat_word(valid_output_bits);
    const auto dirty_bits = splat_word(dirty_bit);
    for (; offset + COLLISION_SIMD_ROWS <= row_count; offset += COLLISION_SIMD_ROWS) {
        const auto relation = read_relation_rows(source_rows, offset);
        const auto old_words = select_forbidden(old_forbidden.mode(), relation);
        const auto new_words = select_forbidden(new_forbidden.mode(), relation);
        auto removed = old_words & ~new_words & valid;
        auto added = new_words & ~old_words & valid;
        const auto changed = removed | added;
        if (!any_words(changed)) {
            continue;
        }

        store_words(
            dirty_column + offset,
            load_words(dirty_column + offset) | (nonzero_lane_mask(changed) & dirty_bits)
        );
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
        *words_added += count_nonzero_words(added);
        *words_subtracted += count_nonzero_words(removed);
#endif
        auto* counters = counter_planes_.column_data(mask_word) + first_y_idx + offset;
        for (std::size_t plane = 0; plane < counter_bits_; ++plane) {
            const auto old = load_words(counters);
            store_words(counters, old ^ added ^ removed);
            // Addition carries through set bits; subtraction borrows through clear bits.
            added &= old;
            removed &= ~old;
            if (!any_words(added | removed)) {
                break;
            }
            counters += counter_plane_stride;
        }
        assert(!any_words(added | removed));
    }
#endif
    for (; offset < row_count; ++offset) {
        const auto relation = source_rows.word(offset);
        const auto old_word = old_forbidden(relation);
        const auto new_word = new_forbidden(relation);
        auto removed = old_word & ~new_word & valid_output_bits;
        auto added = new_word & ~old_word & valid_output_bits;
        if ((removed | added) == 0) {
            continue;
        }

        dirty_column[offset] |= dirty_bit;
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
        *words_added += added != 0 ? 1 : 0;
        *words_subtracted += removed != 0 ? 1 : 0;
#endif
        auto* counter = counter_planes_.column_data(mask_word) + first_y_idx + offset;
        for (std::size_t plane = 0; plane < counter_bits_; ++plane) {
            const auto old = *counter;
            *counter = old ^ added ^ removed;
            // Addition carries through set bits; subtraction borrows through clear bits.
            added &= old;
            removed &= ~old;
            if ((added | removed) == 0) {
                break;
            }
            counter += counter_plane_stride;
        }
        assert((added | removed) == 0);
    }
}

} // namespace ogc

#include "search/collision/mask.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/collision/temporal.hpp"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {
namespace {

using CollisionState = temporal::CollisionState;

// Bit 2 records temporal overlap; bits 0-1 reuse the NFP ABOVE/BELOW relation flags.
// For overlaps: 00 = same window, 01 = existing contains candidate,
// 10 = candidate contains existing, 11 = crossing.
inline constexpr CollisionState COLLISION_DISJOINT = temporal::DISJOINT;
inline constexpr std::int32_t SOURCE_UNPREPARED = -1;
inline constexpr std::int32_t SOURCE_IRRELEVANT = -2;

[[nodiscard]] std::uint8_t required_nfp_planes(CollisionState state) noexcept {
    if (state == COLLISION_DISJOINT) {
        return NFP_NONE;
    }
    const auto directional = static_cast<std::uint8_t>(state & NFP_SPATIAL);
    return directional == NFP_NONE ? NFP_SPATIAL : directional;
}

} // namespace

CollisionMask::CollisionMask(SolverStats& stats) : stats_(stats) {}

void CollisionMask::build(
    Domain domain, const NfpCache& nfp_cache, const std::vector<Placement>& placements,
    std::int32_t block_id, std::int32_t orient_idx, TemporalCollisionEvent event
) {
    assert(!domain.empty());
    domain_ = domain;
    width_ = domain.width();
    height_ = domain.height();
    words_per_row_ = (static_cast<std::size_t>(width_) + 63U) / 64U;
    word_count_ = words_per_row_ * static_cast<std::size_t>(height_);
    dirty_column_count_ = (words_per_row_ + 63U) / 64U;
    nfp_cache_ = &nfp_cache;
    block_id_ = block_id;
    orient_idx_ = orient_idx;
    sources_ = &placements;
    prepared_indices_.assign(placements.size(), SOURCE_UNPREPARED);
    prepared_sources_.clear();
    prepared_sources_.reserve(placements.size());
    contributions_.clear();
    contributions_.reserve(placements.size());
    allocate(placements.size());
    for (const auto& action : event.actions) {
        assert(action.source_index < placements.size());
        assert(action.old_state == COLLISION_DISJOINT);
        append_contribution(action.source_index, action.old_state, action.new_state);
    }
    apply();
}

void CollisionMask::update(TemporalCollisionEvent event) {
    assert(nfp_cache_ != nullptr && sources_ != nullptr);
    contributions_.clear();
    for (const auto& action : event.actions) {
        assert(action.source_index < sources_->size());
        append_contribution(action.source_index, action.old_state, action.new_state);
    }
    apply();
}

std::uint64_t CollisionMask::free_word(std::int32_t y, std::size_t row_word) const noexcept {
    const auto y_idx = static_cast<std::size_t>(y - domain_.y_lo);
    const auto word_index = y_idx * words_per_row_ + row_word;
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
    ++stats_.free_word_requests;
#endif
    if (!dirty(y_idx, row_word)) {
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
        ++stats_.free_word_hits;
#endif
        return free_words_[word_index];
    }
    std::uint64_t occupied = 0;
    for (std::size_t plane = 0; plane < counter_bits_; ++plane) {
        occupied |= counter_planes_(plane * words_per_row_ + row_word, y_idx);
    }
    const auto value = valid_word_mask(row_word) & ~occupied;
    free_words_[word_index] = value;
    clear_dirty(y_idx, row_word);
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
    ++stats_.free_word_derivations;
#endif
    return value;
}

bool CollisionMask::next_free_x(
    std::int32_t y, std::int32_t start_x, std::int32_t& x
) const noexcept {
    if (start_x > domain_.x_hi) {
        return false;
    }
    const auto x_idx = static_cast<std::size_t>(std::max(start_x, domain_.x_lo) - domain_.x_lo);
    auto row_word = x_idx / 64U;
    auto first = true;
    while (row_word < words_per_row_) {
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
        ++stats_.cursor_words_visited;
#endif
        auto word = free_word(y, row_word);
        if (first) {
            word &= ~std::uint64_t{0} << (x_idx & 63U);
            first = false;
        }
        if (word != 0) {
            x = domain_.x_lo + static_cast<std::int32_t>(
                                   row_word * 64U + static_cast<std::size_t>(std::countr_zero(word))
                               );
            return true;
        }
        ++row_word;
    }
    return false;
}

const Domain& CollisionMask::domain() const noexcept {
    return domain_;
}

std::uint64_t CollisionMask::valid_word_mask(std::size_t row_word) const noexcept {
    if (row_word + 1U < words_per_row_ || width_ % 64 == 0) {
        return ~std::uint64_t{0};
    }
    return (std::uint64_t{1} << (static_cast<unsigned>(width_) & 63U)) - 1U;
}

bool CollisionMask::dirty(std::size_t y_idx, std::size_t row_word) const noexcept {
    return (dirty_words_(row_word / 64U, y_idx) & (std::uint64_t{1} << (row_word & 63U))) != 0;
}

void CollisionMask::clear_dirty(std::size_t y_idx, std::size_t row_word) const noexcept {
    dirty_words_(row_word / 64U, y_idx) &= ~(std::uint64_t{1} << (row_word & 63U));
}

void CollisionMask::allocate(std::size_t contribution_bound) {
    counter_bits_ = std::bit_width(contribution_bound);
    counter_planes_.assign(counter_bits_ * words_per_row_, static_cast<std::size_t>(height_), 0);
    // Zero counters make every position free, so only later counter changes need invalidation.
    free_words_.assign(word_count_, ~std::uint64_t{0});
    const auto last_word = words_per_row_ - 1U;
    const auto last_word_mask = valid_word_mask(last_word);
    if (last_word_mask != ~std::uint64_t{0}) {
        for (std::int32_t y_idx = 0; y_idx < height_; ++y_idx) {
            free_words_[static_cast<std::size_t>(y_idx) * words_per_row_ + last_word] =
                last_word_mask;
        }
    }
    dirty_words_.assign(dirty_column_count_, static_cast<std::size_t>(height_), 0);
}

void CollisionMask::append_contribution(
    std::size_t source_index, CollisionState old_state, CollisionState new_state
) {
    const auto prepared_index = prepare_source(source_index);
    if (prepared_index < 0) {
        return;
    }
    const auto required_planes =
        static_cast<std::uint8_t>(required_nfp_planes(old_state) | required_nfp_planes(new_state));
    assert(required_planes != NFP_NONE);
    contributions_.push_back({
        .prepared_index = prepared_index,
        .old_state = old_state,
        .new_state = new_state,
        .required_planes = required_planes,
    });
}

std::int32_t CollisionMask::prepare_source(std::size_t source_index) {
    auto& prepared_index = prepared_indices_[source_index];
    if (prepared_index == SOURCE_IRRELEVANT) {
        return SOURCE_UNPREPARED;
    }
    if (prepared_index >= 0) {
        return prepared_index;
    }

    assert(sources_ != nullptr);
    const auto& existing = (*sources_)[source_index];
    auto relation =
        nfp_cache_->relation(existing.block_id, existing.orient_idx, block_id_, orient_idx_);
    const auto relation_domain = relation.domain();
    if (relation_domain.empty()) {
        prepared_index = SOURCE_IRRELEVANT;
        return SOURCE_UNPREPARED;
    }
    const auto existing_x = static_cast<std::int64_t>(existing.x);
    const auto x_start =
        std::max(static_cast<std::int64_t>(domain_.x_lo), existing_x + relation_domain.x_lo);
    const auto x_stop =
        std::min(static_cast<std::int64_t>(domain_.x_hi), existing_x + relation_domain.x_hi);
    if (x_start > x_stop) {
        prepared_index = SOURCE_IRRELEVANT;
        return SOURCE_UNPREPARED;
    }

    const auto first_word =
        static_cast<std::int32_t>((x_start - static_cast<std::int64_t>(domain_.x_lo)) / 64);
    const auto last_word =
        static_cast<std::int32_t>((x_stop - static_cast<std::int64_t>(domain_.x_lo)) / 64);
    const auto first_dx = static_cast<std::int64_t>(domain_.x_lo) +
                          static_cast<std::int64_t>(first_word) * 64 - existing_x;

    prepared_index = static_cast<std::int32_t>(prepared_sources_.size());
    prepared_sources_.push_back({
        .source_y = existing.y,
        .relative_y_lo = relation_domain.y_lo,
        .relative_y_hi = relation_domain.y_hi,
        .first_mask_word = first_word,
        .last_mask_word = last_word,
        .word_reader = NfpWordReader::create(relation, first_dx),
    });
    return prepared_index;
}

void CollisionMask::apply() {
    if (contributions_.empty()) {
        return;
    }
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
    std::int64_t relation_words = 0;
    std::int64_t plane_words_loaded = 0;
    std::int64_t words_added = 0;
    std::int64_t words_subtracted = 0;
    auto* const source_words = &plane_words_loaded;
#else
    std::int64_t* const source_words = nullptr;
#endif
    for (const auto& contribution : contributions_) {
        const auto& source =
            prepared_sources_[static_cast<std::size_t>(contribution.prepared_index)];
        const auto source_y = static_cast<std::int64_t>(source.source_y);
        const auto first_y =
            std::max(static_cast<std::int64_t>(domain_.y_lo), source_y + source.relative_y_lo);
        const auto last_y =
            std::min(static_cast<std::int64_t>(domain_.y_hi), source_y + source.relative_y_hi);
        if (first_y > last_y) {
            continue;
        }

        const auto first_y_idx =
            static_cast<std::size_t>(first_y - static_cast<std::int64_t>(domain_.y_lo));
        const auto row_count = static_cast<std::size_t>(last_y - first_y + 1);
        for (auto mask_word = source.first_mask_word; mask_word <= source.last_mask_word;
             ++mask_word) {
            const auto mask_word_index = static_cast<std::size_t>(mask_word);
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
            auto* const added_words = &words_added;
            auto* const subtracted_words = &words_subtracted;
#else
            std::int64_t* const added_words = nullptr;
            std::int64_t* const subtracted_words = nullptr;
#endif
            apply_word_rows(
                source.word_reader.word_rows(
                    contribution.required_planes, first_y - source_y,
                    mask_word - source.first_mask_word, static_cast<std::int32_t>(row_count),
                    source_words
                ),
                first_y_idx, mask_word_index, row_count, contribution.old_state,
                contribution.new_state, valid_word_mask(mask_word_index), added_words,
                subtracted_words
            );
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
            relation_words += static_cast<std::int64_t>(row_count) *
                              (contribution.required_planes == NFP_SPATIAL ? 2 : 1);
#endif
        }
    }
#if OGC2026_ENABLE_HOT_DIAGNOSTICS
    stats_.relation_words += relation_words;
    stats_.nfp_plane_words_loaded += plane_words_loaded;
    stats_.mask_words_added += words_added;
    stats_.mask_words_subtracted += words_subtracted;
#endif
}

} // namespace ogc

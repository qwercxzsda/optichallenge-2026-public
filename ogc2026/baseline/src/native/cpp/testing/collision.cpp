#include "testing/collision.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "search/collision/mask.hpp"
#include "search/collision/temporal.hpp"
#include "testing/collision_mask_access.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ogc {
namespace {

[[nodiscard]] std::vector<TemporalCollisionAction> initial_window_actions(
    const std::vector<Placement>& placements, std::int32_t entry, std::int32_t exit
) {
    std::vector<TemporalCollisionAction> actions;
    actions.reserve(placements.size());
    for (std::size_t source_index = 0; source_index < placements.size(); ++source_index) {
        const auto& existing = placements[source_index];
        const auto state = temporal::collision_state(existing, entry, exit);
        if (state == temporal::DISJOINT) {
            continue;
        }
        const auto compact_source_index = static_cast<std::uint32_t>(source_index);
        assert(static_cast<std::size_t>(compact_source_index) == source_index);
        actions.push_back({compact_source_index, temporal::DISJOINT, state});
    }
    return actions;
}

} // namespace

void CollisionMaskTestAccess::update_window(
    CollisionMask& mask, std::int32_t old_entry, std::int32_t old_exit, std::int32_t new_entry,
    std::int32_t new_exit
) {
    assert(mask.nfp_cache_ != nullptr && mask.sources_ != nullptr);
    mask.contributions_.clear();
    for (std::size_t source_index = 0; source_index < mask.sources_->size(); ++source_index) {
        const auto& existing = (*mask.sources_)[source_index];
        const auto old_state = temporal::collision_state(existing, old_entry, old_exit);
        const auto new_state = temporal::collision_state(existing, new_entry, new_exit);
        if (old_state == new_state) {
            continue;
        }
        mask.append_contribution(source_index, old_state, new_state);
    }
    mask.apply();
}

std::vector<std::uint16_t> CollisionMaskTestAccess::counts(const CollisionMask& mask) {
    std::vector<std::uint16_t> result(
        static_cast<std::size_t>(mask.width_) * static_cast<std::size_t>(mask.height_), 0
    );
    for (std::int32_t y_idx = 0; y_idx < mask.height_; ++y_idx) {
        for (std::int32_t x_idx = 0; x_idx < mask.width_; ++x_idx) {
            const auto row_word = static_cast<std::size_t>(x_idx) / 64U;
            const auto bit = std::uint64_t{1} << (static_cast<unsigned>(x_idx) & 63U);
            std::uint16_t count = 0;
            for (std::size_t plane = 0; plane < mask.counter_bits_; ++plane) {
                if ((mask.counter_planes_(
                         plane * mask.words_per_row_ + row_word, static_cast<std::size_t>(y_idx)
                     ) &
                     bit) != 0) {
                    assert(plane < sizeof(std::uint16_t) * 8U);
                    count = static_cast<std::uint16_t>(count | (std::uint16_t{1} << plane));
                }
            }
            result
                [static_cast<std::size_t>(y_idx) * static_cast<std::size_t>(mask.width_) +
                 static_cast<std::size_t>(x_idx)] = count;
        }
    }
    return result;
}

std::uint64_t CollisionMaskTestAccess::free_word(
    const CollisionMask& mask, std::int32_t y, std::size_t row_word
) noexcept {
    return mask.free_word(y, row_word);
}

void CollisionMaskTestAccess::initialize_free_words(
    CollisionMask& mask, Domain domain, const std::vector<std::uint64_t>& free_words
) {
    assert(!domain.empty());
    assert(mask.domain_.empty());
    mask.domain_ = domain;
    mask.width_ = domain.width();
    mask.height_ = domain.height();
    mask.words_per_row_ = (static_cast<std::size_t>(mask.width_) + 63U) / 64U;
    mask.word_count_ = mask.words_per_row_ * static_cast<std::size_t>(mask.height_);
    mask.dirty_column_count_ = (mask.words_per_row_ + 63U) / 64U;
    if (free_words.size() != mask.word_count_) {
        throw std::invalid_argument("free-cursor bitmap has the wrong number of words");
    }
    mask.free_words_ = free_words;
    const auto last_word = mask.words_per_row_ - 1U;
    const auto last_word_mask = mask.valid_word_mask(last_word);
    for (std::int32_t y_idx = 0; y_idx < mask.domain_.height(); ++y_idx) {
        mask.free_words_[static_cast<std::size_t>(y_idx) * mask.words_per_row_ + last_word] &=
            last_word_mask;
    }
    mask.dirty_words_.assign(
        mask.dirty_column_count_, static_cast<std::size_t>(mask.domain_.height()), 0
    );
}

DebugMaskSequence debug_collision_masks(
    const Problem& problem, const std::vector<Placement>& existing, std::int32_t block_id,
    std::int32_t bay_id, std::int32_t orient_idx,
    const std::vector<std::array<std::int32_t, 2>>& windows
) {
    if (windows.empty()) {
        throw std::invalid_argument("at least one collision-mask window is required");
    }
    if (block_id < 0 || block_id >= static_cast<std::int32_t>(problem.blocks.size()) ||
        bay_id < 0 || bay_id >= static_cast<std::int32_t>(problem.bays.size())) {
        throw std::invalid_argument("collision-mask block or bay ID is out of range");
    }
    const auto& block = problem.blocks[static_cast<std::size_t>(block_id)];
    if (orient_idx < 0 ||
        orient_idx >= static_cast<std::int32_t>(block.global_orientation_ids.size())) {
        throw std::invalid_argument("collision-mask orientation is out of range");
    }
    const auto global_orientation_id =
        block.global_orientation_ids[static_cast<std::size_t>(orient_idx)];
    const auto domain = orientation_domain(
        problem.bays[static_cast<std::size_t>(bay_id)],
        problem.orientations[static_cast<std::size_t>(global_orientation_id)]
    );
    if (domain.empty()) {
        throw std::invalid_argument("collision-mask orientation does not fit in the bay");
    }
    SolverStats stats;
    NfpCache cache(problem, stats, 1);
    CollisionMask mask(stats);
    const auto duration = windows.front()[1] - windows.front()[0];
    std::vector<std::int32_t> entries;
    entries.reserve(windows.size());
    for (const auto& window : windows) {
        entries.push_back(window[0]);
    }
    const auto fixed_duration =
        duration > 0 && std::all_of(windows.begin(), windows.end(), [duration](const auto& window) {
            return window[1] - window[0] == duration;
        });
    const auto ordered_entries =
        std::is_sorted(entries.begin(), entries.end()) &&
        std::adjacent_find(entries.begin(), entries.end()) == entries.end();
    const auto replay_events = fixed_duration && ordered_entries;
    TemporalCollisionSchedule events;
    if (replay_events) {
        events = build_temporal_collision_events(existing, duration, std::move(entries));
        mask.build(domain, cache, existing, block_id, orient_idx, events[0]);
    } else {
        const auto entry = windows.front()[0];
        const auto exit = windows.front()[1];
        const auto actions = initial_window_actions(existing, entry, exit);
        mask.build(
            domain, cache, existing, block_id, orient_idx,
            {entry, exit, std::span<const TemporalCollisionAction>(actions)}
        );
    }
    DebugMaskSequence result;
    result.domain = domain;
    result.words_per_row = (static_cast<std::size_t>(domain.width()) + 63U) / 64U;
    const auto capture = [&]() {
        result.masks.push_back(CollisionMaskTestAccess::counts(mask));
        std::vector<std::uint64_t> words;
        words.reserve(static_cast<std::size_t>(domain.height()) * result.words_per_row);
        for (auto y = domain.y_lo; y <= domain.y_hi; ++y) {
            for (std::size_t row_word = 0; row_word < result.words_per_row; ++row_word) {
                words.push_back(CollisionMaskTestAccess::free_word(mask, y, row_word));
            }
        }
        result.free_words.push_back(std::move(words));
    };
    capture();
    for (std::size_t idx = 1; idx < windows.size(); ++idx) {
        if (replay_events) {
            mask.update(events[idx]);
        } else {
            CollisionMaskTestAccess::update_window(
                mask, windows[idx - 1U][0], windows[idx - 1U][1], windows[idx][0], windows[idx][1]
            );
        }
        capture();
    }
    result.free_word_requests = stats.free_word_requests;
    result.free_word_hits = stats.free_word_hits;
    result.free_word_derivations = stats.free_word_derivations;
    return result;
}

} // namespace ogc

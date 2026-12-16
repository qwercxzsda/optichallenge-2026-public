#pragma once

#include "core/problem.hpp"
#include "core/solution.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Test-only sequence of raw collision masks over a shared domain.
struct DebugMaskSequence {
    Domain domain;
    std::vector<std::vector<std::uint16_t>> masks;
    std::size_t words_per_row = 0;
    std::vector<std::vector<std::uint64_t>> free_words;
    std::int64_t free_word_requests = 0;
    std::int64_t free_word_hits = 0;
    std::int64_t free_word_derivations = 0;
};

/// Build test collision masks for successive occupancy windows without running the solver.
[[nodiscard]] DebugMaskSequence debug_collision_masks(
    const Problem& problem, const std::vector<Placement>& existing, std::int32_t block_id,
    std::int32_t bay_id, std::int32_t orient_idx,
    const std::vector<std::array<std::int32_t, 2>>& windows
);

} // namespace ogc

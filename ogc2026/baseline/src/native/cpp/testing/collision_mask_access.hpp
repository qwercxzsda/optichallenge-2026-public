#pragma once

#include "search/collision/mask.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Test-only access to collision-mask state and arbitrary-window differential oracles.
class CollisionMaskTestAccess {
  public:
    static void update_window(
        CollisionMask& mask, std::int32_t old_entry, std::int32_t old_exit, std::int32_t new_entry,
        std::int32_t new_exit
    );
    [[nodiscard]] static std::vector<std::uint16_t> counts(const CollisionMask& mask);
    [[nodiscard]] static std::uint64_t
    free_word(const CollisionMask& mask, std::int32_t y, std::size_t row_word) noexcept;
    static void initialize_free_words(
        CollisionMask& mask, Domain domain, const std::vector<std::uint64_t>& free_words
    );
};

} // namespace ogc

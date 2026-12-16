#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Enumerate an arbitrary row-padded free-word bitmap for differential tests.
/// A zero `max_positions` enumerates the complete bitmap.
[[nodiscard]] std::vector<std::array<std::int32_t, 2>> debug_free_positions(
    std::int32_t x_lo, std::int32_t x_hi, std::int32_t y_lo, std::int32_t y_hi,
    const std::vector<std::uint64_t>& free_words, std::int32_t kappa_mode,
    std::size_t max_positions = 0
);

} // namespace ogc

#include "testing/free_position_cursor.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "search/collision/mask.hpp"
#include "search/insertion/position_cursor/diagonal.hpp"
#include "search/insertion/position_cursor/row_major.hpp"
#include "testing/collision_mask_access.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace ogc {

namespace {

template <typename Cursor>
[[nodiscard]] std::vector<std::array<std::int32_t, 2>>
collect_free_positions(const CollisionMask& mask, std::size_t max_positions) {
    Cursor cursor(mask);
    std::vector<std::array<std::int32_t, 2>> positions;
    std::int32_t x = 0;
    std::int32_t y = 0;
    while ((max_positions == 0 || positions.size() < max_positions) && cursor.next(x, y)) {
        positions.push_back({x, y});
    }
    return positions;
}

} // namespace

std::vector<std::array<std::int32_t, 2>> debug_free_positions(
    std::int32_t x_lo, std::int32_t x_hi, std::int32_t y_lo, std::int32_t y_hi,
    const std::vector<std::uint64_t>& free_words, std::int32_t kappa_mode, std::size_t max_positions
) {
    const Domain domain{x_lo, x_hi, y_lo, y_hi};
    if (domain.empty()) {
        throw std::invalid_argument("free-cursor domain must be nonempty");
    }
    SolverStats stats;
    CollisionMask mask(stats);
    CollisionMaskTestAccess::initialize_free_words(mask, domain, free_words);

    switch (kappa_mode) {
    case 0:
        return collect_free_positions<DiagonalFreePositionCursor>(mask, max_positions);
    case 1:
        return collect_free_positions<RowMajorFreePositionCursor>(mask, max_positions);
    default:
        return {};
    }
}

} // namespace ogc

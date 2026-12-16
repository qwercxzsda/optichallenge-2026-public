#include "search/insertion/position_cursor/row_major.hpp"

#include "search/collision/mask.hpp"

#include <cstdint>

namespace ogc {

RowMajorFreePositionCursor::RowMajorFreePositionCursor(const CollisionMask& mask) noexcept
    : mask_(mask), current_y_(mask.domain_.y_lo), current_x_(mask.domain_.x_lo) {}

bool RowMajorFreePositionCursor::next(std::int32_t& x, std::int32_t& y) {
    while (current_y_ <= mask_.domain_.y_hi) {
        const auto row = static_cast<std::int32_t>(current_y_);
        if (mask_.next_free_x(row, current_x_, x)) {
            y = row;
            if (x < mask_.domain_.x_hi) {
                current_x_ = x + 1;
            } else {
                ++current_y_;
                current_x_ = mask_.domain_.x_lo;
            }
            return true;
        }
        ++current_y_;
        current_x_ = mask_.domain_.x_lo;
    }
    return false;
}

} // namespace ogc

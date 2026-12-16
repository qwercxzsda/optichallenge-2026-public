#include "search/insertion/position_cursor/diagonal.hpp"

#include "search/collision/mask.hpp"

#include <cstdint>

namespace ogc {

bool DiagonalFreePositionCursor::Later::operator()(
    const Entry& left, const Entry& right
) const noexcept {
    const auto left_sum = static_cast<std::int64_t>(left.x) + left.y;
    const auto right_sum = static_cast<std::int64_t>(right.x) + right.y;
    if (left_sum != right_sum) {
        return left_sum > right_sum;
    }
    const auto left_radius =
        static_cast<std::int64_t>(left.x) * left.x + static_cast<std::int64_t>(left.y) * left.y;
    const auto right_radius =
        static_cast<std::int64_t>(right.x) * right.x + static_cast<std::int64_t>(right.y) * right.y;
    if (left_radius != right_radius) {
        return left_radius < right_radius;
    }
    return left.y > right.y;
}

DiagonalFreePositionCursor::DiagonalFreePositionCursor(const CollisionMask& mask)
    : mask_(mask), next_unseeded_y_(mask.domain_.y_lo) {}

void DiagonalFreePositionCursor::seed_reachable_rows() {
    while (next_unseeded_y_ <= static_cast<std::int64_t>(mask_.domain_.y_hi)) {
        if (!heap_.empty()) {
            const auto unseeded_sum =
                static_cast<std::int64_t>(mask_.domain_.x_lo) + next_unseeded_y_;
            const auto& next = heap_.top();
            const auto next_sum = static_cast<std::int64_t>(next.x) + next.y;
            if (unseeded_sum > next_sum) {
                return;
            }
        }

        const auto y = static_cast<std::int32_t>(next_unseeded_y_++);
        std::int32_t first_x = 0;
        if (mask_.next_free_x(y, mask_.domain_.x_lo, first_x)) {
            heap_.push({first_x, y});
        }
    }
}

bool DiagonalFreePositionCursor::next(std::int32_t& x, std::int32_t& y) {
    // Equality is reachable: its radius/y tie-breakers may put that row before the heap top.
    seed_reachable_rows();
    if (heap_.empty()) {
        return false;
    }
    const auto entry = heap_.top();
    heap_.pop();
    x = entry.x;
    y = entry.y;
    if (entry.x < mask_.domain_.x_hi) {
        std::int32_t next_x = 0;
        if (mask_.next_free_x(entry.y, entry.x + 1, next_x)) {
            heap_.push({next_x, entry.y});
        }
    }
    return true;
}

} // namespace ogc

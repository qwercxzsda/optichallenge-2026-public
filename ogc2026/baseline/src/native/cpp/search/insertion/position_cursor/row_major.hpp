#pragma once

#include <cstdint>

namespace ogc {

class CollisionMask;

/// Enumerates cached free words by ascending y and then ascending x.
class RowMajorFreePositionCursor {
  public:
    explicit RowMajorFreePositionCursor(const CollisionMask& mask) noexcept;

    /// Write the next free coordinate and return false after the sequence is exhausted.
    [[nodiscard]] bool next(std::int32_t& x, std::int32_t& y);

  private:
    const CollisionMask& mask_;
    // One-past-the-domain must be representable when the final row is exhausted.
    std::int64_t current_y_;
    std::int32_t current_x_;
};

} // namespace ogc

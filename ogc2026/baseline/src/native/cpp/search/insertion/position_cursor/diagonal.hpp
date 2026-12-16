#pragma once

#include <cstdint>
#include <queue>
#include <vector>

namespace ogc {

class CollisionMask;

/// Enumerates cached free words by the exact diagonal kappa key.
class DiagonalFreePositionCursor {
  public:
    explicit DiagonalFreePositionCursor(const CollisionMask& mask);

    /// Write the next free coordinate and return false after the sequence is exhausted.
    [[nodiscard]] bool next(std::int32_t& x, std::int32_t& y);

  private:
    struct Entry {
        std::int32_t x = 0;
        std::int32_t y = 0;
    };

    struct Later {
        /// Reverse the kappa key because std::priority_queue exposes its greatest element.
        [[nodiscard]] bool operator()(const Entry& left, const Entry& right) const noexcept;
    };

    /// Activate every row whose best possible diagonal can reach the current heap minimum.
    void seed_reachable_rows();

    const CollisionMask& mask_;
    std::priority_queue<Entry, std::vector<Entry>, Later> heap_;
    // One-past-the-domain must be representable after the final row is examined.
    std::int64_t next_unseeded_y_;
};

} // namespace ogc

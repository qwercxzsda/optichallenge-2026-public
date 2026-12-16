#pragma once

#include <algorithm>
#include <cstdint>
#include <random>

namespace ogc {

/// Deterministic random-number facade shared by every native search component.
class Random {
  public:
    /// Seed the underlying 64-bit Mersenne Twister.
    explicit Random(std::uint64_t seed) : engine_(seed) {}

    /// Draw a canonical double in the half-open interval [0, 1).
    [[nodiscard]] double unit() {
        return std::generate_canonical<double, 53>(engine_);
    }

    /// Draw a uniform integer in [0, upper_exclusive), or zero for an empty range.
    [[nodiscard]] std::int32_t integer(std::int32_t upper_exclusive) {
        if (upper_exclusive <= 0) {
            return 0;
        }
        std::uniform_int_distribution<std::int32_t> distribution(0, upper_exclusive - 1);
        return distribution(engine_);
    }

    /// Shuffle an iterator range with the shared deterministic engine.
    template <typename Iterator> void shuffle(Iterator begin, Iterator end) {
        std::shuffle(begin, end, engine_);
    }

    /// Sample an index in proportion to nonnegative weights.
    template <typename Container>
    [[nodiscard]] std::int32_t weighted_index(const Container& probabilities) {
        std::discrete_distribution<std::int32_t> distribution(
            probabilities.begin(), probabilities.end()
        );
        return distribution(engine_);
    }

  private:
    std::mt19937_64 engine_;
};

} // namespace ogc

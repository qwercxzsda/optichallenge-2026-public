#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Self-inclusive bit-matrix reachability for one directed graph.
struct ReachabilityMatrix {
    bool acyclic = true;
    std::size_t vertex_count = 0;
    std::size_t words_per_row = 1;
    std::vector<std::uint64_t> words;

    [[nodiscard]] bool single_word() const noexcept {
        return words_per_row == 1;
    }
    [[nodiscard]] const std::uint64_t* row(std::size_t vertex) const noexcept {
        return words.data() + vertex * words_per_row;
    }
};

/// Build self-inclusive transitive reachability, or mark the result cyclic.
[[nodiscard]] ReachabilityMatrix
build_reachability(const std::vector<std::vector<std::size_t>>& adjacency);

} // namespace ogc

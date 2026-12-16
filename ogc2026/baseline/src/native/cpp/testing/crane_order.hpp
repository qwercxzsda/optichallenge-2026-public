#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Return 0/1/2/3 for unrelated/incoming/outgoing/spatial candidate relations.
[[nodiscard]] std::uint8_t
debug_classify_candidate_precedence(bool is_entry, std::uint8_t relation);
/// Return existing-valid, one-word-path, and candidate-creates-cycle for a synthetic graph.
[[nodiscard]] std::array<bool, 3> debug_cycle_query(
    std::size_t size, const std::vector<std::array<std::size_t, 2>>& edges,
    const std::vector<std::size_t>& incoming, const std::vector<std::size_t>& outgoing
);

} // namespace ogc

#include "testing/crane_order.hpp"

#include "geometry/packed_nfp.hpp"
#include "graph/directed_graph.hpp"
#include "search/crane_order.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace ogc {
namespace {

[[nodiscard]] bool synthetic_cycle(
    const ReachabilityMatrix& reachability, const std::vector<std::size_t>& incoming,
    const std::vector<std::size_t>& outgoing
) {
    const auto validate = [&](const std::vector<std::size_t>& vertices) {
        for (const auto vertex : vertices) {
            if (vertex >= reachability.vertex_count) {
                throw std::invalid_argument("synthetic cycle vertex is out of range");
            }
        }
    };
    validate(incoming);
    validate(outgoing);
    if (reachability.single_word()) {
        std::uint64_t incoming_word = 0;
        std::uint64_t outgoing_reach = 0;
        for (const auto vertex : incoming) {
            incoming_word |= std::uint64_t{1} << vertex;
        }
        for (const auto vertex : outgoing) {
            outgoing_reach |= reachability.words[vertex];
        }
        return (incoming_word & outgoing_reach) != 0;
    }

    std::vector<std::uint64_t> incoming_words(reachability.words_per_row, 0);
    std::vector<std::uint64_t> outgoing_reach(reachability.words_per_row, 0);
    for (const auto vertex : incoming) {
        incoming_words[vertex >> 6U] |= std::uint64_t{1} << (vertex & 63U);
    }
    for (const auto vertex : outgoing) {
        const auto* source = reachability.row(vertex);
        for (std::size_t word = 0; word < reachability.words_per_row; ++word) {
            outgoing_reach[word] |= source[word];
        }
    }
    for (std::size_t word = 0; word < reachability.words_per_row; ++word) {
        if ((incoming_words[word] & outgoing_reach[word]) != 0) {
            return true;
        }
    }
    return false;
}

} // namespace

std::uint8_t debug_classify_candidate_precedence(bool is_entry, std::uint8_t relation) {
    if (relation > NFP_SPATIAL) {
        throw std::invalid_argument("candidate NFP relation is out of range");
    }
    return static_cast<std::uint8_t>(
        classify_crane_precedence(is_entry ? CraneEvent::entry : CraneEvent::exit, relation)
    );
}

std::array<bool, 3> debug_cycle_query(
    std::size_t size, const std::vector<std::array<std::size_t, 2>>& edges,
    const std::vector<std::size_t>& incoming, const std::vector<std::size_t>& outgoing
) {
    std::vector<std::vector<std::size_t>> adjacency(size);
    for (const auto& edge : edges) {
        if (edge[0] >= size || edge[1] >= size) {
            throw std::invalid_argument("synthetic graph edge is out of range");
        }
        adjacency[edge[0]].push_back(edge[1]);
    }
    const auto reachability = build_reachability(adjacency);
    const auto creates_cycle =
        reachability.acyclic ? synthetic_cycle(reachability, incoming, outgoing) : false;
    return {reachability.acyclic, reachability.single_word(), creates_cycle};
}

} // namespace ogc

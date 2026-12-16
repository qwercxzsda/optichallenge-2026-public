#include "graph/directed_graph.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace ogc {
namespace {

template <typename Successors>
[[nodiscard]] std::vector<std::size_t>
topological_order(std::size_t vertex_count, const Successors& successors) {
    std::vector<std::size_t> indegree(vertex_count, 0);
    for (std::size_t vertex = 0; vertex < vertex_count; ++vertex) {
        successors(vertex, [&](std::size_t target) {
            assert(target < vertex_count);
            ++indegree[target];
        });
    }

    std::deque<std::size_t> queue;
    for (std::size_t vertex = 0; vertex < vertex_count; ++vertex) {
        if (indegree[vertex] == 0) {
            queue.push_back(vertex);
        }
    }

    std::vector<std::size_t> order;
    order.reserve(vertex_count);
    while (!queue.empty()) {
        const auto vertex = queue.front();
        queue.pop_front();
        order.push_back(vertex);
        successors(vertex, [&](std::size_t target) {
            if (--indegree[target] == 0) {
                queue.push_back(target);
            }
        });
    }
    return order;
}

} // namespace

ReachabilityMatrix build_reachability(const std::vector<std::vector<std::size_t>>& adjacency) {
    ReachabilityMatrix result;
    result.vertex_count = adjacency.size();
    result.words_per_row = std::max<std::size_t>(1, (adjacency.size() + 63U) / 64U);
    const auto order = topological_order(adjacency.size(), [&](std::size_t vertex, auto&& visit) {
        for (const auto target : adjacency[vertex]) {
            visit(target);
        }
    });
    if (order.size() != adjacency.size()) {
        result.acyclic = false;
        return result;
    }

    result.words.assign(adjacency.size() * result.words_per_row, 0);
    // Reverse order completes successor rows before ORing them into each predecessor.
    for (auto iterator = order.rbegin(); iterator != order.rend(); ++iterator) {
        const auto vertex = *iterator;
        auto* target = result.words.data() + vertex * result.words_per_row;
        target[vertex >> 6U] |= std::uint64_t{1} << (vertex & 63U);
        for (const auto successor : adjacency[vertex]) {
            const auto* source = result.row(successor);
            for (std::size_t word = 0; word < result.words_per_row; ++word) {
                target[word] |= source[word];
            }
        }
    }
    return result;
}

} // namespace ogc

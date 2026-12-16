#pragma once

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "core/solution.hpp"
#include "geometry/packed_nfp.hpp"
#include "graph/directed_graph.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

enum class CraneEvent : std::uint8_t {
    entry,
    exit,
};

/// How one existing placement constrains a candidate at a same-time crane event.
enum class CandidateCraneRelation : std::uint8_t {
    unrelated = 0,
    first_precedes_second = 1,
    second_precedes_first = 2,
    spatial_conflict = 3,
};

/// Classify a two-bit NFP relation from the perspective of a candidate vertex.
[[nodiscard]] CandidateCraneRelation
classify_crane_precedence(CraneEvent event, std::uint8_t relation) noexcept;

/// Same-time crane DAG and its transitive closure for one bay event.
struct EventReachability {
    CraneEvent event = CraneEvent::entry;
    bool spatially_valid = true;
    // placements, bboxes, and reachability rows use the same vertex index.
    std::vector<Placement> placements;
    std::vector<BoundingBox> bboxes;
    ReachabilityMatrix reachability;

    [[nodiscard]] bool valid() const noexcept {
        return spatially_valid && reachability.acyclic;
    }
};

/// Cached ENTRY and EXIT reachability associated with one candidate time window.
struct CraneOrderCache {
    EventReachability entry;
    EventReachability exit;
};

/// Build a same-time crane precedence DAG and transitive-reachability bitsets.
[[nodiscard]] EventReachability build_event_reachability(
    const Problem& problem, const NfpCache& nfp_cache, const std::vector<Placement>& placements,
    std::int32_t bay_id, std::int32_t time, CraneEvent event, SolverStats& stats
);

/// Return whether adding `candidate` preserves spatial feasibility and DAG acyclicity.
[[nodiscard]] bool candidate_preserves_event_order(
    const NfpCache& nfp_cache, const EventReachability& event, const Placement& candidate,
    const BoundingBox& candidate_bbox, SolverStats& stats
);

} // namespace ogc

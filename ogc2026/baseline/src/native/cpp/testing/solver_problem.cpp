#include "testing/solver_problem.hpp"

#include "core/diagnostics.hpp"
#include "core/problem.hpp"
#include "geometry/packed_nfp.hpp"
#include "python/output.hpp"
#include "python/solver_problem.hpp"
#include "search/objective.hpp"
#include "search/operators/destroy.hpp"
#include "search/random.hpp"
#include "search/schedule_compression.hpp"
#include "testing/collision.hpp"
#include "testing/python_io.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <pybind11/cast.h>
#include <pybind11/numpy.h>
#include <pybind11/pytypes.h>
#include <pybind11/stl.h> // NOLINT(misc-include-cleaner): casts debug vector results.
#include <stdexcept>
#include <utility>

namespace py = pybind11;

namespace ogc::testing {

class SolverProblemTestAccess {
  public:
    [[nodiscard]] static const Problem& problem(const SolverProblem& solver) noexcept {
        return solver.problem_;
    }
};

namespace {

[[nodiscard]] std::int32_t resolve_global_orientation_id(
    const Problem& problem, std::int32_t block_id, std::int32_t orientation_index
) {
    const auto block_count = static_cast<std::int32_t>(problem.blocks.size());
    if (block_id < 0 || block_id >= block_count) {
        throw std::invalid_argument("NFP block ID is out of range");
    }
    const auto& global_orientation_ids =
        problem.blocks[static_cast<std::size_t>(block_id)].global_orientation_ids;
    if (orientation_index < 0 ||
        orientation_index >= static_cast<std::int32_t>(global_orientation_ids.size())) {
        throw std::invalid_argument("NFP orientation is out of range");
    }
    return global_orientation_ids[static_cast<std::size_t>(orientation_index)];
}

void validate_nfp_request(
    const Problem& problem, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index
) {
    (void)resolve_global_orientation_id(problem, first_block, first_orientation_index);
    (void)resolve_global_orientation_id(problem, second_block, second_orientation_index);
}

struct DebugNfpRelation {
    std::unique_ptr<PackedNfpTable> table;
    bool reverse = false;
};

[[nodiscard]] DebugNfpRelation build_debug_nfp_relation(
    const Problem& problem, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index
) {
    if (first_block == second_block) {
        return {};
    }
    const auto reverse = first_block > second_block;
    if (reverse) {
        std::swap(first_block, second_block);
        std::swap(first_orientation_index, second_orientation_index);
    }
    const auto first_global_orientation_id =
        resolve_global_orientation_id(problem, first_block, first_orientation_index);
    const auto second_global_orientation_id =
        resolve_global_orientation_id(problem, second_block, second_orientation_index);
    return {
        build_packed_nfp_table(
            problem, problem.orientations[static_cast<std::size_t>(first_global_orientation_id)],
            problem.orientations[static_cast<std::size_t>(second_global_orientation_id)]
        ),
        reverse
    };
}

} // namespace

std::uint8_t debug_nfp_relation_code(
    const SolverProblem& solver, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index, std::int32_t dx,
    std::int32_t dy
) {
    const auto& problem = SolverProblemTestAccess::problem(solver);
    validate_nfp_request(
        problem, first_block, first_orientation_index, second_block, second_orientation_index
    );
    auto debug_relation = build_debug_nfp_relation(
        problem, first_block, first_orientation_index, second_block, second_orientation_index
    );
    return NfpRelation(debug_relation.table.get(), debug_relation.reverse).value_at(dx, dy);
}

py::dict debug_nfp_table_metadata(
    const SolverProblem& solver, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index
) {
    const auto& problem = SolverProblemTestAccess::problem(solver);
    validate_nfp_request(
        problem, first_block, first_orientation_index, second_block, second_orientation_index
    );
    auto debug_relation = build_debug_nfp_relation(
        problem, first_block, first_orientation_index, second_block, second_orientation_index
    );
    const auto relation = NfpRelation(debug_relation.table.get(), debug_relation.reverse);
    const auto* table = relation.table();
    py::dict result;
    result["cells"] = table == nullptr ? 0
                                       : static_cast<std::size_t>(table->dx_count) *
                                             static_cast<std::size_t>(table->dy_count);
    result["bytes"] = table == nullptr ? 0 : table->storage_bytes();
    result["dx_lo"] = table == nullptr ? 0 : table->dx_lo;
    result["dx_hi"] = table == nullptr ? -1 : table->dx_hi();
    result["dy_lo"] = table == nullptr ? 0 : table->dy_lo;
    result["dy_hi"] = table == nullptr ? -1 : table->dy_hi();
    return result;
}

py::dict debug_slab_layer(
    const SolverProblem& solver, std::int32_t block_id, std::int32_t orientation_index,
    std::int32_t layer_index
) {
    const auto& problem = SolverProblemTestAccess::problem(solver);
    const auto global_orientation_id =
        resolve_global_orientation_id(problem, block_id, orientation_index);
    const auto& layers =
        problem.orientations[static_cast<std::size_t>(global_orientation_id)].layers;
    if (layer_index < 0 || layer_index >= static_cast<std::int32_t>(layers.size())) {
        throw std::invalid_argument("slab layer is out of range");
    }
    return pyio::debug_slab_layer_dict(
        layers[static_cast<std::size_t>(layer_index)], problem.slab_scale
    );
}

py::tuple debug_collision_masks(
    const SolverProblem& solver, py::handle placements, std::int32_t block_id, std::int32_t bay_id,
    std::int32_t orientation_index, py::handle windows
) {
    const auto result = ogc::debug_collision_masks(
        SolverProblemTestAccess::problem(solver), pyio::load_placements(placements), block_id,
        bay_id, orientation_index, pyio::load_windows(windows)
    );
    return pyio::debug_masks_tuple(result);
}

py::array_t<std::int32_t>
debug_compress_schedule(const SolverProblem& solver, py::handle placements) {
    const auto& problem = SolverProblemTestAccess::problem(solver);
    SolverStats stats;
    NfpCache nfp_cache(problem, stats, 1);
    auto solution = evaluate_solution(problem, pyio::load_placements(placements));
    solution = compress_schedule(problem, nfp_cache, std::move(solution), stats);
    return pyio::placement_array(solution.placements);
}

py::dict debug_evaluate_objective(const SolverProblem& solver, py::handle placements) {
    const auto objective = evaluate_objective(
        SolverProblemTestAccess::problem(solver), pyio::load_placements(placements)
    );
    py::dict result;
    result["objective"] = objective.objective;
    result["obj1"] = objective.obj1;
    result["obj2"] = objective.obj2;
    result["obj3"] = objective.obj3;
    return result;
}

py::tuple debug_select_destroy_block_ids(
    const SolverProblem& solver, py::handle placements, std::int32_t criterion,
    std::int32_t destroy_count, std::uint64_t seed, const std::array<double, 6>& weights,
    double rank_bias_exponent
) {
    if (criterion < 0 || criterion > static_cast<std::int32_t>(DestroyCriterion::mixed)) {
        throw std::invalid_argument("destroy criterion is out of range");
    }
    const DestroyOperator destroy_operator{
        .criterion = static_cast<DestroyCriterion>(criterion),
        .weights =
            {
                .tardiness = weights[0],
                .waiting = weights[1],
                .imbalance = weights[2],
                .preference = weights[3],
                .congestion = weights[4],
                .geometry = weights[5],
            },
        .rank_bias_exponent = rank_bias_exponent,
    };
    Random random(seed);
    SolverStats stats;
    auto selected = select_destroy_block_ids(
        SolverProblemTestAccess::problem(solver), pyio::load_placements(placements), random,
        destroy_operator, destroy_count, stats
    );
    return py::make_tuple(std::move(selected), std::bit_cast<std::uint64_t>(random.unit()));
}

} // namespace ogc::testing

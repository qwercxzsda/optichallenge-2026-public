#pragma once

#include "python/solver_problem.hpp"

#include <array>
#include <cstdint>
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <vector>

namespace ogc::testing {

/// Return one packed NFP code for geometry differential tests.
[[nodiscard]] std::uint8_t debug_nfp_relation_code(
    const SolverProblem& solver, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index, std::int32_t dx,
    std::int32_t dy
);
/// Return packed NFP dimensions and storage for one orientation pair.
[[nodiscard]] pybind11::dict debug_nfp_table_metadata(
    const SolverProblem& solver, std::int32_t first_block, std::int32_t first_orientation_index,
    std::int32_t second_block, std::int32_t second_orientation_index
);
/// Return one processed slab layer for preprocessing tests.
[[nodiscard]] pybind11::dict debug_slab_layer(
    const SolverProblem& solver, std::int32_t block_id, std::int32_t orientation_index,
    std::int32_t layer_index
);
/// Return incrementally built collision masks for supplied occupancy windows.
[[nodiscard]] pybind11::tuple debug_collision_masks(
    const SolverProblem& solver, pybind11::handle placements, std::int32_t block_id,
    std::int32_t bay_id, std::int32_t orientation_index, pybind11::handle windows
);
/// Compress a supplied complete solution for relation-preservation tests.
[[nodiscard]] pybind11::array_t<std::int32_t>
debug_compress_schedule(const SolverProblem& solver, pybind11::handle placements);
/// Evaluate supplied placements with the native official-objective implementation.
[[nodiscard]] pybind11::dict
debug_evaluate_objective(const SolverProblem& solver, pybind11::handle placements);
/// Select destroy IDs and expose the next random draw for behavior-preservation tests.
[[nodiscard]] pybind11::tuple debug_select_destroy_block_ids(
    const SolverProblem& solver, pybind11::handle placements, std::int32_t criterion,
    std::int32_t destroy_count, std::uint64_t seed, const std::array<double, 6>& weights,
    double rank_bias_exponent
);

} // namespace ogc::testing

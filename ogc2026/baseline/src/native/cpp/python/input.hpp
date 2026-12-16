#pragma once

#include "core/problem.hpp"
#include "core/solver_params.hpp"

#include <cstdint>
#include <pybind11/pybind11.h>

namespace ogc::pyio {

/// Parse the compact Python instance and preprocessed orientation payloads.
[[nodiscard]] Problem load_problem(
    const pybind11::dict& data, const pybind11::list& orientation_payload, std::int32_t slab_scale
);
/// Parse optional solver parameters, preserving native defaults for absent keys.
[[nodiscard]] SolverParams load_params(const pybind11::dict& data);

} // namespace ogc::pyio

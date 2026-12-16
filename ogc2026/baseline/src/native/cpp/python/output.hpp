#pragma once

#include "core/solution.hpp"
#include "native_solver.hpp"

#include <cstdint>
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <vector>

namespace ogc::pyio {

/// Convert native placements to the stable `(n, 7)` Python-boundary representation.
[[nodiscard]] pybind11::array_t<std::int32_t>
placement_array(const std::vector<Placement>& placements);

/// Convert the complete native result to the stable Python payload.
[[nodiscard]] pybind11::dict solve_output_dict(const NativeSolveOutput& output);

} // namespace ogc::pyio

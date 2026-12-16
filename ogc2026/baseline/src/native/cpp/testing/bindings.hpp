#pragma once

#include "python/solver_problem.hpp"

#include <pybind11/pybind11.h>

namespace ogc::testing {

/// Register test-only methods and module functions on the production extension.
void bind_debug_api(pybind11::module_& module, pybind11::class_<SolverProblem>& solver_problem);

} // namespace ogc::testing

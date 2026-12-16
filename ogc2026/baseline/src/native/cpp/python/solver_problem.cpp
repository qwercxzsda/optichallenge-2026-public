#include "python/solver_problem.hpp"

#include "native_solver.hpp"
#include "python/input.hpp"
#include "python/output.hpp"

#include <cstdint>
#include <pybind11/gil.h>
#include <pybind11/pytypes.h>

namespace py = pybind11;

namespace ogc {

SolverProblem::SolverProblem(
    const py::dict& problem, const py::list& orientations, std::int32_t slab_scale
)
    : problem_(pyio::load_problem(problem, orientations, slab_scale)) {}

py::dict SolverProblem::solve(const py::dict& params_data) const {
    const auto params = pyio::load_params(params_data);
    NativeSolveOutput output;
    {
        // Native search does not touch Python objects, so release the GIL for the full solve.
        py::gil_scoped_release release;
        output = solve_native(problem_, params);
    }
    return pyio::solve_output_dict(output);
}

} // namespace ogc

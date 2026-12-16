#include "testing/bindings.hpp"

#include "python/solver_problem.hpp"

#include <cstdint>
#include <pybind11/detail/common.h>
#include <pybind11/pybind11.h>
#include <pybind11/pytypes.h>

namespace py = pybind11;

PYBIND11_MODULE(_solver_cpp, module) {
    module.doc() = "C++ initial construction, ALNS, and packed NFP for OGC 2026";
    py::class_<ogc::SolverProblem> solver_problem(module, "SolverProblem");
    solver_problem
        .def(
            py::init<py::dict, py::list, std::int32_t>(), py::arg("problem_payload"),
            py::arg("slab_orientation_payloads"), py::arg("slab_scale")
        )
        .def("solve", &ogc::SolverProblem::solve, py::arg("solver_params_payload"));
    ogc::testing::bind_debug_api(module, solver_problem);
}

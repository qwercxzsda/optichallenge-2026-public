#pragma once

#include "core/problem.hpp"

#include <cstdint>
#include <pybind11/pybind11.h>

namespace ogc {

namespace testing {
class SolverProblemTestAccess;
}

/// Pybind-owned immutable problem and production solve entry point.
class SolverProblem {
  public:
    /// Parse and retain one problem and its preprocessed orientation geometry.
    SolverProblem(
        const pybind11::dict& problem, const pybind11::list& orientations, std::int32_t slab_scale
    );

    /// Run the native solver while releasing the Python GIL.
    [[nodiscard]] pybind11::dict solve(const pybind11::dict& params_data) const;

  private:
    friend class testing::SolverProblemTestAccess;
    Problem problem_;
};

} // namespace ogc

#pragma once

#include <algorithm>
#include <pybind11/numpy.h>
#include <vector>

namespace ogc::pyio {

/// Copy one native vector into an owning one-dimensional NumPy array.
template <typename T>
[[nodiscard]] pybind11::array_t<T> vector_array(const std::vector<T>& values) {
    pybind11::array_t<T> array(values.size());
    std::copy(values.begin(), values.end(), array.mutable_data());
    return array;
}

} // namespace ogc::pyio

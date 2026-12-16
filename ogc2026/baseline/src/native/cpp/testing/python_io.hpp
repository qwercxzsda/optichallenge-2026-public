#pragma once

#include "core/solution.hpp"
#include "geometry/slab.hpp"
#include "testing/collision.hpp"

#include <array>
#include <cstdint>
#include <pybind11/numpy.h>
#include <pybind11/pybind11.h>
#include <vector>

namespace ogc::pyio {

/// Copy an `(n, 7)` test array into native placements.
[[nodiscard]] std::vector<Placement> load_placements(pybind11::handle object);
/// Copy an `(n, 2)` test array into ENTRY/EXIT windows.
[[nodiscard]] std::vector<std::array<std::int32_t, 2>> load_windows(pybind11::handle object);
/// Convert test collision masks, cached free words, and their domain to Python arrays.
[[nodiscard]] pybind11::tuple debug_masks_tuple(const DebugMaskSequence& result);
/// Convert one canonical native slab layer to test arrays.
[[nodiscard]] pybind11::dict debug_slab_layer_dict(const SlabLayer& layer, std::int32_t scale);

} // namespace ogc::pyio

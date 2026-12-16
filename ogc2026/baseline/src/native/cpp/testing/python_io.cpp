#include "testing/python_io.hpp"

#include "core/solution.hpp"
#include "geometry/slab.hpp"
#include "testing/collision.hpp"
#include "testing/numpy_array.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <pybind11/cast.h>
#include <pybind11/detail/common.h>
#include <pybind11/numpy.h>
#include <pybind11/pytypes.h>
#include <stdexcept>
#include <vector>

namespace py = pybind11;

namespace ogc::pyio {

std::vector<Placement> load_placements(py::handle object) {
    py::object owned = py::reinterpret_borrow<py::object>(object);
    py::array_t<std::int32_t, py::array::c_style | py::array::forcecast> array(owned);
    if (array.ndim() != 2 || array.shape(1) != 7) {
        throw std::invalid_argument("placements must have shape (n, 7)");
    }
    const auto view = array.unchecked<2>();
    std::vector<Placement> placements(static_cast<std::size_t>(array.shape(0)));
    for (py::ssize_t idx = 0; idx < array.shape(0); ++idx) {
        placements[static_cast<std::size_t>(idx)] = {
            view(idx, 0), view(idx, 1), view(idx, 2), view(idx, 3),
            view(idx, 4), view(idx, 5), view(idx, 6),
        };
    }
    return placements;
}

std::vector<std::array<std::int32_t, 2>> load_windows(py::handle object) {
    py::object owned = py::reinterpret_borrow<py::object>(object);
    py::array_t<std::int32_t, py::array::c_style | py::array::forcecast> array(owned);
    if (array.ndim() != 2 || array.shape(1) != 2) {
        throw std::invalid_argument("windows must have shape (n, 2)");
    }
    const auto view = array.unchecked<2>();
    std::vector<std::array<std::int32_t, 2>> windows(static_cast<std::size_t>(array.shape(0)));
    for (py::ssize_t idx = 0; idx < array.shape(0); ++idx) {
        windows[static_cast<std::size_t>(idx)] = {view(idx, 0), view(idx, 1)};
    }
    return windows;
}

py::tuple debug_masks_tuple(const DebugMaskSequence& result) {
    py::array_t<std::uint16_t> masks({
        static_cast<py::ssize_t>(result.masks.size()),
        static_cast<py::ssize_t>(result.domain.width()),
        static_cast<py::ssize_t>(result.domain.height()),
    });
    auto view = masks.mutable_unchecked<3>();
    for (py::ssize_t mask_idx = 0; mask_idx < static_cast<py::ssize_t>(result.masks.size());
         ++mask_idx) {
        const auto& counts = result.masks[static_cast<std::size_t>(mask_idx)];
        for (std::int32_t y_idx = 0; y_idx < result.domain.height(); ++y_idx) {
            for (std::int32_t x_idx = 0; x_idx < result.domain.width(); ++x_idx) {
                view(mask_idx, x_idx, y_idx) = counts
                    [static_cast<std::size_t>(y_idx) *
                         static_cast<std::size_t>(result.domain.width()) +
                     static_cast<std::size_t>(x_idx)];
            }
        }
    }
    py::array_t<std::uint64_t> free_words({
        static_cast<py::ssize_t>(result.free_words.size()),
        static_cast<py::ssize_t>(result.domain.height()),
        static_cast<py::ssize_t>(result.words_per_row),
    });
    auto free_view = free_words.mutable_unchecked<3>();
    for (py::ssize_t mask_idx = 0; mask_idx < static_cast<py::ssize_t>(result.free_words.size());
         ++mask_idx) {
        const auto& words = result.free_words[static_cast<std::size_t>(mask_idx)];
        for (std::int32_t y_idx = 0; y_idx < result.domain.height(); ++y_idx) {
            for (std::size_t row_word = 0; row_word < result.words_per_row; ++row_word) {
                free_view(mask_idx, y_idx, static_cast<py::ssize_t>(row_word)) =
                    words[static_cast<std::size_t>(y_idx) * result.words_per_row + row_word];
            }
        }
    }
    py::dict cache_stats;
    cache_stats["requests"] = result.free_word_requests;
    cache_stats["hits"] = result.free_word_hits;
    cache_stats["derivations"] = result.free_word_derivations;
    return py::make_tuple(
        masks, free_words,
        py::make_tuple(
            result.domain.x_lo, result.domain.x_hi, result.domain.y_lo, result.domain.y_hi
        ),
        cache_stats
    );
}

py::dict debug_slab_layer_dict(const SlabLayer& layer, std::int32_t scale) {
    py::dict result;
    result["scale"] = scale;
    result["slab_row"] = vector_array(layer.slab_row);
    result["x0"] = vector_array(layer.x0);
    result["x1"] = vector_array(layer.x1);
    result["residue_offsets"] = vector_array(layer.residue_offsets);
    return result;
}

} // namespace ogc::pyio

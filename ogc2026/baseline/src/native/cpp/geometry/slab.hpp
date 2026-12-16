#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ogc {

/// Sorted, merged horizontal runs grouped by scaled-y residue.
struct SlabLayer {
    // slab_row, x0, and x1 are parallel arrays. residue_offsets partitions them by scaled-y
    // residue so a sweep can read one contiguous range without per-run modulo operations.
    std::vector<std::int32_t> slab_row;
    std::vector<double> x0;
    std::vector<double> x1;
    std::vector<std::int32_t> residue_offsets;

    friend bool operator==(const SlabLayer&, const SlabLayer&) = default;
};

/// One exact slab geometry and the physical layer-index extrema where it occurs.
struct SlabGeometryGroup {
    std::size_t min_layer_index = 0;
    std::size_t max_layer_index = 0;
};

/// Sort and merge raw strip-intersection intervals, then group and normalize their rows.
[[nodiscard]] SlabLayer build_slab_layer(
    std::int32_t scale, std::vector<std::int64_t> raw_y, std::vector<double> raw_x0,
    std::vector<double> raw_x1
);

/// Group exactly equal slab layers while preserving every physical layer in the input vector.
[[nodiscard]] std::vector<SlabGeometryGroup>
group_identical_slab_layers(const std::vector<SlabLayer>& layers);

} // namespace ogc

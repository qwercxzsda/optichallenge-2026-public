#include "geometry/slab.hpp"

#include "geometry/constants.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

namespace ogc {
namespace {

struct RawSlabRun {
    std::int32_t y = 0;
    double x0 = 0.0;
    double x1 = 0.0;
};

[[nodiscard]] std::int32_t positive_mod(std::int32_t value, std::int32_t scale) noexcept {
    const auto remainder = value % scale;
    return remainder < 0 ? remainder + scale : remainder;
}

} // namespace

SlabLayer build_slab_layer(
    std::int32_t scale, std::vector<std::int64_t> raw_y, std::vector<double> raw_x0,
    std::vector<double> raw_x1
) {
    assert(scale > 0);
    assert(raw_y.size() == raw_x0.size());
    assert(raw_y.size() == raw_x1.size());

    std::vector<RawSlabRun> runs;
    runs.reserve(raw_y.size());
    for (std::size_t idx = 0; idx < raw_y.size(); ++idx) {
        assert(raw_y[idx] >= INT32_MIN);
        assert(raw_y[idx] <= INT32_MAX);
        assert(raw_x0[idx] <= raw_x1[idx]);
        runs.push_back({
            static_cast<std::int32_t>(raw_y[idx]),
            raw_x0[idx],
            raw_x1[idx],
        });
    }

    std::sort(runs.begin(), runs.end(), [scale](const auto& left, const auto& right) {
        const auto left_residue = positive_mod(left.y, scale);
        const auto right_residue = positive_mod(right.y, scale);
        if (left_residue != right_residue) {
            return left_residue < right_residue;
        }
        return std::tie(left.y, left.x0, left.x1) < std::tie(right.y, right.x0, right.x1);
    });

    std::size_t merged_count = 0;
    for (std::size_t idx = 0; idx < runs.size(); ++idx) {
        const auto run = runs[idx];
        if (merged_count != 0) {
            auto& previous = runs[merged_count - 1];
            if (run.y == previous.y && run.x0 <= previous.x1 + GEOMETRY_EPS) {
                previous.x1 = std::max(previous.x1, run.x1);
                continue;
            }
        }
        runs[merged_count] = run;
        ++merged_count;
    }
    runs.resize(merged_count);

    SlabLayer layer;
    layer.slab_row.reserve(runs.size());
    layer.x0.reserve(runs.size());
    layer.x1.reserve(runs.size());
    layer.residue_offsets.assign(static_cast<std::size_t>(scale) + 1U, 0);
    std::size_t run_idx = 0;
    for (std::int32_t residue = 0; residue < scale; ++residue) {
        while (run_idx < runs.size() && positive_mod(runs[run_idx].y, scale) == residue) {
            const auto& run = runs[run_idx];
            layer.slab_row.push_back(
                static_cast<std::int32_t>((static_cast<std::int64_t>(run.y) - residue) / scale)
            );
            layer.x0.push_back(run.x0);
            layer.x1.push_back(run.x1);
            ++run_idx;
        }
        layer.residue_offsets[static_cast<std::size_t>(residue) + 1U] =
            static_cast<std::int32_t>(run_idx);
    }
    assert(run_idx == runs.size());
    return layer;
}

std::vector<SlabGeometryGroup> group_identical_slab_layers(const std::vector<SlabLayer>& layers) {
    std::vector<SlabGeometryGroup> groups;
    groups.reserve(layers.size());
    for (std::size_t layer_index = 0; layer_index < layers.size(); ++layer_index) {
        const auto matching = std::find_if(groups.begin(), groups.end(), [&](const auto& group) {
            return layers[group.min_layer_index] == layers[layer_index];
        });
        if (matching == groups.end()) {
            groups.push_back({layer_index, layer_index});
        } else {
            matching->max_layer_index = layer_index;
        }
    }
    return groups;
}

} // namespace ogc

#include "python/input.hpp"

#include "core/problem.hpp"
#include "core/solver_params.hpp"
#include "geometry/slab.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <pybind11/cast.h>
#include <pybind11/detail/common.h>
#include <pybind11/numpy.h>
#include <pybind11/pytypes.h>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace py = pybind11;

namespace ogc::pyio {
namespace {

template <typename T>
[[nodiscard]] std::vector<T> copy_vector(py::handle object, const char* name) {
    py::object owned = py::reinterpret_borrow<py::object>(object);
    py::array_t<T, py::array::c_style | py::array::forcecast> array(owned);
    if (array.ndim() != 1) {
        throw std::invalid_argument(std::string(name) + " must be one-dimensional");
    }
    const auto view = array.template unchecked<1>();
    std::vector<T> values(static_cast<std::size_t>(view.shape(0)));
    for (py::ssize_t idx = 0; idx < view.shape(0); ++idx) {
        values[static_cast<std::size_t>(idx)] = view(idx);
    }
    return values;
}

[[nodiscard]] std::array<double, 4> copy_bbox(py::handle object) {
    const auto values = copy_vector<double>(object, "bbox");
    if (values.size() != 4) {
        throw std::invalid_argument("bbox must contain four values");
    }
    return {values[0], values[1], values[2], values[3]};
}

[[nodiscard]] SlabLayer load_slab_layer(py::handle object, std::int32_t scale) {
    const auto data = py::reinterpret_borrow<py::dict>(object);
    return build_slab_layer(
        scale, copy_vector<std::int64_t>(data["slab_y"], "slab_y"),
        copy_vector<double>(data["x0"], "x0"), copy_vector<double>(data["x1"], "x1")
    );
}

} // namespace

[[nodiscard]] Problem
load_problem(const py::dict& data, const py::list& orientation_payload, std::int32_t slab_scale) {
    if (slab_scale <= 0) {
        throw std::invalid_argument("slab scale must be positive");
    }
    Problem problem;
    problem.slab_scale = slab_scale;
    const auto weights = copy_vector<double>(data["weights"], "weights");
    if (weights.size() != 3) {
        throw std::invalid_argument("weights must contain three values");
    }
    problem.weights = {weights[0], weights[1], weights[2]};

    py::object bays_object = py::reinterpret_borrow<py::object>(data["bays"]);
    py::array_t<std::int32_t, py::array::c_style | py::array::forcecast> bays(bays_object);
    const auto area_weights = copy_vector<double>(data["bay_area_weights"], "bay_area_weights");
    if (bays.ndim() != 2 || bays.shape(1) != 2 ||
        bays.shape(0) != static_cast<py::ssize_t>(area_weights.size())) {
        throw std::invalid_argument("bays must have shape (m, 2)");
    }
    const auto bays_view = bays.unchecked<2>();
    problem.bays.resize(static_cast<std::size_t>(bays.shape(0)));
    for (py::ssize_t idx = 0; idx < bays.shape(0); ++idx) {
        problem.bays[static_cast<std::size_t>(idx)] = {
            bays_view(idx, 0),
            bays_view(idx, 1),
            area_weights[static_cast<std::size_t>(idx)],
        };
    }

    const auto blocks = py::reinterpret_borrow<py::list>(data["blocks"]);
    const auto block_count = static_cast<py::ssize_t>(py::len(blocks));
    problem.blocks.reserve(static_cast<std::size_t>(block_count));
    for (py::ssize_t block_id = 0; block_id < block_count; ++block_id) {
        const auto block_data = py::reinterpret_borrow<py::dict>(blocks[block_id]);
        Block block;
        block.release_time = py::cast<std::int32_t>(block_data["release_time"]);
        block.due_date = py::cast<std::int32_t>(block_data["due_date"]);
        block.processing_time = py::cast<std::int32_t>(block_data["processing_time"]);
        block.duration = py::cast<std::int32_t>(block_data["duration"]);
        block.workload = py::cast<double>(block_data["workload"]);
        block.bay_preferences =
            copy_vector<double>(block_data["bay_preferences"], "bay_preferences");
        if (block.bay_preferences.size() != problem.bays.size()) {
            throw std::invalid_argument("bay preference count does not match bay count");
        }
        block.max_preference =
            *std::max_element(block.bay_preferences.begin(), block.bay_preferences.end());
        problem.blocks.push_back(std::move(block));
    }

    // Global orientation IDs compactly key shared NFP tables; blocks retain zero-based local IDs.
    const auto orientation_count = static_cast<py::ssize_t>(py::len(orientation_payload));
    problem.orientations.reserve(static_cast<std::size_t>(orientation_count));
    for (py::ssize_t global_orientation_id = 0; global_orientation_id < orientation_count;
         ++global_orientation_id) {
        const auto orientation_data =
            py::reinterpret_borrow<py::dict>(orientation_payload[global_orientation_id]);
        const auto block_id = py::cast<std::int32_t>(orientation_data["block_id"]);
        const auto orient_idx = py::cast<std::int32_t>(orientation_data["orient_idx"]);
        Orientation orientation;
        orientation.bbox = copy_bbox(orientation_data["bbox"]);
        const auto layers = py::reinterpret_borrow<py::list>(orientation_data["layers"]);
        orientation.layers.reserve(static_cast<std::size_t>(py::len(layers)));
        for (const auto layer : layers) {
            orientation.layers.push_back(load_slab_layer(layer, slab_scale));
        }
        orientation.layer_groups = group_identical_slab_layers(orientation.layers);
        if (block_id < 0 || block_id >= static_cast<std::int32_t>(problem.blocks.size())) {
            throw std::invalid_argument("orientation block ID is out of range");
        }
        auto& block = problem.blocks[static_cast<std::size_t>(block_id)];
        if (orient_idx != static_cast<std::int32_t>(block.global_orientation_ids.size())) {
            throw std::invalid_argument("orientations must be ordered and zero-based per block");
        }
        block.global_orientation_ids.push_back(static_cast<std::int32_t>(global_orientation_id));
        block.largest_bbox_area = std::max(block.largest_bbox_area, orientation.bbox_area());
        problem.orientations.push_back(std::move(orientation));
    }
    for (const auto& block : problem.blocks) {
        if (block.global_orientation_ids.empty()) {
            throw std::invalid_argument("every block needs at least one orientation");
        }
    }
    return problem;
}

namespace {

template <typename T>
[[nodiscard]] T value_or(const py::dict& params, const char* key, T fallback) {
    return params.contains(key) ? py::cast<T>(params[key]) : std::move(fallback);
}

[[nodiscard]] EntryEventMode load_entry_event_mode(const py::dict& data, EntryEventMode fallback) {
    const auto value = value_or(data, "event_mode", static_cast<std::int32_t>(fallback));
    switch (value) {
    case 0:
        return EntryEventMode::exits_only;
    case 1:
        return EntryEventMode::expanded;
    case 2:
        return EntryEventMode::sparsifying;
    default:
        throw std::invalid_argument("event_mode must be 0, 1, or 2");
    }
}

[[nodiscard]] ScheduleCompressionMode load_schedule_compression(const py::dict& data) {
    const auto value = value_or(data, "schedule_compression", std::string{"disabled"});
    if (value == "disabled") {
        return ScheduleCompressionMode::disabled;
    }
    if (value == "final_only") {
        return ScheduleCompressionMode::final_only;
    }
    if (value == "strict_bests_and_final") {
        return ScheduleCompressionMode::strict_bests_and_final;
    }
    throw std::invalid_argument(
        "schedule_compression must be disabled, final_only, or strict_bests_and_final"
    );
}

} // namespace

[[nodiscard]] SolverParams load_params(const py::dict& data) {
    SolverParams params;
    params.alns_timelimit = value_or(data, "alns_timelimit", params.alns_timelimit);
    params.max_alns_iterations =
        data.contains("max_alns_iterations") && !data["max_alns_iterations"].is_none()
            ? std::max<std::int64_t>(0, py::cast<std::int64_t>(data["max_alns_iterations"]))
            : -1;
    params.seed = value_or(data, "seed", params.seed);
    params.min_destroy = value_or(data, "min_destroy", params.min_destroy);
    params.max_destroy = value_or(data, "max_destroy", params.max_destroy);
    params.phi_num = value_or(data, "phi_num", params.phi_num);
    params.event_mode = load_entry_event_mode(data, params.event_mode);
    params.kappa_mode = value_or(data, "kappa_mode", params.kappa_mode);
    params.nfp_threads = std::clamp(value_or(data, "nfp_threads", params.nfp_threads), 1, 4);
    params.repair_threads =
        std::clamp(value_or(data, "repair_threads", params.repair_threads), 1, 4);
    params.initial_portfolio = value_or(data, "initial_portfolio", params.initial_portfolio);
    params.schedule_compression = load_schedule_compression(data);
    params.ranked_zero_wait_repair_order =
        value_or(data, "ranked_zero_wait_repair_order", params.ranked_zero_wait_repair_order);
    params.include_long_full_bbox_repair =
        value_or(data, "include_long_full_bbox_repair", params.include_long_full_bbox_repair);
    params.include_global_preference_destroy = value_or(
        data, "include_global_preference_destroy", params.include_global_preference_destroy
    );
    params.include_target_bay_blocker_destroy = value_or(
        data, "include_target_bay_blocker_destroy", params.include_target_bay_blocker_destroy
    );
    params.destroy_profile = value_or(data, "destroy_profile", params.destroy_profile);
    params.objective_weight = value_or(data, "objective_weight", params.objective_weight);
    params.slack_weight = value_or(data, "slack_weight", params.slack_weight);
    params.compactness_weight = value_or(data, "compactness_weight", params.compactness_weight);
    params.bbox_growth_scale = value_or(data, "bbox_growth_scale", params.bbox_growth_scale);
    params.block_area_scale = value_or(data, "block_area_scale", params.block_area_scale);
    params.repair_noise_weight = value_or(data, "repair_noise_weight", params.repair_noise_weight);
    params.temperature_fraction =
        value_or(data, "temperature_fraction", params.temperature_fraction);
    params.cooling = value_or(data, "cooling", params.cooling);
    params.update_interval = value_or(data, "update_interval", params.update_interval);
    params.smoothing = value_or(data, "smoothing", params.smoothing);
    params.operator_reaction = value_or(data, "operator_reaction", params.operator_reaction);
    params.repair_reaction = value_or(data, "repair_reaction", params.operator_reaction);
    params.reward_best = value_or(data, "reward_best", params.reward_best);
    params.reward_improving = value_or(data, "reward_improving", params.reward_improving);
    params.reward_equal = value_or(data, "reward_equal", params.reward_equal);
    params.reward_worse = value_or(data, "reward_worse", params.reward_worse);

    if (params.phi_num <= 0) {
        throw std::invalid_argument("phi_num must be positive");
    }
    if (params.repair_noise_weight < 0.0) {
        throw std::invalid_argument("repair_noise_weight must be nonnegative");
    }
    if (params.repair_reaction < 0.0) {
        throw std::invalid_argument("repair_reaction must be nonnegative");
    }
    if (params.kappa_mode < 0 || params.kappa_mode >= 2) {
        throw std::invalid_argument("kappa_mode must be 0 or 1");
    }
    if (params.initial_portfolio != "single" && params.initial_portfolio != "diverse") {
        throw std::invalid_argument("initial_portfolio must be single or diverse");
    }
    if (params.destroy_profile != "standard" && params.destroy_profile != "dense" &&
        params.destroy_profile != "dense_compact" && params.destroy_profile != "extreme" &&
        params.destroy_profile != "extreme_compact") {
        throw std::invalid_argument("unknown destroy_profile");
    }
    return params;
}

} // namespace ogc::pyio

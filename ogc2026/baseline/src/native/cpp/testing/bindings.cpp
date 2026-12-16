#include "testing/bindings.hpp"

#include "python/solver_problem.hpp"
#include "search/alns.hpp"
#include "search/insertion/block_order.hpp"
#include "search/random.hpp"
#include "testing/crane_order.hpp"
#include "testing/free_position_cursor.hpp"
#include "testing/solver_problem.hpp"
#include "testing/temporal.hpp"

#include <cstdint>
#include <pybind11/cast.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h> // NOLINT(misc-include-cleaner): registers debug vector casters.
#include <vector>

namespace py = pybind11;

namespace ogc::testing {

void bind_debug_api(py::module_& module, py::class_<SolverProblem>& solver_problem) {
    // The distributions and shuffle in <random> are library-specific, even with mt19937_64.
#if defined(__GLIBCXX__)
    module.attr("_debug_uses_libstdcpp") = true;
#else
    module.attr("_debug_uses_libstdcpp") = false;
#endif
    solver_problem
        .def(
            "_debug_nfp_relation_code", &debug_nfp_relation_code, py::arg("first_block_id"),
            py::arg("first_orientation_index"), py::arg("second_block_id"),
            py::arg("second_orientation_index"), py::arg("dx"), py::arg("dy")
        )
        .def(
            "_debug_nfp_table_metadata", &debug_nfp_table_metadata, py::arg("first_block_id"),
            py::arg("first_orientation_index"), py::arg("second_block_id"),
            py::arg("second_orientation_index")
        )
        .def(
            "_debug_slab_layer", &debug_slab_layer, py::arg("block_id"),
            py::arg("orientation_index"), py::arg("layer_index")
        )
        .def(
            "_debug_collision_masks", &debug_collision_masks, py::arg("placements"),
            py::arg("block_id"), py::arg("bay_id"), py::arg("orientation_index"), py::arg("windows")
        )
        .def("_debug_compress_schedule", &debug_compress_schedule, py::arg("placements"))
        .def("_debug_evaluate_objective", &debug_evaluate_objective, py::arg("placements"))
        .def(
            "_debug_select_destroy_block_ids", &debug_select_destroy_block_ids,
            py::arg("placements"), py::arg("criterion"), py::arg("destroy_count"), py::arg("seed"),
            py::arg("weights"), py::arg("rank_bias_exponent")
        );
    module.def(
        "_debug_alns_temperature", &alns_temperature, py::arg("initial_objective"),
        py::arg("temperature_fraction"), py::arg("cooling"), py::arg("progress")
    );
    module.def(
        "_debug_alns_weight", &updated_operator_weight, py::arg("current_weight"),
        py::arg("reward"), py::arg("repair_seconds"), py::arg("reaction")
    );
    module.def(
        "_debug_classify_candidate_precedence", &debug_classify_candidate_precedence,
        py::arg("is_entry"), py::arg("nfp_relation_code")
    );
    module.def(
        "_debug_cycle_query", &debug_cycle_query, py::arg("vertex_count"), py::arg("edges"),
        py::arg("incoming_vertices"), py::arg("outgoing_vertices")
    );
    module.def(
        "_debug_candidate_entry_times", &debug_candidate_entry_times, py::arg("release_time"),
        py::arg("duration"), py::arg("occupied_intervals"), py::arg("event_mode")
    );
    module.def(
        "_debug_candidate_temporal_schedule", &debug_candidate_temporal_schedule,
        py::arg("release_time"), py::arg("duration"), py::arg("occupied_intervals"),
        py::arg("event_mode")
    );
    module.def(
        "_debug_candidate_temporal_schedules", &debug_candidate_temporal_schedules,
        py::arg("case_parameters"), py::arg("occupied_interval_sets")
    );
    module.def(
        "_debug_ranked_window_order",
        [](std::vector<std::int32_t> block_ids, std::int32_t window_size, double rank_decay,
           std::uint64_t seed) {
            Random random(seed);
            apply_ranked_window_order(block_ids, window_size, rank_decay, random);
            return block_ids;
        },
        py::arg("block_ids"), py::arg("window_size"), py::arg("rank_decay"), py::arg("seed")
    );
    module.def(
        "_debug_free_positions", &debug_free_positions, py::arg("x_lo"), py::arg("x_hi"),
        py::arg("y_lo"), py::arg("y_hi"), py::arg("free_words"), py::arg("kappa_mode"),
        py::arg("max_positions") = 0
    );
}

} // namespace ogc::testing

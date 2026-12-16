cmake_minimum_required(VERSION 3.25)

project(ogc2026_native LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(OGC2026_SUBMISSION_BUILD "Build and verify the Ubuntu submission extension" OFF)
option(OGC2026_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OGC2026_ENABLE_HOT_DIAGNOSTICS "Collect timers and counters inside native hot loops" OFF)
option(OGC2026_ENABLE_FULL_LTO "Enable full link-time optimization in Release builds" OFF)
set(OGC2026_TARGET_CPU "" CACHE STRING "Value passed to -march for submission builds")
set(OGC2026_VECTOR_REPORT "off" CACHE STRING "Vectorization report: off, optimized, or all")
set_property(CACHE OGC2026_VECTOR_REPORT PROPERTY STRINGS off optimized all)

include(CompilerOptions)
include(DeveloperTools)
include(SubmissionBuild)

# AppleClang does not ship OpenMP. Local macOS builds use libomp from the
# dedicated C++ build environment instead.
if(APPLE)
    if(NOT DEFINED ENV{CONDA_PREFIX})
        message(FATAL_ERROR "macOS builds require the ogc2026-cpp-build conda environment")
    endif()
    set(_openmp_root "$ENV{CONDA_PREFIX}")
    set(OpenMP_CXX_FLAGS "-Xpreprocessor -fopenmp" CACHE STRING "" FORCE)
    set(OpenMP_CXX_LIB_NAMES "omp" CACHE STRING "" FORCE)
    set(OpenMP_omp_LIBRARY "${_openmp_root}/lib/libomp.dylib" CACHE FILEPATH "" FORCE)
    set(OpenMP_CXX_INCLUDE_DIR "${_openmp_root}/include" CACHE PATH "" FORCE)
endif()

find_package(Python 3.12 EXACT COMPONENTS Interpreter Development.Module REQUIRED)
set(PYBIND11_FINDPYTHON ON)
execute_process(
    COMMAND "${Python_EXECUTABLE}" -m pybind11 --cmakedir
    RESULT_VARIABLE _pybind11_cmake_status
    OUTPUT_VARIABLE _pybind11_cmake_dir
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(_pybind11_cmake_status EQUAL 0 AND IS_DIRECTORY "${_pybind11_cmake_dir}")
    list(PREPEND CMAKE_PREFIX_PATH "${_pybind11_cmake_dir}")
endif()
find_package(pybind11 3.0.3 CONFIG REQUIRED)
find_package(OpenMP REQUIRED COMPONENTS CXX)

set(OGC2026_PRODUCTION_SOURCES
    cpp/python/bindings.cpp
    cpp/python/input.cpp
    cpp/python/output.cpp
    cpp/python/solver_problem.cpp
    cpp/geometry/slab.cpp
    cpp/geometry/packed_nfp.cpp
    cpp/graph/directed_graph.cpp
    cpp/search/objective.cpp
    cpp/search/insertion/block_order.cpp
    cpp/search/insertion/candidate_order.cpp
    cpp/search/insertion/forced_placement.cpp
    cpp/search/insertion/block_inserter.cpp
    cpp/search/insertion/position_cursor/diagonal.cpp
    cpp/search/insertion/position_cursor/row_major.cpp
    cpp/search/collision/temporal.cpp
    cpp/search/collision/temporal_dense.cpp
    cpp/search/collision/temporal_sparse.cpp
    cpp/search/collision/mask.cpp
    cpp/search/collision/mask_rows.cpp
    cpp/search/crane_order.cpp
    cpp/search/operators/configuration.cpp
    cpp/search/operators/initial_portfolio.cpp
    cpp/search/operators/repair_portfolio.cpp
    cpp/search/operators/destroy_portfolio.cpp
    cpp/search/operators/destroy_selection.cpp
    cpp/search/schedule_compression.cpp
    cpp/search/greedy_search.cpp
    cpp/search/alns.cpp
    cpp/native_solver.cpp
)

set(OGC2026_TESTING_SOURCES
    cpp/testing/bindings.cpp
    cpp/testing/collision.cpp
    cpp/testing/crane_order.cpp
    cpp/testing/free_position_cursor.cpp
    cpp/testing/python_io.cpp
    cpp/testing/solver_problem.cpp
    cpp/testing/temporal.cpp
)

set(OGC2026_EXTENSION_SOURCES ${OGC2026_PRODUCTION_SOURCES} ${OGC2026_TESTING_SOURCES})

# Debug bindings share the extension to avoid a second native build, while native/testing.py keeps
# them outside the production facade.
pybind11_add_module(_solver_cpp MODULE NO_EXTRAS ${OGC2026_EXTENSION_SOURCES})
target_include_directories(_solver_cpp PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/cpp")
target_link_libraries(_solver_cpp PRIVATE OpenMP::OpenMP_CXX)
target_compile_definitions(
    _solver_cpp
    PRIVATE OGC2026_ENABLE_HOT_DIAGNOSTICS=$<BOOL:${OGC2026_ENABLE_HOT_DIAGNOSTICS}>
)

ogc2026_apply_compiler_options(_solver_cpp)
ogc2026_enable_full_lto(_solver_cpp)

set_target_properties(
    _solver_cpp
    PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
foreach(_config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(
        _solver_cpp
        PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY_${_config} "${CMAKE_CURRENT_SOURCE_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_${_config} "${CMAKE_CURRENT_SOURCE_DIR}"
    )
endforeach()

if(APPLE)
    set_target_properties(_solver_cpp PROPERTIES BUILD_RPATH "${_openmp_root}/lib")
endif()

if(OGC2026_SUBMISSION_BUILD)
    set_target_properties(_solver_cpp PROPERTIES BUILD_RPATH "\$ORIGIN")
endif()

ogc2026_configure_submission_build(_solver_cpp)
ogc2026_add_developer_tools("${CMAKE_CURRENT_SOURCE_DIR}/cpp" ${OGC2026_EXTENSION_SOURCES})

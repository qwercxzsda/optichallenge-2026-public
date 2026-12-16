include_guard(GLOBAL)

function(ogc2026_configure_submission_build target)
    if(NOT OGC2026_SUBMISSION_BUILD)
        return()
    endif()

    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "Submission builds require Linux")
    endif()
    if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
        message(FATAL_ERROR "Submission builds require x86-64")
    endif()
    if(NOT OGC2026_TARGET_CPU)
        message(FATAL_ERROR "Submission builds require OGC2026_TARGET_CPU")
    endif()

    if(DEFINED ENV{CONDA_PREFIX})
        set(_conda_prefix "$ENV{CONDA_PREFIX}")
        cmake_path(
            IS_PREFIX _conda_prefix "${CMAKE_CXX_COMPILER}" NORMALIZE _compiler_from_conda
        )
        if(_compiler_from_conda)
            message(FATAL_ERROR "Use a system compiler for submission builds: ${CMAKE_CXX_COMPILER}")
        endif()
    endif()

    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-march=${OGC2026_TARGET_CPU}" OGC2026_TARGET_CPU_SUPPORTED)
    if(NOT OGC2026_TARGET_CPU_SUPPORTED)
        message(FATAL_ERROR "Compiler does not support -march=${OGC2026_TARGET_CPU}")
    endif()
    check_cxx_compiler_flag("-fipa-pta" OGC2026_IPA_PTA_SUPPORTED)
    if(NOT OGC2026_IPA_PTA_SUPPORTED)
        message(FATAL_ERROR "Submission compiler does not support -fipa-pta")
    endif()
    target_compile_options(${target} PRIVATE "-march=${OGC2026_TARGET_CPU}" -fipa-pta)
    # Repeat the option for GCC's LTO link so whole-program points-to analysis remains enabled.
    target_link_options(${target} PRIVATE -fipa-pta)

    if(NOT OpenMP_gomp_LIBRARY OR NOT EXISTS "${OpenMP_gomp_LIBRARY}")
        message(
            FATAL_ERROR
            "Submission builds require GCC's shared libgomp runtime, but "
            "OpenMP_gomp_LIBRARY was not found"
        )
    endif()
    file(REAL_PATH "${OpenMP_gomp_LIBRARY}" _libgomp_runtime)

    find_program(_ldd ldd REQUIRED)
    find_program(_readelf readelf REQUIRED)
    add_custom_command(
        TARGET ${target}
        POST_BUILD
        COMMAND
            "${CMAKE_COMMAND}" -E copy_if_different
            "${_libgomp_runtime}"
            "$<TARGET_FILE_DIR:${target}>/libgomp.so.1"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DOGC2026_MODULE=$<TARGET_FILE:${target}>"
            "-DOGC2026_BUNDLED_LIBGOMP=$<TARGET_FILE_DIR:${target}>/libgomp.so.1"
            "-DOGC2026_LDD=${_ldd}"
            "-DOGC2026_READELF=${_readelf}"
            "-DOGC2026_FORBIDDEN_PREFIX=$ENV{CONDA_PREFIX}"
            -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/VerifySubmission.cmake"
        COMMENT "Verifying Ubuntu submission linkage"
        VERBATIM
    )
endfunction()

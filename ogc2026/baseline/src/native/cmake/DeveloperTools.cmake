include_guard(GLOBAL)

function(ogc2026_add_developer_tools source_root)
    file(
        GLOB_RECURSE _format_files
        CONFIGURE_DEPENDS
        "${source_root}/*.cpp"
        "${source_root}/*.hpp"
    )
    find_program(_clang_format clang-format)
    find_program(_clang_tidy clang-tidy)

    if(_clang_format)
        add_custom_target(
            format
            COMMAND "${_clang_format}" -i ${_format_files}
            COMMENT "Formatting native C++ sources"
            VERBATIM
        )
        add_custom_target(
            format-check
            COMMAND "${_clang_format}" --dry-run --Werror ${_format_files}
            COMMENT "Checking native C++ formatting"
            VERBATIM
        )
    endif()

    if(_clang_tidy)
        set(_tidy_sources ${ARGN})
        list(TRANSFORM _tidy_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
        add_custom_target(tidy)
        set(_tidy_index 0)
        foreach(_tidy_source IN LISTS _tidy_sources)
            math(EXPR _tidy_index "${_tidy_index} + 1")
            set(_tidy_target "tidy-${_tidy_index}")
            add_custom_target(
                "${_tidy_target}"
                COMMAND
                    "${CMAKE_COMMAND}"
                    "-DOGC2026_CLANG_TIDY=${_clang_tidy}"
                    "-DOGC2026_BUILD_DIRECTORY=${CMAKE_BINARY_DIR}"
                    "-DOGC2026_TIDY_SOURCES=${_tidy_source}"
                    -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/RunClangTidy.cmake"
                COMMENT "Linting ${_tidy_source}"
                VERBATIM
            )
            add_dependencies(tidy "${_tidy_target}")
        endforeach()
    endif()

    if(TARGET format-check AND TARGET tidy)
        add_custom_target(check)
        add_dependencies(check format-check tidy)
    endif()
endfunction()

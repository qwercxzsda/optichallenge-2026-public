foreach(_required OGC2026_CLANG_TIDY OGC2026_BUILD_DIRECTORY OGC2026_TIDY_SOURCES)
    if(NOT DEFINED ${_required} OR "${${_required}}" STREQUAL "")
        message(FATAL_ERROR "${_required} was not provided")
    endif()
endforeach()

execute_process(
    COMMAND
        "${OGC2026_CLANG_TIDY}" --quiet -p "${OGC2026_BUILD_DIRECTORY}"
        ${OGC2026_TIDY_SOURCES}
    RESULT_VARIABLE _tidy_status
    OUTPUT_VARIABLE _tidy_output
    ERROR_VARIABLE _tidy_error
)
if(NOT _tidy_status EQUAL 0)
    message("${_tidy_output}")
    message("${_tidy_error}")
    message(FATAL_ERROR "clang-tidy failed")
endif()

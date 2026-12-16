foreach(
    _required
    OGC2026_MODULE
    OGC2026_BUNDLED_LIBGOMP
    OGC2026_LDD
    OGC2026_READELF
)
    if(NOT DEFINED ${_required} OR "${${_required}}" STREQUAL "")
        message(FATAL_ERROR "${_required} was not provided")
    endif()
endforeach()

if(NOT EXISTS "${OGC2026_BUNDLED_LIBGOMP}")
    message(FATAL_ERROR "Bundled libgomp does not exist: ${OGC2026_BUNDLED_LIBGOMP}")
endif()
file(REAL_PATH "${OGC2026_BUNDLED_LIBGOMP}" _bundled_libgomp)

execute_process(
    COMMAND "${OGC2026_LDD}" "${OGC2026_MODULE}"
    RESULT_VARIABLE _ldd_status
    OUTPUT_VARIABLE _ldd_output
    ERROR_VARIABLE _ldd_error
)
if(NOT _ldd_status EQUAL 0)
    message(FATAL_ERROR "ldd failed for ${OGC2026_MODULE}:\n${_ldd_error}")
endif()
message(STATUS "Submission linkage:\n${_ldd_output}")

string(FIND "${_ldd_output}" "not found" _missing_index)
if(NOT _missing_index EQUAL -1)
    message(FATAL_ERROR "Submission extension has a missing shared library")
endif()
string(FIND "${_ldd_output}" "libgomp.so.1 => ${_bundled_libgomp}" _libgomp_index)
if(_libgomp_index EQUAL -1)
    message(FATAL_ERROR "Submission extension did not resolve bundled libgomp:\n${_ldd_output}")
endif()

execute_process(
    COMMAND "${OGC2026_READELF}" -d "${OGC2026_MODULE}"
    RESULT_VARIABLE _readelf_status
    OUTPUT_VARIABLE _dynamic_section
    ERROR_VARIABLE _readelf_error
)
if(NOT _readelf_status EQUAL 0)
    message(FATAL_ERROR "readelf failed for ${OGC2026_MODULE}:\n${_readelf_error}")
endif()
if(NOT _dynamic_section MATCHES "\\(RUNPATH\\)")
    message(FATAL_ERROR "Submission extension has no RUNPATH:\n${_dynamic_section}")
endif()
string(FIND "${_dynamic_section}" "[$ORIGIN]" _origin_index)
if(_origin_index EQUAL -1)
    message(FATAL_ERROR "Submission extension RUNPATH does not contain $ORIGIN")
endif()

execute_process(
    COMMAND "${OGC2026_LDD}" "${OGC2026_BUNDLED_LIBGOMP}"
    RESULT_VARIABLE _libgomp_ldd_status
    OUTPUT_VARIABLE _libgomp_ldd_output
    ERROR_VARIABLE _libgomp_ldd_error
)
if(NOT _libgomp_ldd_status EQUAL 0)
    message(FATAL_ERROR "ldd failed for bundled libgomp:\n${_libgomp_ldd_error}")
endif()
string(FIND "${_libgomp_ldd_output}" "not found" _libgomp_missing_index)
if(NOT _libgomp_missing_index EQUAL -1)
    message(FATAL_ERROR "Bundled libgomp has a missing shared library")
endif()

if(OGC2026_FORBIDDEN_PREFIX)
    string(FIND "${_ldd_output}" "${OGC2026_FORBIDDEN_PREFIX}" _linked_prefix_index)
    string(FIND "${_dynamic_section}" "${OGC2026_FORBIDDEN_PREFIX}" _rpath_prefix_index)
    if(NOT _linked_prefix_index EQUAL -1 OR NOT _rpath_prefix_index EQUAL -1)
        message(FATAL_ERROR "Submission extension depends on the build conda environment")
    endif()
    string(FIND
        "${_libgomp_ldd_output}"
        "${OGC2026_FORBIDDEN_PREFIX}"
        _libgomp_prefix_index
    )
    if(NOT _libgomp_prefix_index EQUAL -1)
        message(FATAL_ERROR "Bundled libgomp depends on the build conda environment")
    endif()
endif()

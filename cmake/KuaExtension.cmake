include(CMakeParseArguments)

# Build one KUA native extension and generate its identity header from the
# plugin's canonical kua-plugin.toml manifest.
function(kua_add_extension target)
    cmake_parse_arguments(KUA "" "MANIFEST;OUTPUT_DIRECTORY" "SOURCES" ${ARGN})

    if(KUA_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "kua_add_extension: unknown arguments: ${KUA_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT KUA_SOURCES)
        message(FATAL_ERROR "kua_add_extension(${target}) requires SOURCES.")
    endif()

    if(KUA_MANIFEST)
        get_filename_component(_kua_manifest "${KUA_MANIFEST}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    else()
        set(_kua_manifest "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml")
    endif()
    if(NOT EXISTS "${_kua_manifest}")
        message(FATAL_ERROR "KUA plugin manifest not found: ${_kua_manifest}")
    endif()

    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    get_filename_component(_kua_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.." ABSOLUTE)

    set(_kua_generated "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}")
    set(_kua_header "${_kua_generated}/kicad_unstable_api/kua_plugin_metadata.h")
    add_custom_command(
        OUTPUT "${_kua_header}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "${_kua_generated}/kicad_unstable_api"
        COMMAND "${Python3_EXECUTABLE}" "${_kua_root}/kicad_unstable_api/manifest.py"
                --manifest "${_kua_manifest}"
                --output "${_kua_header}"
        DEPENDS "${_kua_manifest}"
        COMMENT "Generating KUA identity for ${target}"
        VERBATIM)

    add_library(${target} MODULE ${KUA_SOURCES} "${_kua_header}")
    target_include_directories(${target} PRIVATE
        "${_kua_root}/include"
        "${_kua_generated}")

    set(_kua_suffix ".so")
    if(WIN32)
        set(_kua_suffix ".dll")
    elseif(APPLE)
        set(_kua_suffix ".dylib")
    endif()

    if(KUA_OUTPUT_DIRECTORY)
        get_filename_component(_kua_output "${KUA_OUTPUT_DIRECTORY}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
    else()
        set(_kua_output "${CMAKE_CURRENT_SOURCE_DIR}/native/extensions")
    endif()

    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "${target}"
        SUFFIX "${_kua_suffix}"
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        # A generator expression prevents multi-config generators from silently
        # appending Release/Debug to the manifest's expected extension path.
        LIBRARY_OUTPUT_DIRECTORY "$<1:${_kua_output}>"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${_kua_output}>")
endfunction()


# Apply the exact wxWidgets and C++ runtime inputs exported from a matching
# KiCad source/build. This deliberately does not search for an arbitrary system
# wxWidgets installation.
function(_kua_json_array output json)
    set(_path ${ARGN})
    string(JSON _length ERROR_VARIABLE _error LENGTH "${json}" ${_path})
    if(NOT _error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "Invalid wx build metadata array ${_path}: ${_error}")
    endif()

    set(_items)
    if(_length GREATER 0)
        math(EXPR _last "${_length} - 1")
        foreach(_index RANGE 0 ${_last})
            string(JSON _value ERROR_VARIABLE _error GET "${json}" ${_path} ${_index})
            if(NOT _error STREQUAL "NOTFOUND")
                message(FATAL_ERROR "Invalid wx build metadata value ${_path}[${_index}]: ${_error}")
            endif()
            list(APPEND _items "${_value}")
        endforeach()
    endif()
    set(${output} "${_items}" PARENT_SCOPE)
endfunction()

function(_kua_normalize_arch output value)
    string(TOLOWER "${value}" _arch)
    if(_arch MATCHES "^(x86_64|amd64|x64)$")
        set(_arch "x86_64")
    elseif(_arch MATCHES "^(aarch64|arm64)$")
        set(_arch "aarch64")
    endif()
    set(${output} "${_arch}" PARENT_SCOPE)
endfunction()

function(kua_apply_wx_build_config target config_file)
    if(NOT TARGET ${target})
        message(FATAL_ERROR "kua_apply_wx_build_config: unknown target '${target}'")
    endif()
    if(NOT EXISTS "${config_file}")
        message(FATAL_ERROR "KUA wxWidgets build metadata not found: ${config_file}")
    endif()

    file(READ "${config_file}" _kua_wx_json)
    string(JSON _schema ERROR_VARIABLE _error GET "${_kua_wx_json}" schema_version)
    if(NOT _error STREQUAL "NOTFOUND" OR NOT _schema EQUAL 1)
        message(FATAL_ERROR "Unsupported or invalid KUA wxWidgets metadata schema in ${config_file}")
    endif()

    foreach(_field IN ITEMS compiler_id compiler_version system processor build_type)
        string(JSON _actual ERROR_VARIABLE _error GET "${_kua_wx_json}" toolchain ${_field})
        if(NOT _error STREQUAL "NOTFOUND")
            message(FATAL_ERROR "wx metadata is missing toolchain.${_field}: ${_error}")
        endif()
        if(_field STREQUAL "compiler_id" AND NOT _actual STREQUAL CMAKE_CXX_COMPILER_ID)
            message(FATAL_ERROR
                "wxWidgets compiler mismatch: metadata uses ${_actual}, target uses ${CMAKE_CXX_COMPILER_ID}")
        elseif(_field STREQUAL "compiler_version" AND NOT _actual VERSION_EQUAL CMAKE_CXX_COMPILER_VERSION)
            message(FATAL_ERROR
                "wxWidgets compiler version mismatch: metadata uses ${_actual}, target uses ${CMAKE_CXX_COMPILER_VERSION}")
        elseif(_field STREQUAL "system" AND NOT _actual STREQUAL CMAKE_SYSTEM_NAME)
            message(FATAL_ERROR
                "wxWidgets platform mismatch: metadata uses ${_actual}, target uses ${CMAKE_SYSTEM_NAME}")
        elseif(_field STREQUAL "processor")
            _kua_normalize_arch(_metadata_arch "${_actual}")
            _kua_normalize_arch(_target_arch "${CMAKE_SYSTEM_PROCESSOR}")
            if(NOT _metadata_arch STREQUAL _target_arch)
                message(FATAL_ERROR
                    "wxWidgets architecture mismatch: metadata uses ${_actual}, target uses ${CMAKE_SYSTEM_PROCESSOR}")
            endif()
        elseif(_field STREQUAL "build_type" AND NOT _actual STREQUAL CMAKE_BUILD_TYPE)
            message(FATAL_ERROR
                "wxWidgets build mode mismatch: metadata uses ${_actual}, target uses ${CMAKE_BUILD_TYPE}")
        endif()
    endforeach()

    string(JSON _metadata_compiler ERROR_VARIABLE _error GET "${_kua_wx_json}" toolchain compiler)
    if(NOT _error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "wx metadata is missing toolchain.compiler")
    endif()
    get_filename_component(_metadata_compiler_real "${_metadata_compiler}" REALPATH)
    get_filename_component(_target_compiler_real "${CMAKE_CXX_COMPILER}" REALPATH)
    if(NOT _metadata_compiler_real STREQUAL _target_compiler_real)
        message(FATAL_ERROR
            "wxWidgets compiler path mismatch: metadata uses ${_metadata_compiler_real}, target uses ${_target_compiler_real}")
    endif()

    if(CMAKE_CXX_COMPILER_TARGET)
        string(JSON _metadata_target ERROR_VARIABLE _error GET "${_kua_wx_json}" toolchain compiler_target)
        if(NOT _error STREQUAL "NOTFOUND")
            message(FATAL_ERROR "wx metadata is missing toolchain.compiler_target")
        endif()
        if(NOT _metadata_target STREQUAL CMAKE_CXX_COMPILER_TARGET)
            message(FATAL_ERROR
                "wxWidgets compiler target mismatch: metadata uses ${_metadata_target}, target uses ${CMAKE_CXX_COMPILER_TARGET}")
        endif()
    endif()

    string(JSON _wx_version ERROR_VARIABLE _error GET "${_kua_wx_json}" wxwidgets version)
    if(NOT _error STREQUAL "NOTFOUND" OR NOT _wx_version MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)")
        message(FATAL_ERROR "Invalid wxWidgets version in ${config_file}: ${_wx_version}")
    endif()
    set(_wx_major "${CMAKE_MATCH_1}")
    set(_wx_minor "${CMAKE_MATCH_2}")
    set(_wx_release "${CMAKE_MATCH_3}")
    string(JSON _wx_port ERROR_VARIABLE _error GET "${_kua_wx_json}" wxwidgets port)
    if(NOT _error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "wx metadata is missing wxwidgets.port")
    endif()
    string(JSON _wx_unicode ERROR_VARIABLE _error GET "${_kua_wx_json}" wxwidgets unicode)
    if(NOT _error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "wx metadata is missing wxwidgets.unicode")
    endif()
    string(JSON _wx_debug ERROR_VARIABLE _error GET "${_kua_wx_json}" wxwidgets debug)
    if(NOT _error STREQUAL "NOTFOUND")
        message(FATAL_ERROR "wx metadata is missing wxwidgets.debug")
    endif()
    if(_wx_debug AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(FATAL_ERROR "Debug wxWidgets cannot be used with a non-Debug extension build")
    elseif(NOT _wx_debug AND CMAKE_BUILD_TYPE STREQUAL "Debug")
        message(FATAL_ERROR "A Debug extension build requires KiCad's Debug wxWidgets runtime")
    endif()
    string(JSON _wx_shared ERROR_VARIABLE _error GET "${_kua_wx_json}" wxwidgets shared)
    if(NOT _error STREQUAL "NOTFOUND" OR NOT _wx_shared)
        message(FATAL_ERROR "KUA extensions must reuse KiCad's shared wxWidgets runtime; static wxWidgets is unsupported")
    endif()

    _kua_json_array(_wx_includes "${_kua_wx_json}" wxwidgets include_dirs)
    _kua_json_array(_wx_definitions "${_kua_wx_json}" wxwidgets compile_definitions)
    _kua_json_array(_wx_compile_options "${_kua_wx_json}" wxwidgets compile_options)
    _kua_json_array(_wx_library_dirs "${_kua_wx_json}" wxwidgets library_dirs)
    _kua_json_array(_wx_libraries "${_kua_wx_json}" wxwidgets libraries)
    _kua_json_array(_wx_link_options "${_kua_wx_json}" wxwidgets link_options)
    _kua_json_array(_abi_definitions "${_kua_wx_json}" toolchain runtime_abi_definitions)
    _kua_json_array(_abi_options "${_kua_wx_json}" toolchain runtime_abi_options)

    foreach(_directory IN LISTS _wx_includes _wx_library_dirs)
        if(NOT IS_DIRECTORY "${_directory}")
            message(FATAL_ERROR "wxWidgets metadata references a missing directory: ${_directory}")
        endif()
    endforeach()
    if(NOT _wx_includes OR NOT _wx_libraries)
        message(FATAL_ERROR "wxWidgets metadata must contain include directories and libraries")
    endif()

    set(_definitions ${_wx_definitions} ${_abi_definitions}
        "KUA_EXPECTED_WX_MAJOR=${_wx_major}"
        "KUA_EXPECTED_WX_MINOR=${_wx_minor}"
        "KUA_EXPECTED_WX_RELEASE=${_wx_release}")
    if(_wx_unicode)
        list(APPEND _definitions KUA_EXPECTED_WX_UNICODE=1)
    else()
        list(APPEND _definitions KUA_EXPECTED_WX_UNICODE=0)
    endif()

    if(_wx_port MATCHES "^gtk")
        list(APPEND _definitions KUA_EXPECTED_WX_PORT_GTK=1)
    elseif(_wx_port STREQUAL "msw")
        list(APPEND _definitions KUA_EXPECTED_WX_PORT_MSW=1)
    elseif(_wx_port MATCHES "^osx")
        list(APPEND _definitions KUA_EXPECTED_WX_PORT_OSX=1)
    else()
        message(FATAL_ERROR "Unsupported wxWidgets port in metadata: ${_wx_port}")
    endif()

    target_include_directories(${target} SYSTEM PRIVATE ${_wx_includes})
    target_compile_definitions(${target} PRIVATE ${_definitions})
    target_compile_options(${target} PRIVATE ${_wx_compile_options} ${_abi_options})
    if(_wx_library_dirs)
        target_link_directories(${target} PRIVATE ${_wx_library_dirs})
    endif()
    target_link_libraries(${target} PRIVATE ${_wx_libraries})
    if(_wx_link_options)
        target_link_options(${target} PRIVATE ${_wx_link_options})
    endif()

    message(STATUS
        "KUA ${target}: using wxWidgets ${_wx_version} (${_wx_port}), "
        "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
endfunction()

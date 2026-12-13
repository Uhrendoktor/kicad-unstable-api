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
        COMMAND "${CMAKE_COMMAND}" -E env "PYTHONPATH=${_kua_root}"
                "${Python3_EXECUTABLE}" -m kicad_unstable_api.manifest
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

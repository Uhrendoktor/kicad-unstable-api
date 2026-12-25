cmake_minimum_required(VERSION 3.20)

project(kua_wx_metadata_probe LANGUAGES CXX)

if(NOT WIN32 AND NOT KUA_WX_TEST_ALLOW_NON_WINDOWS)
    message(FATAL_ERROR "The native wxWidgets metadata probe is only for the Windows/MSVC FindwxWidgets path.")
endif()

if(NOT KUA_KICAD_CMAKE_MODULE_PATH OR NOT EXISTS "${KUA_KICAD_CMAKE_MODULE_PATH}/FindwxWidgets.cmake")
    message(FATAL_ERROR "KUA_KICAD_CMAKE_MODULE_PATH must point to the pinned KiCad cmake directory.")
endif()
if(NOT KUA_WX_METADATA_OUTPUT)
    message(FATAL_ERROR "KUA_WX_METADATA_OUTPUT is required.")
endif()
if(NOT KUA_WX_COMPONENTS)
    message(FATAL_ERROR "KUA_WX_COMPONENTS is required.")
endif()

list(PREPEND CMAKE_MODULE_PATH "${KUA_KICAD_CMAKE_MODULE_PATH}")
find_package(wxWidgets MODULE REQUIRED COMPONENTS ${KUA_WX_COMPONENTS})

if(NOT wxWidgets_INCLUDE_DIRS OR NOT wxWidgets_LIBRARIES OR NOT wxWidgets_VERSION_STRING)
    message(FATAL_ERROR "KiCad FindwxWidgets returned incomplete configuration metadata.")
endif()

function(kua_json_escape output value)
    string(REPLACE "\\" "\\\\" _value "${value}")
    string(REPLACE "\"" "\\\"" _value "${_value}")
    string(REPLACE "\r" "\\r" _value "${_value}")
    string(REPLACE "\n" "\\n" _value "${_value}")
    set(${output} "${_value}" PARENT_SCOPE)
endfunction()

function(kua_json_array output)
    set(_json "[")
    set(_separator "")
    foreach(_value IN LISTS ARGN)
        kua_json_escape(_escaped "${_value}")
        string(APPEND _json "${_separator}\"${_escaped}\"")
        set(_separator ",")
    endforeach()
    string(APPEND _json "]")
    set(${output} "${_json}" PARENT_SCOPE)
endfunction()

# Resolve imported CMake targets to concrete link inputs. The output metadata
# is consumed by a separate KUA project, so target names local to this probe
# cannot be carried across the project boundary.
set(_resolved_libraries)
foreach(_library IN LISTS wxWidgets_LIBRARIES)
    if(_library STREQUAL "debug" OR _library STREQUAL "optimized" OR _library STREQUAL "general")
        list(APPEND _resolved_libraries "${_library}")
    elseif(TARGET "${_library}")
        get_target_property(_is_imported "${_library}" IMPORTED)
        if(NOT _is_imported)
            message(FATAL_ERROR "wxWidgets link dependency '${_library}' is a non-imported target and cannot be exported.")
        endif()

        string(TOUPPER "${CMAKE_BUILD_TYPE}" _build_config)
        set(_resolved_location "")

        # Respect imported-target configuration remapping (for example
        # Release -> RelWithDebInfo) before falling back to standard configs.
        get_target_property(_mapped_configs "${_library}" "MAP_IMPORTED_CONFIG_${_build_config}")
        if(_mapped_configs AND NOT _mapped_configs MATCHES "-NOTFOUND$")
            set(_config_candidates ${_mapped_configs})
        else()
            set(_config_candidates "${_build_config}")
            get_target_property(_available_configs "${_library}" IMPORTED_CONFIGURATIONS)
            if(_available_configs AND NOT _available_configs MATCHES "-NOTFOUND$")
                list(APPEND _config_candidates ${_available_configs})
            endif()
            list(APPEND _config_candidates NOCONFIG)
        endif()
        list(REMOVE_DUPLICATES _config_candidates)

        foreach(_config IN LISTS _config_candidates)
            string(TOUPPER "${_config}" _config_upper)
            foreach(_property IN ITEMS
                    "IMPORTED_IMPLIB_${_config_upper}"
                    "IMPORTED_LOCATION_${_config_upper}")
                get_target_property(_candidate "${_library}" "${_property}")
                if(_candidate AND NOT _candidate MATCHES "-NOTFOUND$")
                    set(_resolved_location "${_candidate}")
                    break()
                endif()
            endforeach()
            if(_resolved_location)
                break()
            endif()
        endforeach()

        if(NOT _resolved_location)
            foreach(_property IN ITEMS "IMPORTED_IMPLIB" "IMPORTED_LOCATION")
                get_target_property(_candidate "${_library}" "${_property}")
                if(_candidate AND NOT _candidate MATCHES "-NOTFOUND$")
                    set(_resolved_location "${_candidate}")
                    break()
                endif()
            endforeach()
        endif()

        if(NOT _resolved_location)
            message(FATAL_ERROR "Could not resolve imported wxWidgets dependency '${_library}' to an import library or location.")
        endif()
        list(APPEND _resolved_libraries "${_resolved_location}")
    else()
        list(APPEND _resolved_libraries "${_library}")
    endif()
endforeach()

set(_configuration "${wxWidgets_CONFIGURATION}")
if(NOT _configuration)
    message(FATAL_ERROR "KiCad FindwxWidgets did not report wxWidgets_CONFIGURATION.")
endif()

if(_configuration MATCHES "^msw")
    set(_port "msw")
elseif(_configuration MATCHES "^gtk")
    set(_port "gtk")
elseif(_configuration MATCHES "^osx")
    set(_port "osx")
else()
    message(FATAL_ERROR "Unsupported wxWidgets configuration '${_configuration}'.")
endif()

set(_unicode false)
if(_configuration MATCHES "u(d)?$")
    set(_unicode true)
endif()

set(_debug false)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(_debug true)
endif()

# KiCad's finder normally signals shared wx through WXUSINGDLL or a *_dll
# library directory. Its vcpkg branch intentionally uses the generic lib path.
# Recognize only the standard dynamic Windows triplets; static or custom
# triplets remain false unless the finder provides an independent positive signal.
set(_shared false)
if("WXUSINGDLL" IN_LIST wxWidgets_DEFINITIONS)
    set(_shared true)
elseif(DEFINED WX_LIB_DIR AND WX_LIB_DIR MATCHES "[dD][lL][lL]")
    set(_shared true)
elseif(VCPKG_TOOLCHAIN)
    if(VCPKG_TARGET_TRIPLET MATCHES "^(x64|x86|arm64|arm64ec)-windows$")
        set(_shared true)
    endif()
endif()

set(_definitions ${wxWidgets_DEFINITIONS})
if(_debug AND wxWidgets_DEFINITIONS_DEBUG)
    list(APPEND _definitions ${wxWidgets_DEFINITIONS_DEBUG})
endif()
list(REMOVE_DUPLICATES _definitions)

set(_compile_options)
if(wxWidgets_CXX_FLAGS)
    separate_arguments(_compile_options WINDOWS_COMMAND "${wxWidgets_CXX_FLAGS}")
endif()

set(_link_options)
if(wxWidgets_LINK_FLAGS)
    separate_arguments(_link_options WINDOWS_COMMAND "${wxWidgets_LINK_FLAGS}")
endif()

kua_json_escape(_version_json "${wxWidgets_VERSION_STRING}")
kua_json_escape(_configuration_json "${_configuration}")
kua_json_escape(_port_json "${_port}")
kua_json_escape(_raw_cxxflags_json "${wxWidgets_CXX_FLAGS}")
list(JOIN _resolved_libraries ";" _raw_link_flags)
kua_json_escape(_raw_link_flags_json "${_raw_link_flags}")
kua_json_array(_components_json ${KUA_WX_COMPONENTS})
kua_json_array(_includes_json ${wxWidgets_INCLUDE_DIRS})
kua_json_array(_definitions_json ${_definitions})
kua_json_array(_compile_options_json ${_compile_options})
kua_json_array(_library_dirs_json ${wxWidgets_LIBRARY_DIRS})
kua_json_array(_libraries_json ${_resolved_libraries})
kua_json_array(_link_options_json ${_link_options})

string(CONCAT _metadata
    "{\n"
    "  \"version\": \"${_version_json}\",\n"
    "  \"configuration\": \"${_configuration_json}\",\n"
    "  \"port\": \"${_port_json}\",\n"
    "  \"unicode\": ${_unicode},\n"
    "  \"debug\": ${_debug},\n"
    "  \"shared\": ${_shared},\n"
    "  \"components\": ${_components_json},\n"
    "  \"include_dirs\": ${_includes_json},\n"
    "  \"compile_definitions\": ${_definitions_json},\n"
    "  \"compile_options\": ${_compile_options_json},\n"
    "  \"library_dirs\": ${_library_dirs_json},\n"
    "  \"libraries\": ${_libraries_json},\n"
    "  \"link_options\": ${_link_options_json},\n"
    "  \"raw_cxxflags\": \"${_raw_cxxflags_json}\",\n"
    "  \"raw_link_flags\": \"${_raw_link_flags_json}\"\n"
    "}\n")

file(WRITE "${KUA_WX_METADATA_OUTPUT}" "${_metadata}")
message(STATUS "Exported wxWidgets ${wxWidgets_VERSION_STRING} (${_configuration}) using KiCad's Windows CMake finder.")

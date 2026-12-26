cmake_minimum_required(VERSION 3.20)
project(kua_wx_build_config_consumer LANGUAGES CXX)

include(CTest)
include("${KUA_SOURCE_ROOT}/cmake/KuaExtension.cmake")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(_wx_root "${CMAKE_CURRENT_BINARY_DIR}/fake-wx")
set(_wx_include "${CMAKE_CURRENT_SOURCE_DIR}/wx/include")
set(_wx_lib "${_wx_root}/lib")
file(MAKE_DIRECTORY "${_wx_include}" "${_wx_lib}")

file(WRITE "${_wx_include}/kua_wx_metadata_probe.hpp" [=[
#pragma once
int kua_wx_metadata_runtime_value();
]=])
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/runtime.cpp" [=[
int kua_wx_metadata_runtime_value()
{
    return 17;
}
]=])
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/probe.cpp" [=[
#include <kua_wx_metadata_probe.hpp>

#ifndef KUA_WX_METADATA_SHARED
#error "wxWidgets metadata compile definitions were not applied"
#endif

#ifndef KUA_WX_RUNTIME_ABI
#error "KiCad runtime ABI compile definitions were not applied"
#endif

int main()
{
    return kua_wx_metadata_runtime_value() == 17 ? 0 : 1;
}
]=])

add_library(kua_fake_wx_archive STATIC "${CMAKE_CURRENT_BINARY_DIR}/runtime.cpp")
set_target_properties(kua_fake_wx_archive PROPERTIES
    OUTPUT_NAME "kua_wx_metadata_runtime"
    ARCHIVE_OUTPUT_DIRECTORY "$<1:${_wx_lib}>"
    LIBRARY_OUTPUT_DIRECTORY "$<1:${_wx_lib}>"
    RUNTIME_OUTPUT_DIRECTORY "$<1:${_wx_lib}>")

add_executable(kua_wx_metadata_probe "${CMAKE_CURRENT_BINARY_DIR}/probe.cpp")
add_dependencies(kua_wx_metadata_probe kua_fake_wx_archive)

if(MSVC)
    set(_wx_port "msw")
    set(_expected_wx_compile_options "/W3")
    set(_expected_runtime_abi_options "/EHsc")
    set(_expected_wx_link_options "/WX")
    set(_compile_options_json "[\"/W3\"]")
    set(_abi_options_json "[\"/EHsc\"]")
    set(_link_options_json "[\"/WX\"]")
elseif(APPLE)
    set(_wx_port "osx_cocoa")
    set(_expected_wx_compile_options "-Wall")
    set(_expected_runtime_abi_options "-fno-exceptions")
    set(_expected_wx_link_options "-Wl,-undefined,error")
    set(_compile_options_json "[\"-Wall\"]")
    set(_abi_options_json "[\"-fno-exceptions\"]")
    set(_link_options_json "[\"-Wl,-undefined,error\"]")
else()
    set(_wx_port "gtk3")
    set(_expected_wx_compile_options "-Wall")
    set(_expected_runtime_abi_options "-fno-exceptions")
    set(_expected_wx_link_options "-Wl,--no-undefined")
    set(_compile_options_json "[\"-Wall\"]")
    set(_abi_options_json "[\"-fno-exceptions\"]")
    set(_link_options_json "[\"-Wl,--no-undefined\"]")
endif()

file(TO_CMAKE_PATH "${CMAKE_CXX_COMPILER}" _compiler_json)
file(TO_CMAKE_PATH "${_wx_include}" _include_json_path)
file(TO_CMAKE_PATH "${_wx_lib}" _library_json_path)

set(_schema_version 1)
set(_compiler_id "${CMAKE_CXX_COMPILER_ID}")
set(_compiler_path "${_compiler_json}")
set(_metadata_system "${CMAKE_SYSTEM_NAME}")
set(_metadata_processor "${CMAKE_SYSTEM_PROCESSOR}")
set(_metadata_build_type "${CMAKE_BUILD_TYPE}")
set(_metadata_shared true)
set(_metadata_port "${_wx_port}")
set(_metadata_include_dirs "[\"${_include_json_path}\"]")
set(_metadata_libraries "[\"kua_wx_metadata_runtime\"]")

if(KUA_WX_TEST_FAILURE STREQUAL "schema")
    set(_schema_version 99)
elseif(KUA_WX_TEST_FAILURE STREQUAL "compiler_id")
    set(_compiler_id "KUA_INVALID_COMPILER_ID")
elseif(KUA_WX_TEST_FAILURE STREQUAL "compiler_path")
    set(_compiler_path "${_compiler_json}.not-the-active-compiler")
elseif(KUA_WX_TEST_FAILURE STREQUAL "system")
    set(_metadata_system "KUA_INVALID_SYSTEM")
elseif(KUA_WX_TEST_FAILURE STREQUAL "processor")
    set(_metadata_processor "mips64")
elseif(KUA_WX_TEST_FAILURE STREQUAL "port")
    set(_metadata_port "unsupported-port")
elseif(KUA_WX_TEST_FAILURE STREQUAL "static")
    set(_metadata_shared false)
elseif(KUA_WX_TEST_FAILURE STREQUAL "missing_include")
    set(_metadata_include_dirs "[\"${_wx_root}/missing-include\"]")
elseif(KUA_WX_TEST_FAILURE STREQUAL "no_include_dirs")
    set(_metadata_include_dirs "[]")
elseif(KUA_WX_TEST_FAILURE STREQUAL "no_libraries")
    set(_metadata_libraries "[]")
endif()

set(_metadata_template [=[
{
  "schema_version": @_schema_version@,
  "toolchain": {
    "compiler_id": "@_compiler_id@",
    "compiler_version": "@CMAKE_CXX_COMPILER_VERSION@",
    "system": "@_metadata_system@",
    "processor": "@_metadata_processor@",
    "build_type": "@_metadata_build_type@",
    "compiler": "@_compiler_path@",
    "compiler_target": "@CMAKE_CXX_COMPILER_TARGET@",
    "runtime_abi_definitions": ["KUA_WX_RUNTIME_ABI=17"],
    "runtime_abi_options": @_abi_options_json@
  },
  "wxwidgets": {
    "version": "3.4.0",
    "port": "@_metadata_port@",
    "debug": false,
    "shared": @_metadata_shared@,
    "include_dirs": @_metadata_include_dirs@,
    "compile_definitions": ["KUA_WX_METADATA_SHARED=1"],
    "compile_options": @_compile_options_json@,
    "library_dirs": ["@_library_json_path@"],
    "libraries": @_metadata_libraries@,
    "link_options": @_link_options_json@
  }
}
]=])
string(CONFIGURE "${_metadata_template}" _metadata_json @ONLY)
set(_metadata_file "${CMAKE_CURRENT_BINARY_DIR}/kua-wx-build-config.json")
file(WRITE "${_metadata_file}" "${_metadata_json}")

kua_apply_wx_build_config(kua_wx_metadata_probe "${_metadata_file}")

# A successful link alone would not prove the metadata option lists were applied.
# Inspect the target properties so missing compile/ABI/link option forwarding fails.
get_target_property(_applied_compile_options kua_wx_metadata_probe COMPILE_OPTIONS)
foreach(_expected_option IN LISTS _expected_wx_compile_options _expected_runtime_abi_options)
    if(NOT "${_expected_option}" IN_LIST _applied_compile_options)
        message(FATAL_ERROR "wx metadata compile/ABI option was not applied: ${_expected_option}")
    endif()
endforeach()

get_target_property(_applied_link_options kua_wx_metadata_probe LINK_OPTIONS)
foreach(_expected_option IN LISTS _expected_wx_link_options)
    if(NOT "${_expected_option}" IN_LIST _applied_link_options)
        message(FATAL_ERROR "wx metadata link option was not applied: ${_expected_option}")
    endif()
endforeach()

if(BUILD_TESTING)
    add_test(NAME kua_wx_metadata_consumer COMMAND kua_wx_metadata_probe)
endif()

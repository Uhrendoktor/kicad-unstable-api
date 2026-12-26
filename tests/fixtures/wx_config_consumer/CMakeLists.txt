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
elseif(APPLE)
    set(_wx_port "osx_cocoa")
    set(_expected_wx_compile_options "-Wall")
    set(_expected_runtime_abi_options "-fno-exceptions")
    set(_expected_wx_link_options "-Wl,-undefined,error")
else()
    set(_wx_port "gtk3")
    set(_expected_wx_compile_options "-Wall")
    set(_expected_runtime_abi_options "-fno-exceptions")
    set(_expected_wx_link_options "-Wl,--no-undefined")
endif()


# Expose CMake's compiler/toolchain and fixture inputs as ordinary cache
# entries. The Python test uses json.dumps to create the metadata fixture.
set(KUA_TEST_COMPILER_ID "${CMAKE_CXX_COMPILER_ID}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_COMPILER_VERSION "${CMAKE_CXX_COMPILER_VERSION}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_SYSTEM "${CMAKE_SYSTEM_NAME}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_PROCESSOR "${CMAKE_SYSTEM_PROCESSOR}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_BUILD_TYPE "${CMAKE_BUILD_TYPE}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_COMPILER "${CMAKE_CXX_COMPILER}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_COMPILER_TARGET "${CMAKE_CXX_COMPILER_TARGET}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_WX_PORT "${_wx_port}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_WX_INCLUDE_DIR "${_wx_include}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_WX_LIBRARY_DIR "${_wx_lib}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_WX_COMPILE_OPTIONS "${_expected_wx_compile_options}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_RUNTIME_ABI_OPTIONS "${_expected_runtime_abi_options}" CACHE INTERNAL "" FORCE)
set(KUA_TEST_WX_LINK_OPTIONS "${_expected_wx_link_options}" CACHE INTERNAL "" FORCE)

# The first configure pass discovers the active toolchain. Python writes the
# metadata fixture using the standard JSON library, then reruns CMake with it.
if(NOT KUA_WX_METADATA_FILE)
    message(STATUS "Exported consumer fixture inputs to CMake cache; awaiting JSON metadata.")
    return()
endif()
if(NOT EXISTS "${KUA_WX_METADATA_FILE}")
    message(FATAL_ERROR "KUA_WX_METADATA_FILE does not exist: ${KUA_WX_METADATA_FILE}")
endif()

kua_apply_wx_build_config(kua_wx_metadata_probe "${KUA_WX_METADATA_FILE}")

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

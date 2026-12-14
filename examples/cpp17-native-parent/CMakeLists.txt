cmake_minimum_required(VERSION 3.20)

project(kua_cpp17_native_parent LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR
        "This feasibility example is currently validated only on Linux with the pinned KiCad build.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(wxWidgets REQUIRED COMPONENTS core base)
include(${wxWidgets_USE_FILE})

include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/KuaExtension.cmake)

kua_add_extension(kua_cpp17_native_parent
    MANIFEST "${CMAKE_CURRENT_LIST_DIR}/kua-plugin.toml"
    SOURCES native_parent.cpp
    OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/native/extensions")

target_compile_features(kua_cpp17_native_parent PRIVATE cxx_std_17)
target_compile_options(kua_cpp17_native_parent PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(kua_cpp17_native_parent PRIVATE ${wxWidgets_LIBRARIES})

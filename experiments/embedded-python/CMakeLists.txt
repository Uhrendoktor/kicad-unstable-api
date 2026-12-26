cmake_minimum_required(VERSION 3.20)
project(kua_embedded_python_runtime_experiment LANGUAGES CXX)

include(CTest)
include(FetchContent)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Embed)

set(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
include("${KUA_SOURCE_ROOT}/cmake/KuaPythonExtensions.cmake")
kua_require_python_extension_build()

# Build the existing C++ KUA examples as dual-entry-point modules. These are
# not new test-only plugins: the exact binaries export KUA_GetExtension for the
# native loader and a pybind11 PyInit_* entry point for their own interpreter.
set(KUA_WX_BUILD_CONFIG "" CACHE FILEPATH
    "Machine-local wxWidgets build metadata exported from the matching KiCad build")
if(NOT KUA_WX_BUILD_CONFIG OR NOT EXISTS "${KUA_WX_BUILD_CONFIG}")
    message(FATAL_ERROR
        "The existing KUA C++ example plugins require -DKUA_WX_BUILD_CONFIG=<matching KiCad wx metadata JSON>")
endif()

add_subdirectory(
    "${KUA_SOURCE_ROOT}/examples/cpp"
    "${CMAKE_CURRENT_BINARY_DIR}/example-plugins"
)

find_package(Threads REQUIRED)

add_executable(kua_subinterpreter_probe
    src/subinterpreter_probe.cpp
    src/plugin_runtime.cpp
    "${KUA_SOURCE_ROOT}/src/module_loader.cpp"
)
target_include_directories(kua_subinterpreter_probe PRIVATE
    "${KUA_SOURCE_ROOT}/src"
    include
)
target_link_libraries(kua_subinterpreter_probe
    PRIVATE
        pybind11::embed
        Threads::Threads
)
target_compile_features(kua_subinterpreter_probe PRIVATE cxx_std_17)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    KUA_WX_PLUGIN_PATH="$<TARGET_FILE:kua_cpp_wxwidgets_example>"
    KUA_SELECTION_PLUGIN_PATH="$<TARGET_FILE:kua_cpp_selection_window_api>"
)
add_dependencies(kua_subinterpreter_probe
    kua_cpp_wxwidgets_example
    kua_cpp_selection_window_api
)

if(CMAKE_DL_LIBS)
    target_link_libraries(kua_subinterpreter_probe PRIVATE ${CMAKE_DL_LIBS})
endif()

if(MSVC)
    target_compile_options(kua_subinterpreter_probe PRIVATE /W4 /permissive-)
else()
    target_compile_options(kua_subinterpreter_probe PRIVATE -Wall -Wextra -Wpedantic)
endif()

message(STATUS "KUA CPython experiment: Python ${Python3_VERSION}")
message(STATUS "KUA CPython experiment: pinned pybind11 3.1.0")
message(STATUS "KUA CPython experiment: existing C++ KUA examples are import fixtures")

if(BUILD_TESTING)
    add_test(
        NAME kua_embedded_python_subinterpreters
        COMMAND kua_subinterpreter_probe
    )
    set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)
endif()

cmake_minimum_required(VERSION 3.20)
project(kua_embedded_python_runtime_experiment LANGUAGES CXX)

include(CTest)
include(FetchContent)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Embed)

# pybind11 3.1.0 contains the subinterpreter_thread_state RAII API.
# Prefer an exact installed package, otherwise fetch the pinned release.
# Set FETCHCONTENT_SOURCE_DIR_PYBIND11 to use a pre-populated source checkout.
set(PYBIND11_FINDPYTHON ON CACHE BOOL "Use CMake FindPython for pybind11" FORCE)
find_package(pybind11 3.1.0 EXACT CONFIG QUIET)
if(NOT pybind11_FOUND)
    FetchContent_Declare(
        pybind11
        GIT_REPOSITORY https://github.com/pybind/pybind11.git
        GIT_TAG v3.1.0
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(pybind11)
endif()

find_package(Threads REQUIRED)

add_executable(kua_subinterpreter_probe
    src/subinterpreter_probe.cpp
)
target_link_libraries(kua_subinterpreter_probe
    PRIVATE
        pybind11::embed
        Threads::Threads
)
target_compile_features(kua_subinterpreter_probe PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(kua_subinterpreter_probe PRIVATE /W4 /permissive-)
else()
    target_compile_options(kua_subinterpreter_probe PRIVATE -Wall -Wextra -Wpedantic)
endif()

message(STATUS "KUA CPython experiment: Python ${Python3_VERSION}")
message(STATUS "KUA CPython experiment: pinned pybind11 3.1.0")

if(BUILD_TESTING)
    add_test(
        NAME kua_embedded_python_subinterpreters
        COMMAND kua_subinterpreter_probe
    )
    set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 30)
endif()

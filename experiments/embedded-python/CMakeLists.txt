cmake_minimum_required(VERSION 3.20)
project(kua_embedded_python_runtime_experiment LANGUAGES C CXX)

include(CTest)
include(FetchContent)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter Development.Embed)

# One generated binding path: documented C++ declarations produce both the
# pybind11 registration code and the matching Python stub before compilation.
set(KUA_PYTHON_SDK_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/tools/generate_python_sdk.py")
set(KUA_PYTHON_SDK_HEADER "${CMAKE_CURRENT_LIST_DIR}/include/kua_python_sdk.hpp")
set(KUA_PYTHON_SDK_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(KUA_PYTHON_SDK_GENERATED_HEADER "${KUA_PYTHON_SDK_GENERATED_DIR}/kua_python_sdk_bindings.generated.hpp")
set(KUA_PYTHON_SDK_GENERATED_STUB "${KUA_PYTHON_SDK_GENERATED_DIR}/kua.pyi")
set(KUA_PYTHON_SDK_GENERATED_REFERENCE "${KUA_PYTHON_SDK_GENERATED_DIR}/kua-api.md")
add_custom_command(
    OUTPUT
        "${KUA_PYTHON_SDK_GENERATED_HEADER}"
        "${KUA_PYTHON_SDK_GENERATED_STUB}"
        "${KUA_PYTHON_SDK_GENERATED_REFERENCE}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${KUA_PYTHON_SDK_GENERATED_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${KUA_PYTHON_SDK_GENERATOR}"
        --header "${KUA_PYTHON_SDK_HEADER}"
        --output-header "${KUA_PYTHON_SDK_GENERATED_HEADER}"
        --output-stub "${KUA_PYTHON_SDK_GENERATED_STUB}"
        --output-reference "${KUA_PYTHON_SDK_GENERATED_REFERENCE}"
    DEPENDS
        "${KUA_PYTHON_SDK_GENERATOR}"
        "${KUA_PYTHON_SDK_HEADER}"
        "${CMAKE_CURRENT_LIST_DIR}/requirements-codegen.txt"
    VERBATIM
)
add_custom_target(kua_python_sdk_codegen
    DEPENDS
        "${KUA_PYTHON_SDK_GENERATED_HEADER}"
        "${KUA_PYTHON_SDK_GENERATED_STUB}"
        "${KUA_PYTHON_SDK_GENERATED_REFERENCE}"
)

set(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
include("${KUA_SOURCE_ROOT}/cmake/KuaExtension.cmake")
include("${KUA_SOURCE_ROOT}/cmake/KuaPythonExtensions.cmake")
kua_require_python_extension_build()
find_package(Threads REQUIRED)

# Reuse two existing KUA C examples as dual-entry-point native/Python modules.
# The C implementation and KUA manifest are unchanged; the small C++ source in
# this experiment adds only the pybind11 PyInit_* entry point and per-interpreter
# test state. The resulting single binary is loaded by the native loader first,
# then imported by CPython in a dedicated subinterpreter.
set(KUA_ACTION_PLUGIN_ROOT "${CMAKE_CURRENT_BINARY_DIR}/plugins/action-inventory")
set(KUA_SHEET_PLUGIN_ROOT "${CMAKE_CURRENT_BINARY_DIR}/plugins/schematic-sheet-paths")
file(MAKE_DIRECTORY "${KUA_ACTION_PLUGIN_ROOT}")
file(MAKE_DIRECTORY "${KUA_SHEET_PLUGIN_ROOT}")
file(MAKE_DIRECTORY "${KUA_ACTION_PLUGIN_ROOT}/native/extensions")
file(MAKE_DIRECTORY "${KUA_SHEET_PLUGIN_ROOT}/native/extensions")
configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/examples/sdk_smoke.py"
    "${KUA_ACTION_PLUGIN_ROOT}/native/extensions/sdk_smoke.py"
    COPYONLY
)
configure_file(
    "${CMAKE_CURRENT_LIST_DIR}/examples/sdk_smoke.py"
    "${KUA_SHEET_PLUGIN_ROOT}/native/extensions/sdk_smoke.py"
    COPYONLY
)

configure_file(
    "${KUA_SOURCE_ROOT}/examples/c/action-inventory/kua-plugin.toml"
    "${KUA_ACTION_PLUGIN_ROOT}/kua-plugin.toml"
    COPYONLY
)
configure_file(
    "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/kua-plugin.toml"
    "${KUA_SHEET_PLUGIN_ROOT}/kua-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_action_inventory
    MANIFEST "${KUA_ACTION_PLUGIN_ROOT}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${KUA_ACTION_PLUGIN_ROOT}/native/extensions"
    SOURCES
        "${KUA_SOURCE_ROOT}/examples/c/action-inventory/action_inventory.c"
        examples/action_inventory_python.cpp
)
target_link_libraries(kua_action_inventory PRIVATE pybind11::module)

kua_add_extension(kua_schematic_sheet_paths
    MANIFEST "${KUA_SHEET_PLUGIN_ROOT}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${KUA_SHEET_PLUGIN_ROOT}/native/extensions"
    SOURCES
        "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/sheet_paths.c"
        examples/sheet_paths_python.cpp
)
target_link_libraries(kua_schematic_sheet_paths PRIVATE pybind11::module)

add_executable(kua_subinterpreter_probe
    src/subinterpreter_probe.cpp
    src/plugin_runtime.cpp
    src/python_sdk_bindings.cpp
    "${KUA_SOURCE_ROOT}/src/module_loader.cpp"
)
target_include_directories(kua_subinterpreter_probe PRIVATE
    "${KUA_SOURCE_ROOT}/src"
    "${KUA_SOURCE_ROOT}/include"
    include
    "${KUA_PYTHON_SDK_GENERATED_DIR}"
)
add_dependencies(kua_subinterpreter_probe kua_python_sdk_codegen)
target_link_libraries(kua_subinterpreter_probe PRIVATE pybind11::embed Threads::Threads)
target_compile_features(kua_subinterpreter_probe PRIVATE cxx_std_17)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory>"
    KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths>"
)
add_dependencies(kua_subinterpreter_probe
    kua_action_inventory
    kua_schematic_sheet_paths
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
message(STATUS "KUA CPython experiment: existing C action-inventory and schematic-sheet-paths examples")

if(BUILD_TESTING)
    add_test(
        NAME kua_embedded_python_subinterpreters
        COMMAND kua_subinterpreter_probe
    )
    set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)
endif()

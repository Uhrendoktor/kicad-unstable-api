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
add_custom_command(
    OUTPUT
        "${KUA_PYTHON_SDK_GENERATED_HEADER}"
        "${KUA_PYTHON_SDK_GENERATED_STUB}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${KUA_PYTHON_SDK_GENERATED_DIR}"
    COMMAND "${Python3_EXECUTABLE}" "${KUA_PYTHON_SDK_GENERATOR}"
        --header "${KUA_PYTHON_SDK_HEADER}"
        --output-header "${KUA_PYTHON_SDK_GENERATED_HEADER}"
        --output-stub "${KUA_PYTHON_SDK_GENERATED_STUB}"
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
)

set(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
include("${KUA_SOURCE_ROOT}/cmake/KuaExtension.cmake")
include("${KUA_SOURCE_ROOT}/cmake/KuaPythonExtensions.cmake")
kua_require_python_extension_build()
find_package(Threads REQUIRED)

add_library(kua_python_runtime OBJECT
    src/plugin_runtime.cpp
    src/python_sdk_bindings.cpp
    "${KUA_SOURCE_ROOT}/src/module_loader.cpp")
set_target_properties(kua_python_runtime PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_include_directories(kua_python_runtime PUBLIC
    "${KUA_SOURCE_ROOT}/src" "${KUA_SOURCE_ROOT}/include" include "${KUA_PYTHON_SDK_GENERATED_DIR}")
add_dependencies(kua_python_runtime kua_python_sdk_codegen)
target_link_libraries(kua_python_runtime PUBLIC pybind11::embed Threads::Threads ${CMAKE_DL_LIBS})
kua_enable_warnings(kua_python_runtime)

add_library(kua_python_host SHARED src/python_host.cpp)
target_link_libraries(kua_python_host PRIVATE kua_python_runtime)
set_target_properties(kua_python_host PROPERTIES PREFIX "" CXX_VISIBILITY_PRESET hidden)
if(KUA_PYTHON_HOST_ONLY)
    return()
endif()

# Reuse two existing KUA C examples as dual-entry-point native/Python modules.
# The C implementation and KUA manifest are unchanged; the small C++ source in
# this experiment adds only the pybind11 PyInit_* entry point and per-interpreter
# test state. The resulting single binary is loaded by the native loader first,
# then imported by CPython in a dedicated subinterpreter.
set(KUA_BLOCKS_SOURCE_DIR "" CACHE PATH "Optional checkout of kicad-blocks for the consumer probe")
set(extra_packages)
if(KUA_BLOCKS_SOURCE_DIR)
    execute_process(COMMAND "${Python3_EXECUTABLE}" -c
        "import pathlib, platformdirs; print(pathlib.Path(platformdirs.__file__).parent)"
        OUTPUT_VARIABLE platformdirs OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    list(APPEND extra_packages PACKAGES "${KUA_BLOCKS_SOURCE_DIR}/plugin/kicad-blocks/kicad_blocks" "${platformdirs}")
endif()

kua_add_python_extension(kua_action_inventory
    MANIFEST "${KUA_SOURCE_ROOT}/examples/c/action-inventory/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/action-inventory/action_inventory.c"
    BINDINGS examples/action_inventory_python.cpp
    ENTRY examples/sdk_smoke.py ${extra_packages})
kua_add_python_extension(kua_schematic_sheet_paths
    MANIFEST "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/sheet_paths.c"
    BINDINGS examples/sheet_paths_python.cpp
    ENTRY examples/sdk_smoke.py)

kua_add_python_extension(kua_block_selection
    MANIFEST examples/blocks/kua-plugin.toml
    BINDINGS examples/blocks/selection.cpp
    ENTRY examples/blocks/blocks.py)

add_executable(kua_subinterpreter_probe src/subinterpreter_probe.cpp)
target_link_libraries(kua_subinterpreter_probe PRIVATE kua_python_runtime)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    $<$<BOOL:${KUA_BLOCKS_SOURCE_DIR}>:KUA_TEST_BLOCKS>
    KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory>"
    KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths>"
    KUA_PYTHON_SDK_STUB_PATH="${KUA_PYTHON_SDK_GENERATED_STUB}"
)
add_dependencies(kua_subinterpreter_probe
    kua_action_inventory
    kua_schematic_sheet_paths
)

kua_enable_warnings(kua_subinterpreter_probe)

# Exercise the exact loader interface in a process with no Python link dependency.
add_executable(kua_bridge_probe src/bridge_probe.cpp "${KUA_SOURCE_ROOT}/src/module_loader.cpp")
target_include_directories(kua_bridge_probe PRIVATE "${KUA_SOURCE_ROOT}/src" "${KUA_SOURCE_ROOT}/include")
target_compile_definitions(kua_bridge_probe PRIVATE KUA_BLOCK_PLUGIN_PATH="$<TARGET_FILE:kua_block_selection>")
target_link_libraries(kua_bridge_probe PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(kua_bridge_probe kua_python_host kua_block_selection)
message(STATUS "KUA CPython experiment: Python ${Python3_VERSION}")
message(STATUS "KUA CPython experiment: pinned pybind11 3.1.0")
message(STATUS "KUA CPython experiment: existing C action-inventory and schematic-sheet-paths examples")

if(BUILD_TESTING)
    add_test(NAME kua_python_native_bridge COMMAND kua_bridge_probe)
    add_test(
        NAME kua_embedded_python_subinterpreters
        COMMAND kua_subinterpreter_probe
    )
    set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)
endif()

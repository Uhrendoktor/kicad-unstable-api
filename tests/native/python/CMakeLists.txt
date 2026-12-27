get_filename_component(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

add_executable(kua_subinterpreter_probe subinterpreter_probe.cpp)
target_link_libraries(kua_subinterpreter_probe PRIVATE kua_python_runtime)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    $<$<BOOL:${KUA_BLOCKS_SOURCE_DIR}>:KUA_TEST_BLOCKS>
    KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory_python>"
    KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths_python>"
    KUA_PYTHON_SDK_STUB_PATH="$<TARGET_PROPERTY:kua_python_runtime,KUA_SDK_STUB>")
add_dependencies(kua_subinterpreter_probe
    kua_action_inventory_python
    kua_schematic_sheet_paths_python)
kua_enable_warnings(kua_subinterpreter_probe)

# This process intentionally has no CPython link dependency. It verifies the
# host attachment ABI and callback lifecycle through KUA's production loader.
add_executable(kua_bridge_probe
    bridge_probe.cpp
    "${KUA_SOURCE_ROOT}/src/module_loader.cpp")
target_include_directories(kua_bridge_probe PRIVATE
    "${KUA_SOURCE_ROOT}/src"
    "${KUA_SOURCE_ROOT}/include")
target_compile_definitions(kua_bridge_probe PRIVATE
    KUA_BLOCK_PLUGIN_PATH="$<TARGET_FILE:kua_block_selection>")
target_link_libraries(kua_bridge_probe PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(kua_bridge_probe kua_block_selection)

add_test(NAME kua_python_native_bridge COMMAND kua_bridge_probe)
add_test(NAME kua_embedded_python_subinterpreters COMMAND kua_subinterpreter_probe)
set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)

# A separate CMake configure detects dependencies on targets from the KUA build.
add_test(NAME kua_python_external_plugin COMMAND "${CMAKE_CTEST_COMMAND}"
    --build-and-test "${KUA_SOURCE_ROOT}/tests/fixtures/python-external-plugin"
                     "${CMAKE_CURRENT_BINARY_DIR}/external-plugin"
    --build-generator "${CMAKE_GENERATOR}" --build-config "$<CONFIG>"
    --build-options "-DKUA_SOURCE_ROOT=${KUA_SOURCE_ROOT}"
                    "-DKUA_PYTHON_HOST_LIBRARY=$<TARGET_FILE:kua_python_host>"
                    "-DPython3_EXECUTABLE=$<TARGET_FILE:Python3::Interpreter>"
                    "-DCMAKE_BUILD_TYPE=$<CONFIG>")
# Exercise locked per-plugin dependency packaging with the exact CPython and
# uv versions selected for this embedded-runtime matrix cell. This includes
# subinterpreter imports and universal/native wheel acceptance policy.
add_test(NAME kua_python_plugin_dependency_archive
    COMMAND Python3::Interpreter "${KUA_SOURCE_ROOT}/tests/test_python_package.py")
set_tests_properties(kua_python_plugin_dependency_archive PROPERTIES
    LABELS "python" TIMEOUT 180)

set_tests_properties(kua_python_native_bridge kua_embedded_python_subinterpreters
    kua_python_external_plugin PROPERTIES LABELS "python")

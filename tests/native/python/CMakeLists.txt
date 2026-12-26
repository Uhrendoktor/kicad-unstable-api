get_filename_component(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)

add_executable(kua_subinterpreter_probe subinterpreter_probe.cpp)
target_link_libraries(kua_subinterpreter_probe PRIVATE kua_python_runtime)
target_compile_definitions(kua_subinterpreter_probe PRIVATE
    $<$<BOOL:${KUA_BLOCKS_SOURCE_DIR}>:KUA_TEST_BLOCKS>
    KUA_ACTION_PLUGIN_PATH="$<TARGET_FILE:kua_action_inventory_python>"
    KUA_SHEET_PLUGIN_PATH="$<TARGET_FILE:kua_schematic_sheet_paths_python>"
    KUA_PYTHON_SDK_STUB_PATH="${KUA_PYTHON_SDK_GENERATED_STUB}")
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

if(BUILD_TESTING)
    add_test(NAME kua_python_native_bridge COMMAND kua_bridge_probe)
    add_test(NAME kua_embedded_python_subinterpreters COMMAND kua_subinterpreter_probe)
    set_tests_properties(kua_embedded_python_subinterpreters PROPERTIES TIMEOUT 60)
endif()

# Mixed C++/Python examples use the same host and SDK targets as the main build.
get_filename_component(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(KUA_BLOCKS_SOURCE_DIR "" CACHE PATH "Optional checkout of kicad-blocks for the consumer probe")
set(_kua_action_packages "dependency-isolation/v1/dependency_probe")
set(_kua_action_project_args)
if(KUA_BLOCKS_SOURCE_DIR)
    list(APPEND _kua_action_packages "${KUA_BLOCKS_SOURCE_DIR}/plugin/kicad-blocks/kicad_blocks")
    list(APPEND _kua_action_project_args PYPROJECT "${KUA_BLOCKS_SOURCE_DIR}/native/pyproject.toml")
endif()

kua_add_python_extension(kua_action_inventory_python
    MANIFEST "${CMAKE_CURRENT_LIST_DIR}/action-inventory/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/action-inventory/action_inventory.c"
    BINDINGS action_inventory_python.cpp
    ENTRY sdk_smoke.py
    PACKAGES ${_kua_action_packages} ${_kua_action_project_args})

kua_add_python_extension(kua_schematic_sheet_paths_python
    MANIFEST "${CMAKE_CURRENT_LIST_DIR}/schematic-sheet-paths/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/sheet_paths.c"
    BINDINGS sheet_paths_python.cpp
    ENTRY sdk_smoke.py
    PACKAGES dependency-isolation/v2/dependency_probe)

kua_add_python_extension(kua_block_selection
    MANIFEST blocks/kua-plugin.toml
    BINDINGS blocks/selection.cpp
    ENTRY blocks/blocks.py
    PLUGIN_PROJECT blocks/pyproject.toml)

add_custom_target(kua_python_examples
    DEPENDS kua_action_inventory_python kua_schematic_sheet_paths_python kua_block_selection)

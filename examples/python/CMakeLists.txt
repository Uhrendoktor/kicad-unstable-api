# Mixed C++/Python examples use the same host and SDK targets as the main build.
get_filename_component(KUA_SOURCE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(KUA_BLOCKS_SOURCE_DIR "" CACHE PATH "Optional checkout of kicad-blocks for the consumer probe")
set(_kua_extra_packages)
if(KUA_BLOCKS_SOURCE_DIR)
    get_target_property(_kua_python Python3::Interpreter IMPORTED_LOCATION)
    execute_process(
        COMMAND "${_kua_python}" -c
            "import pathlib, platformdirs; print(pathlib.Path(platformdirs.__file__).parent)"
        OUTPUT_VARIABLE _kua_platformdirs
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY)
    list(APPEND _kua_extra_packages
        PACKAGES
        "${KUA_BLOCKS_SOURCE_DIR}/plugin/kicad-blocks/kicad_blocks"
        "${_kua_platformdirs}")
endif()

kua_add_python_extension(kua_action_inventory_python
    MANIFEST "${CMAKE_CURRENT_LIST_DIR}/action-inventory/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/action-inventory/action_inventory.c"
    BINDINGS action_inventory_python.cpp
    ENTRY sdk_smoke.py ${_kua_extra_packages})

kua_add_python_extension(kua_schematic_sheet_paths_python
    MANIFEST "${CMAKE_CURRENT_LIST_DIR}/schematic-sheet-paths/kua-plugin.toml"
    SOURCES "${KUA_SOURCE_ROOT}/examples/c/schematic-sheet-paths/sheet_paths.c"
    BINDINGS sheet_paths_python.cpp
    ENTRY sdk_smoke.py)

kua_add_python_extension(kua_block_selection
    MANIFEST blocks/kua-plugin.toml
    BINDINGS blocks/selection.cpp
    ENTRY blocks/blocks.py)

add_custom_target(kua_python_examples
    DEPENDS kua_action_inventory_python kua_schematic_sheet_paths_python kua_block_selection)

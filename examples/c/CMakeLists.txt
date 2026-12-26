cmake_minimum_required(VERSION 3.20)
project(kua_c_capability_example LANGUAGES C)

include(../../cmake/KuaExtension.cmake)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_c_capability_example
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES capability_extension.c
)

add_subdirectory(canvas-candidate-inspector)

add_subdirectory(graphics-overlay-view)

add_subdirectory(selection-framing)

add_subdirectory(menu-popup-replace)

add_subdirectory(selection-identity-inspector)

add_subdirectory(action-inventory)

add_subdirectory(schematic-sheet-paths)

add_subdirectory(project-netclass-inspector)

add_subdirectory(window-hierarchy-inspector)

add_subdirectory(gui-dispatch)

add_subdirectory(window-controls)

add_subdirectory(notebook-pages)

add_subdirectory(sizer-layout)

add_subdirectory(property-grid-profile)

add_subdirectory(aui-pane-profile)

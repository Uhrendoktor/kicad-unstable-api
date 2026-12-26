configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml"
    "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    COPYONLY
)

kua_add_extension(kua_cpp_selection_window_api
    MANIFEST "${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES selection_window_api.cpp
)

target_link_libraries(kua_cpp_selection_window_api PRIVATE pybind11::module)
kua_apply_wx_build_config(kua_cpp_selection_window_api "${KUA_WX_BUILD_CONFIG}")

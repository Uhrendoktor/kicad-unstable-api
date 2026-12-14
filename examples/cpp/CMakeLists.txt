cmake_minimum_required(VERSION 3.20)
project(kua_cpp_wxwidgets_example LANGUAGES CXX)

include(../../cmake/KuaExtension.cmake)

# The caller must point FindwxWidgets at the same wxWidgets build/runtime that
# the target KiCad process already loads. Do not use a system wxWidgets copy
# merely because it is discoverable.
find_package(wxWidgets REQUIRED COMPONENTS core base)
include(\${wxWidgets_USE_FILE})

if(WIN32)
    set(KUA_MODULE_SUFFIX ".dll")
elseif(APPLE)
    set(KUA_MODULE_SUFFIX ".dylib")
else()
    set(KUA_MODULE_SUFFIX ".so")
endif()

configure_file(
    "\${CMAKE_CURRENT_SOURCE_DIR}/kua-plugin.toml.in"
    "\${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    @ONLY
)

kua_add_extension(kua_cpp_wxwidgets_example
    MANIFEST "\${CMAKE_CURRENT_BINARY_DIR}/kua-plugin.toml"
    OUTPUT_DIRECTORY "\${CMAKE_CURRENT_BINARY_DIR}/native/extensions"
    SOURCES wx_panel_extension.cpp
)

target_include_directories(kua_cpp_wxwidgets_example PRIVATE \${wxWidgets_INCLUDE_DIRS})
target_link_libraries(kua_cpp_wxwidgets_example PRIVATE \${wxWidgets_LIBRARIES})

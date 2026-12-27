cmake_minimum_required(VERSION 3.20)
project(kicad_unstable_api VERSION 0.1.2 LANGUAGES C CXX)
include(CTest)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(cmake/KuaExtension.cmake)

# Probe module used by tools/smoke_real_kicad.py. The exact-source KiCad job
# loads it in real editors to exercise the production API implementation.
# The live-editor fixture is split into domain translation units; keep
# runtime callbacks/results in the shared support module and orchestration small.
# This large integration fixture is built explicitly by the exact-source KiCad job;
# ordinary configure/build/test cycles should not compile it as part of the default target.
# [full-editor-validation] Recheck split fixture compile and pinned live editors.
add_library(kua_real_smoke_extension MODULE EXCLUDE_FROM_ALL
    tests/native/test_real_smoke_extension.cpp
    tests/native/real_smoke_test_support.cpp
    tests/native/real_smoke_document_view.cpp
    tests/native/real_smoke_canvas_item_candidate.cpp
    tests/native/real_smoke_selection_mutation.cpp
    tests/native/real_smoke_windows.cpp
    tests/native/real_smoke_aui.cpp
    tests/native/real_smoke_menus.cpp
    tests/native/real_smoke_canvas_input.cpp
    tests/native/real_smoke_property_grid.cpp
    tests/native/real_smoke_modal_properties.cpp)
target_include_directories(kua_real_smoke_extension PRIVATE include)
set_target_properties(kua_real_smoke_extension PROPERTIES
    PREFIX "" OUTPUT_NAME "kua_real_smoke_extension")

option(KUA_SMOKE_WITH_WX "Build the real-editor smoke extension against wxWidgets" OFF)
set(KUA_WX_BUILD_CONFIG "" CACHE FILEPATH "Machine-local wxWidgets build metadata exported from the matching KiCad build")
if(KUA_SMOKE_WITH_WX)
    if(NOT KUA_WX_BUILD_CONFIG OR NOT EXISTS "${KUA_WX_BUILD_CONFIG}")
        message(FATAL_ERROR "KUA_SMOKE_WITH_WX requires -DKUA_WX_BUILD_CONFIG=<matching KiCad wx metadata JSON>")
    endif()

    # Test the C++ SDK without requiring a live KiCad process. The fake resolver
    # verifies lazy wxWindow lookup and stale-handle invalidation.
    add_executable(kua_cpp_sdk_test tests/native/test_kua_cpp_sdk.cpp)
    target_include_directories(kua_cpp_sdk_test PRIVATE include)
    kua_apply_wx_build_config(kua_cpp_sdk_test "${KUA_WX_BUILD_CONFIG}")
    add_test(NAME cpp_sdk_borrowed_window COMMAND kua_cpp_sdk_test)

    # The live smoke fixture inspects document-owned KiCad items and drives the
    # native canvas input path. The exact-source workflow passes the source
    # translation-unit include paths from KiCad's compile_commands.json.
    set(KUA_KICAD_INCLUDE_DIRS "" CACHE STRING
        "Semicolon-separated KiCad include directories for the live smoke fixture")
    if(KUA_KICAD_INCLUDE_DIRS)
        target_include_directories(kua_real_smoke_extension SYSTEM PRIVATE
            ${KUA_KICAD_INCLUDE_DIRS})
    endif()

    # The standalone cross-probe smoke client queries the already-running
    # Eeschema API server before PCB Editor starts. Link against the same pinned
    # KiCad build's KIAPI protobuf and KICOMMON API client implementation.
    set(KUA_KICAD_BUILD_DIR "" CACHE PATH
        "Build directory of the pinned KiCad source used by the real-editor smoke")
    if(KUA_KICAD_BUILD_DIR)
        set(KUA_KIAPI_INCLUDE_DIR "${KUA_KICAD_BUILD_DIR}/api/cpp")
        set(KUA_KICOMMON_LIBRARY "${KUA_KICAD_BUILD_DIR}/common/libkicommon.so")
        set(KUA_KIAPI_LIBRARY "${KUA_KICAD_BUILD_DIR}/api/libkiapi.so")
        foreach(required_path IN ITEMS "${KUA_KIAPI_INCLUDE_DIR}" "${KUA_KICOMMON_LIBRARY}" "${KUA_KIAPI_LIBRARY}")
            if(NOT EXISTS "${required_path}")
                message(FATAL_ERROR "Missing pinned KiCad KIAPI smoke dependency: ${required_path}")
            endif()
        endforeach()

        add_executable(kua_live_schematic_netlist_probe EXCLUDE_FROM_ALL
            tests/native/live_schematic_netlist_probe.cpp)
        target_include_directories(kua_live_schematic_netlist_probe SYSTEM PRIVATE
            include "${KUA_KIAPI_INCLUDE_DIR}" ${KUA_KICAD_INCLUDE_DIRS})
        target_compile_features(kua_live_schematic_netlist_probe PRIVATE cxx_std_20)
        kua_apply_wx_build_config(kua_live_schematic_netlist_probe "${KUA_WX_BUILD_CONFIG}")
        target_link_libraries(kua_live_schematic_netlist_probe PRIVATE
            "${KUA_KICOMMON_LIBRARY}" "${KUA_KIAPI_LIBRARY}")
        set_target_properties(kua_live_schematic_netlist_probe PROPERTIES
            BUILD_RPATH "${KUA_KICAD_BUILD_DIR}/common;${KUA_KICAD_BUILD_DIR}/api")
    endif()

    # The pinned KiCad headers are compiled as C++20 (for example
    # EDA_DRAW_FRAME uses std::ranges and std::set::contains).
    target_compile_features(kua_real_smoke_extension PRIVATE cxx_std_20)
    target_compile_definitions(kua_real_smoke_extension PRIVATE KUA_SMOKE_WITH_WX=1)
    kua_apply_wx_build_config(kua_real_smoke_extension "${KUA_WX_BUILD_CONFIG}")

    # The Linux-only raw GDK event probe needs GTK's public include and link
    # flags; the KiCad compile database does not include gtk/gtk.h directly.
    if(UNIX AND NOT APPLE)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(GTK3 REQUIRED IMPORTED_TARGET gtk+-3.0)
        target_link_libraries(kua_real_smoke_extension PRIVATE PkgConfig::GTK3)
    endif()
endif()

# Compile the production KIFACE forwarding adapter against a narrow test-only
# projection of the KiCad interface. No synthetic KUA HostApi is built here.
add_executable(kua_kiface_adapter_test
    src/kiface_adapter.cpp
    tests/native/test_kiface_adapter.cpp)
target_include_directories(kua_kiface_adapter_test PRIVATE include src tests/native)
target_compile_definitions(kua_kiface_adapter_test PRIVATE KUA_TEST_KIFACE_TYPES)

# Exercise pointer-range overlap validation independently of wxWidgets and KiCad.
# Linux/macOS compile this focused boundary test with AddressSanitizer and UBSan.
add_executable(kua_output_range_overlap_test tests/native/test_output_range_overlap.cpp)
target_include_directories(kua_output_range_overlap_test PRIVATE src)
if((CMAKE_SYSTEM_NAME STREQUAL "Linux" OR APPLE) AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(kua_output_range_overlap_test PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(kua_output_range_overlap_test PRIVATE -fsanitize=address,undefined)
endif()

# Compile the production dynamic-library loader independently of KiCad so
# path resolution, symbol lookup and handle ownership are tested on each OS.
add_library(kua_test_native_module MODULE tests/native/test_native_module.cpp)
set_target_properties(kua_test_native_module PROPERTIES PREFIX "")
add_executable(kua_module_loader_test
    src/module_loader.cpp
    tests/native/test_module_loader.cpp)
target_include_directories(kua_module_loader_test PRIVATE src)
if(CMAKE_DL_LIBS)
    target_link_libraries(kua_module_loader_test PRIVATE ${CMAKE_DL_LIBS})
endif()
add_dependencies(kua_module_loader_test kua_test_native_module)

# Exercise the common no-throw extension callback boundary without requiring KiCad.
add_executable(kua_callback_guard_test tests/native/test_callback_guard.cpp)
target_include_directories(kua_callback_guard_test PRIVATE src)

# Compile the type-safe C++ value wrappers for opaque KUA handles without wxWidgets.
add_executable(kua_typed_handles_test tests/native/test_kua_typed_handles.cpp)
target_include_directories(kua_typed_handles_test PRIVATE include)

# Compile the header-only C++ window capability facade without wxWidgets.
add_executable(kua_window_client_test tests/native/test_kua_window_client.cpp)
target_include_directories(kua_window_client_test PRIVATE include)

# Compile the header-only C++ Core capability facade without wxWidgets.
add_executable(kua_core_client_test tests/native/test_kua_core_client.cpp)
target_include_directories(kua_core_client_test PRIVATE include)

# Compile the header-only C++ menu capability facade without wxWidgets.
add_executable(kua_menu_client_test tests/native/test_kua_menu_client.cpp)
target_include_directories(kua_menu_client_test PRIVATE include)

# Compile the header-only C++ AUI capability facade without wxWidgets.
add_executable(kua_aui_client_test tests/native/test_kua_aui_client.cpp)
target_include_directories(kua_aui_client_test PRIVATE include)

# Compile the header-only C++ Properties/PropertyGrid capability facade.
add_executable(kua_properties_client_test tests/native/test_kua_properties_client.cpp)
target_include_directories(kua_properties_client_test PRIVATE include)

# Compile the narrow C++ client for the existing geometric canvas candidate query.
add_executable(kua_canvas_client_test tests/native/test_kua_canvas_client.cpp)
target_include_directories(kua_canvas_client_test PRIVATE include)

# Compile the header-only C++ GAL Graphics capability facade.
add_executable(kua_graphics_client_test tests/native/test_kua_graphics_client.cpp)
target_include_directories(kua_graphics_client_test PRIVATE include)

# Compile the RAII C++ owner for native GAL canvas pointer/keyboard subscriptions.
find_package(Threads REQUIRED)
add_executable(kua_canvas_input_client_test tests/native/test_kua_canvas_input_client.cpp)
target_include_directories(kua_canvas_input_client_test PRIVATE include)
target_link_libraries(kua_canvas_input_client_test PRIVATE Threads::Threads)
if(KUA_SMOKE_WITH_WX)
    # The exact-source workflow explicitly builds this existing SDK test target.
    # Make the new standalone CTest executable part of that same build so it is
    # present when the workflow runs CTest with the wxWidgets configuration.
    add_dependencies(kua_cpp_sdk_test kua_canvas_input_client_test)
endif()

# Compile and execute the exception-contained C++ GUI callback adapter.
add_executable(kua_gui_callback_adapter_test tests/native/test_kua_gui_callback_adapter.cpp)
target_include_directories(kua_gui_callback_adapter_test PRIVATE include)

# Compile the extension-facing header as C as well as C++. The extension ABI
# deliberately contains no C++ types and must remain consumable by C plugins.
add_executable(kua_extension_api_c_test tests/native/test_extension_api_c.c)
target_include_directories(kua_extension_api_c_test PRIVATE include)

# Verify the short plugin-registration macros from both C and C++ modules.
add_executable(kua_plugin_macro_c_test tests/native/test_plugin_macro.c)
target_include_directories(kua_plugin_macro_c_test PRIVATE
    tests/native/plugin_metadata include)
add_executable(kua_plugin_macro_cpp_test tests/native/test_plugin_macro.cpp)
target_include_directories(kua_plugin_macro_cpp_test PRIVATE
    tests/native/plugin_metadata include)

if(MSVC)
    foreach(target kua_kiface_adapter_test kua_output_range_overlap_test kua_module_loader_test kua_test_native_module kua_real_smoke_extension kua_callback_guard_test kua_typed_handles_test kua_window_client_test kua_core_client_test kua_menu_client_test kua_aui_client_test kua_properties_client_test kua_canvas_client_test kua_graphics_client_test kua_canvas_input_client_test kua_gui_callback_adapter_test kua_plugin_macro_c_test kua_plugin_macro_cpp_test)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE /W4)
else()
    foreach(target kua_kiface_adapter_test kua_module_loader_test kua_test_native_module kua_real_smoke_extension kua_callback_guard_test kua_typed_handles_test kua_window_client_test kua_core_client_test kua_menu_client_test kua_aui_client_test kua_properties_client_test kua_canvas_client_test kua_graphics_client_test kua_canvas_input_client_test kua_gui_callback_adapter_test kua_plugin_macro_c_test kua_plugin_macro_cpp_test)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE -Wall -Wextra -Wpedantic)
endif()


# Compile the public C11 example in the normal build. The C++/wxWidgets
# example is compiled when the matching wxWidgets smoke configuration exists.
add_subdirectory(examples/c)
if(KUA_SMOKE_WITH_WX)
    add_subdirectory(examples/cpp)
endif()

if(NOT KUA_SMOKE_WITH_WX)
    add_executable(kua_editor_client_test tests/native/test_kua_editor_client.cpp)
    target_include_directories(kua_editor_client_test PRIVATE include)
    add_test(NAME cpp_sdk_editor_client COMMAND kua_editor_client_test)
    add_test(NAME cpp_sdk_typed_handles COMMAND kua_typed_handles_test)
    add_test(NAME cpp_sdk_core_client COMMAND kua_core_client_test)
    add_test(NAME cpp_sdk_window_client COMMAND kua_window_client_test)
    add_test(NAME cpp_sdk_menu_client COMMAND kua_menu_client_test)
    add_test(NAME cpp_sdk_aui_client COMMAND kua_aui_client_test)
    add_test(NAME cpp_sdk_gui_callback_adapter COMMAND kua_gui_callback_adapter_test)
    add_test(NAME cpp_sdk_properties_client COMMAND kua_properties_client_test)
    add_test(NAME cpp_sdk_canvas_client COMMAND kua_canvas_client_test)
    add_test(NAME cpp_sdk_graphics_client COMMAND kua_graphics_client_test)
endif()
add_test(NAME cpp_sdk_canvas_input_client COMMAND kua_canvas_input_client_test)
add_test(NAME c_extension_api_header COMMAND kua_extension_api_c_test)
add_test(NAME c_plugin_registration_macro COMMAND kua_plugin_macro_c_test)
add_test(NAME cpp_plugin_registration_macro COMMAND kua_plugin_macro_cpp_test)
add_test(NAME extension_callback_exception_guard COMMAND kua_callback_guard_test)

add_test(NAME kiface_adapter_forwarding COMMAND kua_kiface_adapter_test)
set_tests_properties(kiface_adapter_forwarding PROPERTIES TIMEOUT 30)

if(NOT KUA_SMOKE_WITH_WX)
    add_test(NAME output_range_overlap_boundary COMMAND kua_output_range_overlap_test)
    set_tests_properties(output_range_overlap_boundary PROPERTIES TIMEOUT 30)
endif()

add_test(NAME native_module_loader COMMAND kua_module_loader_test $<TARGET_FILE:kua_test_native_module>)
set_tests_properties(native_module_loader PROPERTIES TIMEOUT 30)


# Compile the three native C11 panel samples into isolated modules and exercise
# their exported lifecycle callbacks against a deterministic fake KUA host.
# This tests real compiled sample code without editing the shared live-KiCad runner.
function(kua_add_c11_sample_lifecycle_test target sample_source sample_kind)
    add_executable(${target}
        tests/native/test_c11_sample_lifecycle.cpp
        ${sample_source})
    target_include_directories(${target} PRIVATE include tests/native/plugin_metadata)
    target_compile_definitions(${target} PRIVATE KUA_C11_SAMPLE_LIFECYCLE_KIND=${sample_kind})
    if(NOT KUA_SMOKE_WITH_WX)
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES TIMEOUT 20)
    endif()
endfunction()

kua_add_c11_sample_lifecycle_test(
    kua_c11_sizer_lifecycle_test
    examples/c/sizer-layout/sizer_layout.c
    1)
kua_add_c11_sample_lifecycle_test(
    kua_c11_notebook_lifecycle_test
    examples/c/notebook-pages/notebook_pages.c
    2)
kua_add_c11_sample_lifecycle_test(
    kua_c11_window_controls_lifecycle_test
    examples/c/window-controls/window_controls.c
    3)

if(NOT KUA_SMOKE_WITH_WX)
    # Exercise the actual AUI sample reset/frame-destroy/shutdown callbacks against
    # a fake host; the test includes the sample source to seed its private state.
    add_executable(kua_c11_aui_lifecycle_test tests/native/test_c11_aui_lifecycle.c)
    target_include_directories(kua_c11_aui_lifecycle_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_aui_lifecycle_test COMMAND kua_c11_aui_lifecycle_test)
    set_tests_properties(kua_c11_aui_lifecycle_test PROPERTIES TIMEOUT 20)
    
    # Compile and execute the sample's actual callbacks in the portable CTest matrix.
    # Exercise the GAL overlay/view C11 sample's actual drawing and cleanup callbacks.
    add_executable(kua_c11_graphics_overlay_view_test tests/native/test_c11_graphics_overlay_view_lifecycle.c)
    target_include_directories(kua_c11_graphics_overlay_view_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_graphics_overlay_view_test COMMAND kua_c11_graphics_overlay_view_test)
    set_tests_properties(kua_c11_graphics_overlay_view_test PROPERTIES TIMEOUT 20)
    
    # Exercise the opt-in GAL layer-state setters with a configured native layer ID.
    add_executable(kua_c11_graphics_overlay_view_layer_state_test tests/native/test_c11_graphics_overlay_view_lifecycle.c)
    target_include_directories(kua_c11_graphics_overlay_view_layer_state_test PRIVATE include tests/native/plugin_metadata)
    target_compile_definitions(kua_c11_graphics_overlay_view_layer_state_test PRIVATE
        KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE=1
        KUA_GRAPHICS_EXAMPLE_LAYER_ID=42)
    add_test(NAME kua_c11_graphics_overlay_view_layer_state_test COMMAND kua_c11_graphics_overlay_view_layer_state_test)
    set_tests_properties(kua_c11_graphics_overlay_view_layer_state_test PROPERTIES TIMEOUT 20)
    
    # Exercise the actual C11 GUI-dispatch example's queued callback lifetime.
    add_executable(kua_c11_gui_dispatch_lifecycle_test tests/native/test_c11_gui_dispatch_lifecycle.c)
    target_include_directories(kua_c11_gui_dispatch_lifecycle_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_gui_dispatch_lifecycle_test COMMAND kua_c11_gui_dispatch_lifecycle_test)
    set_tests_properties(kua_c11_gui_dispatch_lifecycle_test PROPERTIES TIMEOUT 20)
    
    # Exercise nested menu-popup reset and frame-destruction callbacks from the C11 example.
    add_executable(kua_c11_menu_popup_lifecycle_test tests/native/test_c11_menu_popup_lifecycle.c)
    target_include_directories(kua_c11_menu_popup_lifecycle_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_menu_popup_lifecycle_test COMMAND kua_c11_menu_popup_lifecycle_test)
    set_tests_properties(kua_c11_menu_popup_lifecycle_test PROPERTIES TIMEOUT 20)
    
    # Exercise the real C11 selection-framing menu ownership cleanup path.
    add_executable(kua_c11_menu_ownership_lifecycle_test tests/native/test_c11_menu_ownership_lifecycle.c)
    target_include_directories(kua_c11_menu_ownership_lifecycle_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_menu_ownership_lifecycle_test COMMAND kua_c11_menu_ownership_lifecycle_test)
    set_tests_properties(kua_c11_menu_ownership_lifecycle_test PROPERTIES TIMEOUT 20)
    
    # Exercise the opt-in Symbol Editor open/reuse branch of the C11 window inspector.
    add_executable(kua_c11_symbol_editor_open_test tests/native/test_c11_symbol_editor_open.c)
    target_include_directories(kua_c11_symbol_editor_open_test PRIVATE include tests/native/plugin_metadata)
    add_test(NAME kua_c11_symbol_editor_open_test COMMAND kua_c11_symbol_editor_open_test)
    set_tests_properties(kua_c11_symbol_editor_open_test PROPERTIES TIMEOUT 20)
endif()

# The complete Python unit suite is run once by the CI workflow and is
# documented separately from these native CTest targets.


# The mixed CPython runtime is an optional component of the main KUA build.
# Keeping it opt-in preserves the lightweight native-only developer build.
option(KUA_BUILD_PYTHON_RUNTIME "Build the mixed C++/Python extension runtime and its examples/tests" OFF)
if(KUA_BUILD_PYTHON_RUNTIME)
    include(cmake/KuaPythonExtensions.cmake)
    kua_add_python_runtime()
    add_subdirectory(examples/python)
    if(BUILD_TESTING)
        add_subdirectory(tests/native/python)
    endif()
endif()

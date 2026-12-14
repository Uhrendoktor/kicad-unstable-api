cmake_minimum_required(VERSION 3.20)
project(kicad_unstable_api VERSION 0.1.0 LANGUAGES C CXX)
include(CTest)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
if(KUA_SMOKE_WITH_WX)
    find_package(wxWidgets REQUIRED COMPONENTS core base aui)
    include(${wxWidgets_USE_FILE})

    # The live smoke fixture inspects document-owned KiCad items and drives the
    # native canvas input path. The exact-source workflow passes the source
    # translation-unit include paths from KiCad's compile_commands.json.
    set(KUA_KICAD_INCLUDE_DIRS "" CACHE STRING
        "Semicolon-separated KiCad include directories for the live smoke fixture")
    if(KUA_KICAD_INCLUDE_DIRS)
        target_include_directories(kua_real_smoke_extension SYSTEM PRIVATE
            ${KUA_KICAD_INCLUDE_DIRS})
    endif()

    # The pinned KiCad headers are compiled as C++20 (for example
    # EDA_DRAW_FRAME uses std::ranges and std::set::contains).
    target_compile_features(kua_real_smoke_extension PRIVATE cxx_std_20)
    target_compile_definitions(kua_real_smoke_extension PRIVATE KUA_SMOKE_WITH_WX=1)
    target_link_libraries(kua_real_smoke_extension PRIVATE ${wxWidgets_LIBRARIES})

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
    foreach(target kua_kiface_adapter_test kua_module_loader_test kua_test_native_module kua_real_smoke_extension kua_callback_guard_test kua_plugin_macro_c_test kua_plugin_macro_cpp_test)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE /W4)
else()
    foreach(target kua_kiface_adapter_test kua_module_loader_test kua_test_native_module kua_real_smoke_extension kua_callback_guard_test kua_plugin_macro_c_test kua_plugin_macro_cpp_test)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME c_extension_api_header COMMAND kua_extension_api_c_test)
add_test(NAME c_plugin_registration_macro COMMAND kua_plugin_macro_c_test)
add_test(NAME cpp_plugin_registration_macro COMMAND kua_plugin_macro_cpp_test)
add_test(NAME extension_callback_exception_guard COMMAND kua_callback_guard_test)

add_test(NAME kiface_adapter_forwarding COMMAND kua_kiface_adapter_test)
set_tests_properties(kiface_adapter_forwarding PROPERTIES TIMEOUT 30)

add_test(NAME native_module_loader COMMAND kua_module_loader_test $<TARGET_FILE:kua_test_native_module>)
set_tests_properties(native_module_loader PROPERTIES TIMEOUT 30)

# Prove a Rust-authored cdylib can satisfy the existing C extension loader contract.
# Cargo remains optional for local C/C++-only builds; CI installs it on every platform.
find_program(KUA_CARGO_EXECUTABLE cargo)
if(KUA_CARGO_EXECUTABLE)
    set(KUA_RUST_EXTENSION_CRATE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/examples/rust-extension")
    set(KUA_RUST_EXTENSION_TARGET_DIR "${CMAKE_CURRENT_BINARY_DIR}/cargo")
    if(WIN32)
        set(KUA_RUST_EXTENSION_FILENAME "kua_rust_extension.dll")
    elseif(APPLE)
        set(KUA_RUST_EXTENSION_FILENAME "libkua_rust_extension.dylib")
    else()
        set(KUA_RUST_EXTENSION_FILENAME "libkua_rust_extension.so")
    endif()
    set(KUA_RUST_EXTENSION_MODULE
        "${KUA_RUST_EXTENSION_TARGET_DIR}/debug/${KUA_RUST_EXTENSION_FILENAME}")

    add_custom_command(
        OUTPUT "${KUA_RUST_EXTENSION_MODULE}"
        COMMAND "${KUA_CARGO_EXECUTABLE}" build
            --locked
            --manifest-path "${KUA_RUST_EXTENSION_CRATE_DIR}/Cargo.toml"
            --target-dir "${KUA_RUST_EXTENSION_TARGET_DIR}"
        DEPENDS
            "${KUA_RUST_EXTENSION_CRATE_DIR}/Cargo.toml"
            "${KUA_RUST_EXTENSION_CRATE_DIR}/Cargo.lock"
            "${KUA_RUST_EXTENSION_CRATE_DIR}/src/lib.rs"
            "${KUA_RUST_EXTENSION_CRATE_DIR}/src/ffi.rs"
            "${KUA_RUST_EXTENSION_CRATE_DIR}/src/extension.rs"
        WORKING_DIRECTORY "${KUA_RUST_EXTENSION_CRATE_DIR}"
        COMMENT "Building Rust cdylib extension proof of concept"
        VERBATIM)
    add_custom_target(kua_rust_extension_poc ALL DEPENDS "${KUA_RUST_EXTENSION_MODULE}")

    add_executable(kua_rust_extension_test
        src/module_loader.cpp
        tests/native/test_rust_extension.cpp)
    target_include_directories(kua_rust_extension_test PRIVATE include src)
    if(CMAKE_DL_LIBS)
        target_link_libraries(kua_rust_extension_test PRIVATE ${CMAKE_DL_LIBS})
    endif()
    if(MSVC)
        target_compile_options(kua_rust_extension_test PRIVATE /W4 /permissive-)
    else()
        target_compile_options(kua_rust_extension_test PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_dependencies(kua_rust_extension_test kua_rust_extension_poc)
    add_test(NAME rust_extension_cdylib_lifecycle
        COMMAND kua_rust_extension_test "${KUA_RUST_EXTENSION_MODULE}")
    set_tests_properties(rust_extension_cdylib_lifecycle PROPERTIES TIMEOUT 30)
else()
    message(STATUS "Cargo not found; skipping the optional Rust cdylib integration test")
endif()

# The complete Python unit suite is run once by the CI workflow and is
# documented separately from these native CTest targets.

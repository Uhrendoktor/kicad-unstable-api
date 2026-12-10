cmake_minimum_required(VERSION 3.20)
project(kicad_unstable_api VERSION 0.1.0 LANGUAGES C CXX)
include(CTest)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    set(KUA_KIFACE_SUFFIX ".dll")
else()
    set(KUA_KIFACE_SUFFIX ".kiface")
endif()

set(KUA_MODULE_DIR "${CMAKE_BINARY_DIR}/modules")
set(KUA_RUNTIME_MODULE_DIR "${KUA_MODULE_DIR}/$<CONFIG>")
set(KUA_EXTENSION_DIR "${KUA_RUNTIME_MODULE_DIR}/kicad-unstable-api/extensions")

add_library(kua_test_extension SHARED tests/native/test_extension.cpp)
target_include_directories(kua_test_extension PRIVATE include)
set_target_properties(kua_test_extension PROPERTIES
    PREFIX "" OUTPUT_NAME "kua_test_extension"
    LIBRARY_OUTPUT_DIRECTORY "${KUA_EXTENSION_DIR}"
    RUNTIME_OUTPUT_DIRECTORY "${KUA_EXTENSION_DIR}")

# Probe module used by tools/smoke_real_kicad.py. It remains separate from
# the synthetic test extension so a real editor can exercise its actual GAL.
# The live-editor fixture is split into domain translation units; keep
# runtime callbacks/results in the shared support module and orchestration small.
# [full-editor-validation] Recheck split fixture compile and pinned live editors.
add_library(kua_real_smoke_extension MODULE
    tests/native/test_real_smoke_extension.cpp
    tests/native/real_smoke_test_support.cpp
    tests/native/real_smoke_document_view.cpp
    tests/native/real_smoke_windows.cpp
    tests/native/real_smoke_aui.cpp
    tests/native/real_smoke_menus.cpp
    tests/native/real_smoke_property_grid.cpp)
target_include_directories(kua_real_smoke_extension PRIVATE include)
set_target_properties(kua_real_smoke_extension PROPERTIES
    PREFIX "" OUTPUT_NAME "kua_real_smoke_extension")

option(KUA_SMOKE_WITH_WX "Build the real-editor smoke extension against wxWidgets" OFF)
if(KUA_SMOKE_WITH_WX)
    find_package(wxWidgets REQUIRED COMPONENTS core base aui)
    include(${wxWidgets_USE_FILE})

    # The live smoke fixture may include KiCad-owned headers to seed a native
    # SELECTION with a temporary EDA_ITEM. The exact-source workflow passes the
    # source translation-unit include paths from KiCad's compile_commands.json.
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
endif()

foreach(editor eeschema pcbnew)
    add_library(kua_original_${editor} MODULE tests/native/original_kiface.cpp)
    target_include_directories(kua_original_${editor} PRIVATE tests/native)
    set_target_properties(kua_original_${editor} PROPERTIES
        PREFIX "" OUTPUT_NAME "_${editor}.original" SUFFIX "${KUA_KIFACE_SUFFIX}"
        LIBRARY_OUTPUT_DIRECTORY "${KUA_RUNTIME_MODULE_DIR}"
        RUNTIME_OUTPUT_DIRECTORY "${KUA_RUNTIME_MODULE_DIR}")

    add_library(kua_proxy_${editor} MODULE
        src/kiface_proxy.cpp
        src/kiface_adapter.cpp
        src/editor_api.cpp
        src/property_grid_api.cpp
        src/aui_api.cpp
        src/menu_api.cpp
        src/window_api.cpp
        src/overlay_api.cpp)
    target_include_directories(kua_proxy_${editor} PRIVATE include tests/native)
    target_compile_definitions(kua_proxy_${editor} PRIVATE KUA_SYNTHETIC_ABI)
    if(editor STREQUAL "pcbnew")
        target_compile_definitions(kua_proxy_${editor} PRIVATE KUA_BUILD_EDITOR_PCB)
    endif()
    target_link_libraries(kua_proxy_${editor} PRIVATE ${CMAKE_DL_LIBS})
    set_target_properties(kua_proxy_${editor} PROPERTIES
        PREFIX "" OUTPUT_NAME "_${editor}" SUFFIX "${KUA_KIFACE_SUFFIX}"
        LIBRARY_OUTPUT_DIRECTORY "${KUA_RUNTIME_MODULE_DIR}"
        RUNTIME_OUTPUT_DIRECTORY "${KUA_RUNTIME_MODULE_DIR}")
    add_dependencies(kua_proxy_${editor} kua_original_${editor} kua_test_extension)
endforeach()

add_executable(kua_proxy_test_host tests/native/test_host.cpp)
target_include_directories(kua_proxy_test_host PRIVATE include tests/native)
if(NOT WIN32)
    target_link_libraries(kua_proxy_test_host PRIVATE ${CMAKE_DL_LIBS})
endif()

# Compile the extension-facing header as C as well as C++. The extension ABI
# deliberately contains no C++ types and must remain consumable by C plugins.
add_executable(kua_extension_api_c_test tests/native/test_extension_api_c.c)
target_include_directories(kua_extension_api_c_test PRIVATE include)

if(MSVC)
    foreach(target kua_original_eeschema kua_original_pcbnew kua_test_extension
                   kua_proxy_eeschema kua_proxy_pcbnew kua_proxy_test_host
                   kua_real_smoke_extension)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE /W4)
else()
    foreach(target kua_original_eeschema kua_original_pcbnew kua_test_extension
                   kua_proxy_eeschema kua_proxy_pcbnew kua_proxy_test_host
                   kua_real_smoke_extension)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endforeach()
    target_compile_options(kua_extension_api_c_test PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME c_extension_api_header COMMAND kua_extension_api_c_test)

add_test(NAME eeschema_kiface_proxy_forwarding
    COMMAND kua_proxy_test_host
        "$<TARGET_FILE:kua_proxy_eeschema>"
        "$<TARGET_FILE:kua_test_extension>" "1")
set_tests_properties(eeschema_kiface_proxy_forwarding PROPERTIES TIMEOUT 30)

add_test(NAME pcbnew_kiface_proxy_forwarding
    COMMAND kua_proxy_test_host
        "$<TARGET_FILE:kua_proxy_pcbnew>"
        "$<TARGET_FILE:kua_test_extension>" "2")
set_tests_properties(pcbnew_kiface_proxy_forwarding PROPERTIES TIMEOUT 30)

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_test(NAME python_modloader_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_modloader.py" -v)
add_test(NAME python_real_kicad_build_tool_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_real_kicad_build.py" -v)
add_test(NAME python_real_kicad_smoke_runner_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_real_kicad_smoke_runner.py" -v)
add_test(NAME python_real_kicad_diagnostics_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_real_kicad_diagnostics.py" -v)
add_test(NAME python_kiface_abi_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_kiface_abi.py" -v)
add_test(NAME python_clang_format_gate_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_clang_format_gate.py" -v)
add_test(NAME python_smoke_fixture_structure_unit
    COMMAND ${Python3_EXECUTABLE} -m unittest discover
        -s "${CMAKE_SOURCE_DIR}/tests" -p "test_smoke_fixture_structure.py" -v)
add_test(NAME installed_proxy_roundtrip
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_SOURCE_DIR}/tests/test_installed_proxy.py"
        --proxy "$<TARGET_FILE:kua_proxy_eeschema>"
        --original "$<TARGET_FILE:kua_original_eeschema>"
        --pcb-proxy "$<TARGET_FILE:kua_proxy_pcbnew>"
        --pcb-original "$<TARGET_FILE:kua_original_pcbnew>"
        --extension "$<TARGET_FILE:kua_test_extension>"
        --test-host "$<TARGET_FILE:kua_proxy_test_host>"
        --suffix "${KUA_KIFACE_SUFFIX}")
set_tests_properties(installed_proxy_roundtrip PROPERTIES TIMEOUT 45)

# Production proxies are compiled with tools/build_real_kicad_proxy.py using the
# exact KiCad build's compile_commands.json, so generated headers, wxWidgets
# configuration, target definitions and include paths are reused.

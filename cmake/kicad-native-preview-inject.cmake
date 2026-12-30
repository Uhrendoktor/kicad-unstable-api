# Inject KUA-owned preview bridge translation units into the matching KiCad
# KIFACE object libraries without changing any KiCad source file.
#
# Configure KiCad with:
#   -DCMAKE_PROJECT_INCLUDE=/absolute/path/to/kicad-unstable-api/cmake/kicad-native-preview-inject.cmake
#
# This overlay targets the pinned KiCad build graph and deliberately fails if
# the expected native KIFACE targets are absent. A stock prebuilt KIFACE does
# not contain the bridge and cannot provide these factories.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    # CMAKE_PROJECT_INCLUDE is also evaluated by nested project() calls. Only
    # attach to the top-level KiCad project.
    return()
endif()

get_filename_component(_KUA_PREVIEW_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(_kua_attach_native_preview_bridge_sources)
    if(NOT TARGET eeschema_kiface_objects)
        message(FATAL_ERROR "KUA native preview overlay: eeschema_kiface_objects target is missing")
    endif()

    if(NOT TARGET pcbnew_kiface_objects)
        message(FATAL_ERROR "KUA native preview overlay: pcbnew_kiface_objects target is missing")
    endif()

    target_sources(eeschema_kiface_objects PRIVATE
        "${_KUA_PREVIEW_ROOT}/src/native_preview_bridge_eeschema.cpp"
    )
    if(KUA_TEST_SCHEMATIC_TOOLS)
        target_sources(eeschema_kiface_objects PRIVATE
            "${_KUA_PREVIEW_ROOT}/tests/native/schematic_tools_probe.cpp")
    endif()
    target_include_directories(eeschema_kiface_objects PRIVATE
        "${_KUA_PREVIEW_ROOT}/include"
        "${_KUA_PREVIEW_ROOT}/src"
    )

    target_sources(pcbnew_kiface_objects PRIVATE
        "${_KUA_PREVIEW_ROOT}/src/native_preview_bridge_pcbnew.cpp"
    )
    target_include_directories(pcbnew_kiface_objects PRIVATE
        "${_KUA_PREVIEW_ROOT}/include"
        "${_KUA_PREVIEW_ROOT}/src"
    )

    # KiCad 984d9ebb91 relies on the precompiled header for FOOTPRINT's
    # definition in this one file. KUA builds with KICAD_USE_PCH=OFF so that
    # the exported proxy flags are independent of KiCad's compiler PCH.
    if(NOT KICAD_USE_PCH AND EXISTS "${CMAKE_SOURCE_DIR}/pcbnew/api/footprint_context.cpp")
        set(_context "${CMAKE_SOURCE_DIR}/pcbnew/api/footprint_context.cpp")
        set(_footprint "${CMAKE_SOURCE_DIR}/pcbnew/footprint.h")
        if(MSVC)
            set_property(SOURCE "${_context}" TARGET_DIRECTORY pcbnew_kiface_objects
                APPEND PROPERTY COMPILE_OPTIONS "/FI${_footprint}")
        else()
            set_property(SOURCE "${_context}" TARGET_DIRECTORY pcbnew_kiface_objects
                APPEND PROPERTY COMPILE_OPTIONS "-include" "${_footprint}")
        endif()
    endif()

    message(STATUS "KUA native preview bridge: injected into Eeschema and PCBNew KIFACE object targets")
endfunction()

# The object libraries are declared below the project() call, so attach only
# after the complete top-level KiCad CMakeLists.txt has declared them.
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _kua_attach_native_preview_bridge_sources)

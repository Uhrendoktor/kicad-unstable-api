# Add KUA build targets to an exact KiCad SDK checkout. Neither KiCad
# launcher nor either editor entry point is linked into these targets.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    return()
endif()
get_filename_component(_kua_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

function(_kua_stock_proxies)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "The stock proxy build currently targets Linux ELF.")
    endif()
    execute_process(COMMAND git -C "${CMAKE_SOURCE_DIR}" rev-parse HEAD
        OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT revision STREQUAL "984d9ebb915cfca766b15527c391174a8afaab23")
        message(FATAL_ERROR "Unreviewed KiCad ABI: ${revision}")
    endif()
    set(src "${_kua_root}/src")
    set(files kiface_proxy ui_handle_registry kiface_adapter extension_runtime module_loader
        editor_api property_grid_api property_grid_event_api aui_api menu_api window_api
        sizer_api selection_observer_api overlay_api)
    list(TRANSFORM files PREPEND "${src}/")
    list(TRANSFORM files APPEND ".cpp")
    # This SDK revision assumes FOOTPRINT's definition is in its PCH.
    if(NOT KICAD_USE_PCH)
        set_property(SOURCE "${CMAKE_SOURCE_DIR}/pcbnew/api/footprint_context.cpp"
            TARGET_DIRECTORY pcbnew_kiface_objects APPEND PROPERTY COMPILE_OPTIONS
            "-include" "${CMAKE_SOURCE_DIR}/pcbnew/footprint.h")
    endif()
    foreach(editor IN ITEMS eeschema pcbnew)
        set(target kua_${editor})
        set(sdk ${editor}_kiface)
        get_target_property(libs ${sdk} LINK_LIBRARIES)
        get_target_property(dirs ${sdk} INCLUDE_DIRECTORIES)
        get_target_property(defs ${sdk} COMPILE_DEFINITIONS)
        get_target_property(options ${sdk} COMPILE_OPTIONS)
        add_library(${target} MODULE EXCLUDE_FROM_ALL ${files} "${src}/native_preview_bridge_${editor}.cpp")
        # Use the SDK's model/widgets and dependencies, never its KIFACE_1
        # implementation. The proxy forwards all editor creation to the package.
        target_link_libraries(${target} PRIVATE ${libs} ${CMAKE_DL_LIBS})
        target_include_directories(${target} PRIVATE "${_kua_root}/include" "${src}" ${dirs}
            "${CMAKE_SOURCE_DIR}/pcbnew" "${CMAKE_SOURCE_DIR}/${editor}/dialogs")
        if(defs)
            target_compile_definitions(${target} PRIVATE ${defs})
        endif()
        if(options)
            target_compile_options(${target} PRIVATE ${options})
        endif()
        set(kind PCB)
        if(editor STREQUAL "eeschema")
            set(kind SCHEMATIC)
            # Only this exact-build adapter reads the dialog's bound symbol.
            set_property(SOURCE "${src}/native_preview_bridge_eeschema.cpp"
                APPEND PROPERTY COMPILE_OPTIONS -fno-access-control)
            if(KUA_TEST_SCHEMATIC_TOOLS)
                target_sources(${target} PRIVATE "${_kua_root}/tests/native/schematic_tools_probe.cpp")
            endif()
        endif()
        target_compile_definitions(${target} PRIVATE KUA_STOCK_PROXY
            KUA_KICAD_ABI_TAG="${revision}" KUA_EDITOR_KIND=KUA_EDITOR_KIND_${kind})
        set_target_properties(${target} PROPERTIES OUTPUT_NAME "_${editor}" PREFIX "" SUFFIX ".kiface"
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/kua-proxies"
            BUILD_WITH_INSTALL_RPATH YES INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
        target_link_options(${target} PRIVATE "-Wl,-z,defs"
            "-Wl,--version-script=${_kua_root}/cmake/proxy-exports.map")
    endforeach()
    add_custom_target(kua_stock_proxies DEPENDS kua_eeschema kua_pcbnew)
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _kua_stock_proxies)

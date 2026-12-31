#pragma once

/*
 * Private bridge between KUA's C proxy and the native Eeschema/PCBNew KIFACE
 * modules. This is compiled into the owning KIFACE modules by the optional
 * CMake source overlay. No KiCad C++ object crosses the public extension ABI.
 */
#include "kicad_unstable_api/extension_api.h"
#include "kicad_unstable_api/schematic_tools.h"

#include <cstdint>

#if defined(_WIN32)
#define KUA_NATIVE_PREVIEW_EXPORT __declspec(dllexport)
#else
#define KUA_NATIVE_PREVIEW_EXPORT __attribute__((visibility("default")))
#endif

// Independent, optional service exported only by the Eeschema overlay.
using KUA_OpenLibrarySymbol = int32_t (*)(void*, const char*, const char*, const char*);
#define KUA_OPEN_LIBRARY_SYMBOL "KUA_OpenLibrarySymbolV1"

#define KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID (-1263881281)
#define KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION 1u
#define KUA_NATIVE_PREVIEW_BRIDGE_SYMBOL "KUA_GetNativePreviewBridgeV1"

#define KUA_NATIVE_PREVIEW_KIND_BIT(kind) (1u << (kind))

struct KUA_NativePreviewBridgeV1
{
    uint32_t abi_version;
    uint32_t struct_size;
    uint32_t editor_kind;
    uint32_t supported_kinds;

    int32_t (*create)(void* kiway, void* parent, uint32_t kind, const KUA_PreviewOptions* options, void** state_out,
                      void** window_out);
    int32_t (*load_symbol)(void* state, const char* library_nickname, const char* symbol_name, int32_t unit,
                           uint32_t body_style);
    int32_t (*load_schematic)(void* state, const char* project_path, const char* schematic_path);
    int32_t (*load_footprint)(void* state, const char* library_nickname, const char* footprint_name);
    int32_t (*load_pcb_layout)(void* state, const char* project_path, const char* board_path);
    int32_t (*fit)(void* state);
    int32_t (*refresh)(void* state);
    int32_t (*get_viewport)(void* state, KUA_PreviewViewport* viewport);
    int32_t (*set_viewport)(void* state, const KUA_PreviewViewport* viewport);
    int32_t (*destroy)(void* state);
};

using KUA_NativePreviewGetter = const KUA_NativePreviewBridgeV1* (*)();

// Private, exact-build interface. The proxy checks all editor tokens before crossing the DSO boundary.
struct KUA_SchematicBridgeV2
{
    int32_t (*place)(void*, const char*, const char*, const char*, const char*, const char*);
    int32_t (*pick)(void*, const char*, const char*, double, double);
    int32_t (*symbol)(void*, const char*, const char*, const char*, int32_t);
    void* (*properties)(void*, char*, uint32_t);
    void* (*preferences)(void*, int32_t, int32_t*);
};
using KUA_SchematicBridgeGetter = const KUA_SchematicBridgeV2* (*)();

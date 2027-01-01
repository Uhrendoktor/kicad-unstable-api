/**
 * @page kua_validation_scope Validation and compatibility boundary
 *
 * @brief Distinguish portable loader tests from exact-source KiCad validation.
 *
 * Portable CI validates the fixed-layout public C ABI, KIFACE forwarding
 * adapter, module-loading helpers and Python installer transaction on the
 * configured Linux, Windows and macOS runners. Those tests do not compile
 * or load the complete production proxy in every platform's KiCad install.
 *
 * The production proxy and native API require the exact matching KiCad
 * source/build and wxWidgets runtime. Live-editor validation must exercise
 * the primary Eeschema and PCB Editor frames, native API calls, diagnostics
 * and graceful shutdown against a disposable installation.
 *
 * KIFACE, KiCad C++ object layouts and wxWidgets internals are not stable ABIs.
 * A successful portable ABI build is not evidence of cross-version C++
 * compatibility. The host build tag is provenance metadata, not an independent
 * runtime compatibility check.
 *
 * Pixel-level GAL rendering, complete native input pass-through, authoritative
 * visible/topmost item picking and platform signing/production deployment
 * remain separate acceptance gates. A declaration or example is not proof
 * that a capability is implemented or validated.
 *
 * @see KUA_HostApi
 * @see kua_platform_loader
 */
#include "kiface_adapter.h"
#include "native_preview_bridge.h"
#include "callback_guard.h"
#include "module_loader.h"
#include "python_bridge.hpp"

#include <kiway.h>
#ifdef KUA_STOCK_PROXY
#include "editor_build_config.h"
#include <kiface_base.h>
extern "C" const KUA_NativePreviewBridgeV1* KUA_GetNativePreviewBridgeV1();
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
extern "C" const KUA_SchematicBridgeV2* KUA_GetSchematicBridgeV2();
extern "C" int32_t KUA_OpenLibrarySymbolV1(void*, const char*, const char*, const char*);
#endif
#endif

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace
{

// Both proxies export KIFACE_1. With globally loaded modules its address
// can bind to the first proxy, even when called from the other editor.
// Use a private symbol in this image for both original and plugin lookup.
void proxy_module_anchor() {}

struct LoadedExtension
{
    void* handle{};
    const KUA_ExtensionApi* api{};
    kua::proxy_internal::PythonExtension python{};
};

std::vector<LoadedExtension> g_extensions;
KUA_HostApi g_host_api{};
void* g_original_module_handle{};
void* g_preview_getter{};
void* g_symbol_opener{};
const KUA_SchematicBridgeV2* g_schematic_bridge{};
KIFACE* g_original_kiface{};
bool g_extensions_initialized = false;
bool g_extensions_shutdown = false;

bool load_original(KIFACE_GETTER_FUNC** getter_out, int* version, int kiway_version, PGM_BASE* program)
{
    const auto proxy_path = kua::proxy_internal::current_module_path(&proxy_module_anchor);
    if (proxy_path.empty()) {
        kua::proxy_internal::log_runtime_message(3, "Cannot resolve the loaded proxy module path.");
        return false;
    }

    if (std::getenv("KUA_SMOKE_LOG"))
        kua::proxy_internal::log_runtime_message(1, ("Proxy KIFACE_1 entered: " + proxy_path.string()).c_str());

    const auto original_path = kua::proxy_internal::original_module_path(proxy_path);
    if (std::getenv("KUA_SMOKE_LOG"))
        kua::proxy_internal::log_runtime_message(1,
                                                 ("Opening preserved KiCad KIFACE: " + original_path.string()).c_str());

    kua::proxy_internal::NativeModule original_module(original_path);
    if (!original_module) {
        kua::proxy_internal::log_runtime_message(
            3, ("Cannot load preserved original KIFACE: " + original_path.string()).c_str());
        return false;
    }

    auto* symbol = original_module.symbol("KIFACE_1");
    if (!symbol) {
        kua::proxy_internal::log_runtime_message(3, "Preserved original module does not export KIFACE_1.");
        return false;
    }

    auto getter = reinterpret_cast<KIFACE_GETTER_FUNC*>(symbol);
    KIFACE* original_kiface = getter(version, kiway_version, program);
    if (!original_kiface) {
        kua::proxy_internal::log_runtime_message(3, "Original KIFACE_1 returned a null interface.");
        return false;
    }

#ifdef KUA_STOCK_PROXY
    g_preview_getter = reinterpret_cast<void*>(&KUA_GetNativePreviewBridgeV1);
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
    g_schematic_bridge = KUA_GetSchematicBridgeV2();
    g_symbol_opener = reinterpret_cast<void*>(&KUA_OpenLibrarySymbolV1);
#endif
#else
    if (auto getter = reinterpret_cast<KUA_SchematicBridgeGetter>(original_module.symbol("KUA_GetSchematicBridgeV2")))
        g_schematic_bridge = getter();
    g_symbol_opener = original_module.symbol(KUA_OPEN_LIBRARY_SYMBOL);
    g_preview_getter = original_module.symbol(KUA_NATIVE_PREVIEW_BRIDGE_SYMBOL);
#endif
    g_original_module_handle = original_module.release();
    g_original_kiface = original_kiface;
    *getter_out = getter;
    return true;
}

} // namespace

#ifdef KUA_STOCK_PROXY
// SDK widgets use the active editor's settings and project. Its stock
// KIFACE_1 has returned this exact KIFACE_BASE before any widget is created.
KIFACE_BASE& Kiface() { return *static_cast<KIFACE_BASE*>(g_original_kiface); }
#endif

namespace kua::proxy_internal
{

const KUA_SchematicBridgeV2* schematic_bridge() noexcept { return g_schematic_bridge; }

void* original_symbol_opener() noexcept { return g_symbol_opener; }

void* original_preview_getter() noexcept { return g_preview_getter; }

KIFACE* load_original_kiface(int* version, int kiway_version, PGM_BASE* program)
{
    KIFACE_GETTER_FUNC* getter = nullptr;
    if (!load_original(&getter, version, kiway_version, program) || !g_original_module_handle)
        return nullptr;
    return g_original_kiface;
}

void initialize_extensions(PGM_BASE* program, KIWAY* kiway)
{
    if (g_extensions_initialized)
        return;
    g_extensions_initialized = true;

    const auto module_path = kua::proxy_internal::current_module_path(&proxy_module_anchor);
    if (module_path.empty())
        return;

    const auto extension_dir = module_path.parent_path() / "kicad-unstable-api" / "extensions";
    std::error_code ec;
    if (smoke_logging_enabled())
        log_runtime_message(1, ("Extension search directory: " + extension_dir.string()).c_str());
    if (!std::filesystem::is_directory(extension_dir, ec)) {
        if (smoke_logging_enabled())
            log_runtime_message(2, ("Extension directory is unavailable: " + ec.message()).c_str());
        return;
    }

    g_host_api = make_host_api();
    for (const auto& entry : std::filesystem::directory_iterator(extension_dir, ec)) {
        if (ec || !entry.is_regular_file())
            continue;

        const auto extension = entry.path().extension().string();
#if defined(_WIN32)
        const bool candidate = extension == ".dll";
#elif defined(__APPLE__)
        const bool candidate = extension == ".dylib";
#else
        const bool candidate = extension == ".so";
#endif
        if (!candidate || entry.path().filename() == "kua_python_host" + extension)
            continue;

        kua::proxy_internal::NativeModule module(entry.path());
        if (!module) {
            log_runtime_message(2, ("Could not load extension " + entry.path().string()).c_str());
            continue;
        }

        auto get_api = reinterpret_cast<KUA_GetExtensionApi>(module.symbol("KUA_GetExtension"));
        if (!get_api) {
            log_runtime_message(2, "Extension is missing KUA_GetExtension.");
            continue;
        }

        const KUA_ExtensionApi* api =
            kua::proxy_internal::detail::invoke_extension_callback("KUA_GetExtension", get_api, KUA_EXTENSION_ABI_V1);
        if (!api || api->abi_version != KUA_EXTENSION_ABI_V1 || !api->initialize) {
            log_runtime_message(2, "Extension ABI mismatch or incomplete descriptor.");
            continue;
        }

        if (kua::proxy_internal::detail::invoke_extension_callback("initialize", api->initialize, &g_host_api) == 0) {
            log_runtime_message(2, ("Extension initialization failed: " +
                                    std::string(api->extension_id ? api->extension_id : "<unnamed>"))
                                       .c_str());
            continue;
        }

        // The v1 host and extension tables have fixed sizes. Negotiate this
        // optional family independently, including with mixed C++/Python plugins.
        if (const auto* tools = schematic_tools()) {
            auto bind = reinterpret_cast<KUA_BindSchematicToolsFnV1>(module.symbol("KUA_BindSchematicToolsV1"));
            detail::invoke_extension_callback("KUA_BindSchematicToolsV1", bind, &g_host_api, tools);
            auto bindUi = reinterpret_cast<KUA_BindSchematicUiFnV1>(module.symbol("KUA_BindSchematicUiV1"));
            detail::invoke_extension_callback("KUA_BindSchematicUiV1", bindUi, &g_host_api, schematic_ui());
        }

        PythonExtension python;
        if (!python.attach(module, entry.path(), &g_host_api, api->extension_id)) {
            log_runtime_message(3, "Mixed extension rejected. Check kua_python_host, CPython ABI and plugin archive.");
            detail::invoke_extension_callback("shutdown", api->shutdown);
            (void)module.release();
            continue;
        }
        // These breadcrumbs are enabled only by the disposable exact-source smoke runner.
        if (smoke_logging_enabled()) {
            const std::string python_status = python.editor ? "attached" : "not-attached";
            log_runtime_message(
                1, ("Extension Python lifecycle: " + std::string(api->extension_id ? api->extension_id : "<unnamed>") +
                    "|" + python_status)
                       .c_str());
        }
        g_extensions.push_back({module.release(), api, python});
        log_runtime_message(
            1, ("Loaded extension: " + std::string(api->extension_id ? api->extension_id : "<unnamed>")).c_str());
    }

    (void)program;
    (void)kiway;
}

void notify_extensions_window_created(const KUA_EditorContext& context)
{
    for (const auto& extension : g_extensions) {
        if (!extension.handle || !extension.api)
            continue;

        // Extensions are invoked synchronously on the GUI thread. Production
        // callers defer this until initial frame UI setup has completed and
        // retain a weak wxWindow reference for the duration of the callback.
        if (smoke_logging_enabled()) {
            log_runtime_message(1,
                                ("Editor lifecycle dispatch: " +
                                 std::string(extension.api->extension_id ? extension.api->extension_id : "<unnamed>") +
                                 "|kind=" + std::to_string(context.editor_kind) +
                                 "|python=" + std::to_string(extension.python.editor != nullptr))
                                    .c_str());
        }
        kua::proxy_internal::detail::invoke_extension_callback("on_editor_window_created",
                                                               extension.api->on_editor_window_created, &context);
        detail::invoke_extension_callback("python editor", extension.python.editor, extension.python.instance,
                                          &context);
    }
}

void notify_extensions_reset()
{
    for (const auto& extension : g_extensions) {
        detail::invoke_extension_callback("python reset", extension.python.editor, extension.python.instance, nullptr);
        if (extension.handle && extension.api && extension.api->on_editor_reset)
            kua::proxy_internal::detail::invoke_extension_callback("on_editor_reset", extension.api->on_editor_reset,
                                                                   current_editor_kind());
    }
}

void shutdown_extensions()
{
    if (g_extensions_shutdown)
        return;

    if (smoke_logging_enabled())
        log_runtime_message(1, "Smoke: shutdown_extensions entered.");
    destroy_all_overlays_for_shutdown();
    // Stop queued callbacks before extension-owned state is torn down. CallAfter
    // callbacks check this flag on the GUI thread before entering extension code.
    disable_gui_callbacks_for_shutdown();
    g_extensions_shutdown = true;

    for (auto it = g_extensions.rbegin(); it != g_extensions.rend(); ++it) {
        detail::invoke_extension_callback("python shutdown", it->python.shutdown, it->python.instance);
        if (it->handle && it->api && it->api->shutdown) {
            if (smoke_logging_enabled())
                log_runtime_message(1, "Smoke: invoking extension shutdown callback.");
            kua::proxy_internal::detail::invoke_extension_callback("shutdown", it->api->shutdown);
            if (smoke_logging_enabled())
                log_runtime_message(1, "Smoke: extension shutdown callback returned.");
        }
    }
    // Keep native modules loaded until process exit. KiCad may still retain
    // RTTI/vtable references originating in an extension.
}

} // namespace kua::proxy_internal

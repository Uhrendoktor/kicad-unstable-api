#include "kiface_adapter.h"
#include "callback_guard.h"
#include "module_loader.h"

#include <kiway.h>

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

extern "C" KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program);

namespace
{

struct LoadedExtension
{
    void* handle{};
    const KUA_ExtensionApi* api{};
};

std::vector<LoadedExtension> g_extensions;
KUA_HostApi g_host_api{};
void* g_original_module_handle{};
KIFACE* g_original_kiface{};
bool g_extensions_initialized = false;
bool g_extensions_shutdown = false;

constexpr std::size_t kMinimumExtensionApiSize =
    offsetof(KUA_ExtensionApi, shutdown) + sizeof(((KUA_ExtensionApi*)nullptr)->shutdown);

bool extension_api_has_field(const KUA_ExtensionApi* api, std::size_t field_end)
{
    return api && api->struct_size >= field_end;
}

bool load_original(KIFACE_GETTER_FUNC** getter_out, int* version, int kiway_version, PGM_BASE* program)
{
    const auto proxy_path =
        kua::proxy_internal::current_module_path(reinterpret_cast<kua::proxy_internal::ModuleAnchor>(&KIFACE_1));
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

    g_original_module_handle = original_module.release();
    g_original_kiface = original_kiface;
    *getter_out = getter;
    return true;
}

} // namespace

namespace kua::proxy_internal
{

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

    const auto module_path =
        kua::proxy_internal::current_module_path(reinterpret_cast<kua::proxy_internal::ModuleAnchor>(&KIFACE_1));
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
        if (!candidate)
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
        if (!api || api->abi_version != KUA_EXTENSION_ABI_V1 || api->struct_size < kMinimumExtensionApiSize ||
            !api->initialize) {
            log_runtime_message(2, "Extension ABI mismatch or incomplete descriptor.");
            continue;
        }

        if (kua::proxy_internal::detail::invoke_extension_callback("initialize", api->initialize, &g_host_api) == 0) {
            log_runtime_message(2, ("Extension initialization failed: " +
                                    std::string(api->extension_id ? api->extension_id : "<unnamed>"))
                                       .c_str());
            continue;
        }

        g_extensions.push_back({module.release(), api});
        log_runtime_message(
            1, ("Loaded extension: " + std::string(api->extension_id ? api->extension_id : "<unnamed>")).c_str());
    }

    (void)program;
    (void)kiway;
}

void notify_extensions_window_created(const KUA_EditorContext& context)
{
    for (const auto& extension : g_extensions) {
        if (!extension.handle || !extension.api || !extension.api->on_editor_window_created)
            continue;

        // Extensions are invoked synchronously on the GUI thread. Production
        // callers defer this until initial frame UI setup has completed and
        // retain a weak wxWindow reference for the duration of the callback.
        kua::proxy_internal::detail::invoke_extension_callback("on_editor_window_created",
                                                               extension.api->on_editor_window_created, &context);
    }
}

void notify_extensions_symbol_editor_window_created(const KUA_EditorContext& context)
{
    if (g_extensions_shutdown)
        return;

    constexpr std::size_t field_end =
        offsetof(KUA_ExtensionApi, on_symbol_editor_window_created) +
        sizeof(((KUA_ExtensionApi*)nullptr)->on_symbol_editor_window_created);

    for (const auto& extension : g_extensions) {
        if (!extension.handle || !extension.api ||
            !extension_api_has_field(extension.api, field_end) ||
            !extension.api->on_symbol_editor_window_created)
            continue;

        kua::proxy_internal::detail::invoke_extension_callback(
            "on_symbol_editor_window_created",
            extension.api->on_symbol_editor_window_created, &context);
    }
}

void notify_extensions_symbol_editor_window_closed(uint64_t editor_frame_handle)
{
    if (g_extensions_shutdown)
        return;

    constexpr std::size_t field_end =
        offsetof(KUA_ExtensionApi, on_symbol_editor_window_closed) +
        sizeof(((KUA_ExtensionApi*)nullptr)->on_symbol_editor_window_closed);

    for (const auto& extension : g_extensions) {
        if (!extension.handle || !extension.api ||
            !extension_api_has_field(extension.api, field_end) ||
            !extension.api->on_symbol_editor_window_closed)
            continue;

        kua::proxy_internal::detail::invoke_extension_callback(
            "on_symbol_editor_window_closed",
            extension.api->on_symbol_editor_window_closed, editor_frame_handle);
    }
}

void notify_extensions_reset()
{
    for (const auto& extension : g_extensions) {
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

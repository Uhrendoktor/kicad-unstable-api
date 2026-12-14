#include "kiface_adapter.h"
#include "callback_guard.h"
#include "extension_services.h"
#include "module_loader.h"

#include <kiway.h>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

#include <wx/thread.h>

extern "C" KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program);

namespace
{

constexpr uint64_t kExtensionHostContextMagic = UINT64_C(0x4B55414558544358);

struct ExtensionHostContext
{
    uint64_t magic{kExtensionHostContextMagic};
    std::string extension_id;
    bool active{true};
    bool shutting_down{};
};

struct LoadedExtension
{
    void* handle{};
    const KUA_ExtensionApi* api{};
    std::unique_ptr<KUA_HostApi> host_api;
    std::unique_ptr<ExtensionHostContext> host_context;
};

void dispatch_service_availability(KUA_ExtensionServiceAvailabilityCallback callback, uint32_t event_kind,
                                   uint64_t registration, uint32_t service_version, const void* service_api,
                                   uint32_t service_api_size, void* user_data)
{
    kua::proxy_internal::detail::invoke_extension_callback("extension service availability", callback, event_kind,
                                                           registration, service_version, service_api, service_api_size,
                                                           user_data);
}

kua::proxy_internal::ExtensionServiceRegistry g_extension_services{&dispatch_service_availability};
std::vector<LoadedExtension> g_extensions;
std::unordered_set<ExtensionHostContext*> g_live_extension_contexts;
KUA_HostApi g_host_api{};
void* g_original_module_handle{};
KIFACE* g_original_kiface{};
bool g_extensions_initialized = false;
bool g_extensions_shutdown = false;

ExtensionHostContext* resolve_extension_host_context(void* opaque)
{
    auto* context = static_cast<ExtensionHostContext*>(opaque);
    if (!context || g_live_extension_contexts.find(context) == g_live_extension_contexts.end() ||
        context->magic != kExtensionHostContextMagic)
        return nullptr;
    return context;
}

bool copy_service_identifier(const char* input, std::string* output)
{
    if (!input || !output)
        return false;

    output->clear();
    for (std::size_t index = 0; index <= 127; ++index) {
        const unsigned char value = static_cast<unsigned char>(input[index]);
        if (value == 0)
            return index != 0;

        const bool allowed = (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
                             (value >= '0' && value <= '9') || value == '.' || value == '_' || value == '-';
        if (!allowed || index == 127)
            return false;
        output->push_back(static_cast<char>(value));
    }

    return false;
}

bool valid_service_version_range(uint32_t min_version, uint32_t max_version)
{
    return min_version != 0 && max_version != 0 && min_version <= max_version;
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
        if (!api || api->abi_version != KUA_EXTENSION_ABI_V1 || api->struct_size < sizeof(KUA_ExtensionApi) ||
            !api->initialize) {
            log_runtime_message(2, "Extension ABI mismatch or incomplete descriptor.");
            continue;
        }

        auto host_context = std::make_unique<ExtensionHostContext>();
        host_context->extension_id = api->extension_id ? api->extension_id : "<unnamed>";
        auto extension_host_api = std::make_unique<KUA_HostApi>(g_host_api);
        extension_host_api->user_data = host_context.get();
        g_live_extension_contexts.insert(host_context.get());

        if (kua::proxy_internal::detail::invoke_extension_callback("initialize", api->initialize,
                                                                   extension_host_api.get()) == 0) {
            host_context->shutting_down = true;
            g_extension_services.unregister_owner_services(host_context.get());
            g_extension_services.remove_owner_observers(host_context.get());
            host_context->active = false;
            g_live_extension_contexts.erase(host_context.get());
            log_runtime_message(2, ("Extension initialization failed: " + host_context->extension_id).c_str());
            continue;
        }

        const std::string extension_id = host_context->extension_id;
        g_extensions.push_back({module.release(), api, std::move(extension_host_api), std::move(host_context)});
        log_runtime_message(1, ("Loaded extension: " + extension_id).c_str());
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

void notify_extensions_reset()
{
    for (const auto& extension : g_extensions) {
        if (extension.handle && extension.api && extension.api->on_editor_reset)
            kua::proxy_internal::detail::invoke_extension_callback("on_editor_reset", extension.api->on_editor_reset,
                                                                   current_editor_kind());
    }
}

uint64_t extension_service_register(void* host_context, const char* service_id, uint32_t service_version,
                                    const void* service_api, uint32_t service_api_size)
{
    if (!wxIsMainThread())
        return 0;
    ExtensionHostContext* context = resolve_extension_host_context(host_context);
    std::string identifier;
    if (!context || !context->active || context->shutting_down || !copy_service_identifier(service_id, &identifier) ||
        service_version == 0 || !service_api || service_api_size == 0 || service_api_size > 1024u * 1024u)
        return 0;

    return g_extension_services.register_service(context, identifier, service_version, service_api, service_api_size);
}

int32_t extension_service_unregister(void* host_context, uint64_t registration)
{
    if (!wxIsMainThread())
        return -1;
    ExtensionHostContext* context = resolve_extension_host_context(host_context);
    if (!context || !context->active || context->shutting_down || registration == 0)
        return -1;
    return g_extension_services.unregister_service(context, registration) ? 1 : 0;
}

int32_t extension_service_find(void* host_context, const char* service_id, uint32_t min_version, uint32_t max_version,
                               uint64_t* registration, uint32_t* service_version, const void** service_api,
                               uint32_t* service_api_size)
{
    if (registration)
        *registration = 0;
    if (service_version)
        *service_version = 0;
    if (service_api)
        *service_api = nullptr;
    if (service_api_size)
        *service_api_size = 0;

    if (!wxIsMainThread())
        return -1;
    ExtensionHostContext* context = resolve_extension_host_context(host_context);
    std::string identifier;
    if (!context || !context->active || context->shutting_down || !registration || !service_version || !service_api ||
        !service_api_size || !copy_service_identifier(service_id, &identifier) ||
        !valid_service_version_range(min_version, max_version))
        return -1;

    ExtensionServiceLookup lookup{};
    if (!g_extension_services.find_service(identifier, min_version, max_version, &lookup))
        return 0;

    *registration = lookup.registration;
    *service_version = lookup.version;
    *service_api = lookup.api;
    *service_api_size = lookup.api_size;
    return 1;
}

uint64_t extension_service_observe(void* host_context, const char* service_id, uint32_t min_version,
                                   uint32_t max_version, KUA_ExtensionServiceAvailabilityCallback callback,
                                   void* user_data)
{
    if (!wxIsMainThread())
        return 0;
    ExtensionHostContext* context = resolve_extension_host_context(host_context);
    std::string identifier;
    if (!context || !context->active || context->shutting_down || !copy_service_identifier(service_id, &identifier) ||
        !valid_service_version_range(min_version, max_version) || !callback)
        return 0;

    return g_extension_services.observe_service(context, identifier, min_version, max_version, callback, user_data);
}

int32_t extension_service_unobserve(void* host_context, uint64_t subscription)
{
    if (!wxIsMainThread())
        return -1;
    ExtensionHostContext* context = resolve_extension_host_context(host_context);
    if (!context || !context->active || subscription == 0)
        return -1;
    return g_extension_services.unobserve_service(context, subscription) ? 1 : 0;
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
        if (it->host_context) {
            it->host_context->shutting_down = true;
            // Publish UNAVAILABLE before provider-owned service state is released by shutdown().
            g_extension_services.unregister_owner_services(it->host_context.get());
        }

        if (it->handle && it->api && it->api->shutdown) {
            if (smoke_logging_enabled())
                log_runtime_message(1, "Smoke: invoking extension shutdown callback.");
            kua::proxy_internal::detail::invoke_extension_callback("shutdown", it->api->shutdown);
            if (smoke_logging_enabled())
                log_runtime_message(1, "Smoke: extension shutdown callback returned.");
        }

        if (it->host_context) {
            g_extension_services.remove_owner_observers(it->host_context.get());
            it->host_context->active = false;
        }
    }
    // Keep native modules loaded until process exit. KiCad may still retain
    // RTTI/vtable references originating in an extension.
}

} // namespace kua::proxy_internal

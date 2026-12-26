#include <kicad_unstable_api/plugin_metadata.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

extern "C" const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi);

namespace
{
constexpr uint64_t kEditorFrame = UINT64_C(0x100);
constexpr uint64_t kManager = UINT64_C(0x200);
constexpr uint64_t kObserver = UINT64_C(0x300);

std::vector<std::string> g_calls;
KUA_UiWindowEventCallback g_window_callback = nullptr;
void* g_window_callback_data = nullptr;
const KUA_ExtensionApi* g_extension = nullptr;
bool g_reset_during_add = false;
bool g_destroy_during_add = false;
uint64_t g_next_window = UINT64_C(0x1000);

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            std::fprintf(stderr, "check failed at %s:%d: %s\\n", __FILE__, __LINE__, #condition);                    \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (false)

void record(const char* name) { g_calls.emplace_back(name); }
void unused_api() {}
void host_log(int32_t, const char*) { record("log"); }

uint64_t window_observe(uint64_t frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    record("observe");
    if (frame != kEditorFrame || !callback || !user_data)
        return 0;
    g_window_callback = callback;
    g_window_callback_data = user_data;
    return kObserver;
}

int32_t window_unobserve(uint64_t token)
{
    record("unobserve");
    return token == kObserver ? 1 : -1;
}

uint64_t window_create(uint64_t, uint32_t, int32_t, const char*, int32_t)
{
    record("create");
    return g_next_window++;
}

int32_t window_destroy(uint64_t)
{
    record("destroy");
    return 1;
}

int32_t window_set_position(uint64_t, int32_t, int32_t)
{
    record("set_position");
    return 1;
}

int32_t window_set_size(uint64_t, int32_t, int32_t)
{
    record("set_size");
    return 1;
}

uint64_t aui_get_manager(uint64_t frame)
{
    record("get_manager");
    return frame == kEditorFrame ? kManager : 0;
}

int32_t aui_add_pane(uint64_t, uint64_t, const KUA_AuiPaneOptions*)
{
    record("add_pane");

    if (g_reset_during_add) {
        const size_t before_mismatched_reset = g_calls.size();
        g_extension->on_editor_reset(KUA_EDITOR_PCB);
        if (g_calls.size() != before_mismatched_reset)
            record("mismatched_reset_called_ui");
        g_extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    }

    if (g_destroy_during_add && g_window_callback) {
        const size_t before_destroying = g_calls.size();
        g_window_callback(kEditorFrame, KUA_UI_WINDOW_DESTROYING, g_window_callback_data);
        if (g_calls.size() == before_destroying)
            record("destroy_callback_no_ui");
        else
            record("destroy_callback_called_ui");
    }

    // Fail after the extension has registered its observer and created both
    // owned panels. This drives the real sample cleanup path deterministically.
    return 0;
}

int32_t aui_detach_pane(uint64_t manager, uint64_t)
{
    record("detach");
    return manager == kManager ? 1 : -1;
}

int32_t aui_update(uint64_t manager)
{
    record("aui_update");
    return manager == kManager ? 1 : -1;
}

size_t first_call(const char* name)
{
    const auto it = std::find(g_calls.begin(), g_calls.end(), name);
    return it == g_calls.end() ? g_calls.size() : static_cast<size_t>(it - g_calls.begin());
}

int32_t count_call(const char* name)
{
    return static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), name));
}

template <typename T>
T unused()
{
    return reinterpret_cast<T>(&unused_api);
}

void fill_docking_api(KUA_DockingApi& api)
{
    api.ui_aui_get_manager = &aui_get_manager;
    api.ui_aui_add_pane = &aui_add_pane;
    api.ui_aui_detach_pane = &aui_detach_pane;
    api.ui_aui_update = &aui_update;
    api.ui_aui_get_pane_state = unused<decltype(api.ui_aui_get_pane_state)>();
    api.ui_aui_insert_pane = unused<decltype(api.ui_aui_insert_pane)>();
    api.ui_aui_pane_show = unused<decltype(api.ui_aui_pane_show)>();
    api.ui_aui_save_perspective = unused<decltype(api.ui_aui_save_perspective)>();
    api.ui_aui_load_perspective = unused<decltype(api.ui_aui_load_perspective)>();
    api.ui_aui_get_pane_count = unused<decltype(api.ui_aui_get_pane_count)>();
    api.ui_aui_get_pane_window = unused<decltype(api.ui_aui_get_pane_window)>();
    api.ui_aui_pane_get_details = unused<decltype(api.ui_aui_pane_get_details)>();
    api.ui_aui_pane_get_caption = unused<decltype(api.ui_aui_pane_get_caption)>();
    api.ui_aui_pane_set_caption = unused<decltype(api.ui_aui_pane_set_caption)>();
    api.ui_aui_pane_set_sizes = unused<decltype(api.ui_aui_pane_set_sizes)>();
    api.ui_aui_pane_set_floating_geometry = unused<decltype(api.ui_aui_pane_set_floating_geometry)>();
    api.ui_aui_pane_set_flags = unused<decltype(api.ui_aui_pane_set_flags)>();
    api.ui_aui_save_pane_info = unused<decltype(api.ui_aui_save_pane_info)>();
    api.ui_aui_load_pane_info = unused<decltype(api.ui_aui_load_pane_info)>();
    api.ui_aui_maximize_pane = unused<decltype(api.ui_aui_maximize_pane)>();
    api.ui_aui_restore_pane = unused<decltype(api.ui_aui_restore_pane)>();
    api.ui_aui_restore_maximized_pane = unused<decltype(api.ui_aui_restore_maximized_pane)>();
    api.ui_aui_pane_apply_preset = unused<decltype(api.ui_aui_pane_apply_preset)>();
    api.ui_aui_pane_set_icon = unused<decltype(api.ui_aui_pane_set_icon)>();
    api.ui_aui_pane_clear_icon = unused<decltype(api.ui_aui_pane_clear_icon)>();
    api.ui_aui_pane_set_dock_location = unused<decltype(api.ui_aui_pane_set_dock_location)>();
}

void fill_windows_api(KUA_WindowsApi& api)
{
    api.ui_window_create = &window_create;
    api.ui_window_destroy = &window_destroy;
    api.ui_window_observe = &window_observe;
    api.ui_window_unobserve = &window_unobserve;
    api.ui_window_set_position = &window_set_position;
    api.ui_window_set_size = &window_set_size;
}

void reset_scenario()
{
    g_calls.clear();
    g_window_callback = nullptr;
    g_window_callback_data = nullptr;
    g_reset_during_add = false;
    g_destroy_during_add = false;
    g_next_window = UINT64_C(0x1000);
}
} // namespace

int main()
{
    KUA_CoreApi core{};
    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.log = &host_log;

    KUA_WindowsApi windows{};
    fill_windows_api(windows);

    KUA_DockingApi docking{};
    fill_docking_api(docking);

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    host.windows = &windows;
    host.docking = &docking;

    g_extension = KUA_GetExtension(KUA_EXTENSION_ABI_V1);
    CHECK(g_extension != nullptr);
    CHECK(g_extension->initialize != nullptr);
    CHECK(g_extension->on_editor_window_created != nullptr);
    CHECK(g_extension->on_editor_reset != nullptr);
    CHECK(g_extension->shutdown != nullptr);
    CHECK(g_extension->initialize(&host) == 1);

    KUA_EditorContext context{};
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = kEditorFrame;

    // Normal editor reset must unobserve, detach each owned pane, then destroy
    // the corresponding child windows. A reset for the other editor is ignored.
    reset_scenario();
    g_reset_during_add = true;
    g_extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(count_call("mismatched_reset_called_ui") == 0);
    CHECK(count_call("unobserve") == 1);
    CHECK(count_call("detach") == 2);
    CHECK(count_call("destroy") == 2);
    CHECK(first_call("unobserve") < first_call("detach"));
    CHECK(first_call("detach") < first_call("destroy"));
    CHECK(first_call("destroy") < g_calls.size());

    // A DESTROYING notification invalidates local state only. It must not
    // unobserve, detach or destroy children while the parent frame is dying.
    reset_scenario();
    g_destroy_during_add = true;
    g_extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(count_call("destroy_callback_no_ui") == 1);
    CHECK(count_call("destroy_callback_called_ui") == 0);
    CHECK(count_call("unobserve") == 0);
    CHECK(count_call("detach") == 0);
    CHECK(count_call("destroy") == 0);

    const size_t before_reset_after_destroy = g_calls.size();
    g_extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_calls.size() == before_reset_after_destroy);

    // Final host shutdown runs after normal KUA callbacks are disabled and
    // must not issue UI calls, even after frame state has been invalidated.
    g_extension->shutdown();
    CHECK(g_calls.size() == before_reset_after_destroy);
    return 0;
}

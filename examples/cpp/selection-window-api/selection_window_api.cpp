/**
 * @file selection_window_api.cpp
 * @brief Demonstrate selection mutators and borrowed wxWindow handle conversion.
 */

#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/kua.hpp>

#include <pybind11/pybind11.h>

#include <wx/panel.h>
#include <wx/weakref.h>
#include <wx/window.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

namespace py = pybind11;

namespace
{

constexpr uint32_t kWatchCount = 8;
constexpr int32_t kMenuIdReselect = 73110;
constexpr int32_t kMenuIdClear = 73111;

struct SelectionWindowWatch
{
    bool active{};
    uint32_t editor_kind{};
    uint64_t editor_frame{};
    uint64_t menu_bar{};
    uint64_t menu{};
    bool menu_attached{};
    uint64_t reselect_binding{};
    uint64_t clear_binding{};
    uint64_t window_observer{};
    wxWeakRef<wxPanel> probe_panel;
};

struct SelectionIdentity
{
    char item_uuid[128]{};
    char item_class[128]{};
    char document_uuid[128]{};
    char sheet_path[1024]{};
};

const KUA_HostApi* g_host{};
SelectionWindowWatch g_watches[kWatchCount]{};

void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

void log_result(const char* operation, int32_t result)
{
    char message[192]{};
    std::snprintf(message, sizeof(message), "selection-window-api: %s result=%d", operation, result);
    log_message(result > 0 ? 1 : 2, message);
}

void clear_watch(SelectionWindowWatch* watch)
{
    if (!watch)
        return;

    watch->active = false;
    watch->editor_kind = 0;
    watch->editor_frame = 0;
    watch->menu_bar = 0;
    watch->menu = 0;
    watch->menu_attached = false;
    watch->reselect_binding = 0;
    watch->clear_binding = 0;
    watch->window_observer = 0;
    watch->probe_panel = nullptr;
}

SelectionWindowWatch* allocate_watch()
{
    for (uint32_t i = 0; i < kWatchCount; ++i) {
        if (!g_watches[i].active && g_watches[i].editor_frame == 0)
            return &g_watches[i];
    }

    return nullptr;
}

bool get_first_selection_identity(SelectionWindowWatch* watch, SelectionIdentity* identity)
{
    if (!watch || !identity || !g_host || !g_host->editor)
        return false;

    const int32_t count = g_host->editor->ui_selection_get_count(watch->editor_frame);
    if (count <= 0)
        return false;

    const int32_t result = g_host->editor->ui_selection_get_item_identity(
        watch->editor_frame, 0, identity->item_uuid, sizeof(identity->item_uuid), identity->item_class,
        sizeof(identity->item_class), identity->document_uuid, sizeof(identity->document_uuid), identity->sheet_path,
        sizeof(identity->sheet_path));

    return result == 1;
}

/**
 * @brief Reselect the first selected item through the document-scoped selection API.
 *
 * The item identity and full Eeschema sheet path are copied from the current
 * selection. The example deselects and reselects the same item, ending with
 * the original selected state while demonstrating both values of the
 * selected argument to ui_selection_set_item_selected.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
void reselect_first_item(void* user_data)
{
    auto* watch = static_cast<SelectionWindowWatch*>(user_data);
    if (!watch || !watch->active || !g_host)
        return;

    SelectionIdentity identity;
    if (!get_first_selection_identity(watch, &identity)) {
        log_message(2, "selection-window-api: select an item before running the selection command");
        return;
    }

    const int32_t deselect_result = g_host->editor->ui_selection_set_item_selected(
        watch->editor_frame, identity.document_uuid, identity.sheet_path, identity.item_uuid, 0);
    log_result("ui_selection_set_item_selected(selected=0)", deselect_result);

    if (deselect_result != 1)
        return;

    const int32_t select_result = g_host->editor->ui_selection_set_item_selected(
        watch->editor_frame, identity.document_uuid, identity.sheet_path, identity.item_uuid, 1);
    log_result("ui_selection_set_item_selected(selected=1)", select_result);
}

/**
 * @brief Clear the current selection using its copied document/sheet context.
 *
 * The command requires at least one selected item so the sample can obtain
 * the correct root document UUID and full Eeschema sheet-instance path.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
void clear_selection(void* user_data)
{
    auto* watch = static_cast<SelectionWindowWatch*>(user_data);
    if (!watch || !watch->active || !g_host)
        return;

    SelectionIdentity identity;
    if (!get_first_selection_identity(watch, &identity)) {
        log_message(2, "selection-window-api: select an item before clearing the selection");
        return;
    }

    const int32_t result =
        g_host->editor->ui_selection_clear(watch->editor_frame, identity.document_uuid, identity.sheet_path);
    log_result("ui_selection_clear", result);
}

bool detach_and_destroy_menu(SelectionWindowWatch* watch)
{
    if (!watch || !g_host || !watch->menu)
        return true;

    if (watch->menu_attached) {
        const int32_t count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
        if (count < 0)
            return false;

        bool found = false;
        for (int32_t index = 0; index < count; ++index) {
            if (g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, static_cast<uint32_t>(index)) == watch->menu) {
                if (g_host->menus->ui_menu_bar_remove(watch->menu_bar, static_cast<uint32_t>(index)) != 1)
                    return false;

                found = true;
                break;
            }
        }

        if (!found)
            return false;

        watch->menu_attached = false;
    }

    if (g_host->menus->ui_menu_destroy(watch->menu) != 1)
        return false;

    watch->menu = 0;
    return true;
}

bool stop_watch(SelectionWindowWatch* watch)
{
    if (!watch || !watch->active || !g_host)
        return false;

    if (watch->reselect_binding) {
        if (g_host->menus->ui_menu_unbind(watch->reselect_binding) != 1)
            return false;
        watch->reselect_binding = 0;
    }

    if (watch->clear_binding) {
        if (g_host->menus->ui_menu_unbind(watch->clear_binding) != 1)
            return false;
        watch->clear_binding = 0;
    }

    if (!detach_and_destroy_menu(watch))
        return false;

    if (wxPanel* probe = watch->probe_panel.get()) {
        probe->Destroy();
        watch->probe_panel = nullptr;
    }

    if (watch->window_observer) {
        if (g_host->windows->ui_window_unobserve(watch->window_observer) != 1)
            return false;
        watch->window_observer = 0;
    }

    clear_watch(watch);
    return true;
}

/**
 * @brief Invalidate local state when the borrowed editor root begins destruction.
 *
 * The host revokes frame-scoped menu/window handles as the root is destroyed.
 * No KUA UI function is called from this notification.
 */
void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    auto* watch = static_cast<SelectionWindowWatch*>(user_data);
    if (!watch || !watch->active || window != watch->editor_frame || event_kind != KUA_UI_WINDOW_DESTROYING)
        return;

    clear_watch(watch);
}

/**
 * @brief Validate capabilities used by this example.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->editor ||
        !host->windows || !host->menus)
        return 0;

    if (!host->editor->ui_selection_get_count || !host->editor->ui_selection_get_item_identity ||
        !host->editor->ui_selection_set_item_selected || !host->editor->ui_selection_clear ||
        !host->windows->ui_window_get_handle || !host->windows->ui_window_get_native_window ||
        !host->windows->ui_window_observe || !host->windows->ui_window_unobserve || !host->menus->ui_menu_bar_get ||
        !host->menus->ui_menu_create || !host->menus->ui_menu_append || !host->menus->ui_menu_bar_append ||
        !host->menus->ui_menu_bar_get_menu_count || !host->menus->ui_menu_bar_get_menu ||
        !host->menus->ui_menu_bar_remove || !host->menus->ui_menu_destroy || !host->menus->ui_menu_bind ||
        !host->menus->ui_menu_unbind)
        return 0;

    for (auto& watch : g_watches)
        clear_watch(&watch);

    g_host = host;
    return 1;
}

/**
 * @brief Create the example menu and demonstrate borrowed wxWindow handle conversion.
 *
 * The example creates a hidden extension-owned wxPanel under the borrowed editor
 * root, converts its wxWindow pointer to a KUA handle, then resolves that handle
 * back to the same borrowed pointer. The panel is destroyed during editor reset;
 * the root itself is never owned or destroyed by the extension.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    for (auto& existing : g_watches) {
        if (existing.active && existing.editor_frame == context->editor_window)
            return;
    }

    SelectionWindowWatch* watch = allocate_watch();
    if (!watch) {
        log_message(2, "selection-window-api: no free editor watch slot");
        return;
    }

    clear_watch(watch);
    watch->active = true;
    watch->editor_kind = context->editor_kind;
    watch->editor_frame = context->editor_window;

    watch->window_observer = g_host->windows->ui_window_observe(watch->editor_frame, on_window_event, watch);
    if (!watch->window_observer)
        goto failed;

    {
        const kua::borrowed_wx_window parent = kua::editor_window(g_host, context);
        wxWindow* native_parent = parent.get();
        if (!native_parent)
            goto failed;

        auto* probe = new wxPanel(native_parent, wxID_ANY, wxDefaultPosition, wxSize(1, 1));
        probe->Hide();
        watch->probe_panel = probe;

        const uint64_t probe_handle = g_host->windows->ui_window_get_handle(probe);
        auto* round_trip = static_cast<wxWindow*>(g_host->windows->ui_window_get_native_window(probe_handle));

        if (!probe_handle || round_trip != probe) {
            log_message(2, "selection-window-api: borrowed wxWindow pointer round-trip failed");
            goto failed;
        }

        log_message(1, "selection-window-api: borrowed wxWindow pointer round-trip succeeded");
    }

    watch->menu_bar = g_host->menus->ui_menu_bar_get(watch->editor_frame);
    if (!watch->menu_bar)
        goto failed;

    watch->menu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (!watch->menu)
        goto failed;

    if (g_host->menus->ui_menu_append(watch->menu, kMenuIdReselect, "Reselect first selected item",
                                      "Deselect and reselect the first current selection item",
                                      KUA_UI_MENU_NORMAL) != 1)
        goto failed;

    if (g_host->menus->ui_menu_append(watch->menu, kMenuIdClear, "Clear current selection",
                                      "Clear selection using copied document and sheet identity",
                                      KUA_UI_MENU_NORMAL) != 1)
        goto failed;

    if (g_host->menus->ui_menu_bar_append(watch->menu_bar, watch->menu, "KUA Selection APIs") != 1)
        goto failed;
    watch->menu_attached = true;

    watch->reselect_binding =
        g_host->menus->ui_menu_bind(watch->editor_frame, kMenuIdReselect, reselect_first_item, watch);
    if (!watch->reselect_binding)
        goto failed;

    watch->clear_binding = g_host->menus->ui_menu_bind(watch->editor_frame, kMenuIdClear, clear_selection, watch);
    if (!watch->clear_binding)
        goto failed;

    log_message(1, "selection-window-api: installed selection and window API commands");
    return;

failed:
    if (!stop_watch(watch))
        log_message(2, "selection-window-api: cleanup remains pending until frame destruction");
    log_message(3, "selection-window-api: unable to install the example in this editor");
}

void on_editor_reset(uint32_t editor_kind)
{
    for (auto& watch : g_watches) {
        if (watch.active && watch.editor_kind == editor_kind && !stop_watch(&watch))
            log_message(2, "selection-window-api: editor reset cleanup will retry at frame destruction");
    }
}

/**
 * @brief Clear extension-local state at final shutdown.
 *
 * The host revokes frame-scoped registrations before shutdown. No KUA UI
 * calls are made after ordinary callbacks have been disabled.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
void shutdown_extension()
{
    for (auto& watch : g_watches) {
        if (wxPanel* probe = watch.probe_panel.get()) {
            probe->Destroy();
            watch.probe_panel = nullptr;
        }

        clear_watch(&watch);
    }

    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

/**
 * @brief Expose the selection-window example's native API identity to Python.
 *
 * The same module exports KUA_GetExtension for the native loader and
 * PyInit_kua_cpp_selection_window_api for CPython. pybind11 creates independent
 * module state for each isolated plugin interpreter.
 *
 * @example examples/cpp/selection-window-api/selection_window_api.cpp
 */
PYBIND11_MODULE(kua_cpp_selection_window_api, module, py::multiple_interpreters::per_interpreter_gil())
{
    auto counter = std::make_shared<std::uint64_t>(0);

    module.def("plugin_id", []() { return "org.kicad-unstable-api.examples.cpp-selection-window-api"; });
    module.def("native_api_family", []() { return "Eeschema selection and window"; });
    module.def("native_operation", [](int value) { return value * 3; });
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error", []() -> std::int64_t { throw std::runtime_error("expected example plugin exception"); });
}

#include "real_smoke_test_support.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace kua::smoke;

namespace
{

#if defined(KUA_SMOKE_WITH_WX)
void schedule_graceful_exit(uint32_t editor_kind,
                           wxWeakRef<wxWindow> weak_frame,
                           int delay_ms = 10000);

void graceful_close_top_level_windows(uint32_t editor_kind,
                                      wxWeakRef<wxWindow> weak_frame,
                                      bool modal_loop_was_ended = false)
{
    if (!wxTheApp)
        return;

    if (modal_loop_was_ended)
        record("graceful-modal-dialog-loop-unwound", editor_kind);

    // KiCad's setup wizard runs a nested modal loop. Close(true) dispatches
    // wxEVT_WIZARD_CANCEL, whose KiCad handler opens a confirmation dialog.
    // End the modal dialog directly, then continue after RunWizard() unwinds.
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst();
         node; node = node->GetNext())
    {
        wxWindow* window = node->GetData();
        auto* dialog = dynamic_cast<wxDialog*>(window);
        if (!dialog || !dialog->IsModal())
            continue;

        const wxClassInfo* info = window->GetClassInfo();
        wxString class_name("unknown");
        if (info)
            class_name = info->GetClassName();
        const auto class_utf8 = class_name.utf8_str();
        char details[160]{};
        std::snprintf(details, sizeof(details), "class=%s",
                      class_utf8.data() ? class_utf8.data() : "unknown");
        record("graceful-modal-dialog-end-begin", editor_kind, details);
        dialog->EndModal(wxID_CANCEL);
        record("graceful-modal-dialog-end-requested", editor_kind, details);
        // Do not close the editor from the nested wizard/OnPgmInit stack.
        // Wait for the startup routine to return to the normal app loop.
        schedule_graceful_exit(editor_kind, weak_frame);
        return;
    }

    // Process the deferred wizard Destroy() that KiCad issues immediately
    // after RunWizard() returns, before enumerating the remaining frames.
    wxYieldIfNeeded();
    std::vector<wxWeakRef<wxWindow>> top_level_windows;
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst();
         node; node = node->GetNext())
    {
        if (wxWindow* window = node->GetData())
            top_level_windows.emplace_back(window);
    }

    int32_t close_requested = 0;
    int32_t close_failed = 0;
    // Close modal/auxiliary windows before the active editor frame.
    for (int pass = 0; pass < 2; ++pass)
    {
        for (size_t index = 0; index < top_level_windows.size(); ++index)
        {
            wxWeakRef<wxWindow>& weak_window = top_level_windows[index];
            wxWindow* window = weak_window.get();
            if (!window || window->IsBeingDeleted())
                continue;

            const bool is_editor_frame = window == weak_frame.get();
            if ((pass == 0 && is_editor_frame) || (pass == 1 && !is_editor_frame))
                continue;

            const wxClassInfo* class_info = window->GetClassInfo();
            wxWindow* parent = window->GetParent();
            const wxClassInfo* parent_info = parent ? parent->GetClassInfo() : nullptr;
            wxString class_name("unknown");
            if (class_info)
                class_name = class_info->GetClassName();
            wxString parent_class("none");
            if (parent_info)
                parent_class = parent_info->GetClassName();
            const auto class_utf8 = class_name.utf8_str();
            const auto parent_utf8 = parent_class.utf8_str();
            char details[256]{};
            std::snprintf(details, sizeof(details),
                          "index=%zu|class=%s|parent=%s|shown=%d|editor_frame=%d",
                          index,
                          class_utf8.data() ? class_utf8.data() : "unknown",
                          parent_utf8.data() ? parent_utf8.data() : "none",
                          window->IsShown() ? 1 : 0,
                          is_editor_frame ? 1 : 0);
            record("graceful-window-close-begin", editor_kind, details);

            const bool close_ok = window->Close(true);
            if (close_ok)
            {
                ++close_requested;
                record("graceful-window-close-requested", editor_kind, details);
            }
            else
            {
                ++close_failed;
                record("graceful-window-close-failed", editor_kind, details);
            }

            wxYieldIfNeeded();
            wxWindow* remaining = weak_window.get();
            char processed[256]{};
            std::snprintf(processed, sizeof(processed),
                          "index=%zu|closed=%d|weak_alive=%d|being_deleted=%d",
                          index, close_ok ? 1 : 0, remaining ? 1 : 0,
                          remaining && remaining->IsBeingDeleted() ? 1 : 0);
            record("graceful-window-close-processed", editor_kind, processed);
        }
    }

    char close_details[128]{};
    std::snprintf(close_details, sizeof(close_details),
                  "top_level=%zu|close_requested=%d|close_failed=%d",
                  top_level_windows.size(), close_requested, close_failed);
    record(close_requested > 0 && close_failed == 0
               ? "graceful-windows-close-requested"
               : "graceful-windows-close-failed",
           editor_kind, close_details);
    if (wxTheApp)
        wxTheApp->ExitMainLoop();
}

class KuaSmokeGracefulExitTimer final : public wxTimer
{
public:
    void Arm(uint32_t editor_kind, const wxWeakRef<wxWindow>& weak_frame, int delay_ms)
    {
        editor_kind_ = editor_kind;
        weak_frame_ = weak_frame;
        Stop();
        StartOnce(delay_ms);
    }

    void Notify() override
    {
        if (!wxTheApp)
            return;

        record("graceful-exit-requested", editor_kind_, "deferred_until_startup_complete");
        wxTheApp->SetExitOnFrameDelete(true);
        graceful_close_top_level_windows(editor_kind_, weak_frame_);
    }

private:
    uint32_t editor_kind_ = KUA_EDITOR_UNKNOWN;
    wxWeakRef<wxWindow> weak_frame_;
};

KuaSmokeGracefulExitTimer g_graceful_exit_timer;

void schedule_graceful_exit(uint32_t editor_kind, wxWeakRef<wxWindow> weak_frame, int delay_ms)
{
    char details[64]{};
    std::snprintf(details, sizeof(details), "delay_ms=%d", delay_ms);
    record("graceful-exit-deferred", editor_kind, details);
    g_graceful_exit_timer.Arm(editor_kind, weak_frame, delay_ms);
}
#endif

int initialize(const KUA_HostApi* host)
{
    auto& state = runtime();
    record("initialize-entered", host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN));
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || host->struct_size < sizeof(KUA_HostApi) ||
        !host->overlay_create || !host->overlay_destroy || !host->overlay_set_style || !host->overlay_line ||
        !host->overlay_circle || !host->overlay_rectangle || !host->ui_window_get_top_level_windows ||
        !host->ui_window_observe || !host->ui_window_unobserve || !host->ui_menu_append_submenu ||
        !host->ui_menu_insert_submenu || !host->ui_menu_bar_replace || !host->ui_view_get_scale ||
        !host->ui_aui_pane_get_details || !host->ui_aui_pane_get_caption || !host->ui_aui_pane_set_caption ||
        !host->ui_aui_pane_set_sizes || !host->ui_aui_pane_set_floating_geometry || !host->ui_aui_pane_set_flags ||
        !host->ui_aui_save_pane_info || !host->ui_aui_load_pane_info || !host->ui_aui_maximize_pane ||
        !host->ui_aui_restore_pane || !host->ui_aui_restore_maximized_pane || !host->ui_aui_pane_apply_preset ||
        !host->ui_aui_pane_set_icon || !host->ui_aui_pane_clear_icon || !host->ui_view_get_center ||
        !host->ui_view_get_screen_pixel_size || !host->ui_view_get_viewport || !host->ui_view_refresh ||
        !host->overlay_segment || !host->overlay_arc || !host->overlay_polygon || !host->overlay_polyline ||
        !host->overlay_bitmap_text || !host->ui_view_set_layer_visible || !host->ui_view_set_layer_display_only ||
        !host->ui_document_get_path || !host->ui_document_get_identity || !host->ui_document_is_modified ||
        !host->ui_view_set_scale || !host->ui_view_set_center || !host->ui_property_grid_bind_changing_event ||
        !host->ui_symbol_editor_open) {
        record("initialize-rejected", host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN),
               "invalid-host-api-descriptor");
        return 0;
    }

    if (host->ui_property_grid_bind_changing_event(0, nullptr, nullptr) != 0)
        return 0;

    state.host = host;
    state.editor_kind = host->editor_kind;
    state.shutdown_attached_menu = 0;
    state.shutdown_detached_menu = 0;
    state.shutdown_attached_submenu = 0;
    record("initialize", host->editor_kind, host->host_build_tag ? host->host_build_tag : "");
    return 1;
}

void on_window(const KUA_EditorContext* context)
{
    if (!context || context->struct_size < sizeof(KUA_EditorContext))
        return;

    auto& state = runtime();
    const DocumentViewResult document_view = run_document_view_smoke(state, context);
    const WindowSmokeResult window_result = run_window_controls_smoke(state, document_view.frame_window);
    const AuiSmokeResult aui = run_aui_smoke(state, context, document_view.frame_window, window_result);
    const MenuSmokeResult menus = run_menu_smoke(state, context, document_view.frame_window);
    const PropertyGridSmokeResult properties = run_property_grid_smoke(state, context, document_view.frame_window);
    WindowSmokeResult windows = window_result;
    finish_window_smoke(state, document_view.frame_window, windows);

    const uint64_t symbol_editor_first = state.host->ui_symbol_editor_open(document_view.frame_window);
    const uint64_t symbol_editor_second = state.host->ui_symbol_editor_open(document_view.frame_window);
    char symbol_editor_class[128]{};
    const int32_t symbol_editor_class_read =
        symbol_editor_first ? state.host->ui_window_get_class_name(symbol_editor_first, symbol_editor_class,
                                                                   sizeof(symbol_editor_class))
                            : -1;
    const bool is_eeschema = context->editor_kind == KUA_EDITOR_SCHEMATIC;
    const bool symbol_editor_class_match =
        symbol_editor_class_read > 0 && std::string(symbol_editor_class).find("SYMBOL_EDIT_FRAME") != std::string::npos;
    const bool symbol_editor_open_ok =
        is_eeschema
            ? symbol_editor_first != 0 && symbol_editor_first == symbol_editor_second && symbol_editor_class_match
            : symbol_editor_first == 0 && symbol_editor_second == 0;
    state.symbol_editor_open_ok = symbol_editor_open_ok ? 1 : 0;
    state.symbol_editor_handle = symbol_editor_first;
    char symbol_editor_details[256]{};
    std::snprintf(symbol_editor_details, sizeof(symbol_editor_details), "open=%d|reuse=%d|class=%d|unsupported=%d",
                  symbol_editor_open_ok ? 1 : 0,
                  is_eeschema && symbol_editor_first == symbol_editor_second && symbol_editor_first ? 1 : 0,
                  is_eeschema && symbol_editor_class_match ? 1 : 0,
                  !is_eeschema && !symbol_editor_first && !symbol_editor_second ? 1 : 0);
    record("symbol-editor-open-ready", context->editor_kind, symbol_editor_details);

    char ui_details[3072]{};
    const bool frame_window_valid = document_view.frame_window != 0;
    const bool ui_ok =
        frame_window_valid && document_view.document_ops_ok && document_view.document_identity_ok &&
        document_view.document_summary_ok && document_view.view_coordinates_ok && document_view.view_invalids_ok &&
        document_view.view_state_ok && document_view.view_state_invalids_ok && document_view.view_navigation_ok &&
        document_view.view_navigation_invalids_ok && document_view.view_layer_ops_ok &&
        document_view.view_layer_invalids_ok && document_view.selection_ok && windows.top_level_initial > 0 &&
        windows.window_observer && windows.dialog && windows.dialog_shown > 0 && windows.dialog_hidden > 0 &&
        windows.dialog_enumerated && windows.notebook_ops_ok && windows.dialog_destroyed > 0 &&
        windows.stale_dialog_handle == -1 && state.destroy_event_handle_valid > 0 &&
        windows.expired_destroy_event_handle == -1 && aui.window_observer_removed > 0 &&
        state.window_shown_events > 0 && state.window_hidden_events > 0 && state.window_destroying_events > 0 &&
        windows.panel && windows.panel_destroyed > 0 && windows.notebook && windows.page_added > 0 &&
        windows.page_count == 1 && windows.class_read > 0 &&
        std::string(windows.class_name).find("wxNotebook") != std::string::npos && windows.native_controls_ok &&
        windows.sizer_replacement_ok && windows.sizer_owner_destroyed_ok && windows.sizer_ownership_ok &&
        aui.aui_owner_lifetime_ok && aui.pane_added > 0 && aui.aui_updated > 0 && aui.pane_detached > 0 &&
        aui.aui_ops_ok && menus.menu_attached > 0 && menus.menu_ops_ok && menus.shutdown_detached_item > 0 &&
        menus.menu_binding != 0 && menus.menu_dispatch_ok && menus.menu_unbound > 0 && menus.menu_lifetime_ok &&
        (!properties.property_grid || properties.property_result > 0);

    std::snprintf(
        ui_details, sizeof(ui_details),
        "frame=%d|document=%d|document_identity=%d|document_path_len=%d|document_modified=%d|"
        "view_coordinates=%d|view_invalids=%d|view_state=%d|view_state_invalids=%d|"
        "view_navigation=%d|view_navigation_invalids=%d|view_layer_ops=%d|"
        "view_layer_invalids=%d|selection=%d|top=%d|dialog=%d|shown=%d|hidden=%d|"
        "enumerated=%d|destroy=%d|stale=%d|probe=%d|probe_destroy=%d|probe_stale=%d|"
        "destroy_event_valid=%d|destroy_event_stale=%d|observer=%d|show_events=%d|"
        "hide_events=%d|destroy_events=%d|panel=%d|panel_destroyed=%d|page=%d|count=%d|"
        "notebook_ops=%d|class=%d|controls=%d|text=%d|checkbox=%d|choice=%d|"
        "window_ops=%d|sizer_replace=%d|sizer_destroy=%d|sizer_ownership=%d|aui=%d|"
        "aui_owner_lifetime=%d|pane=%d|update=%d|aui_enumeration=%d|pane_count=%d|"
        "enumerated_panes=%d|aui_floating=%d|aui_pane_serialization=%d|"
        "aui_pane_maximize=%d|aui_pane_invalids=%d|detach=%d|menu=%d|aui_ops=%d|"
        "menu_ops=%d|menu_replace=%d|menu_replace_invalids=%d|menu_owner_destroy=%d|"
        "menu_lifetime=%d|bind=%d|menu_dispatch=%d|menu_calls=%d|unbind=%d|property=%d|"
        "property_grid_typed=%d|property_grid_attributes=%d|"
        "property_grid_categories=%d|property_grid_events=%d|property_grid_changing=%d|"
        "property_grid_event_bind_valid=%d|property_grid_native_grid_found=%d|"
        "property_grid_event_target_found=%d|property_grid_event_property_found=%d|"
        "property_grid_event_process=%d|property_grid_event_count_delta=%d|"
        "property_grid_event_grid_match=%d|property_grid_event_kind_match=%d|"
        "property_grid_event_property_match=%d|property_grid_event_unbound=%d|"
        "property_grid_event_callbacks_stopped=%d|property_grid_panel_observer=%d|"
        "property_grid_owner_binding=%d|property_grid_event_owner_cleanup_armed=%d|"
        "property_grid_event_callback_property=%s",
        frame_window_valid ? 1 : 0, document_view.document_ops_ok ? 1 : 0, document_view.document_identity_ok ? 1 : 0,
        document_view.document_path_length, document_view.document_modified, document_view.view_coordinates_ok ? 1 : 0,
        document_view.view_invalids_ok ? 1 : 0, document_view.view_state_ok ? 1 : 0,
        document_view.view_state_invalids_ok ? 1 : 0, document_view.view_navigation_ok ? 1 : 0,
        document_view.view_navigation_invalids_ok ? 1 : 0, document_view.view_layer_ops_ok ? 1 : 0,
        document_view.view_layer_invalids_ok ? 1 : 0, document_view.selection_ok ? 1 : 0, windows.top_level_initial,
        windows.dialog ? 1 : 0, windows.dialog_shown, windows.dialog_hidden, windows.dialog_enumerated ? 1 : 0,
        windows.dialog_destroyed, windows.stale_dialog_handle, windows.destroy_probe ? 1 : 0,
        windows.destroy_probe_result, windows.stale_destroy_probe, state.destroy_event_handle_valid,
        windows.expired_destroy_event_handle, aui.window_observer_removed, state.window_shown_events,
        state.window_hidden_events, state.window_destroying_events, windows.panel ? 1 : 0, windows.panel_destroyed,
        windows.page_added, windows.page_count, windows.notebook_ops_ok, windows.class_read, windows.native_controls_ok,
        windows.text_control_ok, windows.check_box_ok, windows.choice_control_ok, windows.common_window_ops_ok,
        windows.sizer_replacement_ok, windows.sizer_owner_destroyed_ok, windows.sizer_ownership_ok, aui.manager ? 1 : 0,
        aui.aui_owner_lifetime_ok, aui.pane_added, aui.aui_updated, aui.aui_enumeration_ok, aui.pane_count,
        aui.enumerated_panes, aui.aui_floating_ok, aui.pane_serialization_ok ? 1 : 0, aui.pane_maximize_ok ? 1 : 0,
        aui.pane_advanced_invalids_ok ? 1 : 0, aui.pane_detached, menus.menu_attached, aui.aui_ops_ok,
        menus.menu_ops_ok, menus.menu_replace_ops_ok, menus.menu_replace_invalids_ok && menus.menu_replace_cleanup_ok,
        menus.menu_owner_destroy_ok, menus.menu_lifetime_ok, menus.menu_binding != 0 ? 1 : 0, menus.menu_dispatch_ok,
        menus.menu_callback_count, menus.menu_unbound, properties.property_result,
        properties.property_typed_result > 0 ? 1 : 0, properties.property_attributes_result > 0 ? 1 : 0,
        properties.property_categories_result > 0 ? 1 : 0, properties.property_grid_events_result > 0 ? 1 : 0,
        properties.property_grid_changing_result, properties.property_grid_event_bind_valid,
        properties.property_grid_native_grid_found, properties.property_grid_event_target_found,
        properties.property_grid_event_property_found, properties.property_grid_event_process_result,
        properties.property_grid_event_callback_count_delta, properties.property_grid_event_callback_grid_match,
        properties.property_grid_event_callback_kind_match, properties.property_grid_event_callback_property_match,
        properties.property_grid_event_unbound, properties.property_grid_event_callbacks_stopped,
        properties.property_grid_panel_observer, properties.property_grid_owner_binding,
        state.property_grid_event_owner_cleanup_binding != 0 ? 1 : 0, state.property_grid_event_property);
    record(ui_ok ? "native-ui-ready" : "native-ui-failed",
           context->editor_kind, ui_details);
#if defined(KUA_SMOKE_WITH_WX)
    const char* graceful_exit = std::getenv("KUA_SMOKE_GRACEFUL_EXIT");
    if (ui_ok && graceful_exit && std::strcmp(graceful_exit, "1") == 0 && wxTheApp)
    {
        const uint32_t editor_kind = context->editor_kind;
        wxWeakRef<wxWindow> weak_frame(static_cast<wxWindow*>(context->frame));
        schedule_graceful_exit(editor_kind, weak_frame);
    }
#endif
}

void on_symbol_editor_window_created(const KUA_EditorContext* context)
{
    auto& state = runtime();
    uint64_t handle = 0;
    char class_name[128]{};
    int32_t class_read = -1;

    if (context && context->struct_size >= sizeof(KUA_EditorContext) &&
        context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR && state.host) {
        handle = state.host->ui_window_get_handle(context->frame);
        class_read = handle ? state.host->ui_window_get_class_name(handle, class_name, sizeof(class_name)) : -1;
    }

    const bool class_match = class_read > 0 && std::string(class_name).find("SYMBOL_EDIT_FRAME") != std::string::npos;
    const bool matches_open_handle = context && context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR && handle != 0 &&
                                     handle == state.symbol_editor_handle && class_match;
    state.symbol_editor_ready = matches_open_handle ? 1 : 0;

    char details[256]{};
    std::snprintf(details, sizeof(details), "handle_match=%d|class_match=%d|class_read=%d", matches_open_handle ? 1 : 0,
                  class_match ? 1 : 0, class_read);
    record(matches_open_handle ? "symbol-editor-ready" : "symbol-editor-failed", KUA_EDITOR_SYMBOL_EDITOR, details);
}

void on_symbol_editor_window_closed(uint64_t editor_frame_handle)
{
    auto& state = runtime();
    char class_name[64]{};
    const int32_t stale_result =
        state.host && state.host->ui_window_get_class_name
            ? state.host->ui_window_get_class_name(editor_frame_handle, class_name, sizeof(class_name))
            : -999;
    const bool matched =
        editor_frame_handle != 0 && editor_frame_handle == state.symbol_editor_handle && stale_result == -1;
    state.symbol_editor_closed = matched ? 1 : 0;

    char details[160]{};
    std::snprintf(details, sizeof(details), "handle_match=%d|stale=%d",
                  editor_frame_handle == state.symbol_editor_handle ? 1 : 0, stale_result);
    record(matched ? "symbol-editor-closed" : "symbol-editor-close-failed", KUA_EDITOR_SYMBOL_EDITOR, details);
}

void on_reset(uint32_t editor_kind)
{
    record("reset", editor_kind);
}

void shutdown()
{
    auto& state = runtime();
    if (state.selection_observer_cleanup_result == -2 && state.selection_observer_cleanup_token && state.host &&
        state.host->ui_selection_unobserve) {
        state.selection_observer_cleanup_result =
            state.host->ui_selection_unobserve(state.selection_observer_cleanup_token);
    }
    // KIFACE shutdown clears native PropertyGrid bindings before calling this
    // extension callback. If the panel destroy observer did not run first,
    // verify the binding token has nevertheless already become stale.
    if (state.property_grid_event_owner_cleanup_result != -1 && state.property_grid_event_owner_cleanup_binding &&
        state.host && state.host->ui_property_grid_unbind_event) {
        state.property_grid_event_owner_cleanup_result =
            state.host->ui_property_grid_unbind_event(state.property_grid_event_owner_cleanup_binding);
    }

    const int32_t attached_stale = state.host && state.host->ui_menu_get_item_count && state.shutdown_attached_menu
                                       ? state.host->ui_menu_get_item_count(state.shutdown_attached_menu)
                                       : -999;
    const int32_t detached_stale = state.host && state.host->ui_menu_get_item_count && state.shutdown_detached_menu
                                       ? state.host->ui_menu_get_item_count(state.shutdown_detached_menu)
                                       : -999;
    const int32_t submenu_stale = state.host && state.host->ui_menu_get_item_count && state.shutdown_attached_submenu
                                      ? state.host->ui_menu_get_item_count(state.shutdown_attached_submenu)
                                      : -999;
    const bool symbol_editor_applicable = state.editor_kind == KUA_EDITOR_SCHEMATIC;
    char symbol_editor_stale_class[64]{};
    const int32_t symbol_editor_stale =
        symbol_editor_applicable && state.symbol_editor_handle && state.host && state.host->ui_window_get_class_name
            ? state.host->ui_window_get_class_name(state.symbol_editor_handle, symbol_editor_stale_class,
                                                   sizeof(symbol_editor_stale_class))
            : -2;

    char details[512]{};
    std::snprintf(details, sizeof(details),
                  "attached_stale=%d|detached_stale=%d|submenu_stale=%d|property_grid_event_owner_cleanup=%d|"
                  "selection_observer_cleanup=%d|symbol_editor_stale=%d|symbol_editor_closed=%d|"
                  "symbol_editor_ready=%d|symbol_editor_not_applicable=%d",
                  attached_stale, detached_stale, submenu_stale,
                  state.property_grid_event_owner_cleanup_result == -1 ? 1 : 0,
                  state.selection_observer_cleanup_result == -1 ? 1 : 0, symbol_editor_stale,
                  symbol_editor_applicable ? state.symbol_editor_closed : -2,
                  symbol_editor_applicable ? state.symbol_editor_ready : -2, symbol_editor_applicable ? 0 : 1);
    record("shutdown", state.editor_kind, details);
}

const KUA_ExtensionApi api{KUA_EXTENSION_ABI_V1,
                           sizeof(KUA_ExtensionApi),
                           "kicad-unstable-api.real-smoke",
                           &initialize,
                           &on_window,
                           &on_reset,
                           &shutdown,
                           &on_symbol_editor_window_created,
                           &on_symbol_editor_window_closed};
} // namespace

extern "C" KUA_EXTENSION_EXPORT const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi)
{
    return requested_abi == KUA_EXTENSION_ABI_V1 ? &api : nullptr;
}

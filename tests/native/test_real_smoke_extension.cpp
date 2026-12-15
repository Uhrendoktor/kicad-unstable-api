#include "real_smoke_test_support.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>

#if defined(KUA_SMOKE_WITH_WX)
#include <frame_type.h>
#include <kiway.h>
#include <pcb_base_frame.h>
#include <sch_edit_frame.h>
#include <kiway_player.h>
#include <sch_edit_frame.h>
#include <sch_symbol.h>
#include <wx/wizard.h>
#endif

using namespace kua::smoke;

namespace
{

#if defined(KUA_SMOKE_WITH_WX)
void schedule_graceful_exit(uint32_t editor_kind, wxWeakRef<wxWindow> weak_frame, int delay_ms = 10000);

void graceful_close_top_level_windows(uint32_t editor_kind, wxWeakRef<wxWindow> weak_frame,
                                      bool modal_loop_was_ended = false)
{
    if (!wxTheApp)
        return;

    if (modal_loop_was_ended)
        record("graceful-modal-dialog-loop-unwound", editor_kind);

    // KiCad's setup wizard runs a nested modal loop. Close(true) dispatches
    // wxEVT_WIZARD_CANCEL, whose KiCad handler opens a confirmation dialog.
    // End the modal dialog directly, then continue after RunWizard() unwinds.
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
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
        std::snprintf(details, sizeof(details), "class=%s", class_utf8.data() ? class_utf8.data() : "unknown");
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
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
        if (wxWindow* window = node->GetData())
            top_level_windows.emplace_back(window);
    }

    int32_t close_requested = 0;
    int32_t close_failed = 0;
    // Close modal/auxiliary windows before the active editor frame.
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t index = 0; index < top_level_windows.size(); ++index) {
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
            std::snprintf(details, sizeof(details), "index=%zu|class=%s|parent=%s|shown=%d|editor_frame=%d", index,
                          class_utf8.data() ? class_utf8.data() : "unknown",
                          parent_utf8.data() ? parent_utf8.data() : "none", window->IsShown() ? 1 : 0,
                          is_editor_frame ? 1 : 0);
            record("graceful-window-close-begin", editor_kind, details);

            const bool close_ok = window->Close(true);
            if (close_ok) {
                ++close_requested;
                record("graceful-window-close-requested", editor_kind, details);
            } else {
                ++close_failed;
                record("graceful-window-close-failed", editor_kind, details);
            }

            wxYieldIfNeeded();
            wxWindow* remaining = weak_window.get();
            char processed[256]{};
            std::snprintf(processed, sizeof(processed), "index=%zu|closed=%d|weak_alive=%d|being_deleted=%d", index,
                          close_ok ? 1 : 0, remaining ? 1 : 0, remaining && remaining->IsBeingDeleted() ? 1 : 0);
            record("graceful-window-close-processed", editor_kind, processed);
        }
    }

    char close_details[128]{};
    std::snprintf(close_details, sizeof(close_details), "top_level=%zu|close_requested=%d|close_failed=%d",
                  top_level_windows.size(), close_requested, close_failed);
    record(close_requested > 0 && close_failed == 0 ? "graceful-windows-close-requested"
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

constexpr const char* kCrossProbeSmokeNet = "KUA_XPROBE_NET";

class KuaSmokeCrossProbeTimer final : public wxTimer
{
  public:
    void Arm(uint32_t editor_kind, const wxWeakRef<wxWindow>& weak_frame)
    {
        editor_kind_ = editor_kind;
        weak_frame_ = weak_frame;
        attempts_ = 0;
        phase_ = 0;
        selection_before_ = -1;
        modified_before_ = -1;
        StartOnce(250);
    }

    void Notify() override
    {
        if (!wxTheApp)
            return;

        wxWindow* window = weak_frame_.get();
        auto& state = runtime();
        if (!window || window->IsBeingDeleted() || !state.host || !state.host->ui_window_get_handle ||
            !state.host->ui_cross_probe_highlight_net || !state.host->ui_selection_get_count ||
            !state.host->ui_document_is_modified) {
            fail("editor-or-host-unavailable");
            return;
        }

        const uint64_t frame_handle = state.host->ui_window_get_handle(window);
        if (!frame_handle) {
            retry("frame-handle-unavailable");
            return;
        }

        if (phase_ == 0) {
            selection_before_ = state.host->ui_selection_get_count(frame_handle);
            modified_before_ = state.host->ui_document_is_modified(frame_handle);
            if (selection_before_ < 0 || modified_before_ < 0) {
                fail("could-not-snapshot-selection-or-document-state");
                return;
            }

            if (editor_kind_ == KUA_EDITOR_SCHEMATIC) {
                const int32_t dispatched = state.host->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
                if (dispatched == 1) {
                    record("cross-probe-forward-highlight-dispatched", editor_kind_, "result=1");
                    phase_ = 1;
                    attempts_ = 0;
                } else {
                    retry("forward-highlight-not-dispatched");
                    return;
                }
            } else {
                if (!pcb_net_is_highlighted(window)) {
                    retry("waiting-for-schematic-highlight");
                    return;
                }

                record("cross-probe-forward-highlight-observed", editor_kind_, "net=KUA_XPROBE_NET");
                const int32_t dispatched = state.host->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
                if (dispatched == 1) {
                    record("cross-probe-reverse-highlight-dispatched", editor_kind_, "result=1");
                    phase_ = 1;
                    attempts_ = 0;
                } else {
                    retry("reverse-highlight-not-dispatched");
                    return;
                }
            }
        } else if (editor_kind_ == KUA_EDITOR_SCHEMATIC && phase_ == 1) {
            if (!schematic_net_is_highlighted(window)) {
                // A standalone peer can register its IPC endpoint before its document
                // finishes loading. Re-send while waiting so the first accepted request
                // cannot be lost against an editor that has not loaded this board yet.
                if (attempts_ != 0 && attempts_ % 4 == 0) {
                    const int32_t redispatched =
                        state.host->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
                    char details[64]{};
                    std::snprintf(details, sizeof(details), "result=%d|attempt=%d", redispatched, attempts_);
                    record("cross-probe-forward-highlight-retry", editor_kind_, details);
                }
                retry("waiting-for-board-to-highlight-schematic");
                return;
            }

            record("cross-probe-reverse-highlight-observed", editor_kind_, "net=KUA_XPROBE_NET");
            const int32_t cleared = state.host->ui_cross_probe_highlight_net(frame_handle, "");
            if (cleared != 1) {
                retry("clear-dispatch-to-board-failed");
                return;
            }

            record("cross-probe-forward-clear-dispatched", editor_kind_, "result=1");
            phase_ = 2;
            attempts_ = 0;
        } else if (editor_kind_ == KUA_EDITOR_PCB && phase_ == 1) {
            if (pcb_net_is_highlighted(window)) {
                retry("waiting-for-schematic-to-clear-board");
                return;
            }

            record("cross-probe-forward-clear-observed", editor_kind_, "cleared=1");
            const int32_t cleared = state.host->ui_cross_probe_highlight_net(frame_handle, "");
            if (cleared != 1) {
                retry("clear-dispatch-to-schematic-failed");
                return;
            }

            record("cross-probe-reverse-clear-dispatched", editor_kind_, "result=1");
            phase_ = 2;
            attempts_ = 0;
        } else if (editor_kind_ == KUA_EDITOR_SCHEMATIC && phase_ == 2) {
            if (schematic_net_is_highlighted(window)) {
                retry("waiting-for-board-to-clear-schematic");
                return;
            }

            finish(window, frame_handle);
            return;
        } else if (editor_kind_ == KUA_EDITOR_PCB && phase_ == 2) {
            if (pcb_net_is_highlighted(window)) {
                retry("board-highlight-remained-after-clear");
                return;
            }

            finish(window, frame_handle);
            return;
        }

        StartOnce(250);
    }

  private:
    // This inline SCH_EDIT_FRAME accessor is visible to the extension; do not call the hidden
    // Eeschema NAVIGATION_QUERY implementation from the separately loaded smoke module.
    bool schematic_net_is_highlighted(wxWindow* window) const
    {
        auto* frame = static_cast<SCH_EDIT_FRAME*>(window);
        return frame->GetHighlightedConnection() == wxString::FromUTF8(kCrossProbeSmokeNet);
    }

    bool pcb_net_is_highlighted(wxWindow* window) const
    {
        auto* frame = static_cast<PCB_BASE_FRAME*>(window);
        BOARD* board = frame->GetBoard();
        if (!board || !board->IsHighLightNetON())
            return false;

        // BOARD::FindNet(wxString) is implemented inside the separately loaded
        // PCB KIFACE and is not exported to extension modules. Use only inline
        // accessors on the board's name map and NETINFO_ITEM identity here.
        const auto& nets = board->GetNetInfo().NetsByName();
        const auto net = nets.find(wxString::FromUTF8(kCrossProbeSmokeNet));
        return net != nets.end() && net->second &&
               board->GetHighLightNetCodes().find(net->second->GetNetCode()) != board->GetHighLightNetCodes().end();
    }

    void retry(const char* reason)
    {
        if (++attempts_ >= 240) {
            fail(reason);
            return;
        }

        StartOnce(250);
    }

    void fail(const char* reason)
    {
        char details[192]{};
        std::snprintf(details, sizeof(details), "phase=%d|attempts=%d|reason=%s", phase_, attempts_, reason);
        record("cross-probe-failed", editor_kind_, details);
        Stop();
        wxWeakRef<wxWindow> weak_frame = weak_frame_;
        schedule_graceful_exit(editor_kind_, weak_frame, 1000);
    }

    void finish(wxWindow* window, uint64_t frame_handle)
    {
        const auto& state = runtime();
        const int32_t selection_after = state.host->ui_selection_get_count(frame_handle);
        const int32_t modified_after = state.host->ui_document_is_modified(frame_handle);
        const bool no_document_or_selection_side_effects =
            selection_after == selection_before_ && modified_after == modified_before_;
        char details[192]{};
        std::snprintf(
            details, sizeof(details),
            "phase=%d|selection_before=%d|selection_after=%d|modified_before=%d|modified_after=%d|side_effects=%d",
            phase_, selection_before_, selection_after, modified_before_, modified_after,
            no_document_or_selection_side_effects ? 1 : 0);
        if (!no_document_or_selection_side_effects) {
            fail("selection-or-document-state-changed");
            return;
        }

        record("cross-probe-ready", editor_kind_, details);
        Stop();
        wxWeakRef<wxWindow> weak_frame(window);
        schedule_graceful_exit(editor_kind_, weak_frame, 1000);
    }

    uint32_t editor_kind_{KUA_EDITOR_UNKNOWN};
    wxWeakRef<wxWindow> weak_frame_;
    int phase_{};
    int attempts_{};
    int32_t selection_before_{-1};
    int32_t modified_before_{-1};
};

KuaSmokeCrossProbeTimer g_cross_probe_smoke_timer;

void schedule_cross_probe_smoke(uint32_t editor_kind, const wxWeakRef<wxWindow>& weak_frame)
{
    g_cross_probe_smoke_timer.Arm(editor_kind, weak_frame);
}
#endif

int initialize(const KUA_HostApi* host)
{
    auto& state = runtime();
    record("initialize-entered", host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN));
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || host->struct_size < sizeof(KUA_HostApi) ||
        !host->overlay_create || !host->overlay_destroy || !host->overlay_set_style || !host->overlay_line ||
        !host->ui_window_get_handle || !host->ui_window_get_class_name || !host->overlay_circle ||
        !host->overlay_rectangle || !host->ui_window_get_top_level_windows || !host->ui_window_observe ||
        !host->ui_window_unobserve || !host->ui_menu_append_submenu || !host->ui_menu_insert_submenu ||
        !host->ui_menu_bar_replace || !host->ui_view_get_scale || !host->ui_aui_pane_get_details ||
        !host->ui_aui_pane_get_caption || !host->ui_aui_pane_set_caption || !host->ui_aui_pane_set_sizes ||
        !host->ui_aui_pane_set_floating_geometry || !host->ui_aui_pane_set_flags || !host->ui_aui_save_pane_info ||
        !host->ui_aui_load_pane_info || !host->ui_aui_maximize_pane || !host->ui_aui_restore_pane ||
        !host->ui_aui_restore_maximized_pane || !host->ui_aui_pane_apply_preset || !host->ui_aui_pane_set_icon ||
        !host->ui_aui_pane_clear_icon || !host->ui_view_get_center || !host->ui_view_get_screen_pixel_size ||
        !host->ui_view_get_viewport || !host->ui_view_refresh || !host->overlay_segment || !host->overlay_arc ||
        !host->overlay_polygon || !host->overlay_polyline || !host->overlay_bitmap_text ||
        !host->ui_view_set_layer_visible || !host->ui_view_set_layer_display_only || !host->ui_document_get_path ||
        !host->ui_document_get_identity || !host->ui_document_get_item_class || !host->ui_document_get_item_bounds ||
        !host->ui_cross_probe_highlight_net || !host->ui_document_is_modified ||
        !host->ui_selection_set_item_selected || !host->ui_selection_clear || !host->ui_view_set_scale ||
        !host->ui_view_set_center || !host->ui_canvas_input_subscribe || !host->ui_canvas_input_unsubscribe ||
        !host->ui_action_get_count || !host->ui_action_get_descriptor || !host->ui_property_grid_bind_changing_event ||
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

void run_window_smoke_now(const KUA_EditorContext* context)
{
    if (!context || context->struct_size < sizeof(KUA_EditorContext))
        return;

    auto& state = runtime();
    DocumentViewResult document_view = run_document_view_smoke(state, context);
    const ActionDescriptorSmokeResult actions = run_action_descriptor_smoke(state, document_view.frame_window);
    const char* paired_cross_probe = std::getenv("KUA_SMOKE_PAIRED_CROSS_PROBE");
    const bool paired_cross_probe_mode = paired_cross_probe && std::strcmp(paired_cross_probe, "1") == 0;
    const bool skip_pcb_modal_properties = paired_cross_probe_mode && context->editor_kind == KUA_EDITOR_PCB;
    ModalPropertiesSmokeResult modal{};
    if (skip_pcb_modal_properties) {
        // Keep the paired-process test focused on IPC. The real modal Properties
        // smoke is covered by the single-editor run; a second application window
        // can steal platform double-click focus from PCB Editor under Xvfb.
        record("modal-properties-skipped", context->editor_kind, "reason=paired-cross-probe-pcb-foreground-conflict");
    } else {
        // Exercise the real quasi-modal Properties dialogs before other smoke
        // domains; all acceptance evidence comes from native editor behavior.
        // domains create, float, or destroy AUI panes and auxiliary windows.
        modal = run_modal_properties_smoke(state, context, document_view.frame_window);
    }
    const WindowSmokeResult window_result = run_window_controls_smoke(state, document_view.frame_window);
    const AuiSmokeResult aui = run_aui_smoke(state, context, document_view.frame_window, window_result);
    const MenuSmokeResult menus = run_menu_smoke(state, context, document_view.frame_window);
    const PropertyGridSmokeResult properties = run_property_grid_smoke(state, context, document_view.frame_window);
    WindowSmokeResult windows = window_result;
    finish_window_smoke(state, document_view.frame_window, windows);
    // The canvas smoke opens a native popup menu; run it last so that its nested
    // menu loop cannot perturb the other editor-window lifecycle checks.
    const CanvasInputSmokeResult canvas_input = run_canvas_input_smoke(state, context, document_view.frame_window);

    // Keep the GAL spatial query after every existing UI/input test. It is
    // read-only, but this ordering prevents candidate discovery from affecting
    // selection, modal, menu or canvas-input smoke sequencing.
    char candidate_document_uuid[128]{};
    char candidate_sheet_path[512]{};
    const int32_t candidate_document_length = state.host->ui_document_get_identity(
        document_view.frame_window, candidate_document_uuid, sizeof(candidate_document_uuid));
    const int32_t candidate_sheet_length =
        context->editor_kind == KUA_EDITOR_SCHEMATIC
            ? state.host->ui_schematic_get_current_sheet_path(document_view.frame_window, candidate_sheet_path,
                                                              sizeof(candidate_sheet_path))
            : -1;
    const bool candidate_identity_ok =
        document_view.frame_window != 0 && candidate_document_length > 0 &&
        candidate_document_length < static_cast<int32_t>(sizeof(candidate_document_uuid)) &&
        (context->editor_kind == KUA_EDITOR_SCHEMATIC
             ? candidate_sheet_length >= 0 &&
                   candidate_sheet_length < static_cast<int32_t>(sizeof(candidate_sheet_path))
             : candidate_sheet_length == -1);
    // The candidate query is deliberately last: the existing UI smoke must
    // complete before the additional GAL view traversal runs.
    document_view.canvas_item_candidate_ok =
        run_canvas_item_candidate_smoke(state, context, document_view.frame_window, candidate_document_uuid,
                                        candidate_sheet_path, candidate_identity_ok);

    char ui_details[5120]{};
    const bool frame_window_valid = document_view.frame_window != 0;
    const bool modal_ok =
        skip_pcb_modal_properties ||
        (modal.item_found && modal.observer_registered && modal.first_click_selection_count == 1 &&
         modal.first_click_contains_target && modal.first_click_target_selected && modal.second_click_timer_started &&
         modal.second_click_callback_entered && modal.second_click_canvas_available &&
         modal.second_click_mouse_click_sent && modal.second_click_event_filter_seen &&
         modal.second_click_event_object_is_gl_child && modal.second_click_event_position_matched &&
         modal.second_click_parent_monitor_registered && modal.second_click_parent_event_seen &&
         modal.second_click_parent_event_is_gl_child && modal.second_click_parent_event_position_matched &&
         modal.second_click_parent_monitor_removed && modal.dialog_seen && modal.dialog_class_matched &&
         modal.top_level_dialog_found && modal.notebook_found && modal.notebook_identity_matched &&
         modal.close_timer_started && modal.close_quasi_modal_observed && modal.close_end_dialog_shim_called &&
         modal.page_added > 0 && modal.page_count_after == modal.page_count_before + 1 &&
         modal.page_selection == modal.page_count_before && modal.page_label_matched && modal.restored_selection > 0 &&
         modal.dialog_destroyed && !modal.watchdog_fired && modal.dialog_stale == -1 && modal.notebook_stale == -1 &&
         modal.page_stale == -1 && modal.observer_removed > 0 && modal.fixture_selection_preserved);
    const bool ui_ok =
        frame_window_valid && actions.ok && document_view.document_ops_ok && document_view.document_identity_ok &&
        document_view.selection_mutation_ok && document_view.document_focus_ok &&
        document_view.document_focus_items_ok && document_view.canvas_item_candidate_ok &&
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
        canvas_input.input_ops_ok && (!properties.property_grid || properties.property_result > 0) && modal_ok;

    std::snprintf(
        ui_details, sizeof(ui_details),
        "frame=%d|document=%d|document_identity=%d|document_path_len=%d|document_modified=%d|selection_mutation=%d|"
        "document_focus=%d|document_focus_items=%d|canvas_item_candidate=%d|"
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
        "modal_properties=%d|modal_first_selection_count=%d|modal_first_contains_target=%d|"
        "modal_first_target_selected=%d|modal_dialog=%d|modal_top_level=%d|modal_notebook=%d|"
        "modal_identity=%d|modal_second_click_timer_started=%d|modal_second_click_callback_entered=%d|"
        "modal_second_click_canvas_available=%d|modal_second_click_mouse_click_sent=%d|"
        "modal_second_click_mouse_down_seen=%d|modal_second_click_mouse_up_seen=%d|"
        "modal_second_click_event_filter_seen=%d|modal_second_click_event_object_is_gl_child=%d|"
        "modal_second_click_event_position_matched=%d|modal_second_click_parent_monitor_registered=%d|"
        "modal_second_click_parent_event_seen=%d|modal_second_click_parent_event_is_gl_child=%d|"
        "modal_second_click_parent_event_position_matched=%d|modal_second_click_parent_monitor_removed=%d|"
        "modal_second_click_event_filter_id=%d|"
        "modal_second_click_event_filter_x=%d|modal_second_click_event_filter_y=%d|"
        "modal_second_click_system_dclick_ms=%d|modal_second_click_system_dclick_x=%d|"
        "modal_second_click_system_dclick_y=%d|modal_second_click_callback_delta_ms=%lld|"
        "modal_close_timer_started=%d|modal_close_quasi_modal=%d|modal_end_dialog_shim=%d|"
        "modal_page_added=%d|modal_page_"
        "count=%d|"
        "modal_page_selected=%d|"
        "modal_page_label=%d|modal_fixture_selection_preserved=%d|modal_closed=%d|"
        "modal_dialog_stale=%d|modal_notebook_stale=%d|modal_page_stale=%d|"
        "modal_observer_removed=%d|modal_watchdog=%d|"
        "canvas_input=%d|canvas_move=%d|canvas_coordinates=%d|canvas_right_down=%d|"
        "canvas_right_click_passthrough=%d|canvas_popup=%d|canvas_key_down=%d|canvas_unsubscribed=%d|canvas_callbacks_"
        "stopped=%d|"
        "property_grid_event_callback_property=%s|actions=%d|action_count=%d|action_descriptor=%d|action_invalids=%d",
        frame_window_valid ? 1 : 0, document_view.document_ops_ok ? 1 : 0, document_view.document_identity_ok ? 1 : 0,
        document_view.document_path_length, document_view.document_modified,
        document_view.selection_mutation_ok ? 1 : 0, document_view.document_focus_ok ? 1 : 0,
        document_view.document_focus_items_ok ? 1 : 0, document_view.canvas_item_candidate_ok ? 1 : 0,
        document_view.view_coordinates_ok ? 1 : 0, document_view.view_invalids_ok ? 1 : 0,
        document_view.view_state_ok ? 1 : 0, document_view.view_state_invalids_ok ? 1 : 0,
        document_view.view_navigation_ok ? 1 : 0, document_view.view_navigation_invalids_ok ? 1 : 0,
        document_view.view_layer_ops_ok ? 1 : 0, document_view.view_layer_invalids_ok ? 1 : 0,
        document_view.selection_ok ? 1 : 0, windows.top_level_initial, windows.dialog ? 1 : 0, windows.dialog_shown,
        windows.dialog_hidden, windows.dialog_enumerated ? 1 : 0, windows.dialog_destroyed, windows.stale_dialog_handle,
        windows.destroy_probe ? 1 : 0, windows.destroy_probe_result, windows.stale_destroy_probe,
        state.destroy_event_handle_valid, windows.expired_destroy_event_handle, aui.window_observer_removed,
        state.window_shown_events, state.window_hidden_events, state.window_destroying_events, windows.panel ? 1 : 0,
        windows.panel_destroyed, windows.page_added, windows.page_count, windows.notebook_ops_ok, windows.class_read,
        windows.native_controls_ok, windows.text_control_ok, windows.check_box_ok, windows.choice_control_ok,
        windows.common_window_ops_ok, windows.sizer_replacement_ok, windows.sizer_owner_destroyed_ok,
        windows.sizer_ownership_ok, aui.manager ? 1 : 0, aui.aui_owner_lifetime_ok, aui.pane_added, aui.aui_updated,
        aui.aui_enumeration_ok, aui.pane_count, aui.enumerated_panes, aui.aui_floating_ok,
        aui.pane_serialization_ok ? 1 : 0, aui.pane_maximize_ok ? 1 : 0, aui.pane_advanced_invalids_ok ? 1 : 0,
        aui.pane_detached, menus.menu_attached, aui.aui_ops_ok, menus.menu_ops_ok, menus.menu_replace_ops_ok,
        menus.menu_replace_invalids_ok && menus.menu_replace_cleanup_ok, menus.menu_owner_destroy_ok,
        menus.menu_lifetime_ok, menus.menu_binding != 0 ? 1 : 0, menus.menu_dispatch_ok, menus.menu_callback_count,
        menus.menu_unbound, properties.property_result, properties.property_typed_result > 0 ? 1 : 0,
        properties.property_attributes_result > 0 ? 1 : 0, properties.property_categories_result > 0 ? 1 : 0,
        properties.property_grid_events_result > 0 ? 1 : 0, properties.property_grid_changing_result,
        properties.property_grid_event_bind_valid, properties.property_grid_native_grid_found,
        properties.property_grid_event_target_found, properties.property_grid_event_property_found,
        properties.property_grid_event_process_result, properties.property_grid_event_callback_count_delta,
        properties.property_grid_event_callback_grid_match, properties.property_grid_event_callback_kind_match,
        properties.property_grid_event_callback_property_match, properties.property_grid_event_unbound,
        properties.property_grid_event_callbacks_stopped, properties.property_grid_panel_observer,
        properties.property_grid_owner_binding, state.property_grid_event_owner_cleanup_binding != 0 ? 1 : 0,
        modal.item_found && modal.dialog_seen ? 1 : 0, modal.first_click_selection_count,
        modal.first_click_contains_target ? 1 : 0, modal.first_click_target_selected ? 1 : 0, modal.dialog_seen ? 1 : 0,
        modal.top_level_dialog_found ? 1 : 0, modal.notebook_found ? 1 : 0, modal.notebook_identity_matched ? 1 : 0,
        modal.second_click_timer_started ? 1 : 0, modal.second_click_callback_entered ? 1 : 0,
        modal.second_click_canvas_available ? 1 : 0, modal.second_click_mouse_click_sent ? 1 : 0,
        modal.second_click_mouse_down_seen ? 1 : 0, modal.second_click_mouse_up_seen ? 1 : 0,
        modal.second_click_event_filter_seen ? 1 : 0, modal.second_click_event_object_is_gl_child ? 1 : 0,
        modal.second_click_event_position_matched ? 1 : 0, modal.second_click_parent_monitor_registered ? 1 : 0,
        modal.second_click_parent_event_seen ? 1 : 0, modal.second_click_parent_event_is_gl_child ? 1 : 0,
        modal.second_click_parent_event_position_matched ? 1 : 0, modal.second_click_parent_monitor_removed ? 1 : 0,
        modal.second_click_event_filter_id, modal.second_click_event_filter_x, modal.second_click_event_filter_y,
        modal.second_click_system_dclick_ms, modal.second_click_system_dclick_x, modal.second_click_system_dclick_y,
        static_cast<long long>(modal.second_click_callback_delta_ms), modal.close_timer_started ? 1 : 0,
        modal.close_quasi_modal_observed ? 1 : 0, modal.close_end_dialog_shim_called ? 1 : 0, modal.page_added,
        modal.page_count_after, modal.page_selection == modal.page_count_before ? 1 : 0,
        modal.page_label_matched ? 1 : 0, modal.fixture_selection_preserved ? 1 : 0, modal.dialog_destroyed ? 1 : 0,
        modal.dialog_stale, modal.notebook_stale, modal.page_stale, modal.observer_removed,
        modal.watchdog_fired ? 1 : 0, canvas_input.input_ops_ok ? 1 : 0, canvas_input.pointer_move_seen ? 1 : 0,
        canvas_input.pointer_coordinates_ok ? 1 : 0, canvas_input.right_down_seen ? 1 : 0,
        canvas_input.right_click_passthrough_reached_native ? 1 : 0, canvas_input.popup_result,
        canvas_input.key_down_seen ? 1 : 0, canvas_input.unsubscribe_ok ? 1 : 0, canvas_input.callbacks_stopped ? 1 : 0,
        state.property_grid_event_property, actions.ok ? 1 : 0, actions.count, actions.descriptor_result,
        actions.invalids_ok ? 1 : 0);
    record(ui_ok ? "native-ui-ready" : "native-ui-failed", context->editor_kind, ui_details);
#if defined(KUA_SMOKE_WITH_WX)
    const char* graceful_exit = std::getenv("KUA_SMOKE_GRACEFUL_EXIT");
    if (ui_ok && context->editor_kind == KUA_EDITOR_SCHEMATIC && graceful_exit &&
        std::strcmp(graceful_exit, "1") == 0 && wxTheApp) {
        const uint64_t first_handle = state.host && state.host->ui_symbol_editor_open
                                          ? state.host->ui_symbol_editor_open(document_view.frame_window)
                                          : 0;
        const uint64_t second_handle = first_handle && state.host->ui_symbol_editor_open
                                           ? state.host->ui_symbol_editor_open(document_view.frame_window)
                                           : 0;
        char symbol_class[128]{};
        const int32_t class_read =
            first_handle && state.host->ui_window_get_class_name
                ? state.host->ui_window_get_class_name(first_handle, symbol_class, sizeof(symbol_class))
                : -1;
        // KiCad's editor-kind callback is authoritative; wx runtime class names may be base classes.
        const bool class_name_available = class_read > 0 && symbol_class[0] != '\0';
        const bool invalid_handle_rejected =
            state.host && state.host->ui_symbol_editor_open && state.host->ui_symbol_editor_open(UINT64_MAX) == 0;
        const bool player_created = first_handle != 0;
        const bool player_reused = player_created && first_handle == second_handle;
        state.symbol_editor_open_handle = first_handle;

        char symbol_open_details[192]{};
        std::snprintf(symbol_open_details, sizeof(symbol_open_details),
                      "opened=%d|reused=%d|class_name=%d|root=%d|invalids=%d", player_created ? 1 : 0,
                      player_reused ? 1 : 0, class_name_available ? 1 : 0, first_handle ? 1 : 0,
                      invalid_handle_rejected ? 1 : 0);
        record(player_created && player_reused && class_name_available && invalid_handle_rejected
                   ? "symbol-editor-open-requested"
                   : "symbol-editor-open-failed",
               context->editor_kind, symbol_open_details);
    }

    if (ui_ok && graceful_exit && std::strcmp(graceful_exit, "1") == 0 && wxTheApp) {
        const uint32_t editor_kind = context->editor_kind;
        wxWeakRef<wxWindow> weak_frame(static_cast<wxWindow*>(context->frame));
        const char* paired_cross_probe = std::getenv("KUA_SMOKE_PAIRED_CROSS_PROBE");
        if (paired_cross_probe && std::strcmp(paired_cross_probe, "1") == 0)
            schedule_cross_probe_smoke(editor_kind, weak_frame);
        else
            schedule_graceful_exit(editor_kind, weak_frame);
    }
#endif
}

#if defined(KUA_SMOKE_WITH_WX)
class DeferredSmokeTimer final : public wxTimer
{
  public:
    void Schedule(const KUA_EditorContext& context)
    {
        if (m_pending || m_finished || !context.frame)
            return;

        // KUA_EditorContext contains borrowed native pointers. Keep scalar
        // metadata and a wx weak reference only; reacquire native pointers
        // after the deferred timer fires.
        m_struct_size = context.struct_size;
        m_editor_kind = context.editor_kind;
        m_class_id = context.class_id;
        m_kiway = context.kiway;
        m_frame = wxWeakRef<wxWindow>(static_cast<wxWindow*>(context.frame));
        m_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        m_attempts = 0;
        m_progress_wait_attempts = 0;
        m_progress_wait_announced = false;
        m_pending = true;

        record("native-ui-deferred", m_editor_kind, "waiting-for-command-line-document");
        StartOnce(100);
    }

    void Cancel(uint32_t editor_kind = KUA_EDITOR_UNKNOWN)
    {
        if (editor_kind != KUA_EDITOR_UNKNOWN && editor_kind != m_editor_kind)
            return;

        Stop();
        m_pending = false;
        m_finished = false;
    }

    void Notify() override
    {
        if (!m_pending)
            return;

        wxWindow* frame = m_frame.get();
        if (!frame || frame->IsBeingDeleted()) {
            m_pending = false;
            m_finished = true;
            record("native-ui-failed", m_editor_kind, "editor-frame-destroyed-before-document-ready");
            return;
        }

        // A first-run KiCad setup wizard runs a nested modal event loop
        // before single_top.cpp reaches its positional-file OpenProjectFiles()
        // call. End only that wizard so startup can resume; do not send its
        // cancel event, which opens a confirmation dialog.
        if (dismiss_startup_wizard()) {
            StartOnce(100);
            return;
        }

        // KiCad attaches the command-line document through startup idle handlers.
        // Yield alone drains queued events but does not guarantee that this idle
        // attachment path has run. Process it before probing the active screen.
        wxTheApp->ProcessIdle();

        // Idle processing may destroy the frame; reacquire the weak reference
        // before borrowing any KiCad frame, canvas or screen pointers.
        frame = m_frame.get();
        if (!frame || frame->IsBeingDeleted()) {
            m_pending = false;
            m_finished = true;
            record("native-ui-failed", m_editor_kind, "editor-frame-destroyed-during-startup-idle");
            return;
        }

        KUA_EditorContext live_context{};
        live_context.struct_size = m_struct_size;
        live_context.editor_kind = m_editor_kind;
        live_context.class_id = m_class_id;
        live_context.kiway = m_kiway;
        live_context.frame = frame;

        auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(frame);
        auto* canvas = draw_frame->GetCanvas();
        live_context.canvas = canvas;
        live_context.view = canvas ? canvas->GetView() : nullptr;

        ++m_attempts;
        const bool item_ready = fixture_item_available(live_context);

        char progress_details[192]{};
        const bool progress_dialog_active = visible_load_progress_dialog(progress_details, sizeof(progress_details));
        if (progress_dialog_active) {
            ++m_progress_wait_attempts;
            if (!m_progress_wait_announced) {
                record("native-ui-waiting-for-load-progress", m_editor_kind, progress_details);
                m_progress_wait_announced = true;
            }
        }

        // A PCB footprint can enter BOARD before LoadBoard() has finished its
        // connectivity/cache pipeline. Its WX_PROGRESS_REPORTER remains a
        // top-level wxProgressDialog and disables editor input while it pumps
        // events. Do not start any native UI tests until that real load dialog
        // has hidden; item presence alone is not editor-startup readiness.
        if ((!item_ready || progress_dialog_active) && std::chrono::steady_clock::now() < m_deadline) {
            StartOnce(100);
            return;
        }

        if (progress_dialog_active) {
            m_pending = false;
            m_finished = true;
            record("native-ui-failed", m_editor_kind, "load-progress-dialog-remained-visible-at-startup-deadline");
            return;
        }

        m_pending = false;
        m_finished = true;

        char details[192]{};
        std::snprintf(details, sizeof(details), "attempts=%d|item=%d|progress_wait_attempts=%d", m_attempts,
                      item_ready ? 1 : 0, m_progress_wait_attempts);
        record(item_ready ? "native-ui-document-ready" : "native-ui-document-not-ready", m_editor_kind, details);

        run_window_smoke_now(&live_context);
    }

  private:
    bool visible_load_progress_dialog(char* details, size_t capacity) const
    {
        for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
            wxWindow* window = node->GetData();
            if (!window || window->IsBeingDeleted() || !window->IsShown())
                continue;

            const wxClassInfo* info = window->GetClassInfo();
            if (!info)
                continue;

            const wxString class_name = info->GetClassName();
            if (class_name != wxT("wxProgressDialog") && class_name != wxT("wxGenericProgressDialog"))
                continue;

            const wxScopedCharBuffer class_utf8 = class_name.utf8_str();
            const wxScopedCharBuffer name_utf8 = window->GetName().utf8_str();
            if (details && capacity > 0) {
                std::snprintf(details, capacity, "class=%s|id=%d|name=%s|shown=1",
                              class_utf8.data() ? class_utf8.data() : "unknown", window->GetId(),
                              name_utf8.data() ? name_utf8.data() : "");
            }
            return true;
        }

        return false;
    }

    bool dismiss_startup_wizard() const
    {
        for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
            wxWindow* window = node->GetData();
            wxWizard* wizard = window ? wxDynamicCast(window, wxWizard) : nullptr;
            if (!wizard || !wizard->IsModal())
                continue;

            record("startup-wizard-dismiss-begin", m_editor_kind);
            wizard->EndModal(wxID_CANCEL);
            record("startup-wizard-dismissed", m_editor_kind);
            return true;
        }

        return false;
    }

    bool fixture_item_available(const KUA_EditorContext& context) const
    {
        if (context.editor_kind == KUA_EDITOR_SCHEMATIC) {
            auto* frame = static_cast<SCH_EDIT_FRAME*>(context.frame);
            SCH_SCREEN* screen = frame ? static_cast<SCH_SCREEN*>(frame->GetScreen()) : nullptr;
            if (!screen)
                return false;

            for (SCH_ITEM* item : screen->Items().OfType(SCH_SYMBOL_T)) {
                if (item)
                    return true;
            }
        } else if (context.editor_kind == KUA_EDITOR_PCB) {
            auto* frame = static_cast<PCB_BASE_FRAME*>(context.frame);
            BOARD* board = frame ? frame->GetBoard() : nullptr;
            return board && !board->Footprints().empty();
        }

        return false;
    }

    uint32_t m_struct_size{};
    uint32_t m_editor_kind{KUA_EDITOR_UNKNOWN};
    int32_t m_class_id{};
    void* m_kiway{};
    wxWeakRef<wxWindow> m_frame;
    std::chrono::steady_clock::time_point m_deadline{};
    int m_attempts{};
    int m_progress_wait_attempts{};
    bool m_progress_wait_announced{};
    bool m_pending{};
    bool m_finished{};
};

DeferredSmokeTimer g_deferred_smoke_timer;
#endif

void on_window(const KUA_EditorContext* context)
{
    if (!context || context->struct_size < sizeof(KUA_EditorContext))
        return;

    auto& state = runtime();
#if defined(KUA_SMOKE_WITH_WX)
#if defined(KUA_SMOKE_WITH_WX)
    if (context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR) {
        char class_name[128]{};
        const uint64_t root =
            state.host && state.host->ui_window_get_handle ? state.host->ui_window_get_handle(context->frame) : 0;
        const int32_t class_read = root && state.host->ui_window_get_class_name
                                       ? state.host->ui_window_get_class_name(root, class_name, sizeof(class_name))
                                       : -1;
        uint64_t top_level_handles[32]{};
        const int32_t top_level_count = root && state.host->ui_window_get_top_level_windows
                                            ? state.host->ui_window_get_top_level_windows(root, top_level_handles, 32)
                                            : -1;
        bool root_is_top_level = false;
        for (int32_t index = 0; index < top_level_count && index < 32; ++index)
            root_is_top_level = root_is_top_level || top_level_handles[index] == root;

        state.symbol_editor_root_handle = root;
        state.symbol_editor_window_observer =
            root && state.host->ui_window_observe
                ? state.host->ui_window_observe(root, &on_native_symbol_editor_window_event, nullptr)
                : 0;

        const bool open_handle_matches = root != 0 && root == state.symbol_editor_open_handle;
        const bool ready = context->class_id == FRAME_SCH_SYMBOL_EDITOR && open_handle_matches && class_read > 0 &&
                           class_name[0] != '\0' && root_is_top_level && state.symbol_editor_window_observer != 0 &&
                           context->canvas == nullptr && context->view == nullptr;
        char details[352]{};
        std::snprintf(details, sizeof(details),
                      "class_id=%d|handle=%d|open_handle_match=%d|class_name_present=%d|top_level=%d|"
                      "observer=%d|canvas=%d|view=%d",
                      context->class_id == FRAME_SCH_SYMBOL_EDITOR ? 1 : 0, root ? 1 : 0, open_handle_matches ? 1 : 0,
                      class_read > 0 && class_name[0] != '\0' ? 1 : 0, root_is_top_level ? 1 : 0,
                      state.symbol_editor_window_observer ? 1 : 0, context->canvas ? 1 : 0, context->view ? 1 : 0);
        record(ready ? "symbol-editor-ready" : "symbol-editor-failed", KUA_EDITOR_SYMBOL_EDITOR, details);
        return;
    }
#endif
    if (!wxTheApp)
        return;

    // The proxy queues this callback during frame creation. KiCad's
    // single_top.cpp still has to call OpenProjectFiles() after its initial
    // wxSafeYield(), so document-dependent work must be deferred and polled
    // without blocking the startup event stack.
    g_deferred_smoke_timer.Schedule(*context);
#else
    run_window_smoke_now(context);
#endif
}

void on_reset(uint32_t editor_kind)
{
#if defined(KUA_SMOKE_WITH_WX)
    g_deferred_smoke_timer.Cancel(editor_kind);
#endif
    record("reset", editor_kind);
}

void shutdown()
{
#if defined(KUA_SMOKE_WITH_WX)
    g_deferred_smoke_timer.Cancel();
#endif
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
    char details[320]{};
    std::snprintf(details, sizeof(details),
                  "attached_stale=%d|detached_stale=%d|submenu_stale=%d|property_grid_event_owner_cleanup=%d|"
                  "selection_observer_cleanup=%d",
                  attached_stale, detached_stale, submenu_stale,
                  state.property_grid_event_owner_cleanup_result == -1 ? 1 : 0,
                  state.selection_observer_cleanup_result == -1 ? 1 : 0);
    record("shutdown", state.editor_kind, details);
}

const KUA_ExtensionApi api{KUA_EXTENSION_ABI_V1,
                           sizeof(KUA_ExtensionApi),
                           "kicad-unstable-api.real-smoke",
                           &initialize,
                           &on_window,
                           &on_reset,
                           &shutdown};
} // namespace

extern "C" KUA_EXTENSION_EXPORT const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi)
{
    return requested_abi == KUA_EXTENSION_ABI_V1 ? &api : nullptr;
}

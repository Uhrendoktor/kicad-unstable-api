#include "real_smoke_test_support.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#include <chrono>
#include <cstdint>
#include <algorithm>
#include <climits>
#if defined(__linux__)
#include <execinfo.h>
#endif

#if defined(KUA_SMOKE_WITH_WX)
#include <frame_type.h>
#include <kiway.h>
#include <kiway_player.h>
#include <sch_edit_frame.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_symbol.h>
#include <schematic.h>
#include <wx/gauge.h>
#include <wx/utils.h>
#include <wx/stattext.h>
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

    const char* close_veto_probe = std::getenv("KUA_SMOKE_SELECTION_CLOSE_VETO");
    const bool require_selection_close_veto = close_veto_probe && std::strcmp(close_veto_probe, "1") == 0;
    int32_t close_requested = 0;
    int32_t close_failed = 0;
    int32_t close_vetoed = 0;
    int32_t close_retried = 0;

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

            // The close-veto lifecycle probe must send a vetoable event. Keep
            // the existing forced-close behavior for all ordinary smoke runs.
            const bool close_ok = window->Close(is_editor_frame && require_selection_close_veto ? false : true);
            wxYieldIfNeeded();
            wxWindow* remaining = weak_window.get();
            const bool vetoed_editor_close =
                is_editor_frame && require_selection_close_veto && remaining && !remaining->IsBeingDeleted();

            if (vetoed_editor_close) {
                ++close_vetoed;
                record("graceful-window-close-veto-observed", editor_kind, details);

                // Allow KUA's delayed 250 ms resume and the selection example's
                // 500 ms mutation timer to run on the real GUI event loop.
                for (int tick = 0; tick < 12; ++tick) {
                    wxMilliSleep(100);
                    wxYieldIfNeeded();
                }

                remaining = weak_window.get();
                if (remaining && !remaining->IsBeingDeleted()) {
                    record("graceful-window-close-retry-begin", editor_kind, details);
                    (void)remaining->Close(true);
                    wxYieldIfNeeded();
                    remaining = weak_window.get();
                    if (!remaining || remaining->IsBeingDeleted()) {
                        ++close_requested;
                        ++close_retried;
                        record("graceful-window-close-retried", editor_kind, details);
                    } else {
                        ++close_failed;
                        record("graceful-window-close-retry-failed", editor_kind, details);
                    }
                } else {
                    ++close_failed;
                    record("graceful-window-close-retry-failed", editor_kind, details);
                }
            } else if (close_ok) {
                ++close_requested;
                record("graceful-window-close-requested", editor_kind, details);
            } else {
                ++close_failed;
                record("graceful-window-close-failed", editor_kind, details);
            }

            remaining = weak_window.get();
            char processed[320]{};
            std::snprintf(processed, sizeof(processed), "index=%zu|closed=%d|weak_alive=%d|being_deleted=%d|vetoed=%d",
                          index, close_ok ? 1 : 0, remaining ? 1 : 0, remaining && remaining->IsBeingDeleted() ? 1 : 0,
                          vetoed_editor_close ? 1 : 0);
            record("graceful-window-close-processed", editor_kind, processed);
        }
    }

    if (require_selection_close_veto && (close_vetoed != 1 || close_retried != 1))
        ++close_failed;

    char close_details[192]{};
    std::snprintf(close_details, sizeof(close_details),
                  "top_level=%zu|close_requested=%d|close_failed=%d|close_vetoed=%d|close_retried=%d",
                  top_level_windows.size(), close_requested, close_failed, close_vetoed, close_retried);
    const bool accepted = close_requested > 0 && close_failed == 0 &&
                          (!require_selection_close_veto || (close_vetoed == 1 && close_retried == 1));
    record(accepted ? "graceful-windows-close-requested" : "graceful-windows-close-failed", editor_kind, close_details);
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
    const uint32_t editor_kind = host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN);
    record("initialize-entered", editor_kind);

    const bool core_abi_matches = host && host->core && host->abi_version == KUA_EXTENSION_ABI_V1 &&
                                  host->core->abi_version == KUA_EXTENSION_ABI_V1 &&
                                  host->core->abi_version == host->abi_version;
    const bool core_editor_kind_matches =
        host && host->core && (host->editor_kind == KUA_EDITOR_SCHEMATIC || host->editor_kind == KUA_EDITOR_PCB) &&
        host->core->editor_kind == host->editor_kind;
    const bool core_build_tag_matches = host && host->core && host->host_build_tag && host->host_build_tag[0] != '\0' &&
                                        host->core->host_build_tag &&
                                        std::strcmp(host->core->host_build_tag, host->host_build_tag) == 0;
    const bool core_log_available = host && host->core && host->core->log;
    const bool core_api_matches =
        core_abi_matches && core_editor_kind_matches && core_build_tag_matches && core_log_available;

    char core_details[192]{};
    std::snprintf(core_details, sizeof(core_details), "abi_match=%d|editor_kind_match=%d|build_tag_match=%d|log=%d",
                  core_abi_matches ? 1 : 0, core_editor_kind_matches ? 1 : 0, core_build_tag_matches ? 1 : 0,
                  core_log_available ? 1 : 0);
    record(core_api_matches ? "core-api-ready" : "core-api-failed", editor_kind, core_details);

    if (!core_api_matches || !host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->dispatch ||
        !host->editor || !host->windows || !host->menus || !host->docking || !host->properties || !host->graphics ||
        !host->graphics->overlay_create || !host->graphics->overlay_destroy || !host->graphics->overlay_set_style ||
        !host->graphics->overlay_line || !host->windows->ui_window_get_handle ||
        !host->windows->ui_window_get_class_name || !host->graphics->overlay_circle ||
        !host->graphics->overlay_rectangle || !host->windows->ui_window_get_top_level_windows ||
        !host->windows->ui_window_observe || !host->windows->ui_window_unobserve ||
        !host->menus->ui_menu_append_submenu || !host->menus->ui_menu_insert_submenu ||
        !host->menus->ui_menu_bar_replace || !host->graphics->ui_view_get_scale ||
        !host->docking->ui_aui_pane_get_details || !host->docking->ui_aui_pane_get_caption ||
        !host->docking->ui_aui_pane_set_caption || !host->docking->ui_aui_pane_set_sizes ||
        !host->docking->ui_aui_pane_set_floating_geometry || !host->docking->ui_aui_pane_set_flags ||
        !host->docking->ui_aui_save_pane_info || !host->docking->ui_aui_load_pane_info ||
        !host->docking->ui_aui_maximize_pane || !host->docking->ui_aui_restore_pane ||
        !host->docking->ui_aui_restore_maximized_pane || !host->docking->ui_aui_pane_apply_preset ||
        !host->docking->ui_aui_pane_set_icon || !host->docking->ui_aui_pane_clear_icon ||
        !host->graphics->ui_view_get_center || !host->graphics->ui_view_get_screen_pixel_size ||
        !host->graphics->ui_view_get_viewport || !host->graphics->ui_view_refresh || !host->graphics->overlay_segment ||
        !host->graphics->overlay_arc || !host->graphics->overlay_polygon || !host->graphics->overlay_polyline ||
        !host->graphics->overlay_bitmap_text || !host->graphics->ui_view_set_layer_visible ||
        !host->graphics->ui_view_set_layer_display_only || !host->editor->ui_document_get_path ||
        !host->editor->ui_document_get_identity || !host->editor->ui_document_get_item_class ||
        !host->editor->ui_document_is_modified || !host->editor->ui_selection_set_item_selected ||
        !host->editor->ui_selection_clear || !host->graphics->ui_view_set_scale ||
        !host->graphics->ui_view_set_center || !host->graphics->ui_canvas_input_subscribe ||
        !host->graphics->ui_canvas_input_unsubscribe || !host->editor->ui_action_get_count ||
        !host->editor->ui_action_get_descriptor || !host->properties->ui_property_grid_bind_changing_event ||
        !host->editor->ui_symbol_editor_open) {
        record("initialize-rejected", host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN),
               "invalid-host-api-descriptor");
        return 0;
    }

    if (host->properties->ui_property_grid_bind_changing_event(0, nullptr, nullptr) != 0)
        return 0;

    state.host = host;
    state.editor_kind = host->editor_kind;
    state.shutdown_attached_menu = 0;
    state.shutdown_detached_menu = 0;
    state.shutdown_attached_submenu = 0;
    record("initialize", host->editor_kind, host->host_build_tag ? host->host_build_tag : "");
    return 1;
}

#if defined(KUA_SMOKE_WITH_WX)
bool sheet_path_control_enabled()
{
    const char* value = std::getenv("KUA_SMOKE_SHEET_PATH_ONLY");
    return value && std::strcmp(value, "1") == 0;
}

void run_sheet_path_control_smoke(const KUA_EditorContext* context)
{
    auto& state = runtime();
    if (!state.host || !state.host->editor || !state.host->editor->ui_document_get_identity ||
        !state.host->editor->ui_schematic_get_sheet_path_count || !state.host->editor->ui_schematic_get_sheet_path_at) {
        record("native-ui-failed", context->editor_kind, "sheet-path-control-api-unavailable");
        return;
    }

    char document_uuid[64]{};
    const int32_t document_length =
        state.host->editor->ui_document_get_identity(context->editor_window, document_uuid, sizeof(document_uuid));
    uint32_t path_count = std::numeric_limits<uint32_t>::max();
    const int32_t count_result =
        state.host->editor->ui_schematic_get_sheet_path_count(context->editor_window, document_uuid, &path_count);

    std::vector<std::string> paths;
    std::vector<uint32_t> depth_counts(4, 0);
    // KiCad issue10926 fixture: root, two shared-child instances, and four nested paths.
    constexpr const char* expected_paths[] = {
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/48e5c29d-dae7-410f-a801-6c402cc42990/"
        "efd6cf1d-46e4-43a3-833d-ac2e75973904",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/48e5c29d-dae7-410f-a801-6c402cc42990",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/48e5c29d-dae7-410f-a801-6c402cc42990/"
        "0203a5e0-a22b-467e-bbd1-13728dd7050e",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/745d7512-5b57-4355-bb9c-332f95478133/"
        "efd6cf1d-46e4-43a3-833d-ac2e75973904",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/745d7512-5b57-4355-bb9c-332f95478133",
        "/30037e9f-fb8a-4b65-9af4-98689a2fae61/745d7512-5b57-4355-bb9c-332f95478133/"
        "0203a5e0-a22b-467e-bbd1-13728dd7050e",
    };
    bool paths_valid = document_length == 36 && count_result == 1 &&
                       path_count == static_cast<uint32_t>(sizeof(expected_paths) / sizeof(expected_paths[0]));

    for (uint32_t index = 0; paths_valid && index < path_count; ++index) {
        char path_buffer[512]{};
        const int32_t path_length = state.host->editor->ui_schematic_get_sheet_path_at(
            context->editor_window, document_uuid, index, path_buffer, sizeof(path_buffer));
        if (path_length <= 0 || path_length >= static_cast<int32_t>(sizeof(path_buffer)) ||
            std::strlen(path_buffer) != static_cast<size_t>(path_length) || path_buffer[0] != '/') {
            paths_valid = false;
            break;
        }

        const std::string path(path_buffer);
        const uint32_t depth = static_cast<uint32_t>(std::count(path.begin(), path.end(), '/'));
        if (depth < 1 || depth > 3 || std::find(paths.begin(), paths.end(), path) != paths.end()) {
            paths_valid = false;
            break;
        }

        size_t segment_start = 1;
        for (size_t position = 1; position <= path.size(); ++position) {
            if (position == path.size() || path[position] == '/') {
                if (position - segment_start != 36) {
                    paths_valid = false;
                    break;
                }
                segment_start = position + 1;
            }
        }

        if (paths_valid) {
            ++depth_counts[depth];
            paths.push_back(path);
        }
    }

    for (size_t index = 0; index < paths.size(); ++index) {
        char path_details[512]{};
        std::snprintf(path_details, sizeof(path_details), "index=%zu|path=%s", index, paths[index].c_str());
        record("sheet-path-control-item", context->editor_kind, path_details);
    }

    bool ordered_paths_match = paths_valid && paths.size() == sizeof(expected_paths) / sizeof(expected_paths[0]);
    for (size_t index = 0; ordered_paths_match && index < paths.size(); ++index)
        ordered_paths_match = paths[index] == expected_paths[index];

    // KiCad repairs the fixture's duplicate page 4 and missing page number during load,
    // assigning the affected paths pages 6 and 7 before SortByPageNumbers().
    const bool hierarchy_paths_valid = paths_valid && ordered_paths_match && paths.size() == 7 &&
                                       depth_counts[1] == 1 && depth_counts[2] == 2 && depth_counts[3] == 4;
    wxWindow* frame_window = context_window(state.host, context);
    const bool frame_window_valid = frame_window && !frame_window->IsBeingDeleted();

    bool sheet_item_queries_ok = false;
    char sheet_item_query_details[1600]{};
    if (hierarchy_paths_valid && frame_window_valid && paths.size() == 7) {
        auto* editor_frame = static_cast<SCH_EDIT_FRAME*>(frame_window);
        SCH_SCREEN* root_screen = editor_frame ? static_cast<SCH_SCREEN*>(editor_frame->GetScreen()) : nullptr;
        auto last_path_component = [](const std::string& path) {
            const size_t separator = path.find_last_of('/');
            return separator == std::string::npos ? std::string() : path.substr(separator + 1);
        };
        auto find_sheet = [](SCH_SCREEN* parent_screen, const std::string& uuid) -> SCH_SHEET* {
            if (!parent_screen)
                return nullptr;
            for (SCH_ITEM* item : parent_screen->Items().OfType(SCH_SHEET_T)) {
                auto* sheet = item ? static_cast<SCH_SHEET*>(item) : nullptr;
                if (sheet && sheet->m_Uuid.AsStdString() == uuid)
                    return sheet;
            }
            return nullptr;
        };

        // Paths [2] and [5] are two distinct instances of the same child screen.
        // Paths [3] and [6] address the same nested sheet beneath those instances.
        SCH_SHEET* shared_a = find_sheet(root_screen, last_path_component(paths[2]));
        SCH_SHEET* shared_b = find_sheet(root_screen, last_path_component(paths[5]));
        SCH_SCREEN* shared_screen_a = shared_a ? shared_a->GetScreen() : nullptr;
        SCH_SCREEN* shared_screen_b = shared_b ? shared_b->GetScreen() : nullptr;
        SCH_SHEET* nested_sheet = find_sheet(shared_screen_a, last_path_component(paths[3]));
        SCH_SCREEN* nested_screen = nested_sheet ? nested_sheet->GetScreen() : nullptr;
        SCH_SYMBOL* native_symbol = nullptr;
        if (nested_screen) {
            for (SCH_ITEM* item : nested_screen->Items().OfType(SCH_SYMBOL_T)) {
                if (item) {
                    native_symbol = static_cast<SCH_SYMBOL*>(item);
                    break;
                }
            }
        }

        const bool shared_screen_match =
            shared_screen_a && shared_screen_a == shared_screen_b && nested_screen && nested_sheet;
        // Keep the wxString alive while its UTF-8 conversion buffer is read.
        const wxString native_class_wx = native_symbol ? native_symbol->GetClass() : wxString();
        const wxScopedCharBuffer native_class_utf8 = native_class_wx.utf8_str();
        const std::string native_class = native_class_utf8.data() ? native_class_utf8.data() : "";
        const std::string native_item_uuid = native_symbol ? native_symbol->m_Uuid.AsStdString() : std::string();
        bool locate_any_contains_symbol = false;
        bool all_items_contains_symbol = false;
        if (nested_screen && native_symbol) {
            for (SCH_ITEM* item : nested_screen->Items().OfType(SCH_LOCATE_ANY_T)) {
                if (item && item->m_Uuid == native_symbol->m_Uuid) {
                    locate_any_contains_symbol = true;
                    break;
                }
            }
            for (SCH_ITEM* item : nested_screen->Items()) {
                if (item && item->m_Uuid == native_symbol->m_Uuid) {
                    all_items_contains_symbol = true;
                    break;
                }
            }
        }
        const BOX2I native_bounds = native_symbol ? native_symbol->GetBoundingBox() : BOX2I();
        const int32_t native_has_bounds = native_symbol && native_bounds.IsValid() ? 1 : 0;
        const double native_left = native_has_bounds ? static_cast<double>(native_bounds.GetLeft()) : 0.0;
        const double native_top = native_has_bounds ? static_cast<double>(native_bounds.GetTop()) : 0.0;
        const double native_right = native_has_bounds ? static_cast<double>(native_bounds.GetRight()) : 0.0;
        const double native_bottom = native_has_bounds ? static_cast<double>(native_bounds.GetBottom()) : 0.0;

        char active_path_before[512]{};
        char active_path_after[512]{};
        const int32_t active_path_before_length = state.host->editor->ui_schematic_get_current_sheet_path(
            context->editor_window, active_path_before, sizeof(active_path_before));
        const int32_t selection_before = state.host->editor->ui_selection_get_count(context->editor_window);
        const int32_t modified_before = state.host->editor->ui_document_is_modified(context->editor_window);

        char class_a[128]{};
        char class_b[128]{};
        const int32_t class_a_length =
            native_item_uuid.empty()
                ? -1
                : state.host->editor->ui_document_get_item_class(
                      context->editor_window, document_uuid, paths[3].c_str(), native_item_uuid.c_str(), nullptr, 0);
        const int32_t class_a_read = native_item_uuid.empty()
                                         ? -1
                                         : state.host->editor->ui_document_get_item_class(
                                               context->editor_window, document_uuid, paths[3].c_str(),
                                               native_item_uuid.c_str(), class_a, sizeof(class_a));
        const int32_t class_b_length =
            native_item_uuid.empty()
                ? -1
                : state.host->editor->ui_document_get_item_class(
                      context->editor_window, document_uuid, paths[6].c_str(), native_item_uuid.c_str(), nullptr, 0);
        const int32_t class_b_read = native_item_uuid.empty()
                                         ? -1
                                         : state.host->editor->ui_document_get_item_class(
                                               context->editor_window, document_uuid, paths[6].c_str(),
                                               native_item_uuid.c_str(), class_b, sizeof(class_b));
        const bool class_matches =
            !native_class.empty() && class_a_length == static_cast<int32_t>(native_class.size()) &&
            class_a_read == class_a_length && std::string(class_a) == native_class &&
            class_b_length == class_a_length && class_b_read == class_b_length && std::string(class_b) == native_class;

        int32_t bounds_has_a = -1;
        double bounds_left_a = -1.0, bounds_top_a = -1.0, bounds_right_a = -1.0, bounds_bottom_a = -1.0;
        int32_t bounds_has_b = -1;
        double bounds_left_b = -1.0, bounds_top_b = -1.0, bounds_right_b = -1.0, bounds_bottom_b = -1.0;
        const int32_t bounds_a = native_item_uuid.empty() ? -1
                                                          : state.host->editor->ui_document_get_item_bounds(
                                                                context->editor_window, document_uuid, paths[3].c_str(),
                                                                native_item_uuid.c_str(), &bounds_has_a, &bounds_left_a,
                                                                &bounds_top_a, &bounds_right_a, &bounds_bottom_a);
        const int32_t bounds_b = native_item_uuid.empty() ? -1
                                                          : state.host->editor->ui_document_get_item_bounds(
                                                                context->editor_window, document_uuid, paths[6].c_str(),
                                                                native_item_uuid.c_str(), &bounds_has_b, &bounds_left_b,
                                                                &bounds_top_b, &bounds_right_b, &bounds_bottom_b);
        const bool bounds_match =
            bounds_a == 1 && bounds_b == 1 && bounds_has_a == native_has_bounds && bounds_has_b == native_has_bounds &&
            bounds_left_a == native_left && bounds_top_a == native_top && bounds_right_a == native_right &&
            bounds_bottom_a == native_bottom && bounds_left_b == native_left && bounds_top_b == native_top &&
            bounds_right_b == native_right && bounds_bottom_b == native_bottom;

        // A valid but unrelated root-sheet path must report not-found, preserving every output.
        char untouched_class[128] = "sheet-item-query-sentinel";
        const int32_t class_not_found = native_item_uuid.empty()
                                            ? -1
                                            : state.host->editor->ui_document_get_item_class(
                                                  context->editor_window, document_uuid, paths[0].c_str(),
                                                  native_item_uuid.c_str(), untouched_class, sizeof(untouched_class));
        int32_t missing_has_bounds = 61;
        double missing_left = 62.0, missing_top = 63.0, missing_right = 64.0, missing_bottom = 65.0;
        const int32_t bounds_not_found =
            native_item_uuid.empty()
                ? -1
                : state.host->editor->ui_document_get_item_bounds(
                      context->editor_window, document_uuid, paths[0].c_str(), native_item_uuid.c_str(),
                      &missing_has_bounds, &missing_left, &missing_top, &missing_right, &missing_bottom);

        char invalid_class[128] = "invalid-sheet-query-sentinel";
        const int32_t invalid_sheet_class = state.host->editor->ui_document_get_item_class(
            context->editor_window, document_uuid, "not-a-sheet-path", native_item_uuid.c_str(), invalid_class,
            sizeof(invalid_class));
        int32_t invalid_has_bounds = 71;
        double invalid_left = 72.0, invalid_top = 73.0, invalid_right = 74.0, invalid_bottom = 75.0;
        const int32_t invalid_sheet_bounds = state.host->editor->ui_document_get_item_bounds(
            context->editor_window, document_uuid, "not-a-sheet-path", native_item_uuid.c_str(), &invalid_has_bounds,
            &invalid_left, &invalid_top, &invalid_right, &invalid_bottom);

        const int32_t selection_after = state.host->editor->ui_selection_get_count(context->editor_window);
        const int32_t modified_after = state.host->editor->ui_document_is_modified(context->editor_window);
        const int32_t active_path_after_length = state.host->editor->ui_schematic_get_current_sheet_path(
            context->editor_window, active_path_after, sizeof(active_path_after));
        const bool read_only_unchanged = selection_before >= 0 && selection_after == selection_before &&
                                         modified_before >= 0 && modified_after == modified_before &&
                                         active_path_before_length > 0 &&
                                         active_path_after_length == active_path_before_length &&
                                         std::string(active_path_before) == active_path_after;
        const bool non_active_path_queried =
            active_path_before_length > 0 &&
            (std::string(active_path_before) != paths[3] && std::string(active_path_before) != paths[6]);
        const bool not_found_and_invalids =
            class_not_found == 0 && std::string(untouched_class) == "sheet-item-query-sentinel" &&
            bounds_not_found == 0 && missing_has_bounds == 61 && missing_left == 62.0 && missing_top == 63.0 &&
            missing_right == 64.0 && missing_bottom == 65.0 && invalid_sheet_class == -1 &&
            std::string(invalid_class) == "invalid-sheet-query-sentinel" && invalid_sheet_bounds == -1 &&
            invalid_has_bounds == 71 && invalid_left == 72.0 && invalid_top == 73.0 && invalid_right == 74.0 &&
            invalid_bottom == 75.0;

        sheet_item_queries_ok = shared_screen_match && native_symbol && non_active_path_queried && class_matches &&
                                bounds_match && not_found_and_invalids && read_only_unchanged;
        std::snprintf(sheet_item_query_details, sizeof(sheet_item_query_details),
                      "shared_screen=%d|symbol=%d|non_active_path=%d|class=%d|bounds=%d|not_found=%d|"
                      "invalid_path=%d|read_only=%d|locate_any=%d|all_items=%d|native_class_bytes=%zu|native_class=%s|"
                      "class_a_len=%d|class_a_read=%d|class_a=%s|class_b_len=%d|class_b_read=%d|class_b=%s|"
                      "bounds_a=%d|bounds_b=%d|item_uuid=%s|path_a=%s|path_b=%s",
                      shared_screen_match ? 1 : 0, native_symbol ? 1 : 0, non_active_path_queried ? 1 : 0,
                      class_matches ? 1 : 0, bounds_match ? 1 : 0, not_found_and_invalids ? 1 : 0,
                      invalid_sheet_class == -1 && invalid_sheet_bounds == -1 ? 1 : 0, read_only_unchanged ? 1 : 0,
                      locate_any_contains_symbol ? 1 : 0, all_items_contains_symbol ? 1 : 0, native_class.size(),
                      native_class.c_str(), class_a_length, class_a_read, class_a, class_b_length, class_b_read,
                      class_b, bounds_a, bounds_b, native_item_uuid.c_str(), paths[3].c_str(), paths[6].c_str());
    }

    char details[640]{};
    std::snprintf(details, sizeof(details),
                  "frame=%d|document_identity=%d|count_result=%d|path_count=%u|unique_paths=%zu|"
                  "root_paths=%u|shared_child_paths=%u|nested_child_paths=%u|ordered_paths=%d|"
                  "item_query=%d|%s",
                  frame_window_valid ? 1 : 0, document_length == 36 ? 1 : 0, count_result, path_count, paths.size(),
                  depth_counts[1], depth_counts[2], depth_counts[3], ordered_paths_match ? 1 : 0,
                  sheet_item_queries_ok ? 1 : 0, sheet_item_query_details);
    const bool control_ready = hierarchy_paths_valid && frame_window_valid && sheet_item_queries_ok;
    record(frame_window_valid ? "window" : "native-ui-failed", context->editor_kind, details);
    record(sheet_item_queries_ok ? "sheet-item-query-control-ready" : "sheet-item-query-control-failed",
           context->editor_kind, sheet_item_query_details);
    record(control_ready ? "sheet-path-control-ready" : "sheet-path-control-failed", context->editor_kind, details);
    record(control_ready ? "native-ui-ready" : "native-ui-failed", context->editor_kind, details);

    const char* graceful_exit = std::getenv("KUA_SMOKE_GRACEFUL_EXIT");
    if (control_ready && graceful_exit && std::strcmp(graceful_exit, "1") == 0 && wxTheApp) {
        wxWeakRef<wxWindow> weak_frame(context_window(state.host, context));
        schedule_graceful_exit(context->editor_kind, weak_frame);
    }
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
        if (!window || window->IsBeingDeleted() || !state.host || !state.host->windows ||
            !state.host->windows->ui_window_get_handle || !state.host->editor ||
            !state.host->editor->ui_cross_probe_highlight_net || !state.host->editor->ui_selection_get_count ||
            !state.host->editor->ui_document_is_modified) {
            fail("editor-or-host-unavailable");
            return;
        }

        const uint64_t frame_handle = state.host->windows->ui_window_get_handle(window);
        if (!frame_handle) {
            retry("frame-handle-unavailable");
            return;
        }

        if (phase_ == 0) {
            selection_before_ = state.host->editor->ui_selection_get_count(frame_handle);
            modified_before_ = state.host->editor->ui_document_is_modified(frame_handle);
            if (selection_before_ < 0 || modified_before_ < 0) {
                fail("could-not-snapshot-selection-or-document-state");
                return;
            }

            if (editor_kind_ == KUA_EDITOR_SCHEMATIC) {
                const int32_t dispatched =
                    state.host->editor->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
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
                const int32_t dispatched =
                    state.host->editor->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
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
                if (attempts_ != 0 && attempts_ % 4 == 0) {
                    const int32_t redispatched =
                        state.host->editor->ui_cross_probe_highlight_net(frame_handle, kCrossProbeSmokeNet);
                    char details[64]{};
                    std::snprintf(details, sizeof(details), "result=%d|attempt=%d", redispatched, attempts_);
                    record("cross-probe-forward-highlight-retry", editor_kind_, details);
                }
                retry("waiting-for-board-to-highlight-schematic");
                return;
            }

            record("cross-probe-reverse-highlight-observed", editor_kind_, "net=KUA_XPROBE_NET");
            const int32_t cleared = state.host->editor->ui_cross_probe_highlight_net(frame_handle, "");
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
            const int32_t cleared = state.host->editor->ui_cross_probe_highlight_net(frame_handle, "");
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
        const int32_t selection_after = state.host->editor->ui_selection_get_count(frame_handle);
        const int32_t modified_after = state.host->editor->ui_document_is_modified(frame_handle);
        const bool no_document_or_selection_side_effects =
            selection_after == selection_before_ && modified_after == modified_before_;
        char details[192]{};
        std::snprintf(details, sizeof(details),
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

void run_window_smoke_now(const KUA_EditorContext* context)
{
    if (!context || !context->editor_window)
        return;

    auto& state = runtime();
    const char* paired_cross_probe_value = std::getenv("KUA_SMOKE_PAIRED_CROSS_PROBE");
    const bool paired_cross_probe_mode = paired_cross_probe_value && std::strcmp(paired_cross_probe_value, "1") == 0;
    DocumentViewResult document_view = run_document_view_smoke(state, context);
    const ActionDescriptorSmokeResult actions = run_action_descriptor_smoke(state, document_view.frame_window);
    // Exercise the real quasi-modal Properties dialogs before other smoke
    // domains; all acceptance evidence comes from native editor behavior.
    // domains create, float, or destroy AUI panes and auxiliary windows.
    ModalPropertiesSmokeResult modal{};
    const bool skip_pcb_modal_properties = paired_cross_probe_mode && context->editor_kind == KUA_EDITOR_PCB;
    if (skip_pcb_modal_properties) {
        record("modal-properties-skipped", context->editor_kind,
               "reason=paired-cross-probe-pcb-foreground-conflict");
    } else {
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
    const int32_t candidate_document_length = state.host->editor->ui_document_get_identity(
        document_view.frame_window, candidate_document_uuid, sizeof(candidate_document_uuid));
    const int32_t candidate_sheet_length =
        context->editor_kind == KUA_EDITOR_SCHEMATIC
            ? state.host->editor->ui_schematic_get_current_sheet_path(document_view.frame_window, candidate_sheet_path,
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
    const bool ui_ok =
        frame_window_valid && actions.ok && document_view.document_ops_ok && document_view.document_identity_ok &&
        document_view.selection_mutation_ok && document_view.document_focus_ok &&
        document_view.document_focus_items_ok && document_view.canvas_item_candidate_ok &&
        document_view.document_builtin_field_value_ok && document_view.project_netclasses_ok &&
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
        canvas_input.input_ops_ok && (!properties.property_grid || properties.property_result > 0) &&
        (skip_pcb_modal_properties ||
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
          modal.page_stale == -1 && modal.observer_removed > 0 && modal.fixture_selection_preserved));

    std::snprintf(
        ui_details, sizeof(ui_details),
        "frame=%d|document=%d|document_identity=%d|document_path_len=%d|document_modified=%d|selection_mutation=%d|"
        "document_focus=%d|document_focus_items=%d|canvas_item_candidate=%d|document_builtin_field_value=%d|"
        "project_netclasses=%d|"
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
        "property_grid_event_callback_property=%s|actions=%d|action_count=%d|action_descriptor=%d|action_invalids=%d|"
        "document_summary=%s",
        frame_window_valid ? 1 : 0, document_view.document_ops_ok ? 1 : 0, document_view.document_identity_ok ? 1 : 0,
        document_view.document_path_length, document_view.document_modified,
        document_view.selection_mutation_ok ? 1 : 0, document_view.document_focus_ok ? 1 : 0,
        document_view.document_focus_items_ok ? 1 : 0, document_view.canvas_item_candidate_ok ? 1 : 0,
        document_view.document_builtin_field_value_ok ? 1 : 0, document_view.project_netclasses_ok ? 1 : 0,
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
        actions.invalids_ok ? 1 : 0, document_view.document_summary_details);
    record(ui_ok ? "native-ui-ready" : "native-ui-failed", context->editor_kind, ui_details);
#if defined(KUA_SMOKE_WITH_WX)
    const char* graceful_exit = std::getenv("KUA_SMOKE_GRACEFUL_EXIT");
    if (ui_ok && context->editor_kind == KUA_EDITOR_SCHEMATIC && graceful_exit &&
        std::strcmp(graceful_exit, "1") == 0 && wxTheApp) {
        const uint64_t first_handle = state.host && state.host->editor->ui_symbol_editor_open
                                          ? state.host->editor->ui_symbol_editor_open(document_view.frame_window)
                                          : 0;
        const uint64_t second_handle = first_handle && state.host->editor->ui_symbol_editor_open
                                           ? state.host->editor->ui_symbol_editor_open(document_view.frame_window)
                                           : 0;
        char symbol_class[128]{};
        const int32_t class_read =
            first_handle && state.host->windows->ui_window_get_class_name
                ? state.host->windows->ui_window_get_class_name(first_handle, symbol_class, sizeof(symbol_class))
                : -1;
        // KiCad's editor-kind callback is authoritative; wx runtime class names may be base classes.
        const bool class_name_available = class_read > 0 && symbol_class[0] != '\0';
        const bool invalid_handle_rejected = state.host && state.host->editor->ui_symbol_editor_open &&
                                             state.host->editor->ui_symbol_editor_open(UINT64_MAX) == 0;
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

    const char* selection_close_veto_probe = std::getenv("KUA_SMOKE_SELECTION_CLOSE_VETO");
    if (ui_ok && selection_close_veto_probe && std::strcmp(selection_close_veto_probe, "1") == 0) {
        const KUA_EditorApi* editor = state.host ? state.host->editor : nullptr;
        const bool identity_ready = document_view.selection_probe_identity_ready && editor &&
                                    editor->ui_selection_clear && editor->ui_selection_set_item_selected &&
                                    editor->ui_selection_get_count;
        const int32_t cleared = identity_ready
                                    ? editor->ui_selection_clear(document_view.frame_window,
                                                                 document_view.selection_probe_document_uuid.c_str(),
                                                                 document_view.selection_probe_sheet_path.c_str())
                                    : -1;
        const int32_t selected =
            cleared == 1 ? editor->ui_selection_set_item_selected(document_view.frame_window,
                                                                  document_view.selection_probe_document_uuid.c_str(),
                                                                  document_view.selection_probe_sheet_path.c_str(),
                                                                  document_view.selection_probe_item_uuid.c_str(), 1)
                         : -1;
        const int32_t selection_count =
            identity_ready ? editor->ui_selection_get_count(document_view.frame_window) : -1;
        const bool armed = identity_ready && cleared == 1 && selected == 1 && selection_count == 1;
        char probe_details[256]{};
        std::snprintf(probe_details, sizeof(probe_details), "identity=%d|clear=%d|select=%d|selection_count=%d|item=%s",
                      identity_ready ? 1 : 0, cleared, selected, selection_count,
                      document_view.selection_probe_item_uuid.c_str());
        record(armed ? "selection-close-veto-armed" : "selection-close-veto-arm-failed", context->editor_kind,
               probe_details);
    }

    if (ui_ok && paired_cross_probe_mode && wxTheApp) {
        wxWeakRef<wxWindow> weak_frame(context_window(state.host, context));
        schedule_cross_probe_smoke(context->editor_kind, weak_frame);
    } else if (ui_ok && graceful_exit && std::strcmp(graceful_exit, "1") == 0 && wxTheApp) {
        const uint32_t editor_kind = context->editor_kind;
        wxWeakRef<wxWindow> weak_frame(context_window(state.host, context));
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
        if (m_pending || m_finished || !context.editor_window)
            return;

        // Keep only the KUA root-window handle and a weak wxWidgets reference.
        // KiCad-native objects are reacquired by this test fixture when needed.
        m_editor_window = context.editor_window;
        m_editor_kind = context.editor_kind;
        m_frame = wxWeakRef<wxWindow>(context_window(runtime().host, &context));
        m_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        m_attempts = 0;
        m_progress_wait_attempts = 0;
        m_progress_wait_announced = false;
        m_initial_idle_processed = false;
        m_last_progress_sample = {};
        m_stack_sampled = false;
        m_sheet_path_control_probed = false;
        m_progress_dialog = nullptr;
        m_progress_dialog_hidden_recorded = false;
        m_pending = true;

        record("native-ui-deferred", m_editor_kind, "waiting-for-command-line-document");
        StartOnce(100);
    }

    void Cancel(uint32_t editor_kind = KUA_EDITOR_UNKNOWN)
    {
        if (editor_kind != KUA_EDITOR_UNKNOWN && editor_kind != m_editor_kind)
            return;

        Stop();
        clear_progress_dialog_observer();
        m_pending = false;
        m_finished = false;
    }

    void Notify() override
    {
        if (!m_pending)
            return;

        wxWindow* frame = m_frame.get();
        if (!frame || frame->IsBeingDeleted()) {
            clear_progress_dialog_observer();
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
        // Process idle work exactly once after the optional startup wizard. The
        // native load progress reporter itself pumps a nested wx event loop; calling
        // ProcessIdle again from timer callbacks inside that loop re-enters startup
        // idle processing while the synchronous schematic load is still active.
        // Mark before dispatch because ProcessIdle can itself dispatch nested events.
        if (!m_initial_idle_processed) {
            m_initial_idle_processed = true;
            wxTheApp->ProcessIdle();
        }

        // Idle processing may destroy the frame; reacquire the weak reference
        // before borrowing any KiCad frame, canvas or screen pointers.
        frame = m_frame.get();
        if (!frame || frame->IsBeingDeleted()) {
            clear_progress_dialog_observer();
            m_pending = false;
            m_finished = true;
            record("native-ui-failed", m_editor_kind, "editor-frame-destroyed-during-startup-idle");
            return;
        }

        KUA_EditorContext live_context{};
        live_context.editor_kind = m_editor_kind;
        live_context.editor_window = m_editor_window;

        ++m_attempts;
        const bool item_ready = fixture_item_available(live_context);
        char hierarchy_details[320]{};
        const bool hierarchy_ready =
            fixture_hierarchy_available(live_context, hierarchy_details, sizeof(hierarchy_details));

        // The upstream shared-screen control must probe the sheet-path ABI as soon
        // as the hierarchy exists, even if KiCad remains inside its load reporter.
        // This is a read-only test query; the runner closes the disposable process
        // immediately after it captures the result.
        if (m_editor_kind == KUA_EDITOR_SCHEMATIC && sheet_path_control_enabled() && item_ready && hierarchy_ready &&
            !m_sheet_path_control_probed) {
            m_sheet_path_control_probed = true;
            run_sheet_path_control_smoke(&live_context);

            // The upstream fixture is a control-only process. Once its explicit
            // hierarchy result is recorded, stop observing it so the still-visible
            // synchronous KiCad load reporter cannot turn a passing control into a
            // watchdog failure. The runner terminates this disposable process.
            clear_progress_dialog_observer();
            Stop();
            m_pending = false;
            m_finished = true;
            return;
        }

        char progress_details[512]{};
        wxWindow* progress_dialog = nullptr;
        const bool progress_dialog_active =
            visible_load_progress_dialog(progress_details, sizeof(progress_details), &progress_dialog);
        if (progress_dialog_active) {
            ++m_progress_wait_attempts;
            if (!m_progress_wait_announced) {
                record("native-ui-waiting-for-load-progress", m_editor_kind, progress_details);
                m_progress_wait_announced = true;
            }

            const auto now = std::chrono::steady_clock::now();
            if (m_last_progress_sample.time_since_epoch().count() == 0 ||
                now - m_last_progress_sample >= std::chrono::seconds(1)) {
                if (!m_stack_sampled) {
                    char stack_details[4096]{};
                    capture_progress_stack(stack_details, sizeof(stack_details));
                    record("native-ui-progress-stack", m_editor_kind, stack_details);
                    m_stack_sampled = true;
                }

                char sample_details[2048]{};
                std::snprintf(sample_details, sizeof(sample_details),
                              "attempts=%d|item_ready=%d|hierarchy_ready=%d|progress_wait_attempts=%d|%s|%s",
                              m_attempts, item_ready ? 1 : 0, hierarchy_ready ? 1 : 0, m_progress_wait_attempts,
                              progress_details, hierarchy_details);
                record("native-ui-progress-sample", m_editor_kind, sample_details);
                m_last_progress_sample = now;
            }
        }

        // A native load progress dialog pumps a nested wx event loop. A repeating
        // 100-ms smoke timer becomes an event source inside that loop and can keep
        // wxGenericProgressDialog::Update()/YieldFor from returning to the synchronous
        // KiCad loader. Stop polling while it is visible; observe its hide/destroy
        // lifecycle instead. Keep a single deadline watchdog so the original 60-s
        // failure boundary remains enforced without recurring nested-loop events.
        if (progress_dialog_active) {
            observe_progress_dialog(progress_dialog);
            Stop();
            const auto remaining =
                std::chrono::duration_cast<std::chrono::milliseconds>(m_deadline - std::chrono::steady_clock::now());
            if (remaining.count() > 0) {
                char paused_details[256]{};
                std::snprintf(paused_details, sizeof(paused_details),
                              "timer_paused=1|deadline_watchdog_ms=%lld|dialog_found=%d",
                              static_cast<long long>(remaining.count()), progress_dialog ? 1 : 0);
                record("native-ui-progress-poll-paused", m_editor_kind, paused_details);
                StartOnce(static_cast<int>(std::min<int64_t>(remaining.count(), INT_MAX)));
                return;
            }
        }

        if (!progress_dialog_active && !item_ready && std::chrono::steady_clock::now() < m_deadline) {
            StartOnce(100);
            return;
        }

        if (progress_dialog_active) {
            int window_index = 0;

            for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node;
                 node = node->GetNext(), ++window_index) {
                wxWindow* window = node->GetData();
                if (!window)
                    continue;

                const wxClassInfo* info = window->GetClassInfo();
                const wxString class_name = info ? wxString(info->GetClassName()) : wxString();
                const wxScopedCharBuffer class_utf8 = class_name.utf8_str();
                const wxScopedCharBuffer name_utf8 = window->GetName().utf8_str();
                auto* dialog = wxDynamicCast(window, wxDialog);
                char window_details[320]{};
                std::snprintf(
                    window_details, sizeof(window_details),
                    "index=%d|class=%s|id=%d|name=%s|shown=%d|shown_on_screen=%d|enabled=%d|deleting=%d|modal=%d",
                    window_index, class_utf8.data() ? class_utf8.data() : "unknown", window->GetId(),
                    name_utf8.data() ? name_utf8.data() : "", window->IsShown() ? 1 : 0,
                    window->IsShownOnScreen() ? 1 : 0, window->IsEnabled() ? 1 : 0, window->IsBeingDeleted() ? 1 : 0,
                    dialog && dialog->IsModal() ? 1 : 0);
                record("native-ui-top-level-window", m_editor_kind, window_details);
            }

            wxWindow* focus = wxWindow::FindFocus();
            if (focus) {
                const wxClassInfo* info = focus->GetClassInfo();
                const wxString class_name = info ? wxString(info->GetClassName()) : wxString();
                const wxScopedCharBuffer class_utf8 = class_name.utf8_str();
                const wxScopedCharBuffer name_utf8 = focus->GetName().utf8_str();
                char focus_details[256]{};
                std::snprintf(focus_details, sizeof(focus_details), "class=%s|id=%d|name=%s|shown=%d|enabled=%d",
                              class_utf8.data() ? class_utf8.data() : "unknown", focus->GetId(),
                              name_utf8.data() ? name_utf8.data() : "", focus->IsShown() ? 1 : 0,
                              focus->IsEnabled() ? 1 : 0);
                record("native-ui-focus-window", m_editor_kind, focus_details);
            }

            char failure_details[1024]{};
            std::snprintf(failure_details, sizeof(failure_details),
                          "attempts=%d|item_ready=%d|hierarchy_ready=%d|progress_wait_attempts=%d|%s|%s", m_attempts,
                          item_ready ? 1 : 0, hierarchy_ready ? 1 : 0, m_progress_wait_attempts, progress_details,
                          hierarchy_details);
            clear_progress_dialog_observer();
            m_pending = false;
            m_finished = true;
            record("native-ui-failed", m_editor_kind, failure_details);
            return;
        }

        clear_progress_dialog_observer();
        m_pending = false;
        m_finished = true;

        char details[192]{};
        std::snprintf(details, sizeof(details), "attempts=%d|item=%d|progress_wait_attempts=%d", m_attempts,
                      item_ready ? 1 : 0, m_progress_wait_attempts);
        record(item_ready ? "native-ui-document-ready" : "native-ui-document-not-ready", m_editor_kind, details);

        run_window_smoke_now(&live_context);
    }

  private:
    void clear_progress_dialog_observer()
    {
        if (wxWindow* dialog = m_progress_dialog.get()) {
            dialog->Unbind(wxEVT_SHOW, &DeferredSmokeTimer::on_progress_dialog_show, this);
            dialog->Unbind(wxEVT_DESTROY, &DeferredSmokeTimer::on_progress_dialog_destroy, this);
        }

        m_progress_dialog = nullptr;
    }

    void observe_progress_dialog(wxWindow* dialog)
    {
        if (!dialog || m_progress_dialog.get() == dialog)
            return;

        clear_progress_dialog_observer();
        m_progress_dialog = wxWeakRef<wxWindow>(dialog);
        m_progress_dialog_hidden_recorded = false;
        dialog->Bind(wxEVT_SHOW, &DeferredSmokeTimer::on_progress_dialog_show, this);
        dialog->Bind(wxEVT_DESTROY, &DeferredSmokeTimer::on_progress_dialog_destroy, this);
    }

    void on_progress_dialog_show(wxShowEvent& event)
    {
        const bool hidden = !event.IsShown();
        event.Skip();
        if (!hidden || !m_pending)
            return;

        // KiCad temporarily hides and re-shows this reporter around the bus-migration
        // dialog and a second connectivity pass. Hidden is diagnostic only; wait for
        // wxEVT_DESTROY before resuming the document smoke.
        if (!m_progress_dialog_hidden_recorded) {
            record("native-ui-progress-dialog-hidden-awaiting-destroy", m_editor_kind);
            m_progress_dialog_hidden_recorded = true;
        }
    }

    void on_progress_dialog_destroy(wxWindowDestroyEvent& event)
    {
        event.Skip();
        if (!m_pending)
            return;

        m_progress_dialog = nullptr;
        m_progress_dialog_hidden_recorded = false;
        record("native-ui-progress-dialog-destroyed", m_editor_kind);
        // Replace the one-shot deadline watchdog with a single readiness probe.
        // Notify() still checks the original absolute m_deadline; no time is added.
        Stop();
        StartOnce(100);
    }

    void capture_progress_stack(char* details, size_t capacity) const
    {
        if (!details || capacity == 0)
            return;

#if defined(__linux__)
        // The timer runs inside wxProgressDialog's nested event loop; capture the
        // main-thread caller stack to identify which synchronous load stage yielded.
        void* frames[20]{};
        const int frame_count = backtrace(frames, 20);
        char** symbols = frame_count > 0 ? backtrace_symbols(frames, frame_count) : nullptr;
        size_t used = 0;

        for (int index = 0; index < frame_count && used < capacity; ++index) {
            char frame[192]{};
            const char* symbol = symbols && symbols[index] ? symbols[index] : "unresolved";
            std::snprintf(frame, sizeof(frame), "%s%d:%s", index == 0 ? "" : ";", index, symbol);

            for (char* character = frame; *character; ++character) {
                if (*character == '|')
                    *character = '/';
                else if (*character == '\\n' || *character == '\\r')
                    *character = ' ';
            }

            const size_t remaining = capacity - used;
            const size_t frame_length = std::strlen(frame);
            const size_t copy_length = frame_length < remaining - 1 ? frame_length : remaining - 1;
            std::memcpy(details + used, frame, copy_length);
            used += copy_length;
            details[used] = '\\0';
        }

        std::free(symbols);
#else
        std::snprintf(details, capacity, "native stack capture unavailable on this platform");
#endif
    }

    bool visible_load_progress_dialog(char* details, size_t capacity, wxWindow** matched_window = nullptr) const
    {
        if (matched_window)
            *matched_window = nullptr;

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

            wxString title;
            if (auto* dialog = wxDynamicCast(window, wxDialog))
                title = dialog->GetTitle();

            wxString message;
            int progress_value = -1;
            int progress_range = -1;
            for (wxWindowList::compatibility_iterator child_node = window->GetChildren().GetFirst(); child_node;
                 child_node = child_node->GetNext()) {
                wxWindow* child = child_node->GetData();
                if (!child)
                    continue;

                if (auto* label = wxDynamicCast(child, wxStaticText)) {
                    const wxString text = label->GetLabel();
                    if (!text.empty()) {
                        if (!message.empty())
                            message += wxS(" / ");
                        message += text;
                    }
                }

                if (auto* gauge = wxDynamicCast(child, wxGauge)) {
                    progress_value = gauge->GetValue();
                    progress_range = gauge->GetRange();
                }
            }

            title.Replace(wxS("|"), wxS("/"));
            title.Replace(wxS("\r"), wxS(" "));
            title.Replace(wxS("\n"), wxS(" "));
            message.Replace(wxS("|"), wxS("/"));
            message.Replace(wxS("\r"), wxS(" "));
            message.Replace(wxS("\n"), wxS(" "));

            const wxScopedCharBuffer class_utf8 = class_name.utf8_str();
            const wxScopedCharBuffer name_utf8 = window->GetName().utf8_str();
            const wxScopedCharBuffer title_utf8 = title.utf8_str();
            const wxScopedCharBuffer message_utf8 = message.utf8_str();
            if (details && capacity > 0) {
                std::snprintf(details, capacity, "class=%s|id=%d|name=%s|title=%s|message=%s|value=%d|range=%d|shown=1",
                              class_utf8.data() ? class_utf8.data() : "unknown", window->GetId(),
                              name_utf8.data() ? name_utf8.data() : "", title_utf8.data() ? title_utf8.data() : "",
                              message_utf8.data() ? message_utf8.data() : "", progress_value, progress_range);
            }
            if (matched_window)
                *matched_window = window;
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
            auto* frame = static_cast<SCH_EDIT_FRAME*>(context_window(runtime().host, &context));
            SCH_SCREEN* screen = frame ? static_cast<SCH_SCREEN*>(frame->GetScreen()) : nullptr;
            if (!screen)
                return false;

            for (SCH_ITEM* item : screen->Items().OfType(SCH_SYMBOL_T)) {
                if (item)
                    return true;
            }

            if (sheet_path_control_enabled()) {
                for (SCH_ITEM* item : screen->Items().OfType(SCH_SHEET_T)) {
                    auto* sheet = item ? static_cast<SCH_SHEET*>(item) : nullptr;
                    SCH_SCREEN* child_screen = sheet ? sheet->GetScreen() : nullptr;
                    if (!child_screen)
                        continue;

                    for (SCH_ITEM* nested_item : child_screen->Items().OfType(SCH_SHEET_T)) {
                        auto* nested_sheet = nested_item ? static_cast<SCH_SHEET*>(nested_item) : nullptr;
                        SCH_SCREEN* nested_screen = nested_sheet ? nested_sheet->GetScreen() : nullptr;
                        if (nested_screen) {
                            for (SCH_ITEM* symbol : nested_screen->Items().OfType(SCH_SYMBOL_T)) {
                                if (symbol)
                                    return true;
                            }
                        }
                    }
                }
            }
        } else if (context.editor_kind == KUA_EDITOR_PCB) {
            auto* frame = static_cast<PCB_BASE_FRAME*>(context_window(runtime().host, &context));
            BOARD* board = frame ? frame->GetBoard() : nullptr;
            return board && !board->Footprints().empty();
        }

        return false;
    }

    bool fixture_hierarchy_available(const KUA_EditorContext& context, char* details, size_t capacity) const
    {
        if (context.editor_kind != KUA_EDITOR_SCHEMATIC) {
            if (details && capacity > 0)
                std::snprintf(details, capacity, "root_sheets=-1|shared_screen=-1|nested_sheets=-1");
            return false;
        }

        auto* frame = static_cast<SCH_EDIT_FRAME*>(context_window(runtime().host, &context));
        SCH_SCREEN* root_screen = frame ? static_cast<SCH_SCREEN*>(frame->GetScreen()) : nullptr;
        if (!root_screen) {
            if (details && capacity > 0)
                std::snprintf(details, capacity, "root_screen=0|root_sheets=0|shared_screen=0|nested_sheets=0");
            return false;
        }

        std::vector<SCH_SHEET*> root_sheets;
        for (SCH_ITEM* item : root_screen->Items().OfType(SCH_SHEET_T)) {
            if (item)
                root_sheets.push_back(static_cast<SCH_SHEET*>(item));
        }

        SCH_SCREEN* first_child_screen = root_sheets.size() > 0 ? root_sheets[0]->GetScreen() : nullptr;
        SCH_SCREEN* second_child_screen = root_sheets.size() > 1 ? root_sheets[1]->GetScreen() : nullptr;
        const bool shared_screen = first_child_screen && first_child_screen == second_child_screen;

        std::vector<SCH_SHEET*> nested_sheets;
        if (shared_screen) {
            for (SCH_ITEM* item : first_child_screen->Items().OfType(SCH_SHEET_T)) {
                if (item)
                    nested_sheets.push_back(static_cast<SCH_SHEET*>(item));
            }
        }

        SCH_SCREEN* nested_child_screen = nullptr;
        bool nested_screen_ready = nested_sheets.size() == 2;
        for (SCH_SHEET* nested_sheet : nested_sheets) {
            SCH_SCREEN* screen = nested_sheet ? nested_sheet->GetScreen() : nullptr;
            if (!screen) {
                nested_screen_ready = false;
                continue;
            }

            if (!nested_child_screen)
                nested_child_screen = screen;
            else if (screen != nested_child_screen)
                nested_screen_ready = false;
        }

        if (details && capacity > 0) {
            std::snprintf(details, capacity,
                          "root_screen=1|root_sheets=%zu|shared_screen=%d|nested_sheets=%zu|nested_screen=%d",
                          root_sheets.size(), shared_screen ? 1 : 0, nested_sheets.size(), nested_screen_ready ? 1 : 0);
        }

        return root_sheets.size() == 2 && shared_screen && nested_screen_ready;
    }

    uint64_t m_editor_window{};
    uint32_t m_editor_kind{KUA_EDITOR_UNKNOWN};
    wxWeakRef<wxWindow> m_frame;
    std::chrono::steady_clock::time_point m_deadline{};
    int m_attempts{};
    int m_progress_wait_attempts{};
    bool m_progress_wait_announced{};
    bool m_initial_idle_processed{};
    wxWeakRef<wxWindow> m_progress_dialog;
    bool m_progress_dialog_hidden_recorded{};
    std::chrono::steady_clock::time_point m_last_progress_sample{};
    bool m_stack_sampled{};
    bool m_sheet_path_control_probed{};
    bool m_pending{};
    bool m_finished{};
};

DeferredSmokeTimer g_deferred_smoke_timer;
#endif

void on_window(const KUA_EditorContext* context)
{
    if (!context || !context->editor_window)
        return;

    auto& state = runtime();
#if defined(KUA_SMOKE_WITH_WX)
#if defined(KUA_SMOKE_WITH_WX)
    if (context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR) {
        char class_name[128]{};
        const uint64_t root = context->editor_window;
        const int32_t class_read =
            root && state.host->windows->ui_window_get_class_name
                ? state.host->windows->ui_window_get_class_name(root, class_name, sizeof(class_name))
                : -1;
        uint64_t top_level_handles[32]{};
        const int32_t top_level_count =
            root && state.host->windows->ui_window_get_top_level_windows
                ? state.host->windows->ui_window_get_top_level_windows(root, top_level_handles, 32)
                : -1;
        bool root_is_top_level = false;
        for (int32_t index = 0; index < top_level_count && index < 32; ++index)
            root_is_top_level = root_is_top_level || top_level_handles[index] == root;

        state.symbol_editor_root_handle = root;
        state.symbol_editor_window_observer =
            root && state.host->windows->ui_window_observe
                ? state.host->windows->ui_window_observe(root, &on_native_symbol_editor_window_event, nullptr)
                : 0;

        const bool open_handle_matches = root != 0 && root == state.symbol_editor_open_handle;
        const bool ready = context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR && open_handle_matches && class_read > 0 &&
                           class_name[0] != '\0' && root_is_top_level && state.symbol_editor_window_observer != 0 &&
                           context_canvas(state.host, context) == nullptr &&
                           context_view(state.host, context) == nullptr;
        char details[352]{};
        std::snprintf(details, sizeof(details),
                      "class_id=%d|handle=%d|open_handle_match=%d|class_name_present=%d|top_level=%d|"
                      "observer=%d|canvas=%d|view=%d",
                      context->editor_kind == KUA_EDITOR_SYMBOL_EDITOR ? 1 : 0, root ? 1 : 0,
                      open_handle_matches ? 1 : 0, class_read > 0 && class_name[0] != '\0' ? 1 : 0,
                      root_is_top_level ? 1 : 0, state.symbol_editor_window_observer ? 1 : 0,
                      context_canvas(state.host, context) ? 1 : 0, context_view(state.host, context) ? 1 : 0);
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
        state.host->editor->ui_selection_unobserve) {
        state.selection_observer_cleanup_result =
            state.host->editor->ui_selection_unobserve(state.selection_observer_cleanup_token);
    }
    // KIFACE shutdown clears native PropertyGrid bindings before calling this
    // extension callback. If the panel destroy observer did not run first,
    // verify the binding token has nevertheless already become stale.
    if (state.property_grid_event_owner_cleanup_result != -1 && state.property_grid_event_owner_cleanup_binding &&
        state.host && state.host->properties->ui_property_grid_unbind_event) {
        state.property_grid_event_owner_cleanup_result =
            state.host->properties->ui_property_grid_unbind_event(state.property_grid_event_owner_cleanup_binding);
    }

    const int32_t attached_stale =
        state.host && state.host->menus->ui_menu_get_item_count && state.shutdown_attached_menu
            ? state.host->menus->ui_menu_get_item_count(state.shutdown_attached_menu)
            : -999;
    const int32_t detached_stale =
        state.host && state.host->menus->ui_menu_get_item_count && state.shutdown_detached_menu
            ? state.host->menus->ui_menu_get_item_count(state.shutdown_detached_menu)
            : -999;
    const int32_t submenu_stale =
        state.host && state.host->menus->ui_menu_get_item_count && state.shutdown_attached_submenu
            ? state.host->menus->ui_menu_get_item_count(state.shutdown_attached_submenu)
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

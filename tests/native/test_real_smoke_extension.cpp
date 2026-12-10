#include "kicad_unstable_api/extension_api.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <vector>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/app.h>
#include <wx/event.h>
#include <wx/dialog.h>
#include <wx/notebook.h>
#include <wx/frame.h>
#include <wx/menu.h>
#include <wx/sizer.h>
#include <wx/aui/aui.h>
#include <wx/panel.h>
#include <wx/weakref.h>
#include <wx/timer.h>
#include <wx/propgrid/propgrid.h>
#include <wx/string.h>
#include <eda_draw_frame.h>
#include <eda_item.h>
#include <pcb_base_frame.h>
#include <board.h>
#include <sch_screen.h>
#include <tool/selection.h>
#endif

namespace
{
const KUA_HostApi* g_host{};
int g_window_shown_events = 0;
int g_window_hidden_events = 0;
int g_window_destroying_events = 0;
int g_destroy_event_handle_valid = 0;
uint64_t g_last_destroy_event_handle = 0;
uint64_t g_managed_aui_manager_handle = 0;
int g_aui_manager_destroy_callback_result = 0;
bool g_expect_aui_manager_destroy = false;
uint32_t g_editor_kind = KUA_EDITOR_UNKNOWN;
uint64_t g_shutdown_attached_menu = 0;
uint64_t g_shutdown_detached_menu = 0;
uint64_t g_shutdown_attached_submenu = 0;
int g_property_grid_event_calls = 0;
uint64_t g_property_grid_event_grid = 0;
int g_property_grid_changing_calls = 0;
uint64_t g_property_grid_changing_grid = 0;
int32_t g_property_grid_changing_decision = 1;
char g_property_grid_changing_property[128]{};
char g_property_grid_changing_value[128]{};
uint32_t g_property_grid_event_kind = 0;
char g_property_grid_event_property[128]{};
uint64_t g_property_grid_event_owner_cleanup_panel = 0;
uint64_t g_property_grid_event_owner_cleanup_binding = 0;
int32_t g_property_grid_event_owner_cleanup_result = -2;

#if defined(KUA_SMOKE_WITH_WX)
class KuaSmokeManagedAuiPanel final : public wxPanel
{
public:
    explicit KuaSmokeManagedAuiPanel(wxWindow* parent)
        : wxPanel(parent, wxID_ANY), manager_(this)
    {
    }

private:
    // Mirrors the common ownership pattern where a child window owns its manager.
    wxAuiManager manager_;
};

wxPropertyGrid* find_native_property_grid(wxWindow* root)
{
    if (!root)
        return nullptr;
    if (auto* grid = dynamic_cast<wxPropertyGrid*>(root))
        return grid;
    for (wxWindowList::compatibility_iterator node = root->GetChildren().GetFirst();
         node; node = node->GetNext())
    {
        if (wxPropertyGrid* grid = find_native_property_grid(node->GetData()))
            return grid;
    }
    return nullptr;
}
#endif

void on_native_property_grid_event(uint64_t grid, uint32_t event_kind,
                                   const char* property_name, void*)
{
    ++g_property_grid_event_calls;
    g_property_grid_event_grid = grid;
    g_property_grid_event_kind = event_kind;
    std::snprintf(g_property_grid_event_property, sizeof(g_property_grid_event_property),
                  "%s", property_name ? property_name : "");
}

int32_t on_native_property_grid_changing_event(
    uint64_t grid, const char* property_name, const char* proposed_value, void*)
{
    ++g_property_grid_changing_calls;
    g_property_grid_changing_grid = grid;
    std::snprintf(g_property_grid_changing_property,
                  sizeof(g_property_grid_changing_property), "%s",
                  property_name ? property_name : "");
    std::snprintf(g_property_grid_changing_value,
                  sizeof(g_property_grid_changing_value), "%s",
                  proposed_value ? proposed_value : "");
    return g_property_grid_changing_decision;
}

void on_native_window_event(uint64_t window, uint32_t event_kind, void*)
{
    if (!window)
        return;
    if (event_kind == KUA_UI_WINDOW_SHOWN)
        ++g_window_shown_events;
    else if (event_kind == KUA_UI_WINDOW_HIDDEN)
        ++g_window_hidden_events;
    else if (event_kind == KUA_UI_WINDOW_DESTROYING)
    {
        ++g_window_destroying_events;
        g_last_destroy_event_handle = window;
        char class_name[64]{};
        if (g_host && g_host->ui_window_get_class_name &&
            g_host->ui_window_get_class_name(window, class_name, sizeof(class_name)) > 0)
            ++g_destroy_event_handle_valid;

        if (g_expect_aui_manager_destroy && g_managed_aui_manager_handle &&
            g_host && g_host->ui_aui_update)
        {
            // DESTROYING handles are callback-scoped tokens, not the earlier
            // ui_window_get_handle token. Arm this check only for the panel
            // whose synchronous Destroy() is under test.
            g_aui_manager_destroy_callback_result =
                g_host->ui_aui_update(g_managed_aui_manager_handle) == -1 ? 1 : -1;
            g_expect_aui_manager_destroy = false;
        }

        // The proxy revokes PropertyGrid bindings before emitting DESTROYING
        // notifications for the owning native Properties panel.
        if (window == g_property_grid_event_owner_cleanup_panel &&
            g_property_grid_event_owner_cleanup_binding && g_host &&
            g_host->ui_property_grid_unbind_event)
        {
            g_property_grid_event_owner_cleanup_result =
                g_host->ui_property_grid_unbind_event(
                    g_property_grid_event_owner_cleanup_binding);
        }
    }
}

void record(const char* event, uint32_t editor_kind, const char* details = "")
{
    const char* path = std::getenv("KUA_SMOKE_LOG");
    if (!path || !*path)
        return;

    if (FILE* file = std::fopen(path, "a"))
    {
        std::fprintf(file, "%s|editor=%u|%s\n", event, editor_kind, details);
        std::fflush(file);
        std::fclose(file);
    }
}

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

void schedule_graceful_exit(uint32_t editor_kind,
                            wxWeakRef<wxWindow> weak_frame,
                            int delay_ms)
{
    char details[64]{};
    std::snprintf(details, sizeof(details), "delay_ms=%d", delay_ms);
    record("graceful-exit-deferred", editor_kind, details);
    g_graceful_exit_timer.Arm(editor_kind, weak_frame, delay_ms);
}
#endif


int initialize(const KUA_HostApi* host)
{
    record("initialize-entered", host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN));
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        host->struct_size < sizeof(KUA_HostApi) || !host->overlay_create ||
        !host->overlay_destroy || !host->overlay_set_style || !host->overlay_line ||
        !host->overlay_circle || !host->overlay_rectangle ||
        !host->ui_window_get_top_level_windows || !host->ui_window_observe ||
        !host->ui_window_unobserve || !host->ui_menu_append_submenu ||
        !host->ui_menu_insert_submenu || !host->ui_menu_bar_replace || !host->ui_view_get_scale ||
        !host->ui_aui_pane_get_details || !host->ui_aui_pane_get_caption ||
        !host->ui_aui_pane_set_caption || !host->ui_aui_pane_set_sizes ||
        !host->ui_aui_pane_set_floating_geometry || !host->ui_aui_pane_set_flags ||
        !host->ui_aui_save_pane_info || !host->ui_aui_load_pane_info ||
        !host->ui_aui_maximize_pane || !host->ui_aui_restore_pane ||
        !host->ui_aui_restore_maximized_pane ||
        !host->ui_aui_pane_apply_preset || !host->ui_aui_pane_set_icon ||
        !host->ui_aui_pane_clear_icon ||
        !host->ui_view_get_center || !host->ui_view_get_screen_pixel_size ||
        !host->ui_view_get_viewport || !host->ui_view_refresh ||
        !host->overlay_segment || !host->overlay_arc || !host->overlay_polygon ||
        !host->overlay_polyline || !host->overlay_bitmap_text ||
        !host->ui_view_set_layer_visible || !host->ui_view_set_layer_display_only || !host->ui_document_get_path ||
         !host->ui_document_is_modified || !host->ui_view_set_scale ||
         !host->ui_view_set_center || !host->ui_property_grid_bind_changing_event)
    {
        record("initialize-rejected",
               host ? host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN),
               "invalid-host-api-descriptor");
        return 0;
    }

    if (host->ui_property_grid_bind_changing_event(0, nullptr, nullptr) != 0)
        return 0;

    g_host = host;
    g_editor_kind = host->editor_kind;
    g_shutdown_attached_menu = 0;
    g_shutdown_detached_menu = 0;
    g_shutdown_attached_submenu = 0;
    record("initialize", host->editor_kind, host->host_build_tag ? host->host_build_tag : "");
    return 1;
}

void on_menu_command(void* user_data);

void on_window(const KUA_EditorContext* context)
{
    if (!context || context->struct_size < sizeof(KUA_EditorContext))
        return;

    char details[768]{};
    std::snprintf(details, sizeof(details), "frame=%d|canvas=%d|view=%d",
                  context->frame != nullptr, context->canvas != nullptr, context->view != nullptr);
    record("window", context->editor_kind, details);

    if (!g_host || !context->frame || !context->canvas || !context->view)
    {
        record("overlay-failed", context->editor_kind, "missing-frame-canvas-or-view");
        return;
    }

    const uint64_t overlay = g_host->overlay_create(context->frame, context->canvas, context->view);
    if (!overlay)
    {
        record("overlay-failed", context->editor_kind, "overlay_create-returned-zero");
        return;
    }

    const int32_t styled = g_host->overlay_set_style(
        overlay, 0.10, 0.85, 0.20, 1.0, 0.10, 0.85, 0.20, 0.15, 1.0, 1, 0);
    const int32_t line = g_host->overlay_line(overlay, -200000.0, 0.0, 200000.0, 0.0);
    const int32_t circle = g_host->overlay_circle(overlay, 0.0, 0.0, 50000.0);
    const int32_t rectangle = g_host->overlay_rectangle(
        overlay, -100000.0, -100000.0, 100000.0, 100000.0);
    const int32_t segment = g_host->overlay_segment(
        overlay, -150000.0, -80000.0, 150000.0, -80000.0, 2500.0);
    const int32_t arc = g_host->overlay_arc(overlay, 0.0, 0.0, 40000.0, 0.0, 180.0);
    constexpr double polygon_points[] = {
        -70000.0, -50000.0, -30000.0, -50000.0,
        -30000.0, -10000.0, -70000.0, -10000.0
    };
    constexpr double polyline_points[] = {
        30000.0, -50000.0, 70000.0, -30000.0,
        110000.0, -50000.0, 150000.0, -30000.0
    };
    const int32_t polygon = g_host->overlay_polygon(overlay, polygon_points, 4);
    const int32_t polyline = g_host->overlay_polyline(overlay, polyline_points, 4);
    const int32_t bitmap_text = g_host->overlay_bitmap_text(
        overlay, "KUA", -50000, 30000, 0.0, 20000, 30000);
    const bool overlay_invalids_ok =
        g_host->overlay_segment(0, 0.0, 0.0, 1.0, 1.0, 1.0) == -1 &&
        g_host->overlay_arc(0, 0.0, 0.0, 1.0, 0.0, 90.0) == -1 &&
        g_host->overlay_polygon(overlay, nullptr, 4) == -1 &&
        g_host->overlay_polyline(overlay, polyline_points, 1) == -1 &&
        g_host->overlay_bitmap_text(overlay, nullptr, 0, 0, 0.0, 10, 10) == -1;

    std::snprintf(details, sizeof(details),
                  "handle=%llu|style=%d|line=%d|circle=%d|rectangle=%d|segment=%d|arc=%d|"
                  "polygon=%d|polyline=%d|bitmap_text=%d|overlay_invalids=%d",
                  static_cast<unsigned long long>(overlay), styled, line, circle, rectangle,
                  segment, arc, polygon, polyline, bitmap_text, overlay_invalids_ok ? 1 : 0);
    record((styled > 0 && line > 0 && circle > 0 && rectangle > 0 &&
            segment > 0 && arc > 0 && polygon > 0 && polyline > 0 &&
            bitmap_text > 0 && overlay_invalids_ok)
               ? "overlay-ready"
               : "overlay-failed",
           context->editor_kind, details);

    // Exercise native wxWidgets UI bindings through KUA: child windows,
    // wxNotebook pages, the editor's existing AUI manager and menu bar.
    const uint64_t frame_window = g_host->ui_window_get_handle(context->frame);

    // Seed a temporary editor-native selection member so the copied identity path
    // is exercised even when the editor starts with an empty document.
#if defined(KUA_SMOKE_WITH_WX)
    auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(context->frame);
    SELECTION& native_selection = draw_frame->GetCurrentSelection();
    const int32_t selection_before = static_cast<int32_t>(native_selection.GetSize());
    // Reuse a live editor-owned document object. This avoids adding a foreign
    // EDA_ITEM subclass whose RTTI is not exported across KiCad's KIFACE DSO.
    EDA_ITEM* selection_probe = nullptr;
    if (context->editor_kind == KUA_EDITOR_PCB)
        selection_probe = static_cast<PCB_BASE_FRAME*>(draw_frame)->GetBoard();
    else
        selection_probe = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    if (selection_probe)
        native_selection.Add(selection_probe);
    const int32_t selection_after_add = static_cast<int32_t>(native_selection.GetSize());
    int32_t selection_probe_index = -1;
    for (uint32_t i = 0; i < native_selection.GetSize(); ++i)
    {
        if (native_selection[i] == selection_probe)
        {
            selection_probe_index = static_cast<int32_t>(i);
            break;
        }
    }
#else
    const int32_t selection_before = 0;
    const int32_t selection_after_add = -1;
    const int32_t selection_probe_index = -1;
#endif
    std::string expected_item_uuid;
    std::string expected_document_uuid;
    std::string expected_sheet_path;
#if defined(KUA_SMOKE_WITH_WX)
    if (selection_probe)
        expected_item_uuid = selection_probe->m_Uuid.AsStdString();

    if (context->editor_kind == KUA_EDITOR_PCB)
    {
        auto* board = static_cast<PCB_BASE_FRAME*>(draw_frame)->GetBoard();
        if (board)
            expected_document_uuid = board->m_Uuid.AsStdString();
    }
    else
    {
        auto* screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        if (screen)
        {
            const auto& sheet_instances = screen->GetSheetInstances();
            if (sheet_instances.empty())
            {
                const KIID& root_uuid = screen->GetUuid();
                expected_document_uuid = root_uuid.AsStdString();
                KIID_PATH root_path;
                root_path.push_back(root_uuid);
                const wxString root_path_string = root_path.AsString();
                const auto path_utf8 = root_path_string.utf8_str();
                expected_sheet_path = path_utf8.data() ? path_utf8.data() : "";
            }
            else
            {
                const KIID_PATH& path = sheet_instances.front().m_Path;
                if (!path.empty())
                {
                    expected_document_uuid = path.front().AsStdString();
                    if (sheet_instances.size() == 1)
                    {
                        const wxString sheet_path_string = path.AsString();
                        const auto path_utf8 = sheet_path_string.utf8_str();
                        expected_sheet_path = path_utf8.data() ? path_utf8.data() : "";
                    }
                }
            }
        }
    }
#endif
    char selected_item_uuid[64]{};
    char selected_item_class[128]{};
    char selected_document_uuid[64]{};
    char selected_sheet_path[4096]{};
    const int32_t selection_count = frame_window
        ? g_host->ui_selection_get_count(frame_window) : -1;
    const int32_t selection_identity_result = selection_probe_index >= 0
        ? g_host->ui_selection_get_item_identity(
              frame_window, static_cast<uint32_t>(selection_probe_index),
              selected_item_uuid, sizeof(selected_item_uuid),
              selected_item_class, sizeof(selected_item_class),
              selected_document_uuid, sizeof(selected_document_uuid),
              selected_sheet_path, sizeof(selected_sheet_path))
        : -1;
    const char* expected_selection_class =
        context->editor_kind == KUA_EDITOR_PCB ? "BOARD" : "SCH_SCREEN";
    const bool item_uuid_matches = expected_item_uuid.size() == 36 &&
        std::string(selected_item_uuid) == expected_item_uuid;
    const bool document_uuid_matches = expected_document_uuid.size() == 36 &&
        std::string(selected_document_uuid) == expected_document_uuid;
    const bool sheet_path_matches =
        std::string(selected_sheet_path) == expected_sheet_path;
    const bool identity_ok = selection_identity_result > 0 &&
        item_uuid_matches &&
        std::string(selected_item_class) == expected_selection_class &&
        document_uuid_matches && sheet_path_matches;
    char untouched_uuid[64] = "uuid-sentinel";
    char untouched_class[128] = "class-sentinel";
    char untouched_document[64] = "document-sentinel";
    char untouched_sheet[4096] = "sheet-sentinel";
    const bool short_buffer_rejected =
        g_host->ui_selection_get_item_identity(
            frame_window, selection_probe_index < 0 ? 0u : static_cast<uint32_t>(selection_probe_index),
            untouched_uuid, 1, untouched_class, sizeof(untouched_class),
            untouched_document, sizeof(untouched_document),
            untouched_sheet, sizeof(untouched_sheet)) == -1 &&
        std::strcmp(untouched_uuid, "uuid-sentinel") == 0 &&
        std::strcmp(untouched_class, "class-sentinel") == 0 &&
        std::strcmp(untouched_document, "document-sentinel") == 0 &&
        std::strcmp(untouched_sheet, "sheet-sentinel") == 0;
    const bool selection_index_invalid = selection_count > 0 &&
        g_host->ui_selection_get_item_identity(
            frame_window, static_cast<uint32_t>(selection_count),
            selected_item_uuid, sizeof(selected_item_uuid),
            selected_item_class, sizeof(selected_item_class),
            selected_document_uuid, sizeof(selected_document_uuid),
            selected_sheet_path, sizeof(selected_sheet_path)) == -1;
    const bool selection_invalids_ok =
        g_host->ui_selection_get_count(0) == -1 &&
        g_host->ui_selection_get_item_identity(
            0, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0) == -1 &&
        short_buffer_rejected && selection_index_invalid;
#if defined(KUA_SMOKE_WITH_WX)
    if (selection_probe)
        native_selection.Remove(selection_probe);
    const bool selection_restored =
        static_cast<int32_t>(native_selection.GetSize()) == selection_before;
#else
    const bool selection_restored = false;
#endif
    const bool selection_ok = frame_window && selection_before >= 0 &&
        selection_after_add == selection_before + 1 &&
        selection_count == selection_after_add && identity_ok &&
        selection_invalids_ok && selection_restored;
    char selection_details[1024]{};
    size_t expected_sheet_instances = 0;
#if defined(KUA_SMOKE_WITH_WX) && !defined(KUA_BUILD_EDITOR_PCB)
    if (context->editor_kind == KUA_EDITOR_SCHEMATIC)
    {
        auto* screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        if (screen)
            expected_sheet_instances = screen->GetSheetInstances().size();
    }
#endif
    std::snprintf(selection_details, sizeof(selection_details),
                  "count=%d|count_nonnegative=%d|items=%d|identity=%d|class_match=%d|"
                  "uuid_match=%d|document_uuid=%d|sheet_path=%d|invalids=%d|restore=%d|"
                  "sheet_instances=%zu|expected_sheet_path=%s|actual_sheet_path=%s",
                  selection_count, selection_count >= 0 ? 1 : 0, selection_count,
                  identity_ok ? 1 : 0,
                  std::strcmp(selected_item_class, expected_selection_class) == 0 ? 1 : 0,
                  item_uuid_matches ? 1 : 0,
                  document_uuid_matches ? 1 : 0,
                  sheet_path_matches ? 1 : 0,
                  selection_invalids_ok ? 1 : 0, selection_restored ? 1 : 0,
                  expected_sheet_instances, expected_sheet_path.c_str(), selected_sheet_path);
    record(selection_ok ? "selection-ready" : "selection-failed",
           context->editor_kind, selection_details);

    char document_path[1024]{};
    const int32_t document_path_length = frame_window
        ? g_host->ui_document_get_path(frame_window, nullptr, 0) : -1;
    const int32_t document_path_read = frame_window
        ? g_host->ui_document_get_path(frame_window, document_path, sizeof(document_path)) : -1;
    char short_document_path[2] = {'x', 'x'};
    const int32_t document_path_truncated = frame_window
        ? g_host->ui_document_get_path(frame_window, short_document_path,
                                       sizeof(short_document_path)) : -1;
    const int32_t document_modified = frame_window
        ? g_host->ui_document_is_modified(frame_window) : -1;
    const size_t expected_document_bytes = document_path_length < 0 ? 0 :
        (document_path_length >= static_cast<int32_t>(sizeof(document_path))
            ? sizeof(document_path) - 1 : static_cast<size_t>(document_path_length));
    const bool document_ops_ok = frame_window && document_path_length >= 0 &&
        document_path_read == document_path_length &&
        std::strlen(document_path) == expected_document_bytes &&
        document_path_truncated == document_path_length &&
        short_document_path[document_path_length > 0 ? 1 : 0] == '\0' &&
        (document_modified == 0 || document_modified == 1) &&
        g_host->ui_document_get_path(0, nullptr, 0) == -1 &&
        g_host->ui_document_get_path(frame_window, nullptr, 1) == -1 &&
        g_host->ui_document_is_modified(0) == -1;

    char current_sheet_path[4096]{};
    const int32_t sheet_path_length = frame_window
        ? g_host->ui_schematic_get_current_sheet_path(frame_window, nullptr, 0) : -1;
    const int32_t sheet_path_read = frame_window
        ? g_host->ui_schematic_get_current_sheet_path(frame_window, current_sheet_path,
                                                       sizeof(current_sheet_path)) : -1;
    char short_sheet_path[2] = {'x', 'x'};
    const int32_t sheet_path_truncated = frame_window
        ? g_host->ui_schematic_get_current_sheet_path(frame_window, short_sheet_path,
                                                       sizeof(short_sheet_path)) : -1;
    const bool sheet_path_ok = g_editor_kind == KUA_EDITOR_SCHEMATIC
        ? (sheet_path_length >= 0 && sheet_path_read == sheet_path_length &&
           std::strlen(current_sheet_path) == static_cast<size_t>(sheet_path_length) &&
           sheet_path_truncated == sheet_path_length &&
           short_sheet_path[sheet_path_length > 0 ? 1 : 0] == '\0')
        : (sheet_path_length == -1 && sheet_path_read == -1 && sheet_path_truncated == -1);

    constexpr uint64_t kCountSentinel = std::numeric_limits<uint64_t>::max();
    uint64_t footprint_count = kCountSentinel;
    uint64_t track_item_count = kCountSentinel;
    uint64_t drawing_count = kCountSentinel;
    uint64_t zone_count = kCountSentinel;
    const int32_t board_counts_result = frame_window
        ? g_host->ui_board_get_item_counts(frame_window, &footprint_count, &track_item_count,
                                           &drawing_count, &zone_count) : -1;
    const bool board_values_written = footprint_count != kCountSentinel &&
        track_item_count != kCountSentinel && drawing_count != kCountSentinel &&
        zone_count != kCountSentinel;
    const bool board_values_untouched = footprint_count == kCountSentinel &&
        track_item_count == kCountSentinel && drawing_count == kCountSentinel &&
        zone_count == kCountSentinel;
    const bool board_counts_ok = g_editor_kind == KUA_EDITOR_PCB
        ? (board_counts_result == 1 && board_values_written)
        : (board_counts_result == -1 && board_values_untouched);

    uint64_t invalid_board_counts[4]{};
    const bool document_summary_invalids_ok =
        g_host->ui_schematic_get_current_sheet_path(0, nullptr, 0) == -1 &&
        g_host->ui_schematic_get_current_sheet_path(frame_window, nullptr, 1) == -1 &&
        g_host->ui_board_get_item_counts(0, &invalid_board_counts[0], &invalid_board_counts[1],
                                         &invalid_board_counts[2], &invalid_board_counts[3]) == -1 &&
        g_host->ui_board_get_item_counts(frame_window, nullptr, &invalid_board_counts[1],
                                         &invalid_board_counts[2], &invalid_board_counts[3]) == -1 &&
        g_host->ui_board_get_item_counts(frame_window, &invalid_board_counts[0],
                                         &invalid_board_counts[0], &invalid_board_counts[2],
                                         &invalid_board_counts[3]) == -1;
    const bool document_summary_ok = frame_window && sheet_path_ok &&
                                     board_counts_ok && document_summary_invalids_ok;
    char document_summary_details[256]{};
    std::snprintf(document_summary_details, sizeof(document_summary_details),
                  "sheet_path=%d|board_counts=%d|invalids=%d",
                  g_editor_kind == KUA_EDITOR_SCHEMATIC ? (sheet_path_ok ? 1 : 0) : -1,
                  g_editor_kind == KUA_EDITOR_PCB ? (board_counts_ok ? 1 : 0) : -1,
                  document_summary_invalids_ok ? 1 : 0);
    record(document_summary_ok ? "document-summary-ready" : "document-summary-failed",
           context->editor_kind, document_summary_details);

    // KiCad VIEW transforms screen pixels to internal world units and back.
    // Test both absolute points (translation included) and relative vectors.
    constexpr double test_screen_x = 123.25;
    constexpr double test_screen_y = 87.5;
    double point_world_x = 0.0;
    double point_world_y = 0.0;
    double point_screen_x = 0.0;
    double point_screen_y = 0.0;
    const int32_t point_to_world = frame_window
        ? g_host->ui_view_to_world(frame_window, 1, test_screen_x, test_screen_y,
                                   &point_world_x, &point_world_y) : -1;
    const int32_t point_to_screen = point_to_world > 0
        ? g_host->ui_view_to_screen(frame_window, 1, point_world_x, point_world_y,
                                    &point_screen_x, &point_screen_y) : -1;

    constexpr double test_vector_x = 12.5;
    constexpr double test_vector_y = -7.75;
    double vector_world_x = 0.0;
    double vector_world_y = 0.0;
    double vector_screen_x = 0.0;
    double vector_screen_y = 0.0;
    const int32_t vector_to_world = frame_window
        ? g_host->ui_view_to_world(frame_window, 0, test_vector_x, test_vector_y,
                                   &vector_world_x, &vector_world_y) : -1;
    const int32_t vector_to_screen = vector_to_world > 0
        ? g_host->ui_view_to_screen(frame_window, 0, vector_world_x, vector_world_y,
                                    &vector_screen_x, &vector_screen_y) : -1;
    const int32_t invalid_view_handle =
        g_host->ui_view_to_world(0, 1, test_screen_x, test_screen_y,
                                 &point_world_x, &point_world_y);
    const int32_t invalid_absolute =
        g_host->ui_view_to_world(frame_window, 2, test_screen_x, test_screen_y,
                                 &point_world_x, &point_world_y);
    const int32_t invalid_non_finite =
        g_host->ui_view_to_world(frame_window, 1,
                                 std::numeric_limits<double>::quiet_NaN(), test_screen_y,
                                 &point_world_x, &point_world_y);
    const int32_t invalid_output =
        g_host->ui_view_to_screen(frame_window, 1, point_world_x, point_world_y,
                                  nullptr, &point_screen_y);
    const bool view_coordinates_ok =
        point_to_world > 0 && point_to_screen > 0 &&
        std::fabs(point_screen_x - test_screen_x) <= 1e-6 &&
        std::fabs(point_screen_y - test_screen_y) <= 1e-6 &&
        vector_to_world > 0 && vector_to_screen > 0 &&
        std::fabs(vector_screen_x - test_vector_x) <= 1e-6 &&
        std::fabs(vector_screen_y - test_vector_y) <= 1e-6;
    const bool view_invalids_ok =
        invalid_view_handle == -1 && invalid_absolute == -1 &&
        invalid_non_finite == -1 && invalid_output == -1;

    double view_scale = 0.0;
    double view_center_x = 0.0;
    double view_center_y = 0.0;
    double viewport_left = 0.0;
    double viewport_top = 0.0;
    double viewport_right = 0.0;
    double viewport_bottom = 0.0;
    int32_t view_pixel_width = -1;
    int32_t view_pixel_height = -1;
    const int32_t view_scale_result = frame_window
        ? g_host->ui_view_get_scale(frame_window, &view_scale) : -1;
    const int32_t view_center_result = frame_window
        ? g_host->ui_view_get_center(frame_window, &view_center_x, &view_center_y) : -1;
    const int32_t view_pixel_size_result = frame_window
        ? g_host->ui_view_get_screen_pixel_size(frame_window,
                                                &view_pixel_width, &view_pixel_height) : -1;
    const int32_t view_viewport_result = frame_window
        ? g_host->ui_view_get_viewport(frame_window, &viewport_left, &viewport_top,
                                       &viewport_right, &viewport_bottom) : -1;
    const int32_t view_refresh_result =
        frame_window ? g_host->ui_view_refresh(frame_window) : -1;
    const int32_t layer_visible_on =
        frame_window ? g_host->ui_view_set_layer_visible(frame_window, 0, 1) : -1;
    const int32_t layer_visible_off =
        frame_window ? g_host->ui_view_set_layer_visible(frame_window, 0, 0) : -1;
    const int32_t layer_display_only_on =
        frame_window ? g_host->ui_view_set_layer_display_only(frame_window, 0, 1) : -1;
    const int32_t layer_display_only_off =
        frame_window ? g_host->ui_view_set_layer_display_only(frame_window, 0, 0) : -1;
    const bool view_layer_ops_ok = layer_visible_on > 0 && layer_visible_off > 0 &&
                                   layer_display_only_on > 0 && layer_display_only_off > 0;
    const bool view_layer_invalids_ok =
        g_host->ui_view_set_layer_visible(0, 0, 1) == -1 &&
        g_host->ui_view_set_layer_display_only(0, 0, 1) == -1 &&
        g_host->ui_view_set_layer_visible(frame_window, 0, 2) == -1 &&
        g_host->ui_view_set_layer_display_only(frame_window, 0, 2) == -1;
    const bool view_state_ok =
        view_scale_result > 0 && std::isfinite(view_scale) && view_scale > 0.0 &&
        view_center_result > 0 && std::isfinite(view_center_x) &&
        std::isfinite(view_center_y) &&
        view_pixel_size_result > 0 && view_pixel_width > 0 && view_pixel_height > 0 &&
        view_viewport_result > 0 && std::isfinite(viewport_left) &&
        std::isfinite(viewport_top) && std::isfinite(viewport_right) &&
        std::isfinite(viewport_bottom) && viewport_right >= viewport_left &&
        viewport_bottom >= viewport_top && view_refresh_result > 0;

    // Exercise native zoom and pan setters, then restore the original state so
    // the smoke leaves the user's editor view unchanged.
    const double requested_view_scale = view_scale * 0.95;
    const int32_t view_set_scale_result = frame_window
        ? g_host->ui_view_set_scale(frame_window, requested_view_scale) : -1;
    double view_scale_after_set = 0.0;
    const int32_t view_scale_after_set_result = frame_window
        ? g_host->ui_view_get_scale(frame_window, &view_scale_after_set) : -1;
    const double requested_center_x = view_center_x + 1000.0;
    const double requested_center_y = view_center_y - 1000.0;
    const int32_t view_set_center_result = frame_window
        ? g_host->ui_view_set_center(frame_window, requested_center_x,
                                     requested_center_y) : -1;
    double view_center_x_after_set = 0.0;
    double view_center_y_after_set = 0.0;
    const int32_t view_center_after_set_result = frame_window
        ? g_host->ui_view_get_center(frame_window, &view_center_x_after_set,
                                     &view_center_y_after_set) : -1;
    const int32_t view_restore_center_result = frame_window
        ? g_host->ui_view_set_center(frame_window, view_center_x, view_center_y) : -1;
    const int32_t view_restore_scale_result = frame_window
        ? g_host->ui_view_set_scale(frame_window, view_scale) : -1;
    const int32_t view_restore_refresh_result = frame_window
        ? g_host->ui_view_refresh(frame_window) : -1;
    double restored_view_scale = 0.0;
    double restored_view_center_x = 0.0;
    double restored_view_center_y = 0.0;
    const int32_t restored_view_scale_result = frame_window
        ? g_host->ui_view_get_scale(frame_window, &restored_view_scale) : -1;
    const int32_t restored_view_center_result = frame_window
        ? g_host->ui_view_get_center(frame_window, &restored_view_center_x,
                                     &restored_view_center_y) : -1;
    const bool view_restore_matches =
        restored_view_scale_result > 0 && restored_view_center_result > 0 &&
        std::fabs(restored_view_scale - view_scale) <= (std::fabs(view_scale) + 1.0) * 1e-9 &&
        std::fabs(restored_view_center_x - view_center_x) <= (std::fabs(view_center_x) + 1.0) * 1e-9 &&
        std::fabs(restored_view_center_y - view_center_y) <= (std::fabs(view_center_y) + 1.0) * 1e-9;
    const bool view_navigation_ok =
        view_set_scale_result > 0 && view_scale_after_set_result > 0 &&
        std::isfinite(view_scale_after_set) && view_scale_after_set > 0.0 &&
        view_set_center_result > 0 && view_center_after_set_result > 0 &&
        std::isfinite(view_center_x_after_set) && std::isfinite(view_center_y_after_set) &&
        view_restore_center_result > 0 && view_restore_scale_result > 0 &&
        view_restore_refresh_result > 0 && view_restore_matches;

    const int32_t invalid_view_set_scale_handle =
        g_host->ui_view_set_scale(0, 1.0);
    const int32_t invalid_view_set_scale_zero =
        g_host->ui_view_set_scale(frame_window, 0.0);
    const int32_t invalid_view_set_scale_non_finite =
        g_host->ui_view_set_scale(frame_window, std::numeric_limits<double>::quiet_NaN());
    const int32_t invalid_view_set_center_handle =
        g_host->ui_view_set_center(0, 0.0, 0.0);
    const int32_t invalid_view_set_center_non_finite =
        g_host->ui_view_set_center(frame_window,
                                   std::numeric_limits<double>::infinity(), 0.0);
    const int32_t invalid_view_scale_handle = g_host->ui_view_get_scale(0, &view_scale);
    const int32_t invalid_view_center_output =
        g_host->ui_view_get_center(frame_window, nullptr, &view_center_y);
    const int32_t invalid_view_pixel_output =
        g_host->ui_view_get_screen_pixel_size(frame_window, &view_pixel_width, nullptr);
    const int32_t invalid_viewport_output =
        g_host->ui_view_get_viewport(frame_window, &viewport_left, nullptr,
                                     &viewport_right, &viewport_bottom);
    const int32_t invalid_view_refresh_handle = g_host->ui_view_refresh(0);
    const bool view_state_invalids_ok =
        invalid_view_scale_handle == -1 && invalid_view_center_output == -1 &&
        invalid_view_pixel_output == -1 && invalid_viewport_output == -1 &&
        invalid_view_refresh_handle == -1;
    const bool view_navigation_invalids_ok =
        invalid_view_set_scale_handle == -1 && invalid_view_set_scale_zero == -1 &&
        invalid_view_set_scale_non_finite == -1 && invalid_view_set_center_handle == -1 &&
        invalid_view_set_center_non_finite == -1;

    const int32_t top_level_initial = frame_window
        ? g_host->ui_window_get_top_level_windows(frame_window, nullptr, 0)
        : -1;
    const uint64_t window_observer = frame_window
        ? g_host->ui_window_observe(frame_window, &on_native_window_event, nullptr)
        : 0;
    const uint64_t dialog = frame_window
        ? g_host->ui_window_create(frame_window, KUA_UI_WINDOW_DIALOG, -1, "KUA dialog smoke", 0)
        : 0;
    const int32_t dialog_shown = dialog ? g_host->ui_window_show(dialog, 1) : -1;
    const int32_t dialog_hidden = dialog ? g_host->ui_window_show(dialog, 0) : -1;
    uint64_t top_level_windows[128]{};
    const int32_t top_level_count = frame_window
        ? g_host->ui_window_get_top_level_windows(frame_window, top_level_windows, 128)
        : -1;
    bool dialog_enumerated = false;
    for (int32_t i = 0; i < top_level_count && i < 128; ++i)
        dialog_enumerated = dialog_enumerated || top_level_windows[i] == dialog;
    const int32_t dialog_destroyed = dialog ? g_host->ui_window_destroy(dialog) : -1;
    char destroyed_class[64]{};
    const int32_t stale_dialog_handle = dialog
        ? g_host->ui_window_get_class_name(dialog, destroyed_class, sizeof(destroyed_class))
        : 0;
    // Child windows are destroyed synchronously by wxWindow::Destroy(), so
    // this probe verifies delivery of the native wxEVT_DESTROY notification.
    const uint64_t destroy_probe = frame_window
        ? g_host->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1, "KUA destroy probe", 0)
        : 0;
    const int32_t destroy_probe_result = destroy_probe
        ? g_host->ui_window_destroy(destroy_probe)
        : -1;
    char destroyed_probe_class[64]{};
    const int32_t stale_destroy_probe = destroy_probe
        ? g_host->ui_window_get_class_name(destroy_probe, destroyed_probe_class,
                                           sizeof(destroyed_probe_class))
        : 0;
    char expired_destroy_event_class[64]{};
    const int32_t expired_destroy_event_handle = g_last_destroy_event_handle
        ? g_host->ui_window_get_class_name(g_last_destroy_event_handle,
                                           expired_destroy_event_class,
                                           sizeof(expired_destroy_event_class))
        : 0;
    const uint64_t panel = frame_window
        ? g_host->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1, "KUA UI smoke", 0)
        : 0;
    const uint64_t notebook = panel
        ? g_host->ui_window_create(panel, KUA_UI_WINDOW_NOTEBOOK, -1, "", 0)
        : 0;
    const uint64_t page = notebook
        ? g_host->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, "", 0)
        : 0;
    const int32_t page_added = notebook && page
        ? g_host->ui_notebook_add_page(notebook, page, "Native binding", 1)
        : -1;
    const int32_t page_count = notebook ? g_host->ui_notebook_get_page_count(notebook) : -1;
    const int32_t page_selection = notebook ? g_host->ui_notebook_get_selection(notebook) : -2;
    const uint64_t retrieved_page = notebook
        ? g_host->ui_notebook_get_page(notebook, 0) : 0;
    char initial_page_text[96]{};
    const int32_t initial_page_text_read = notebook
        ? g_host->ui_notebook_get_page_text(notebook, 0,
                                            initial_page_text, sizeof(initial_page_text)) : -1;
    const int32_t page_text_set = notebook
        ? g_host->ui_notebook_set_page_text(notebook, 0, "Native page renamed") : -1;
    char updated_page_text[96]{};
    const int32_t updated_page_text_read = notebook
        ? g_host->ui_notebook_get_page_text(notebook, 0,
                                            updated_page_text, sizeof(updated_page_text)) : -1;

    const uint64_t second_page = notebook
        ? g_host->ui_window_create(notebook, KUA_UI_WINDOW_PANEL, -1, "second page", 0) : 0;
    const int32_t second_page_inserted = notebook && second_page
        ? g_host->ui_notebook_insert_page(notebook, 0, second_page, "Second", 1) : -1;
    const uint64_t retrieved_second_page = second_page_inserted > 0
        ? g_host->ui_notebook_get_page(notebook, 0) : 0;
    const int32_t second_page_selection = notebook
        ? g_host->ui_notebook_get_selection(notebook) : -2;
    const int32_t second_page_removed = second_page_inserted > 0
        ? g_host->ui_notebook_remove_page(notebook, 0) : -1;
    char removed_page_class[64]{};
    const int32_t removed_page_still_live = second_page
        ? g_host->ui_window_get_class_name(second_page, removed_page_class,
                                           sizeof(removed_page_class)) : -1;
    const int32_t second_page_reinserted = second_page_removed > 0
        ? g_host->ui_notebook_insert_page(notebook, 0, second_page,
                                          "Second restored", 1) : -1;
    const int32_t second_page_deleted = second_page_reinserted > 0
        ? g_host->ui_notebook_delete_page(notebook, 0) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (second_page_deleted > 0)
        wxYieldIfNeeded();
#endif
    char deleted_page_class[64]{};
    const int32_t deleted_page_stale = second_page
        ? g_host->ui_window_get_class_name(second_page, deleted_page_class,
                                           sizeof(deleted_page_class)) : -1;
    const int32_t page_count_after_delete = notebook
        ? g_host->ui_notebook_get_page_count(notebook) : -1;
    const int notebook_ops_ok =
        page_added > 0 && page_count == 1 && page_selection == 0 &&
        retrieved_page == page &&
        initial_page_text_read > 0 &&
        std::strcmp(initial_page_text, "Native binding") == 0 &&
        page_text_set > 0 && updated_page_text_read > 0 &&
        std::strcmp(updated_page_text, "Native page renamed") == 0 &&
        second_page_inserted > 0 && retrieved_second_page == second_page &&
        second_page_selection == 0 && second_page_removed > 0 &&
        removed_page_still_live > 0 && second_page_reinserted > 0 &&
        second_page_deleted > 0 && deleted_page_stale == -1 &&
        page_count_after_delete == 1;

    char class_name[128]{};
    const int32_t class_read = notebook
        ? g_host->ui_window_get_class_name(notebook, class_name, sizeof(class_name))
        : -1;

    // Exercise every newly appended control/window operation with live native
    // wxWidgets objects. These checks run against both real editor processes.
    int native_controls_ok = 1;
    int text_control_ok = 1;
    int check_box_ok = 1;
    int choice_control_ok = 1;
    int common_window_ops_ok = 1;
    const uint64_t text_ctrl = panel
        ? g_host->ui_window_create(panel, KUA_UI_WINDOW_TEXT_CTRL, -1, "initial", 0)
        : 0;
    const uint64_t check_box = panel
        ? g_host->ui_window_create(panel, KUA_UI_WINDOW_CHECK_BOX, -1, "enabled", 0)
        : 0;
    const uint64_t choice = panel
        ? g_host->ui_window_create(panel, KUA_UI_WINDOW_CHOICE, -1, "", 0)
        : 0;

    char text_value[96]{};
    const int32_t text_set = text_ctrl
        ? g_host->ui_text_ctrl_set_value(text_ctrl, "KUA native text round-trip")
        : -1;
    const int32_t text_get = text_ctrl
        ? g_host->ui_text_ctrl_get_value(text_ctrl, text_value, sizeof(text_value))
        : -1;
    text_control_ok = text_set > 0 && text_get > 0 &&
                      std::strcmp(text_value, "KUA native text round-trip") == 0;

    const int32_t checkbox_set_off = check_box
        ? g_host->ui_check_box_set_value(check_box, 0) : -1;
    const int32_t checkbox_off = check_box
        ? g_host->ui_check_box_get_value(check_box) : -1;
    const int32_t checkbox_set_on = check_box
        ? g_host->ui_check_box_set_value(check_box, 7) : -1;
    const int32_t checkbox_on = check_box
        ? g_host->ui_check_box_get_value(check_box) : -1;
    check_box_ok = checkbox_set_off > 0 && checkbox_off == 0 &&
                   checkbox_set_on > 0 && checkbox_on == 1;

    const int32_t choice_append_first = choice
        ? g_host->ui_choice_append(choice, "first") : -1;
    const int32_t choice_append_second = choice
        ? g_host->ui_choice_append(choice, "second") : -1;
    const int32_t choice_count = choice ? g_host->ui_choice_get_count(choice) : -1;
    const int32_t choice_select = choice
        ? g_host->ui_choice_set_selection(choice, 1) : -1;
    const int32_t choice_selection = choice
        ? g_host->ui_choice_get_selection(choice) : -1;
    char choice_value[64]{};
    const int32_t choice_text = choice
        ? g_host->ui_choice_get_string_selection(choice, choice_value, sizeof(choice_value))
        : -1;
    const int32_t choice_clear = choice ? g_host->ui_choice_clear(choice) : -1;
    const int32_t choice_empty_count = choice ? g_host->ui_choice_get_count(choice) : -1;
    const int32_t choice_empty_selection = choice
        ? g_host->ui_choice_get_selection(choice) : -2;
    choice_control_ok = choice_append_first > 0 && choice_append_second > 0 &&
                        choice_count == 2 && choice_select > 0 &&
                        choice_selection == 1 && choice_text > 0 &&
                        std::strcmp(choice_value, "second") == 0 &&
                        choice_clear > 0 && choice_empty_count == 0 &&
                        choice_empty_selection == -1;

    const int32_t disable_window = panel ? g_host->ui_window_enable(panel, 0) : -1;
    const int32_t enable_window = panel ? g_host->ui_window_enable(panel, 1) : -1;
    const int32_t raise_window = panel ? g_host->ui_window_raise(panel) : -1;
    const int32_t focus_text = text_ctrl ? g_host->ui_window_set_focus(text_ctrl) : -1;
    const int32_t set_window_size = panel
        ? g_host->ui_window_set_size(panel, 321, 213) : -1;
    int32_t window_width = -1;
    int32_t window_height = -1;
    const int32_t get_window_size = panel
        ? g_host->ui_window_get_size(panel, &window_width, &window_height) : -1;
    const int32_t set_window_position = panel
        ? g_host->ui_window_set_position(panel, 37, 41) : -1;
    int32_t window_x = -1;
    int32_t window_y = -1;
    const int32_t get_window_position = panel
        ? g_host->ui_window_get_position(panel, &window_x, &window_y) : -1;
    common_window_ops_ok = disable_window > 0 && enable_window > 0 &&
                           raise_window > 0 && focus_text > 0 &&
                           set_window_size > 0 && get_window_size > 0 &&
                           window_width == 321 && window_height == 213 &&
                           set_window_position > 0 && get_window_position > 0 &&
                           window_x == 37 && window_y == 41;
    native_controls_ok = text_control_ok && check_box_ok &&
                         choice_control_ok && common_window_ops_ok;

    int sizer_replacement_ok = 1;
    int sizer_owner_destroyed_ok = 1;
    int sizer_ownership_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
    const uint64_t old_root_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t old_nested_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t old_deep_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t old_deep_added = old_nested_sizer && old_deep_sizer
        ? g_host->ui_sizer_add(old_nested_sizer, old_deep_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t old_nested_added = old_root_sizer && old_nested_sizer
        ? g_host->ui_sizer_add(old_root_sizer, old_nested_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t old_sizer_attached = old_root_sizer
        ? g_host->ui_window_set_sizer(panel, old_root_sizer) : -1;

    const uint64_t new_root_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t new_nested_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t new_deep_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t new_deep_added = new_nested_sizer && new_deep_sizer
        ? g_host->ui_sizer_add(new_nested_sizer, new_deep_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t new_nested_added = new_root_sizer && new_nested_sizer
        ? g_host->ui_sizer_add(new_root_sizer, new_nested_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t new_sizer_attached = new_root_sizer
        ? g_host->ui_window_set_sizer(panel, new_root_sizer) : -1;
    const uint64_t late_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t late_sizer_added = new_deep_sizer && late_sizer
        ? g_host->ui_sizer_add(new_deep_sizer, late_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t old_root_stale = old_root_sizer
        ? g_host->ui_sizer_add(old_root_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t old_nested_stale = old_nested_sizer
        ? g_host->ui_sizer_add(old_nested_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t old_deep_stale = old_deep_sizer
        ? g_host->ui_sizer_add(old_deep_sizer, frame_window, 0, 0, 0) : 0;
    sizer_replacement_ok = old_deep_added > 0 && old_nested_added > 0 &&
                           old_sizer_attached > 0 && new_deep_added > 0 &&
                           new_nested_added > 0 && new_sizer_attached > 0 &&
                           late_sizer_added > 0 && old_root_stale == -1 &&
                           old_nested_stale == -1 && old_deep_stale == -1;

    const uint64_t sizer_owner_a = g_host->ui_window_create(
        panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner A", 0);
    const uint64_t sizer_owner_b = g_host->ui_window_create(
        panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner B", 0);
    const uint64_t sizer_owner_c = g_host->ui_window_create(
        panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner C", 0);
    const uint64_t sizer_owner_d = g_host->ui_window_create(
        panel, KUA_UI_WINDOW_PANEL, -1, "KUA sizer owner D", 0);
    const uint64_t sizer_foreign_window = sizer_owner_b
        ? g_host->ui_window_create(sizer_owner_b, KUA_UI_WINDOW_BUTTON, -1, "foreign", 0)
        : 0;
    const uint64_t sizer_owned_window = sizer_owner_a
        ? g_host->ui_window_create(sizer_owner_a, KUA_UI_WINDOW_BUTTON, -1, "owned", 0)
        : 0;
    const uint64_t window_sizer_a = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t window_sizer_b = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t first_window_membership = window_sizer_a && sizer_owned_window
        ? g_host->ui_sizer_add(window_sizer_a, sizer_owned_window, 0, 0, 0) : -1;
    const int32_t duplicate_window_membership = window_sizer_b && sizer_owned_window
        ? g_host->ui_sizer_add(window_sizer_b, sizer_owned_window, 0, 0, 0) : -1;
    const int32_t window_sizer_a_attached = sizer_owner_a && window_sizer_a
        ? g_host->ui_window_set_sizer(sizer_owner_a, window_sizer_a) : -1;
    const int32_t window_sizer_b_attached = sizer_owner_b && window_sizer_b
        ? g_host->ui_window_set_sizer(sizer_owner_b, window_sizer_b) : -1;
    const int32_t window_sizer_same_owner = sizer_owner_a && window_sizer_a
        ? g_host->ui_window_set_sizer(sizer_owner_a, window_sizer_a) : -1;
    const int32_t window_sizer_second_owner = sizer_owner_b && window_sizer_a
        ? g_host->ui_window_set_sizer(sizer_owner_b, window_sizer_a) : 0;
    const int32_t foreign_window_membership = window_sizer_a && sizer_foreign_window
        ? g_host->ui_sizer_add(window_sizer_a, sizer_foreign_window, 0, 0, 0) : -1;

    const uint64_t nested_sizer_a = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t nested_sizer_b = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const uint64_t nested_child_sizer = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t nested_first_parent = nested_sizer_a && nested_child_sizer
        ? g_host->ui_sizer_add(nested_sizer_a, nested_child_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t nested_second_parent = nested_sizer_b && nested_child_sizer
        ? g_host->ui_sizer_add(nested_sizer_b, nested_child_sizer, 1, wxEXPAND, 0) : -1;
    const int32_t nested_direct_window_root = sizer_owner_c && nested_child_sizer
        ? g_host->ui_window_set_sizer(sizer_owner_c, nested_child_sizer) : -1;
    const int32_t nested_root_a_attached = sizer_owner_c && nested_sizer_a
        ? g_host->ui_window_set_sizer(sizer_owner_c, nested_sizer_a) : -1;
    const int32_t nested_root_b_attached = sizer_owner_d && nested_sizer_b
        ? g_host->ui_window_set_sizer(sizer_owner_d, nested_sizer_b) : -1;

    const uint64_t foreign_window_root = g_host->ui_sizer_create(
        KUA_UI_SIZER_BOX, wxVERTICAL, 0, 0, 0, 0);
    const int32_t foreign_window_root_add = foreign_window_root && sizer_foreign_window
        ? g_host->ui_sizer_add(foreign_window_root, sizer_foreign_window, 0, 0, 0) : -1;
    const int32_t foreign_window_wrong_root = sizer_owner_a && foreign_window_root
        ? g_host->ui_window_set_sizer(sizer_owner_a, foreign_window_root) : -1;
    const int32_t foreign_window_right_root = sizer_owner_b && foreign_window_root
        ? g_host->ui_window_set_sizer(sizer_owner_b, foreign_window_root) : -1;

    sizer_ownership_ok = first_window_membership > 0 &&
                         duplicate_window_membership == -1 &&
                         window_sizer_a_attached > 0 && window_sizer_b_attached > 0 &&
                         window_sizer_same_owner > 0 && window_sizer_second_owner == -1 &&
                         foreign_window_membership == -1 &&
                         nested_first_parent > 0 && nested_second_parent == -1 &&
                         nested_direct_window_root == -1 &&
                         nested_root_a_attached > 0 && nested_root_b_attached > 0 &&
                         foreign_window_root_add > 0 && foreign_window_wrong_root == -1 &&
                         foreign_window_right_root > 0;
#endif

    const uint64_t manager = frame_window ? g_host->ui_aui_get_manager(frame_window) : 0;
    KUA_AuiPaneOptions pane{};
    pane.struct_size = sizeof(pane);
    pane.name = "KUA_UiBindingSmoke";
    pane.caption = "KUA UI binding smoke";
    pane.direction = KUA_AUI_RIGHT;
    pane.layer = 1;
    pane.best_width = 260;
    pane.best_height = 220;
    pane.min_width = 160;
    pane.min_height = 120;
    pane.flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_CAPTION_VISIBLE |
                 KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE | KUA_AUI_RESIZABLE |
                 KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE;
    const int32_t pane_added = manager && panel
        ? g_host->ui_aui_add_pane(manager, panel, &pane)
        : -1;
    const int32_t aui_updated = pane_added > 0 ? g_host->ui_aui_update(manager) : -1;

    const int32_t pane_count = manager ? g_host->ui_aui_get_pane_count(manager) : -1;
    int32_t enumerated_panes = 0;
    int32_t enumerated_pane_states = 0;
    int32_t enumerated_panel_found = 0;
    for (int32_t index = 0; pane_count > 0 && index < pane_count; ++index)
    {
        const uint64_t enumerated_window =
            g_host->ui_aui_get_pane_window(manager, static_cast<uint32_t>(index));
        if (!enumerated_window)
            continue;

        ++enumerated_panes;
        if (enumerated_window == panel)
            enumerated_panel_found = 1;

        KUA_AuiPaneState enumerated_state{};
        enumerated_state.struct_size = sizeof(enumerated_state);
        if (g_host->ui_aui_get_pane_state(manager, enumerated_window,
                                         &enumerated_state) > 0 &&
            enumerated_state.is_ok == 1)
            ++enumerated_pane_states;
    }
    const uint64_t pane_at_end = manager && pane_count >= 0
        ? g_host->ui_aui_get_pane_window(manager, static_cast<uint32_t>(pane_count)) : 1;
    const int32_t invalid_manager_pane_count = g_host->ui_aui_get_pane_count(0);
    const uint64_t invalid_manager_pane_window = g_host->ui_aui_get_pane_window(0, 0);
    const int aui_enumeration_ok =
        pane_count >= 1 && enumerated_panes == pane_count &&
        enumerated_pane_states == pane_count && enumerated_panel_found == 1 &&
        pane_at_end == 0 && invalid_manager_pane_count == -1 &&
        invalid_manager_pane_window == 0;

    // Floating panes are reparented by wxAuiManager into wxAuiFloatingFrame.
    // Enumeration and state lookup must remain valid even though the pane is
    // no longer a descendant of the manager's managed editor frame.
    const uint64_t floating_panel = frame_window
        ? g_host->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1,
                                   "KUA floating pane enumeration smoke", 0) : 0;
    KUA_AuiPaneOptions floating_options{};
    floating_options.struct_size = sizeof(floating_options);
    floating_options.name = "KUA_UiBindingFloatingSmoke";
    floating_options.caption = "KUA floating pane smoke";
    floating_options.direction = KUA_AUI_FLOATING;
    floating_options.layer = 2;
    floating_options.best_width = 180;
    floating_options.best_height = 140;
    floating_options.min_width = 120;
    floating_options.min_height = 90;
    floating_options.flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_CAPTION_VISIBLE |
                             KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE |
                             KUA_AUI_RESIZABLE | KUA_AUI_FLOATABLE |
                             KUA_AUI_DOCKABLE;
    const int32_t floating_added = manager && floating_panel
        ? g_host->ui_aui_add_pane(manager, floating_panel, &floating_options) : -1;
    const int32_t floating_updated = floating_added > 0
        ? g_host->ui_aui_update(manager) : -1;
    const int32_t floating_count = floating_updated > 0
        ? g_host->ui_aui_get_pane_count(manager) : -1;
    int32_t floating_enumerated = 0;
    int32_t floating_window_found = 0;
    int32_t floating_state_ok = 0;
    for (int32_t index = 0; index < floating_count; ++index)
    {
        const uint64_t enumerated_window =
            g_host->ui_aui_get_pane_window(manager, static_cast<uint32_t>(index));
        if (!enumerated_window)
            continue;
        ++floating_enumerated;
        if (enumerated_window == floating_panel)
        {
            floating_window_found = 1;
            KUA_AuiPaneState floating_state{};
            floating_state.struct_size = sizeof(floating_state);
            floating_state_ok =
                g_host->ui_aui_get_pane_state(manager, enumerated_window, &floating_state) > 0 &&
                floating_state.is_ok == 1 && floating_state.is_floating == 1 &&
                floating_state.direction == KUA_AUI_FLOATING ? 1 : 0;
        }
    }
    const int32_t floating_detached = floating_added > 0
        ? g_host->ui_aui_detach_pane(manager, floating_panel) : -1;
    const int32_t floating_detach_update = floating_detached > 0
        ? g_host->ui_aui_update(manager) : -1;
    const int32_t floating_destroyed = floating_panel
        ? g_host->ui_window_destroy(floating_panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (floating_destroyed > 0)
        wxYieldIfNeeded();
#endif
    char floating_panel_class[64]{};
    const int32_t floating_panel_stale = floating_panel
        ? g_host->ui_window_get_class_name(floating_panel, floating_panel_class,
                                           sizeof(floating_panel_class)) : -1;
    const int aui_floating_ok =
        floating_added > 0 && floating_updated > 0 &&
        floating_count == pane_count + 1 &&
        floating_enumerated == floating_count && floating_window_found == 1 &&
        floating_state_ok == 1 && floating_detached > 0 &&
        floating_detach_update > 0 && floating_destroyed > 0 &&
        floating_panel_stale == -1;

    KUA_AuiPaneState pane_state{};
    pane_state.struct_size = sizeof(pane_state);
    const int32_t pane_state_read = pane_added > 0
        ? g_host->ui_aui_get_pane_state(manager, panel, &pane_state) : -1;
    const int32_t pane_hidden = pane_added > 0
        ? g_host->ui_aui_pane_show(manager, panel, 0) : -1;
    const int32_t pane_hide_update = pane_hidden > 0 ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneState hidden_pane_state{};
    hidden_pane_state.struct_size = sizeof(hidden_pane_state);
    const int32_t hidden_pane_state_read = pane_hidden > 0
        ? g_host->ui_aui_get_pane_state(manager, panel, &hidden_pane_state) : -1;
    const int32_t pane_shown = pane_hidden > 0
        ? g_host->ui_aui_pane_show(manager, panel, 1) : -1;
    const int32_t pane_show_update = pane_shown > 0 ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneState shown_pane_state{};
    shown_pane_state.struct_size = sizeof(shown_pane_state);
    const int32_t shown_pane_state_read = pane_shown > 0
        ? g_host->ui_aui_get_pane_state(manager, panel, &shown_pane_state) : -1;

    const int32_t perspective_size = manager
        ? g_host->ui_aui_save_perspective(manager, nullptr, 0) : -1;
    char saved_perspective[8192];
    std::memset(saved_perspective, 'X', sizeof(saved_perspective));
    const int32_t perspective_written = perspective_size > 0 &&
                                        perspective_size < static_cast<int32_t>(sizeof(saved_perspective))
        ? g_host->ui_aui_save_perspective(manager, saved_perspective,
                                          sizeof(saved_perspective)) : -1;
    const int32_t perspective_nul_terminated =
        perspective_written == perspective_size && perspective_written >= 0 &&
        perspective_written < static_cast<int32_t>(sizeof(saved_perspective)) &&
        saved_perspective[perspective_written] == '\0' ? 1 : 0;
    const int32_t perspective_loaded = perspective_nul_terminated > 0
        ? g_host->ui_aui_load_perspective(manager, saved_perspective, 1) : -1;

    const uint64_t insert_panel = frame_window
        ? g_host->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1,
                                   "KUA AUI insert smoke", 0) : 0;
    // InsertPane must support both adding a window not already managed and
    // repositioning a pane already managed by this wxAuiManager.
    const int32_t pane_inserted = manager && insert_panel
        ? g_host->ui_aui_insert_pane(manager, insert_panel, panel, KUA_AUI_INSERT_PANE) : -1;
    const int32_t insert_update = pane_inserted > 0 ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneState inserted_pane_state{};
    inserted_pane_state.struct_size = sizeof(inserted_pane_state);
    const int32_t inserted_pane_state_read = pane_inserted > 0
        ? g_host->ui_aui_get_pane_state(manager, insert_panel, &inserted_pane_state) : -1;
    const int32_t pane_repositioned = pane_inserted > 0
        ? g_host->ui_aui_insert_pane(manager, insert_panel, panel, KUA_AUI_INSERT_ROW) : -1;
    const int32_t reposition_update = pane_repositioned > 0
        ? g_host->ui_aui_update(manager) : -1;

    const char* configured_pane_caption = "KUA AUI configured caption";
    const int32_t caption_set = pane_repositioned > 0
        ? g_host->ui_aui_pane_set_caption(manager, insert_panel, configured_pane_caption) : -1;
    const int32_t caption_required = caption_set > 0
        ? g_host->ui_aui_pane_get_caption(manager, insert_panel, nullptr, 0) : -1;
    char configured_caption[128]{};
    const int32_t caption_written = caption_required >= 0
        ? g_host->ui_aui_pane_get_caption(manager, insert_panel,
                                          configured_caption, sizeof(configured_caption)) : -1;
    const bool pane_caption_ok =
        caption_set > 0 && caption_required == static_cast<int32_t>(std::strlen(configured_pane_caption)) &&
        caption_written == caption_required &&
        std::strcmp(configured_caption, configured_pane_caption) == 0;

    const int32_t pane_sizes_set = pane_repositioned > 0
        ? g_host->ui_aui_pane_set_sizes(manager, insert_panel,
                                        230, 180, 110, 90, 510, 420) : -1;
    const int32_t pane_floating_geometry_set = pane_repositioned > 0
        ? g_host->ui_aui_pane_set_floating_geometry(manager, insert_panel,
                                                    35, 45, 700, 500) : -1;
    const uint32_t pane_config_flag_mask =
        KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_MINIMIZE_BUTTON |
        KUA_AUI_GRIPPER | KUA_AUI_GRIPPER_TOP | KUA_AUI_DESTROY_ON_CLOSE |
        KUA_AUI_DOCK_FIXED | KUA_AUI_TOP_DOCKABLE | KUA_AUI_BOTTOM_DOCKABLE |
        KUA_AUI_LEFT_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;
    const uint32_t pane_config_flags =
        KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_GRIPPER |
        KUA_AUI_DESTROY_ON_CLOSE | KUA_AUI_DOCK_FIXED |
        KUA_AUI_TOP_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;
    const int32_t pane_flags_set = pane_repositioned > 0
        ? g_host->ui_aui_pane_set_flags(manager, insert_panel,
                                        pane_config_flag_mask, pane_config_flags) : -1;
    const int32_t pane_config_update =
        pane_flags_set > 0 ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails pane_details{};
    pane_details.struct_size = sizeof(pane_details);
    const int32_t pane_details_read = pane_config_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &pane_details) : -1;
    const bool pane_details_ok =
        pane_details_read > 0 &&
        pane_details.best_width == 230 && pane_details.best_height == 180 &&
        pane_details.min_width == 110 && pane_details.min_height == 90 &&
        pane_details.max_width == 510 && pane_details.max_height == 420 &&
        pane_details.floating_x == 35 && pane_details.floating_y == 45 &&
        pane_details.floating_width == 700 && pane_details.floating_height == 500 &&
        pane_details.is_maximized == 0 &&
        pane_details.maximize_button == 1 && pane_details.minimize_button == 0 &&
        pane_details.has_gripper == 1 && pane_details.gripper_top == 0 &&
        pane_details.destroy_on_close == 1 && pane_details.dock_fixed == 1 &&
        pane_details.top_dockable == 1 && pane_details.bottom_dockable == 0 &&
        pane_details.left_dockable == 0 && pane_details.right_dockable == 1;

    // Older extensions may provide only the original pane-details prefix.
    // The getter must accept that size and leave appended fields untouched.
    KUA_AuiPaneDetails legacy_pane_details{};
    legacy_pane_details.struct_size = offsetof(KUA_AuiPaneDetails, is_toolbar);
    legacy_pane_details.is_toolbar = 12345;
    legacy_pane_details.has_icon = 23456;
    const int32_t legacy_pane_read =
        g_host->ui_aui_pane_get_details(manager, insert_panel, &legacy_pane_details);
    const bool pane_details_prefix_compat =
        legacy_pane_read > 0 && legacy_pane_details.is_toolbar == 12345 &&
        legacy_pane_details.has_icon == 23456;

    const bool pane_config_ok = pane_caption_ok && pane_sizes_set > 0 &&
                                pane_floating_geometry_set > 0 &&
                                pane_flags_set > 0 && pane_config_update > 0 &&
                                pane_details_ok;

    // Save and restore native pane state without replacing the editor-owned window.
    const int32_t pane_info_required = pane_config_ok
        ? g_host->ui_aui_save_pane_info(manager, insert_panel, nullptr, 0) : -1;
    char saved_pane_info[4096]{};
    const int32_t pane_info_written =
        pane_info_required > 0 && pane_info_required < static_cast<int32_t>(sizeof(saved_pane_info))
            ? g_host->ui_aui_save_pane_info(manager, insert_panel,
                                             saved_pane_info, sizeof(saved_pane_info)) : -1;
    const bool pane_info_saved = pane_info_written == pane_info_required &&
        pane_info_written > 0 &&
        pane_info_written < static_cast<int32_t>(sizeof(saved_pane_info)) &&
        std::strlen(saved_pane_info) == static_cast<size_t>(pane_info_written);
    const int32_t pane_caption_overwritten = pane_info_saved
        ? g_host->ui_aui_pane_set_caption(manager, insert_panel, "KUA temporary pane caption")
        : -1;
    const int32_t pane_caption_overwrite_update = pane_caption_overwritten > 0
        ? g_host->ui_aui_update(manager) : -1;
    const int32_t pane_info_loaded = pane_caption_overwrite_update > 0
        ? g_host->ui_aui_load_pane_info(manager, insert_panel, saved_pane_info) : -1;
    char restored_pane_caption[128]{};
    const int32_t restored_pane_caption_read = pane_info_loaded > 0
        ? g_host->ui_aui_pane_get_caption(manager, insert_panel,
                                           restored_pane_caption, sizeof(restored_pane_caption)) : -1;
    KUA_AuiPaneDetails restored_pane_details{};
    restored_pane_details.struct_size = sizeof(restored_pane_details);
    const int32_t restored_pane_details_read = pane_info_loaded > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &restored_pane_details) : -1;
    const bool pane_serialization_ok =
        pane_info_saved && pane_caption_overwritten > 0 &&
        pane_caption_overwrite_update > 0 && pane_info_loaded > 0 &&
        restored_pane_caption_read == static_cast<int32_t>(std::strlen(configured_pane_caption)) &&
        std::strcmp(restored_pane_caption, configured_pane_caption) == 0 &&
        restored_pane_details_read > 0 &&
        restored_pane_details.best_width == 230 && restored_pane_details.best_height == 180 &&
        restored_pane_details.min_width == 110 && restored_pane_details.min_height == 90 &&
        restored_pane_details.max_width == 510 && restored_pane_details.max_height == 420 &&
        restored_pane_details.floating_x == 35 && restored_pane_details.floating_y == 45 &&
        restored_pane_details.floating_width == 700 && restored_pane_details.floating_height == 500 &&
        restored_pane_details.maximize_button == 1 && restored_pane_details.has_gripper == 1;

    const int32_t pane_maximized = pane_serialization_ok
        ? g_host->ui_aui_maximize_pane(manager, insert_panel) : -1;
    KUA_AuiPaneDetails maximized_pane_details{};
    maximized_pane_details.struct_size = sizeof(maximized_pane_details);
    const int32_t maximized_pane_details_read = pane_maximized > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &maximized_pane_details) : -1;
    const int32_t pane_restored = maximized_pane_details_read > 0
        ? g_host->ui_aui_restore_pane(manager, insert_panel) : -1;
    KUA_AuiPaneDetails restored_maximize_details{};
    restored_maximize_details.struct_size = sizeof(restored_maximize_details);
    const int32_t restored_maximize_details_read = pane_restored > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &restored_maximize_details) : -1;
    const int32_t pane_maximized_again = restored_maximize_details_read > 0
        ? g_host->ui_aui_maximize_pane(manager, insert_panel) : -1;
    const int32_t pane_restore_maximized = pane_maximized_again > 0
        ? g_host->ui_aui_restore_maximized_pane(manager) : -1;
    KUA_AuiPaneDetails restore_maximized_details{};
    restore_maximized_details.struct_size = sizeof(restore_maximized_details);
    const int32_t restore_maximized_details_read = pane_restore_maximized > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &restore_maximized_details) : -1;
    const bool pane_maximize_ok =
        pane_maximized > 0 && maximized_pane_details_read > 0 &&
        maximized_pane_details.is_maximized == 1 &&
        pane_restored > 0 && restored_maximize_details_read > 0 &&
        restored_maximize_details.is_maximized == 0 &&
        pane_maximized_again > 0 && pane_restore_maximized > 0 &&
        restore_maximized_details_read > 0 &&
        restore_maximized_details.is_maximized == 0;

    // Exercise native wxAuiPaneInfo presets, maximize/restore and a caller-owned
    // RGBA icon. Each mutation is committed through wxAuiManager::Update.
    const int32_t toolbar_preset = pane_details_read > 0
        ? g_host->ui_aui_pane_apply_preset(manager, insert_panel,
                                           KUA_AUI_PANE_PRESET_TOOLBAR) : -1;
    const int32_t toolbar_update = toolbar_preset > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails toolbar_details{};
    toolbar_details.struct_size = sizeof(toolbar_details);
    const int32_t toolbar_read = toolbar_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &toolbar_details) : -1;
    const bool toolbar_preset_ok = toolbar_read > 0 && toolbar_details.is_toolbar == 1;

    // wxAuiPaneInfo::DefaultPane() is additive: it preserves the toolbar
    // option when called after ToolbarPane(). Verify that native behavior.
    const int32_t default_after_toolbar = toolbar_read > 0
        ? g_host->ui_aui_pane_apply_preset(manager, insert_panel,
                                           KUA_AUI_PANE_PRESET_DEFAULT) : -1;
    const int32_t default_toolbar_update = default_after_toolbar > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails default_toolbar_details{};
    default_toolbar_details.struct_size = sizeof(default_toolbar_details);
    const int32_t default_toolbar_read = default_toolbar_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel,
                                          &default_toolbar_details) : -1;
    const bool default_preserves_toolbar_ok =
        default_toolbar_read > 0 && default_toolbar_details.is_toolbar == 1;

    const int32_t center_preset = default_toolbar_read > 0
        ? g_host->ui_aui_pane_apply_preset(manager, insert_panel,
                                           KUA_AUI_PANE_PRESET_CENTER) : -1;
    const int32_t center_update = center_preset > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneState center_state{};
    center_state.struct_size = sizeof(center_state);
    const int32_t center_read = center_update > 0
        ? g_host->ui_aui_get_pane_state(manager, insert_panel, &center_state) : -1;
    KUA_AuiPaneDetails center_details{};
    center_details.struct_size = sizeof(center_details);
    const int32_t center_details_read = center_read > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &center_details) : -1;
    const bool center_preset_ok = center_read > 0 && center_details_read > 0 &&
        center_state.direction == KUA_AUI_CENTER && center_details.is_toolbar == 0;

    const int32_t default_preset = center_details_read > 0
        ? g_host->ui_aui_pane_apply_preset(manager, insert_panel,
                                           KUA_AUI_PANE_PRESET_DEFAULT) : -1;
    const int32_t default_update = default_preset > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails default_details{};
    default_details.struct_size = sizeof(default_details);
    const int32_t default_read = default_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &default_details) : -1;
    const bool default_preset_ok = default_read > 0 &&
        default_details.is_toolbar == 0 && default_details.caption_visible == 1 &&
        default_details.pane_border == 1 && default_details.close_button == 1;

    const bool maximize_ok = pane_maximize_ok;
    const bool restore_ok = pane_maximize_ok;

    const uint8_t pane_icon_rgba[16] = {
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 0, 128
    };
    const int32_t icon_set = default_read > 0
        ? g_host->ui_aui_pane_set_icon(manager, insert_panel,
                                       pane_icon_rgba, 2, 2, sizeof(pane_icon_rgba)) : -1;
    const int32_t icon_update = icon_set > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails icon_details{};
    icon_details.struct_size = sizeof(icon_details);
    const int32_t icon_read = icon_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &icon_details) : -1;
    const bool icon_set_ok = icon_read > 0 && icon_details.has_icon == 1;

    const int32_t icon_clear = icon_read > 0
        ? g_host->ui_aui_pane_clear_icon(manager, insert_panel) : -1;
    const int32_t icon_clear_update = icon_clear > 0
        ? g_host->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails no_icon_details{};
    no_icon_details.struct_size = sizeof(no_icon_details);
    const int32_t no_icon_read = icon_clear_update > 0
        ? g_host->ui_aui_pane_get_details(manager, insert_panel, &no_icon_details) : -1;
    const bool icon_clear_ok = no_icon_read > 0 && no_icon_details.has_icon == 0;

    const bool pane_advanced_ok =
        toolbar_preset_ok && default_preserves_toolbar_ok &&
        center_preset_ok && default_preset_ok &&
        maximize_ok && restore_ok && icon_set_ok && icon_clear_ok &&
        pane_details_prefix_compat;

    const uint8_t invalid_icon_rgba[4] = {0, 0, 0, 255};
    const bool pane_presets_icons_invalids_ok =
        g_host->ui_aui_pane_apply_preset(0, insert_panel,
                                         KUA_AUI_PANE_PRESET_DEFAULT) == -1 &&
        g_host->ui_aui_pane_apply_preset(manager, insert_panel, 99u) == -1 &&
        g_host->ui_aui_pane_set_icon(0, insert_panel, invalid_icon_rgba, 1, 1, 4) == -1 &&
        g_host->ui_aui_pane_set_icon(manager, insert_panel, nullptr, 1, 1, 4) == -1 &&
        g_host->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 1, 1, 3) == -1 &&
        g_host->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 0, 1, 4) == -1 &&
        g_host->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 257, 1, 1028) == -1 &&
        g_host->ui_aui_pane_clear_icon(0, insert_panel) == -1;

    const bool pane_advanced_invalids_ok =
        g_host->ui_aui_save_pane_info(0, insert_panel, nullptr, 0) == -1 &&
        g_host->ui_aui_save_pane_info(manager, insert_panel, nullptr, 1) == -1 &&
        g_host->ui_aui_load_pane_info(0, insert_panel, saved_pane_info) == -1 &&
        g_host->ui_aui_load_pane_info(manager, insert_panel, nullptr) == -1 &&
        g_host->ui_aui_load_pane_info(manager, insert_panel, "not-pane-info") == -1 &&
        g_host->ui_aui_maximize_pane(0, insert_panel) == -1 &&
        g_host->ui_aui_restore_pane(0, insert_panel) == -1 &&
        g_host->ui_aui_restore_maximized_pane(0) == -1;
    const bool pane_config_invalids_ok =
        g_host->ui_aui_pane_get_details(0, insert_panel, &pane_details) == -1 &&
        g_host->ui_aui_pane_get_caption(0, insert_panel, nullptr, 0) == -1 &&
        g_host->ui_aui_pane_set_caption(0, insert_panel, "invalid") == -1 &&
        g_host->ui_aui_pane_set_sizes(manager, insert_panel,
                                      -2, -2, -1, -1, -1, -1) == -1 &&
        g_host->ui_aui_pane_set_floating_geometry(manager, insert_panel,
                                                  0, 0, -2, -2) == -1 &&
        g_host->ui_aui_pane_set_flags(manager, insert_panel, 0x80000000u, 0) == -1 &&
        g_host->ui_aui_pane_set_flags(manager, insert_panel,
                                      KUA_AUI_CLOSE_BUTTON, KUA_AUI_PIN_BUTTON) == -1 &&
        pane_presets_icons_invalids_ok;
    char pane_config_details[1024]{};
    std::snprintf(pane_config_details, sizeof(pane_config_details),
                  "caption=%d|sizes=%d|floating=%d|flags=%d|snapshot=%d|compat=%d|toolbar=%d|"
                  "default_preserves_toolbar=%d|center=%d|default=%d|maximize=%d|restore=%d|"
                  "icon_set=%d|icon_clear=%d|advanced=%d|advanced_invalids=%d|"
                  "serialization_invalids=%d|invalids=%d",
                  pane_caption_ok ? 1 : 0, pane_sizes_set > 0 ? 1 : 0,
                  pane_floating_geometry_set > 0 ? 1 : 0,
                  pane_flags_set > 0 ? 1 : 0, pane_details_ok ? 1 : 0,
                  pane_details_prefix_compat ? 1 : 0,
                  toolbar_preset_ok ? 1 : 0, default_preserves_toolbar_ok ? 1 : 0,
                  center_preset_ok ? 1 : 0, default_preset_ok ? 1 : 0,
                  pane_maximize_ok ? 1 : 0, pane_maximize_ok ? 1 : 0,
                  icon_set_ok ? 1 : 0, icon_clear_ok ? 1 : 0,
                  pane_advanced_ok ? 1 : 0, pane_presets_icons_invalids_ok ? 1 : 0,
                  pane_advanced_invalids_ok ? 1 : 0, pane_config_invalids_ok ? 1 : 0);
    record(pane_config_ok && pane_config_invalids_ok && pane_advanced_ok &&
               pane_presets_icons_invalids_ok && pane_advanced_invalids_ok
               ? "aui-config-ready" : "aui-config-failed",
           context->editor_kind, pane_config_details);

    const int32_t invalid_insert_level = pane_repositioned > 0
        ? g_host->ui_aui_insert_pane(manager, insert_panel, panel, 99u) : 0;
    const int32_t insert_panel_detached = pane_inserted > 0
        ? g_host->ui_aui_detach_pane(manager, insert_panel) : -1;
    if (insert_panel_detached > 0)
        g_host->ui_aui_update(manager);
    const int32_t insert_panel_destroyed = insert_panel
        ? g_host->ui_window_destroy(insert_panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (insert_panel_destroyed > 0)
        wxYieldIfNeeded();
#endif
    char inserted_panel_class[64]{};
    const int32_t insert_panel_stale = insert_panel
        ? g_host->ui_window_get_class_name(insert_panel, inserted_panel_class,
                                           sizeof(inserted_panel_class)) : -1;

    const int32_t pane_detached = pane_added > 0
        ? g_host->ui_aui_detach_pane(manager, panel)
        : -1;
    if (pane_detached > 0)
        g_host->ui_aui_update(manager);

    const int aui_ops_ok =
        aui_enumeration_ok && aui_floating_ok &&
        pane_serialization_ok && pane_maximize_ok && pane_advanced_invalids_ok &&
        pane_state_read > 0 && pane_state.is_ok == 1 && pane_state.is_shown == 1 &&
        pane_state.direction == KUA_AUI_RIGHT && pane_state.layer == 1 &&
        pane_state.is_movable == 1 && pane_state.is_resizable == 1 &&
        pane_hidden > 0 && pane_hide_update > 0 && hidden_pane_state_read > 0 &&
        hidden_pane_state.is_shown == 0 &&
        pane_shown > 0 && pane_show_update > 0 && shown_pane_state_read > 0 &&
        shown_pane_state.is_shown == 1 &&
        perspective_size > 0 && perspective_written == perspective_size &&
        perspective_nul_terminated > 0 && perspective_loaded > 0 &&
        pane_inserted > 0 && insert_update > 0 &&
        inserted_pane_state_read > 0 && inserted_pane_state.is_ok == 1 &&
        inserted_pane_state.direction == KUA_AUI_RIGHT &&
        pane_repositioned > 0 && reposition_update > 0 &&
        pane_config_ok && pane_config_invalids_ok && pane_advanced_ok &&
        pane_presets_icons_invalids_ok &&
        invalid_insert_level == -1 &&
        insert_panel_detached > 0 && insert_panel_destroyed > 0 &&
        insert_panel_stale == -1;

    int aui_owner_lifetime_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
    auto* managed_editor_frame = dynamic_cast<wxFrame*>(static_cast<wxWindow*>(context->frame));
    auto* managed_panel = managed_editor_frame
        ? new KuaSmokeManagedAuiPanel(managed_editor_frame)
        : nullptr;
    const uint64_t managed_panel_handle = managed_panel
        ? g_host->ui_window_get_handle(managed_panel)
        : 0;
    const uint64_t managed_manager = managed_panel_handle
        ? g_host->ui_aui_get_manager(managed_panel_handle)
        : 0;
    const int32_t managed_manager_before_destroy = managed_manager
        ? g_host->ui_aui_update(managed_manager)
        : -1;
    g_managed_aui_manager_handle = managed_manager;
    g_aui_manager_destroy_callback_result = 0;
    g_expect_aui_manager_destroy = true;
    const bool managed_panel_destroyed = managed_panel && managed_panel->Destroy();
    g_expect_aui_manager_destroy = false;
    const int32_t managed_manager_after_destroy = managed_manager
        ? g_host->ui_aui_update(managed_manager)
        : -2;
    aui_owner_lifetime_ok = managed_panel_handle && managed_manager &&
                            managed_manager_before_destroy > 0 &&
                            managed_panel_destroyed &&
                            g_aui_manager_destroy_callback_result == 1 &&
                            managed_manager_after_destroy == -1;
    g_managed_aui_manager_handle = 0;
#endif

    const int32_t window_observer_removed = window_observer
        ? g_host->ui_window_unobserve(window_observer)
        : -1;

    const uint64_t menu_bar = frame_window ? g_host->ui_menu_bar_get(frame_window) : 0;
    const int32_t menu_bar_count_before = menu_bar
        ? g_host->ui_menu_bar_get_menu_count(menu_bar) : -1;

    const uint64_t disposable_menu = menu_bar ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t disposable_menu_item = disposable_menu
        ? g_host->ui_menu_append(disposable_menu, 61010, "Disposable", "", KUA_UI_MENU_NORMAL)
        : -1;
    const int32_t disposable_menu_destroy = disposable_menu_item > 0
        ? g_host->ui_menu_destroy(disposable_menu) : -1;
    const int32_t disposable_menu_stale = disposable_menu
        ? g_host->ui_menu_get_item_count(disposable_menu) : -1;

#if defined(KUA_SMOKE_WITH_WX)
    auto* menu_owner_probe_frame = dynamic_cast<wxFrame*>(static_cast<wxWindow*>(context->frame))
        ? new wxFrame(static_cast<wxWindow*>(context->frame), wxID_ANY,
                      "KUA menu ownership probe")
        : nullptr;
    if (menu_owner_probe_frame)
        menu_owner_probe_frame->SetMenuBar(new wxMenuBar());
    const uint64_t menu_owner_probe_handle = menu_owner_probe_frame
        ? g_host->ui_window_get_handle(menu_owner_probe_frame) : 0;
    const uint64_t menu_owner_probe_bar = menu_owner_probe_handle
        ? g_host->ui_menu_bar_get(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_detached = menu_owner_probe_bar
        ? g_host->ui_menu_create(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_attached = menu_owner_probe_bar
        ? g_host->ui_menu_create(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_submenu = menu_owner_probe_bar
        ? g_host->ui_menu_create(menu_owner_probe_handle) : 0;
    const int32_t menu_owner_submenu_item = menu_owner_submenu
        ? g_host->ui_menu_append(menu_owner_submenu, 61040, "Probe submenu item", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t menu_owner_submenu_attach =
        menu_owner_attached && menu_owner_submenu_item > 0
        ? g_host->ui_menu_append_submenu(menu_owner_attached, menu_owner_submenu,
                                         61041, "Probe submenu", "") : -1;
    const int32_t menu_owner_attached_result = menu_owner_attached
        ? g_host->ui_menu_bar_append(menu_owner_probe_bar, menu_owner_attached,
                                     "Owned by probe bar") : -1;
    const int32_t menu_owner_submenu_destroy_rejected = menu_owner_submenu_attach > 0
        ? g_host->ui_menu_destroy(menu_owner_submenu) : -2;
    const bool menu_owner_probe_destroyed =
        menu_owner_probe_frame && menu_owner_detached && menu_owner_attached &&
        menu_owner_submenu_attach > 0 && menu_owner_submenu_destroy_rejected == -1 &&
        menu_owner_attached_result > 0 && menu_owner_probe_frame->Destroy();
    if (menu_owner_probe_destroyed)
        wxYieldIfNeeded();
    const int32_t menu_owner_detached_stale = menu_owner_detached
        ? g_host->ui_menu_get_item_count(menu_owner_detached) : -1;
    const int32_t menu_owner_attached_stale = menu_owner_attached
        ? g_host->ui_menu_get_item_count(menu_owner_attached) : -1;
    const int32_t menu_owner_submenu_stale = menu_owner_submenu
        ? g_host->ui_menu_get_item_count(menu_owner_submenu) : -1;
    const bool menu_owner_destroy_ok =
        menu_owner_probe_destroyed && menu_owner_detached_stale == -1 &&
        menu_owner_attached_stale == -1 && menu_owner_submenu_stale == -1;
#else
    const bool menu_owner_destroy_ok = true;
#endif

#if defined(KUA_SMOKE_WITH_WX)
    auto* menu_replace_probe_frame = new wxFrame(
        static_cast<wxWindow*>(context->frame), wxID_ANY, "KUA menu replace probe");
    if (menu_replace_probe_frame)
        menu_replace_probe_frame->SetMenuBar(new wxMenuBar());
    const uint64_t menu_replace_probe_frame_handle = menu_replace_probe_frame
        ? g_host->ui_window_get_handle(menu_replace_probe_frame) : 0;
    const uint64_t menu_replace_probe_bar = menu_replace_probe_frame_handle
        ? g_host->ui_menu_bar_get(menu_replace_probe_frame_handle) : 0;
    const uint64_t menu_replace_old = menu_replace_probe_bar
        ? g_host->ui_menu_create(menu_replace_probe_frame_handle) : 0;
    const uint64_t menu_replace_new = menu_replace_probe_bar
        ? g_host->ui_menu_create(menu_replace_probe_frame_handle) : 0;
    const int32_t menu_replace_old_item = menu_replace_old
        ? g_host->ui_menu_append(menu_replace_old, 61070, "Old menu item", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t menu_replace_new_item = menu_replace_new
        ? g_host->ui_menu_append(menu_replace_new, 61071, "New menu item", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t menu_replace_old_attached = menu_replace_old_item > 0
        ? g_host->ui_menu_bar_append(menu_replace_probe_bar, menu_replace_old,
                                     "Old title") : -1;

    constexpr uint64_t kMenuReplaceSentinel = UINT64_C(0x9a78b6c4d2e0f135);
    uint64_t menu_replace_untouched = kMenuReplaceSentinel;
    const bool menu_replace_invalids_ok =
        g_host->ui_menu_bar_replace(0, 0, menu_replace_new, "Invalid",
                                    &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        g_host->ui_menu_bar_replace(menu_replace_probe_bar, 1, menu_replace_new,
                                    "Invalid index", &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        g_host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_old,
                                    "Already attached", &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        g_host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new,
                                    nullptr, &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        g_host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new,
                                    "Missing output", nullptr) == -1;

    uint64_t menu_replace_displaced = 0;
    const int32_t menu_replace_result =
        menu_replace_old_attached > 0 && menu_replace_new_item > 0
        ? g_host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new,
                                      "Replaced title", &menu_replace_displaced)
        : -1;
    const int32_t menu_replace_count = menu_replace_result > 0
        ? g_host->ui_menu_bar_get_menu_count(menu_replace_probe_bar) : -1;
    const uint64_t menu_replace_current = menu_replace_result > 0
        ? g_host->ui_menu_bar_get_menu(menu_replace_probe_bar, 0) : 0;
    char menu_replace_title[96]{};
    const int32_t menu_replace_title_read = menu_replace_result > 0
        ? g_host->ui_menu_bar_get_label(menu_replace_probe_bar, 0,
                                        menu_replace_title, sizeof(menu_replace_title))
        : -1;
    const int32_t menu_replace_displaced_count = menu_replace_displaced
        ? g_host->ui_menu_get_item_count(menu_replace_displaced) : -1;
    const int32_t menu_replace_displaced_append = menu_replace_displaced_count > 0
        ? g_host->ui_menu_append(menu_replace_displaced, 61072,
                                 "Returned menu remains usable", "", KUA_UI_MENU_NORMAL)
        : -1;
    const int32_t menu_replace_displaced_destroy = menu_replace_displaced_append > 0
        ? g_host->ui_menu_destroy(menu_replace_displaced) : -1;
    const int32_t menu_replace_displaced_stale =
        menu_replace_displaced ? g_host->ui_menu_get_item_count(menu_replace_displaced) : 0;
    const int32_t menu_replace_removed = menu_replace_result > 0
        ? g_host->ui_menu_bar_remove(menu_replace_probe_bar, 0) : -1;
    const int32_t menu_replace_after_remove = menu_replace_removed > 0
        ? g_host->ui_menu_bar_get_menu_count(menu_replace_probe_bar) : -1;
    const int32_t menu_replace_new_destroy = menu_replace_removed > 0
        ? g_host->ui_menu_destroy(menu_replace_new) : -1;
    const int32_t menu_replace_new_stale = g_host->ui_menu_get_item_count(menu_replace_new);
    const bool menu_replace_probe_destroyed =
        menu_replace_probe_frame && menu_replace_probe_frame->Destroy();
    if (menu_replace_probe_destroyed)
        wxYieldIfNeeded();
    const bool menu_replace_ops_ok =
        menu_replace_old_attached > 0 && menu_replace_result > 0 &&
        menu_replace_displaced == menu_replace_old &&
        menu_replace_count == 1 && menu_replace_current == menu_replace_new &&
        menu_replace_title_read > 0 &&
        std::strcmp(menu_replace_title, "Replaced title") == 0 &&
        menu_replace_displaced_count == 1 && menu_replace_displaced_append > 0 &&
        menu_replace_displaced_destroy > 0 && menu_replace_displaced_stale == -1 &&
        menu_replace_removed > 0 && menu_replace_after_remove == 0 &&
        menu_replace_new_destroy > 0 && menu_replace_new_stale == -1 &&
        menu_replace_probe_destroyed;
    const bool menu_replace_cleanup_ok =
        menu_replace_probe_destroyed &&
        g_host->ui_menu_get_item_count(menu_replace_displaced) == -1 &&
        g_host->ui_menu_get_item_count(menu_replace_new) == -1;
#else
    const bool menu_replace_ops_ok = true;
    const bool menu_replace_invalids_ok = true;
    const bool menu_replace_cleanup_ok = true;
#endif

    const uint64_t menu = menu_bar ? g_host->ui_menu_create(frame_window) : 0;
    constexpr int32_t smoke_menu_id = 61000;
    const int32_t menu_item = menu
        ? g_host->ui_menu_append(menu, smoke_menu_id, "KUA UI binding smoke", "", KUA_UI_MENU_NORMAL)
        : -1;
    const int32_t menu_attached = menu_item > 0
        ? g_host->ui_menu_bar_append(menu_bar, menu, "KUA Smoke")
        : -1;
    const uint64_t shutdown_detached_menu = menu_bar
        ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t shutdown_detached_item = shutdown_detached_menu
        ? g_host->ui_menu_append(shutdown_detached_menu, 61020, "Shutdown cleanup probe", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    g_shutdown_detached_menu = shutdown_detached_item > 0 ? shutdown_detached_menu : 0;
    // Append/insert a KUA submenu, then delete the parent item. wxMenu::Delete
    // detaches (rather than destroys) a submenu, so the child handle returns to
    // KUA ownership and can be explicitly destroyed.
    const uint64_t append_submenu = menu ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t append_submenu_item = append_submenu
        ? g_host->ui_menu_append(append_submenu, 61051, "Append submenu command", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t append_submenu_result = append_submenu_item > 0
        ? g_host->ui_menu_append_submenu(menu, append_submenu, 61050,
                                         "KUA appended submenu", "append") : -1;
    const int32_t append_submenu_destroy_rejected = append_submenu_result > 0
        ? g_host->ui_menu_destroy(append_submenu) : -2;
    const int32_t append_submenu_parent_delete = append_submenu_result > 0
        ? g_host->ui_menu_delete(menu, 61050) : -1;
    const int32_t append_submenu_child_count = append_submenu_parent_delete > 0
        ? g_host->ui_menu_get_item_count(append_submenu) : -1;
    const int32_t append_submenu_destroy = append_submenu_parent_delete > 0
        ? g_host->ui_menu_destroy(append_submenu) : -1;
    const int32_t append_submenu_stale = g_host->ui_menu_get_item_count(append_submenu);

    const uint64_t insert_submenu = menu ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t insert_submenu_item = insert_submenu
        ? g_host->ui_menu_append(insert_submenu, 61053, "Insert submenu command", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t insert_submenu_result = insert_submenu_item > 0
        ? g_host->ui_menu_insert_submenu(menu, 0, insert_submenu, 61052,
                                         "KUA inserted submenu", "insert") : -1;
    const int32_t insert_submenu_delete = insert_submenu_result > 0
        ? g_host->ui_menu_delete(menu, 61052) : -1;
    const int32_t insert_submenu_destroy = insert_submenu_delete > 0
        ? g_host->ui_menu_destroy(insert_submenu) : -1;
    const int32_t insert_submenu_stale = g_host->ui_menu_get_item_count(insert_submenu);

    const uint64_t submenu_parent_destroy = menu ? g_host->ui_menu_create(frame_window) : 0;
    const uint64_t submenu_child_destroy = menu ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t submenu_child_destroy_item = submenu_child_destroy
        ? g_host->ui_menu_append(submenu_child_destroy, 61055, "Nested command", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t submenu_parent_attach = submenu_child_destroy_item > 0
        ? g_host->ui_menu_append_submenu(submenu_parent_destroy, submenu_child_destroy,
                                         61054, "Nested parent", "") : -1;
    const int32_t submenu_cycle_rejected = submenu_parent_attach > 0
        ? g_host->ui_menu_append_submenu(submenu_child_destroy, submenu_parent_destroy,
                                         61056, "cycle", "") : -2;
    const int32_t submenu_parent_destroy_result = submenu_parent_attach > 0
        ? g_host->ui_menu_destroy(submenu_parent_destroy) : -1;
    const int32_t submenu_parent_child_stale =
        g_host->ui_menu_get_item_count(submenu_child_destroy);

    const uint64_t submenu_invalid_candidate = g_host->ui_menu_create(frame_window);
    const bool submenu_invalids_ok =
        submenu_invalid_candidate != 0 &&
        g_host->ui_menu_append_submenu(0, submenu_invalid_candidate, 61057, "bad parent", "") == -1 &&
        g_host->ui_menu_insert_submenu(menu, 9999, submenu_invalid_candidate,
                                       61058, "bad index", "") == -1 &&
        g_host->ui_menu_append_submenu(menu, menu, 61059, "self", "") == -1 &&
        g_host->ui_menu_append_submenu(menu, submenu_invalid_candidate,
                                       -1, "bad id", "") == -1 &&
        submenu_cycle_rejected == -1;
    const int32_t submenu_invalid_candidate_destroy = submenu_invalid_candidate
        ? g_host->ui_menu_destroy(submenu_invalid_candidate) : -1;

    const bool submenu_ops_ok =
        append_submenu_result > 0 && append_submenu_destroy_rejected == -1 &&
        append_submenu_parent_delete > 0 && append_submenu_child_count == 1 &&
        append_submenu_destroy > 0 && append_submenu_stale == -1 &&
        insert_submenu_result > 0 && insert_submenu_delete > 0 &&
        insert_submenu_destroy > 0 && insert_submenu_stale == -1 &&
        submenu_parent_attach > 0 && submenu_parent_destroy_result > 0 &&
        submenu_parent_child_stale == -1 && submenu_invalids_ok &&
        submenu_invalid_candidate_destroy > 0;
    char submenu_details[384]{};
    std::snprintf(submenu_details, sizeof(submenu_details),
                  "append=%d|insert=%d|delete=%d|parent_destroy=%d|owner_destroy=%d|invalids=%d",
                  append_submenu_result > 0 && append_submenu_destroy_rejected == -1 ? 1 : 0,
                  insert_submenu_result > 0 ? 1 : 0,
                  append_submenu_parent_delete > 0 && append_submenu_destroy > 0 &&
                      insert_submenu_delete > 0 && insert_submenu_destroy > 0 ? 1 : 0,
                  submenu_parent_destroy_result > 0 && submenu_parent_child_stale == -1 ? 1 : 0,
                  menu_owner_destroy_ok ? 1 : 0,
                  submenu_invalids_ok ? 1 : 0);
    record(submenu_ops_ok ? "submenu-ready" : "submenu-failed",
           context->editor_kind, submenu_details);

    const int32_t attached_menu_destroy_rejected = menu_attached > 0
        ? g_host->ui_menu_destroy(menu) : -2;
    const int32_t duplicate_menu_append = menu_attached > 0
        ? g_host->ui_menu_bar_append(menu_bar, menu, "KUA Duplicate") : 0;
    const int32_t duplicate_menu_insert = menu_attached > 0
        ? g_host->ui_menu_bar_insert(menu_bar, 0, menu, "KUA Duplicate") : 0;
    const int32_t menu_bar_count_after_append = menu_attached > 0
        ? g_host->ui_menu_bar_get_menu_count(menu_bar) : -1;
    const uint64_t attached_menu = menu_bar_count_after_append > 0
        ? g_host->ui_menu_bar_get_menu(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_append - 1)) : 0;
    const int32_t attached_menu_item_count = attached_menu
        ? g_host->ui_menu_get_item_count(attached_menu) : -1;
    char menu_bar_label[96]{};
    const int32_t menu_bar_label_read = menu_bar_count_after_append > 0
        ? g_host->ui_menu_bar_get_label(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_append - 1),
              menu_bar_label, sizeof(menu_bar_label)) : -1;
    const int32_t menu_bar_label_set = menu_bar_count_after_append > 0
        ? g_host->ui_menu_bar_set_label(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_append - 1), "KUA Smoke Renamed") : -1;
    char renamed_menu_bar_label[96]{};
    const int32_t renamed_menu_bar_label_read = menu_bar_count_after_append > 0
        ? g_host->ui_menu_bar_get_label(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_append - 1),
              renamed_menu_bar_label, sizeof(renamed_menu_bar_label)) : -1;
    const int32_t menu_bar_label_restore = menu_bar_count_after_append > 0
        ? g_host->ui_menu_bar_set_label(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_append - 1), "KUA Smoke") : -1;

    constexpr int32_t smoke_toggle_id = 61001;
    constexpr int32_t smoke_radio_id = 61002;
    const int32_t menu_radio_insert = menu
        ? g_host->ui_menu_insert(menu, 0, smoke_radio_id, "KUA radio", "",
                                 KUA_UI_MENU_RADIO) : -1;
    const int32_t menu_toggle_append = menu
        ? g_host->ui_menu_append(menu, smoke_toggle_id, "KUA toggle", "",
                                 KUA_UI_MENU_CHECK) : -1;
    const int32_t menu_separator_append = menu
        ? g_host->ui_menu_append_separator(menu) : -1;
    const int32_t menu_separator_insert = menu
        ? g_host->ui_menu_insert_separator(menu, 2) : -1;
    const int32_t menu_item_count_built = menu
        ? g_host->ui_menu_get_item_count(menu) : -1;
    const int32_t menu_toggle_disable = menu
        ? g_host->ui_menu_enable(menu, smoke_toggle_id, 0) : -1;
    const int32_t menu_toggle_disabled = menu
        ? g_host->ui_menu_is_enabled(menu, smoke_toggle_id) : -1;
    const int32_t menu_toggle_enable = menu
        ? g_host->ui_menu_enable(menu, smoke_toggle_id, 1) : -1;
    const int32_t menu_toggle_enabled = menu
        ? g_host->ui_menu_is_enabled(menu, smoke_toggle_id) : -1;
    const int32_t menu_toggle_check = menu
        ? g_host->ui_menu_check(menu, smoke_toggle_id, 1) : -1;
    const int32_t menu_toggle_checked = menu
        ? g_host->ui_menu_is_checked(menu, smoke_toggle_id) : -1;
    const int32_t menu_toggle_uncheck = menu
        ? g_host->ui_menu_check(menu, smoke_toggle_id, 0) : -1;
    const int32_t menu_toggle_unchecked = menu
        ? g_host->ui_menu_is_checked(menu, smoke_toggle_id) : -1;
    const int32_t menu_toggle_set_label = menu
        ? g_host->ui_menu_set_label(menu, smoke_toggle_id, "KUA toggle revised") : -1;
    char menu_toggle_label[96]{};
    const int32_t menu_toggle_get_label = menu
        ? g_host->ui_menu_get_label(menu, smoke_toggle_id,
                                    menu_toggle_label, sizeof(menu_toggle_label)) : -1;
    const int32_t menu_toggle_delete = menu
        ? g_host->ui_menu_delete(menu, smoke_toggle_id) : -1;
    const int32_t menu_item_count_after_delete = menu
        ? g_host->ui_menu_get_item_count(menu) : -1;

    const uint64_t inserted_bar_menu = menu_bar ? g_host->ui_menu_create(frame_window) : 0;
    const uint64_t shutdown_attached_submenu = inserted_bar_menu
        ? g_host->ui_menu_create(frame_window) : 0;
    const int32_t shutdown_attached_submenu_item = shutdown_attached_submenu
        ? g_host->ui_menu_append(shutdown_attached_submenu, 61061, "Shutdown submenu item", "",
                                 KUA_UI_MENU_NORMAL) : -1;
    const int32_t shutdown_attached_submenu_result = shutdown_attached_submenu_item > 0
        ? g_host->ui_menu_append_submenu(inserted_bar_menu, shutdown_attached_submenu,
                                         61060, "Shutdown submenu", "") : -1;
    const int32_t menu_bar_insert = inserted_bar_menu && shutdown_attached_submenu_result > 0
        ? g_host->ui_menu_bar_insert(menu_bar, 0, inserted_bar_menu, "KUA First") : -1;
    // This root menu and its nested submenu remain attached until KIFACE shutdown.
    g_shutdown_attached_menu = menu_bar_insert > 0 ? inserted_bar_menu : 0;
    g_shutdown_attached_submenu = menu_bar_insert > 0 ? shutdown_attached_submenu : 0;
    const int32_t menu_bar_count_after_insert = menu_bar_insert > 0
        ? g_host->ui_menu_bar_get_menu_count(menu_bar) : -1;
    const uint64_t first_bar_menu = menu_bar_count_after_insert > 0
        ? g_host->ui_menu_bar_get_menu(menu_bar, 0) : 0;
    const int32_t first_bar_menu_item_count = first_bar_menu
        ? g_host->ui_menu_get_item_count(first_bar_menu) : -1;
    const int32_t first_bar_menu_label_set = menu_bar_insert > 0
        ? g_host->ui_menu_bar_set_label(menu_bar, 0, "KUA First Renamed") : -1;
    char first_bar_menu_label[96]{};
    const int32_t first_bar_menu_label_get = menu_bar_insert > 0
        ? g_host->ui_menu_bar_get_label(menu_bar, 0,
                                        first_bar_menu_label, sizeof(first_bar_menu_label)) : -1;

    const int menu_ops_ok =
        menu_bar_count_before >= 0 && menu_item > 0 && menu_attached > 0 &&
        duplicate_menu_append == -1 && duplicate_menu_insert == -1 &&
        menu_bar_count_after_append == menu_bar_count_before + 1 &&
        attached_menu && attached_menu_item_count == 1 &&
        menu_bar_label_read > 0 && std::strcmp(menu_bar_label, "KUA Smoke") == 0 &&
        menu_bar_label_set > 0 && renamed_menu_bar_label_read > 0 &&
        std::strcmp(renamed_menu_bar_label, "KUA Smoke Renamed") == 0 &&
        menu_bar_label_restore > 0 &&
        menu_radio_insert > 0 && menu_toggle_append > 0 &&
        menu_separator_append > 0 && menu_separator_insert > 0 &&
        menu_item_count_built == 5 &&
        menu_toggle_disable > 0 && menu_toggle_disabled == 0 &&
        menu_toggle_enable > 0 && menu_toggle_enabled == 1 &&
        menu_toggle_check > 0 && menu_toggle_checked == 1 &&
        menu_toggle_uncheck > 0 && menu_toggle_unchecked == 0 &&
        menu_toggle_set_label > 0 && menu_toggle_get_label > 0 &&
        std::strcmp(menu_toggle_label, "KUA toggle revised") == 0 &&
        menu_toggle_delete > 0 && menu_item_count_after_delete == 4 &&
        submenu_ops_ok && menu_replace_ops_ok && menu_replace_invalids_ok &&
        menu_replace_cleanup_ok &&
        menu_bar_insert > 0 && menu_bar_count_after_insert == menu_bar_count_after_append + 1 &&
        first_bar_menu && first_bar_menu_item_count == 1 &&
        first_bar_menu_label_set > 0 && first_bar_menu_label_get > 0 &&
        std::strcmp(first_bar_menu_label, "KUA First Renamed") == 0;

    int menu_callback_count = 0;
    const uint64_t menu_binding = menu_attached > 0
        ? g_host->ui_menu_bind(frame_window, smoke_menu_id, &on_menu_command,
                               &menu_callback_count)
        : 0;
    int menu_dispatch_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
    auto* editor_frame = dynamic_cast<wxFrame*>(static_cast<wxWindow*>(context->frame));
    wxMenuBar* native_menu_bar = editor_frame ? editor_frame->GetMenuBar() : nullptr;
    const int native_menu_count = native_menu_bar ? native_menu_bar->GetMenuCount() : 0;
    wxMenu* source_menu = native_menu_count > 0
        ? native_menu_bar->GetMenu(native_menu_count - 1) : nullptr;
    bool menu_event_processed = false;
    if (editor_frame && source_menu && menu_binding)
    {
        wxCommandEvent menu_event(wxEVT_MENU, smoke_menu_id);
        menu_event.SetEventObject(source_menu);
        menu_event_processed = editor_frame->GetEventHandler()->ProcessEvent(menu_event);
    }
    menu_dispatch_ok = menu_event_processed && menu_callback_count == 1 ? 1 : 0;
#endif
    const int32_t menu_unbound = menu_binding
        ? g_host->ui_menu_unbind(menu_binding)
        : -1;
    const int32_t menu_bar_remove = menu_bar_count_after_insert > 0
        ? g_host->ui_menu_bar_remove(menu_bar,
              static_cast<uint32_t>(menu_bar_count_after_insert - 1)) : -1;
    const int32_t menu_bar_count_after_remove = menu_bar_remove > 0
        ? g_host->ui_menu_bar_get_menu_count(menu_bar) : -1;
    const int32_t removed_menu_destroy = menu_bar_remove > 0
        ? g_host->ui_menu_destroy(menu) : -1;
    const int32_t removed_menu_stale = g_host->ui_menu_get_item_count(menu);
    const int32_t attached_inserted_menu_destroy_rejected = first_bar_menu
        ? g_host->ui_menu_destroy(first_bar_menu) : -2;
    const bool menu_lifetime_ok =
        disposable_menu_destroy > 0 && disposable_menu_stale == -1 &&
        menu_owner_destroy_ok &&
        attached_menu_destroy_rejected == -1 && menu_bar_remove > 0 &&
        menu_bar_count_after_remove == menu_bar_count_after_insert - 1 &&
        removed_menu_destroy > 0 && removed_menu_stale == -1 &&
        attached_inserted_menu_destroy_rejected == -1;

    const uint64_t properties_panel = frame_window
        ? g_host->ui_properties_get_panel(frame_window)
        : 0;
    const uint64_t property_grid = properties_panel
        ? g_host->ui_properties_get_grid(properties_panel)
        : 0;
    int32_t property_result = 0;
    int32_t property_typed_result = 0;
    int32_t property_attributes_result = 0;
    int32_t property_categories_result = 0;
    int32_t property_grid_events_result = 0;
    int32_t property_grid_changing_result = 0;
    int32_t property_grid_event_bind_valid = 0;
    int32_t property_grid_native_grid_found = 0;
    int32_t property_grid_event_target_found = 0;
    int32_t property_grid_event_property_found = 0;
    int32_t property_grid_event_process_result = 0;
    int32_t property_grid_event_callback_count_delta = 0;
    int32_t property_grid_event_callback_grid_match = 0;
    int32_t property_grid_event_callback_kind_match = 0;
    int32_t property_grid_event_callback_property_match = 0;
    int32_t property_grid_event_unbound = 0;
    int32_t property_grid_event_callbacks_stopped = 0;
    int32_t property_grid_panel_observer = 0;
    int32_t property_grid_owner_binding = 0;
    if (property_grid)
    {
        constexpr const char* string_name = "KUA_UI_Binding_String";
        constexpr const char* bool_name = "KUA_UI_Binding_Bool";
        constexpr const char* int_name = "KUA_UI_Binding_Int";
        constexpr const char* float_name = "KUA_UI_Binding_Float";
        const int32_t append_string = g_host->ui_property_grid_append_string(
            property_grid, "KUA UI binding smoke", string_name, "created");
        const int32_t append_bool = g_host->ui_property_grid_append_bool(
            property_grid, "KUA UI binding bool", bool_name, 1);
        const int32_t append_int = g_host->ui_property_grid_append_int(
            property_grid, "KUA UI binding integer", int_name, 41);
        const int32_t append_float = g_host->ui_property_grid_append_float(
            property_grid, "KUA UI binding float", float_name, 1.25);

        char string_value[64]{};
        char property_label[96]{};
        char property_help[128]{};
        const int32_t string_set = g_host->ui_property_grid_set_string(
            property_grid, string_name, "updated");
        const int32_t string_get = g_host->ui_property_grid_get_string(
            property_grid, string_name, string_value, sizeof(string_value));
        const int32_t label_set = g_host->ui_property_grid_set_label(
            property_grid, string_name, "KUA UI binding label");
        const int32_t label_get = g_host->ui_property_grid_get_label(
            property_grid, string_name, property_label, sizeof(property_label));
        const int32_t help_set = g_host->ui_property_grid_set_help(
            property_grid, string_name, "Typed Properties-grid API smoke");
        const int32_t help_get = g_host->ui_property_grid_get_help(
            property_grid, string_name, property_help, sizeof(property_help));

        int32_t bool_value = -1;
        const int32_t bool_get_initial = g_host->ui_property_grid_get_bool(
            property_grid, bool_name, &bool_value);
        const int32_t initial_bool_value = bool_value;
        const int32_t bool_set = g_host->ui_property_grid_set_bool(
            property_grid, bool_name, 0);
        const int32_t bool_get = g_host->ui_property_grid_get_bool(
            property_grid, bool_name, &bool_value);

        int64_t int_value = 0;
        const int32_t int_set = g_host->ui_property_grid_set_int(
            property_grid, int_name, 73);
        const int32_t int_get = g_host->ui_property_grid_get_int(
            property_grid, int_name, &int_value);

        double float_value = 0.0;
        const int32_t float_set = g_host->ui_property_grid_set_float(
            property_grid, float_name, 2.5);
        const int32_t float_get = g_host->ui_property_grid_get_float(
            property_grid, float_name, &float_value);

        // A type mismatch is distinct from an invalid handle/name.
        const int32_t wrong_bool_type = g_host->ui_property_grid_set_bool(
            property_grid, string_name, 1);
        const int32_t wrong_int_type = g_host->ui_property_grid_get_int(
            property_grid, bool_name, &int_value);
        const int32_t missing_property = g_host->ui_property_grid_get_bool(
            property_grid, "KUA_UI_Binding_Missing", &bool_value);
        const int32_t invalid_output = g_host->ui_property_grid_get_float(
            property_grid, float_name, nullptr);

        const bool typed_values_ok =
            append_string > 0 && append_bool > 0 && append_int > 0 && append_float > 0 &&
            string_set > 0 && string_get > 0 && std::strcmp(string_value, "updated") == 0 &&
            label_set > 0 && label_get > 0 &&
            std::strcmp(property_label, "KUA UI binding label") == 0 &&
            help_set > 0 && help_get > 0 &&
            std::strcmp(property_help, "Typed Properties-grid API smoke") == 0 &&
            bool_get_initial > 0 && initial_bool_value == 1 &&
            bool_value == 0 && bool_set > 0 && bool_get > 0 &&
            int_set > 0 && int_get > 0 && int_value == 73 &&
            float_set > 0 && float_get > 0 && float_value == 2.5 &&
            wrong_bool_type == 0 && wrong_int_type == 0 &&
            missing_property == -1 && invalid_output == -1;

        property_typed_result = typed_values_ok ? 1 : -1;

        constexpr const char* attr_string = "KUA.Custom.String";
        constexpr const char* attr_bool = "KUA.Custom.Bool";
        constexpr const char* attr_int = "KUA.Custom.Int";
        constexpr const char* attr_float = "KUA.Custom.Float";
        const int32_t set_attr_string = g_host->ui_property_grid_set_attribute_string(
            property_grid, string_name, attr_string, "attribute-value");
        char attr_string_value[64]{};
        const int32_t get_attr_string = g_host->ui_property_grid_get_attribute_string(
            property_grid, string_name, attr_string, attr_string_value, sizeof(attr_string_value));

        const int32_t set_attr_bool = g_host->ui_property_grid_set_attribute_bool(
            property_grid, string_name, attr_bool, 1);
        int32_t attr_bool_value = 0;
        const int32_t get_attr_bool = g_host->ui_property_grid_get_attribute_bool(
            property_grid, string_name, attr_bool, &attr_bool_value);

        const int32_t set_attr_int = g_host->ui_property_grid_set_attribute_int(
            property_grid, string_name, attr_int, 29);
        int64_t attr_int_value = 0;
        const int32_t get_attr_int = g_host->ui_property_grid_get_attribute_int(
            property_grid, string_name, attr_int, &attr_int_value);

        const int32_t set_attr_float = g_host->ui_property_grid_set_attribute_float(
            property_grid, string_name, attr_float, 0.75);
        double attr_float_value = 0.0;
        const int32_t get_attr_float = g_host->ui_property_grid_get_attribute_float(
            property_grid, string_name, attr_float, &attr_float_value);

        int32_t wrong_attr_type_value = 0;
        const int32_t wrong_attr_type = g_host->ui_property_grid_get_attribute_bool(
            property_grid, string_name, attr_string, &wrong_attr_type_value);
        char missing_attr_value[32]{};
        const int32_t missing_attr = g_host->ui_property_grid_get_attribute_string(
            property_grid, string_name, "KUA.Custom.Missing",
            missing_attr_value, sizeof(missing_attr_value));

        const int32_t clear_attr_string = g_host->ui_property_grid_clear_attribute(
            property_grid, string_name, attr_string);
        const int32_t clear_attr_bool = g_host->ui_property_grid_clear_attribute(
            property_grid, string_name, attr_bool);
        const int32_t clear_attr_int = g_host->ui_property_grid_clear_attribute(
            property_grid, string_name, attr_int);
        const int32_t clear_attr_float = g_host->ui_property_grid_clear_attribute(
            property_grid, string_name, attr_float);
        char cleared_attr_value[32]{};
        const int32_t get_cleared_attr = g_host->ui_property_grid_get_attribute_string(
            property_grid, string_name, attr_string, cleared_attr_value,
            sizeof(cleared_attr_value));

        const bool attributes_ok =
            set_attr_string > 0 && get_attr_string > 0 &&
            std::strcmp(attr_string_value, "attribute-value") == 0 &&
            set_attr_bool > 0 && get_attr_bool > 0 && attr_bool_value == 1 &&
            set_attr_int > 0 && get_attr_int > 0 && attr_int_value == 29 &&
            set_attr_float > 0 && get_attr_float > 0 && attr_float_value == 0.75 &&
            wrong_attr_type == 0 && missing_attr == 0 &&
            clear_attr_string > 0 && clear_attr_bool > 0 &&
            clear_attr_int > 0 && clear_attr_float > 0 && get_cleared_attr == 0;
        property_attributes_result = attributes_ok ? 1 : -1;

        constexpr const char* category_name = "KUA_UI_Binding_Category";
        const int32_t category_added = g_host->ui_property_grid_append_category(
            property_grid, "KUA UI binding category", category_name);
        const int32_t category_duplicate = g_host->ui_property_grid_append_category(
            property_grid, "KUA duplicate category", category_name);
        const int32_t category_string = g_host->ui_property_grid_append_string_in_category(
            property_grid, category_name, "KUA category string", "KUA_Category_String", "nested");
        const int32_t category_bool = g_host->ui_property_grid_append_bool_in_category(
            property_grid, category_name, "KUA category bool", "KUA_Category_Bool", 1);
        const int32_t category_int = g_host->ui_property_grid_append_int_in_category(
            property_grid, category_name, "KUA category int", "KUA_Category_Int", 17);
        const int32_t category_float = g_host->ui_property_grid_append_float_in_category(
            property_grid, category_name, "KUA category float", "KUA_Category_Float", 4.5);
        const int32_t insert_before = g_host->ui_property_grid_insert_string_before(
            property_grid, "KUA_Category_Int", "KUA inserted string", "KUA_Category_Inserted", "inserted");
        const int32_t inserted_index = g_host->ui_property_grid_get_property_index(
            property_grid, "KUA_Category_Inserted");
        const int32_t target_index_after_insert = g_host->ui_property_grid_get_property_index(
            property_grid, "KUA_Category_Int");
        // A non-category property cannot be used as an AppendIn parent.
        const int32_t invalid_category = g_host->ui_property_grid_append_string_in_category(
            property_grid, string_name, "Invalid child", "KUA_Invalid_Child", "invalid");
        char category_string_value[32]{};
        int32_t category_bool_value = 0;
        int64_t category_int_value = 0;
        double category_float_value = 0.0;
        const int32_t category_string_get = g_host->ui_property_grid_get_string(
            property_grid, "KUA_Category_String", category_string_value,
            sizeof(category_string_value));
        const int32_t category_bool_get = g_host->ui_property_grid_get_bool(
            property_grid, "KUA_Category_Bool", &category_bool_value);
        const int32_t category_int_get = g_host->ui_property_grid_get_int(
            property_grid, "KUA_Category_Int", &category_int_value);
        const int32_t category_float_get = g_host->ui_property_grid_get_float(
            property_grid, "KUA_Category_Float", &category_float_value);
        const int32_t category_inserted_removed = g_host->ui_property_grid_delete(
            property_grid, "KUA_Category_Inserted");
        const int32_t category_inserted_stale = g_host->ui_property_grid_get_property_index(
            property_grid, "KUA_Category_Inserted");
        const int32_t category_removed = g_host->ui_property_grid_delete(
            property_grid, category_name);
        const int32_t category_child_stale = g_host->ui_property_grid_get_string(
            property_grid, "KUA_Category_String", category_string_value,
            sizeof(category_string_value));
        const bool categories_ok =
            category_added > 0 && category_duplicate == -1 &&
            category_string > 0 && category_bool > 0 &&
            category_int > 0 && category_float > 0 && invalid_category == -1 &&
            insert_before > 0 && inserted_index == 2 && target_index_after_insert == 3 &&
            category_string_get > 0 && std::strcmp(category_string_value, "nested") == 0 &&
            category_bool_get > 0 && category_bool_value == 1 &&
            category_int_get > 0 && category_int_value == 17 &&
            category_float_get > 0 && category_float_value == 4.5 &&
            category_inserted_removed > 0 && category_inserted_stale == -1 &&
            category_removed > 0 && category_child_stale == -1;
        property_categories_result = categories_ok ? 1 : -1;

        // Bind a public, notification-only wxEVT_PG_CHANGED callback and synthesize
        // the native event so the test is deterministic and does not need mouse input.
        const uint64_t changed_event_binding = g_host->ui_property_grid_bind_event(
            property_grid, KUA_UI_PROPERTY_GRID_CHANGED, &on_native_property_grid_event, nullptr);
        const uint64_t changing_event_binding = g_host->ui_property_grid_bind_changing_event(
            property_grid, &on_native_property_grid_changing_event, nullptr);
        const uint64_t invalid_event_binding = g_host->ui_property_grid_bind_event(
            property_grid, UINT32_MAX, &on_native_property_grid_event, nullptr);
        property_grid_event_bind_valid = changed_event_binding != 0 ? 1 : 0;
        const int initial_event_calls = g_property_grid_event_calls;
        int32_t event_dispatch_ok = 0;
#if defined(KUA_SMOKE_WITH_WX)
        wxPropertyGrid* native_property_grid =
            find_native_property_grid(static_cast<wxWindow*>(context->frame));
        // KiCad's PROPERTIES_PANEL binds wxPropertyGrid notifications on the
        // grid's parent (wxPropertyGrid::m_eventObject), not on the grid child.
        wxWindow* native_property_grid_event_target = native_property_grid
            ? native_property_grid->GetParent() : nullptr;
        wxPGProperty* event_property = native_property_grid
            ? native_property_grid->GetProperty(string_name) : nullptr;
        property_grid_native_grid_found = native_property_grid ? 1 : 0;
        property_grid_event_target_found = native_property_grid_event_target ? 1 : 0;
        property_grid_event_property_found = event_property ? 1 : 0;
        if (native_property_grid && native_property_grid_event_target &&
            event_property && changed_event_binding)
        {
            // Mirror wxPropertyGrid::SendEvent() exactly: grid first, then target,
            // property snapshot, column/value, and native HandleWindowEvent delivery.
            wxPropertyGridEvent changed_event(wxEVT_PG_CHANGED,
                                              native_property_grid_event_target->GetId());
            changed_event.SetPropertyGrid(native_property_grid);
            changed_event.SetEventObject(native_property_grid_event_target);
            changed_event.SetProperty(event_property);
            changed_event.SetColumn(1);
            changed_event.SetPropertyValue(native_property_grid->GetPropertyValue(event_property));
            property_grid_event_process_result =
                native_property_grid_event_target->HandleWindowEvent(changed_event) ? 1 : 0;
            property_grid_event_callback_count_delta =
                g_property_grid_event_calls - initial_event_calls;
            property_grid_event_callback_grid_match =
                g_property_grid_event_grid == property_grid ? 1 : 0;
            property_grid_event_callback_kind_match =
                g_property_grid_event_kind == KUA_UI_PROPERTY_GRID_CHANGED ? 1 : 0;
            property_grid_event_callback_property_match =
                std::strcmp(g_property_grid_event_property, string_name) == 0 ? 1 : 0;
            event_dispatch_ok =
                property_grid_event_callback_count_delta == 1 &&
                property_grid_event_callback_grid_match == 1 &&
                property_grid_event_callback_kind_match == 1 &&
                property_grid_event_callback_property_match == 1 ? 1 : 0;
        }
#endif
        const int32_t changed_event_unbound = changed_event_binding
            ? g_host->ui_property_grid_unbind_event(changed_event_binding) : -1;
        property_grid_event_unbound = changed_event_unbound > 0 ? 1 : 0;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target &&
            event_property && changed_event_unbound > 0)
        {
            wxPropertyGridEvent second_event(wxEVT_PG_CHANGED,
                                             native_property_grid_event_target->GetId());
            second_event.SetPropertyGrid(native_property_grid);
            second_event.SetEventObject(native_property_grid_event_target);
            second_event.SetProperty(event_property);
            second_event.SetColumn(1);
            second_event.SetPropertyValue(native_property_grid->GetPropertyValue(event_property));
            native_property_grid_event_target->HandleWindowEvent(second_event);
        }
#endif
        int32_t changing_dispatch_ok = 0;
        int32_t changing_unbound = -1;
        int32_t changing_callbacks_stopped = 0;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target &&
            event_property && changing_event_binding)
        {
            const int initial_changing_calls = g_property_grid_changing_calls;
            g_property_grid_changing_decision = 0;
            wxPropertyGridEvent rejected_event(wxEVT_PG_CHANGING,
                                                native_property_grid_event_target->GetId());
            rejected_event.SetPropertyGrid(native_property_grid);
            rejected_event.SetEventObject(native_property_grid_event_target);
            rejected_event.SetProperty(event_property);
            rejected_event.SetColumn(1);
            rejected_event.SetPropertyValue(wxVariant(wxString::FromUTF8("rejected")));
            rejected_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(rejected_event);

            g_property_grid_changing_decision = 1;
            wxPropertyGridEvent accepted_event(wxEVT_PG_CHANGING,
                                               native_property_grid_event_target->GetId());
            accepted_event.SetPropertyGrid(native_property_grid);
            accepted_event.SetEventObject(native_property_grid_event_target);
            accepted_event.SetProperty(event_property);
            accepted_event.SetColumn(1);
            accepted_event.SetPropertyValue(wxVariant(wxString::FromUTF8("accepted")));
            accepted_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(accepted_event);

            changing_dispatch_ok =
                rejected_event.WasVetoed() && !accepted_event.WasVetoed() &&
                g_property_grid_changing_calls == initial_changing_calls + 2 &&
                g_property_grid_changing_grid == property_grid &&
                std::strcmp(g_property_grid_changing_property, string_name) == 0 &&
                std::strcmp(g_property_grid_changing_value, "accepted") == 0 ? 1 : 0;
        }
#endif
        changing_unbound = changing_event_binding
            ? g_host->ui_property_grid_unbind_event(changing_event_binding) : -1;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target &&
            event_property && changing_unbound > 0)
        {
            const int calls_before_stale_event = g_property_grid_changing_calls;
            wxPropertyGridEvent stale_event(wxEVT_PG_CHANGING,
                                            native_property_grid_event_target->GetId());
            stale_event.SetPropertyGrid(native_property_grid);
            stale_event.SetEventObject(native_property_grid_event_target);
            stale_event.SetProperty(event_property);
            stale_event.SetColumn(1);
            stale_event.SetPropertyValue(wxVariant(wxString::FromUTF8("stale")));
            stale_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(stale_event);
            changing_callbacks_stopped =
                g_property_grid_changing_calls == calls_before_stale_event ? 1 : 0;
        }
#endif
        property_grid_changing_result =
            changing_dispatch_ok == 1 && changing_unbound > 0 &&
            changing_callbacks_stopped == 1 ? 1 : -1;

        const int callbacks_stopped = g_property_grid_event_calls == initial_event_calls + 1 ? 1 : 0;
        property_grid_event_callbacks_stopped = callbacks_stopped;
        // Keep a second binding alive and observe the native Properties panel.
        // The proxy must revoke that binding before invoking the panel DESTROYING callback.
        const uint64_t properties_panel_observer = g_host->ui_window_observe(
            properties_panel, &on_native_window_event, nullptr);
        g_property_grid_event_owner_cleanup_panel = properties_panel;
        g_property_grid_event_owner_cleanup_binding = g_host->ui_property_grid_bind_event(
            property_grid, KUA_UI_PROPERTY_GRID_SELECTED, &on_native_property_grid_event, nullptr);
        property_grid_panel_observer = properties_panel_observer != 0 ? 1 : 0;
        property_grid_owner_binding = g_property_grid_event_owner_cleanup_binding != 0 ? 1 : 0;
        property_grid_events_result =
            event_dispatch_ok == 1 && changed_event_unbound > 0 &&
            invalid_event_binding == 0 && callbacks_stopped == 1 &&
            property_grid_changing_result == 1 &&
            properties_panel_observer != 0 &&
            g_property_grid_event_owner_cleanup_binding != 0 ? 1 : -1;

        const int32_t remove_string = g_host->ui_property_grid_delete(property_grid, string_name);
        const int32_t remove_bool = g_host->ui_property_grid_delete(property_grid, bool_name);
        const int32_t remove_int = g_host->ui_property_grid_delete(property_grid, int_name);
        const int32_t remove_float = g_host->ui_property_grid_delete(property_grid, float_name);
        property_result = property_typed_result > 0 && property_attributes_result > 0 &&
                          property_categories_result > 0 && property_grid_events_result > 0 &&
                          remove_string > 0 && remove_bool > 0 &&
                          remove_int > 0 && remove_float > 0 ? 1 : -1;
    }

    const int32_t panel_destroyed = panel ? g_host->ui_window_destroy(panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    const int32_t new_root_stale = new_root_sizer
        ? g_host->ui_sizer_add(new_root_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t new_nested_stale = new_nested_sizer
        ? g_host->ui_sizer_add(new_nested_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t new_deep_stale = new_deep_sizer
        ? g_host->ui_sizer_add(new_deep_sizer, frame_window, 0, 0, 0) : 0;
    const int32_t late_sizer_stale = late_sizer
        ? g_host->ui_sizer_add(late_sizer, frame_window, 0, 0, 0) : 0;
    sizer_owner_destroyed_ok = panel_destroyed > 0 && new_root_stale == -1 &&
                               new_nested_stale == -1 && new_deep_stale == -1 &&
                               late_sizer_stale == -1;
#endif

    char ui_details[3072]{};
    std::snprintf(ui_details, sizeof(ui_details),
                  "frame=%d|document=%d|document_path_len=%d|document_modified=%d|"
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
                  frame_window != 0, document_ops_ok ? 1 : 0, document_path_length,
                  document_modified, view_coordinates_ok ? 1 : 0, view_invalids_ok ? 1 : 0,
                  view_state_ok ? 1 : 0, view_state_invalids_ok ? 1 : 0,
                  view_navigation_ok ? 1 : 0, view_navigation_invalids_ok ? 1 : 0,
                  view_layer_ops_ok ? 1 : 0, view_layer_invalids_ok ? 1 : 0,
                  selection_ok ? 1 : 0,
                  top_level_initial, dialog != 0, dialog_shown, dialog_hidden,
                  dialog_enumerated, dialog_destroyed, stale_dialog_handle, destroy_probe != 0,
                  destroy_probe_result, stale_destroy_probe, g_destroy_event_handle_valid,
                  expired_destroy_event_handle, window_observer_removed,
                  g_window_shown_events, g_window_hidden_events, g_window_destroying_events,
                  panel != 0, panel_destroyed, page_added, page_count, notebook_ops_ok, class_read,
                  native_controls_ok, text_control_ok, check_box_ok, choice_control_ok,
                  common_window_ops_ok, sizer_replacement_ok, sizer_owner_destroyed_ok,
                  sizer_ownership_ok, manager != 0, aui_owner_lifetime_ok, pane_added,
                  aui_updated, aui_enumeration_ok, pane_count, enumerated_panes,
                  aui_floating_ok, pane_serialization_ok ? 1 : 0,
                   pane_maximize_ok ? 1 : 0, pane_advanced_invalids_ok ? 1 : 0,
                   pane_detached, menu_attached, aui_ops_ok, menu_ops_ok,
                   menu_replace_ops_ok, menu_replace_invalids_ok && menu_replace_cleanup_ok,
                   menu_owner_destroy_ok, menu_lifetime_ok, menu_binding != 0, menu_dispatch_ok,
                  menu_callback_count, menu_unbound, property_result, property_typed_result > 0 ? 1 : 0,
                  property_attributes_result > 0 ? 1 : 0,
                  property_categories_result > 0 ? 1 : 0,
                  property_grid_events_result > 0 ? 1 : 0,
                  property_grid_changing_result,
                  property_grid_event_bind_valid, property_grid_native_grid_found,
                  property_grid_event_target_found, property_grid_event_property_found,
                  property_grid_event_process_result, property_grid_event_callback_count_delta,
                  property_grid_event_callback_grid_match, property_grid_event_callback_kind_match,
                  property_grid_event_callback_property_match, property_grid_event_unbound,
                  property_grid_event_callbacks_stopped, property_grid_panel_observer,
                  property_grid_owner_binding,
                  g_property_grid_event_owner_cleanup_binding != 0 ? 1 : 0,
                  g_property_grid_event_property);
    const bool ui_ok = frame_window && document_ops_ok && document_summary_ok &&
                       view_coordinates_ok && view_invalids_ok &&
                       view_state_ok && view_state_invalids_ok &&
                       view_navigation_ok && view_navigation_invalids_ok &&
                       view_layer_ops_ok && view_layer_invalids_ok && selection_ok &&
                       top_level_initial > 0 && window_observer &&
                       dialog && dialog_shown > 0 && dialog_hidden > 0 && dialog_enumerated &&
                       notebook_ops_ok &&
                       dialog_destroyed > 0 && stale_dialog_handle == -1 &&
                       g_destroy_event_handle_valid > 0 && expired_destroy_event_handle == -1 &&
                       window_observer_removed > 0 && g_window_shown_events > 0 &&
                       g_window_hidden_events > 0 && g_window_destroying_events > 0 &&
                       panel && panel_destroyed > 0 && notebook && page_added > 0 &&
                       page_count == 1 && class_read > 0 &&
                       std::string(class_name).find("wxNotebook") != std::string::npos &&
                       native_controls_ok &&
                       sizer_replacement_ok && sizer_owner_destroyed_ok && sizer_ownership_ok &&
                       aui_owner_lifetime_ok && pane_added > 0 && aui_updated > 0 &&
                       pane_detached > 0 && aui_ops_ok &&
                       menu_attached > 0 && menu_ops_ok && shutdown_detached_item > 0 &&
                       menu_binding != 0 && menu_dispatch_ok &&
                       menu_unbound > 0 && menu_lifetime_ok &&
                       (!property_grid || property_result > 0);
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

void on_menu_command(void* user_data)
{
    if (user_data)
        ++*static_cast<int*>(user_data);
    record("menu-command",
           g_host ? g_host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN));
}

void on_reset(uint32_t editor_kind)
{
    record("reset", editor_kind);
}

void shutdown()
{
    // KIFACE shutdown clears native PropertyGrid bindings before calling this
    // extension callback. If the panel destroy observer did not run first,
    // verify the binding token has nevertheless already become stale.
    if (g_property_grid_event_owner_cleanup_result != -1 &&
        g_property_grid_event_owner_cleanup_binding && g_host &&
        g_host->ui_property_grid_unbind_event)
    {
        g_property_grid_event_owner_cleanup_result =
            g_host->ui_property_grid_unbind_event(g_property_grid_event_owner_cleanup_binding);
    }

    const int32_t attached_stale = g_host && g_host->ui_menu_get_item_count &&
                                   g_shutdown_attached_menu
        ? g_host->ui_menu_get_item_count(g_shutdown_attached_menu) : -999;
    const int32_t detached_stale = g_host && g_host->ui_menu_get_item_count &&
                                   g_shutdown_detached_menu
        ? g_host->ui_menu_get_item_count(g_shutdown_detached_menu) : -999;
    const int32_t submenu_stale = g_host && g_host->ui_menu_get_item_count &&
                                  g_shutdown_attached_submenu
        ? g_host->ui_menu_get_item_count(g_shutdown_attached_submenu) : -999;
    char details[224]{};
    std::snprintf(details, sizeof(details),
                  "attached_stale=%d|detached_stale=%d|submenu_stale=%d|property_grid_event_owner_cleanup=%d",
                  attached_stale, detached_stale, submenu_stale,
                  g_property_grid_event_owner_cleanup_result == -1 ? 1 : 0);
    record("shutdown", g_editor_kind, details);
}

const KUA_ExtensionApi api{
    KUA_EXTENSION_ABI_V1, sizeof(KUA_ExtensionApi), "kicad-unstable-api.real-smoke",
    &initialize, &on_window, &on_reset, &shutdown
};
} // namespace

extern "C" KUA_EXTENSION_EXPORT const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi)
{
    return requested_abi == KUA_EXTENSION_ABI_V1 ? &api : nullptr;
}

#pragma once

#include "kicad_unstable_api/extension_api.h"
#include "kicad_unstable_api/kua.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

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
#include <class_draw_panel_gal.h>
#include <eda_item.h>
#include <pcb_base_frame.h>
#include <board.h>
#include <sch_screen.h>
#include <tool/selection.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>
#endif

namespace kua::smoke
{

inline std::int32_t read_document_modified_state(const KUA_EditorApi* editor, std::uint64_t editor_frame)
{
    if (!editor || !editor->ui_document_is_modified || !editor_frame)
        return -1;

    std::int32_t modified = -1;
    if (editor->ui_document_is_modified(editor_frame, &modified) != KUA_STATUS_OK || (modified != 0 && modified != 1))
        return -1;
    return modified;
}

#if defined(KUA_SMOKE_WITH_WX)
inline wxWindow* context_window(const KUA_HostApi* host, const KUA_EditorContext* context)
{
    if (!host || !context)
        return nullptr;

    return ::kua::editor_window(host, context).get();
}

inline EDA_DRAW_FRAME* context_draw_frame(const KUA_HostApi* host, const KUA_EditorContext* context)
{
    if (!context || (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return nullptr;

    // The host's editor-kind discriminator guarantees that primary editor roots
    // are EDA_DRAW_FRAME instances. Avoid dynamic_cast: KiCad intentionally hides
    // EDA_DRAW_FRAME RTTI, so importing its typeinfo prevents extension loading.
    return static_cast<EDA_DRAW_FRAME*>(context_window(host, context));
}

inline EDA_DRAW_PANEL_GAL* context_canvas(const KUA_HostApi* host, const KUA_EditorContext* context)
{
    EDA_DRAW_FRAME* frame = context_draw_frame(host, context);
    return frame ? frame->GetCanvas() : nullptr;
}

inline auto* context_view(const KUA_HostApi* host, const KUA_EditorContext* context)
{
    EDA_DRAW_PANEL_GAL* canvas = context_canvas(host, context);
    return canvas ? canvas->GetView() : nullptr;
}
#endif

struct SelectionObserverStats
{
    int changed{};
    uint64_t last_editor_frame{};
    int32_t last_selection_count{-1};
    uint64_t reentrant_unobserve_token{};
    int32_t reentrant_unobserve_result{-2};
};

struct SmokeRuntime
{
    const KUA_HostApi* host{};
    int window_shown_events{};
    int window_hidden_events{};
    int window_destroying_events{};
    int destroy_event_handle_valid{};
    uint64_t last_destroy_event_handle{};
    uint64_t managed_aui_manager_handle{};
    int aui_manager_destroy_callback_result{};
    bool expect_aui_manager_destroy{};
    uint32_t editor_kind{KUA_EDITOR_UNKNOWN};
    uint64_t symbol_editor_root_handle{};
    uint64_t symbol_editor_open_handle{};
    uint64_t symbol_editor_window_observer{};
    int32_t symbol_editor_destroying_events{};
    int32_t symbol_editor_root_stale{-2};
    int32_t symbol_editor_observer_stale{-2};
    uint64_t shutdown_attached_menu{};
    uint64_t shutdown_detached_menu{};
    uint64_t shutdown_attached_submenu{};
    int property_grid_event_calls{};
    uint64_t property_grid_event_grid{};
    int property_grid_changing_calls{};
    uint64_t property_grid_changing_grid{};
    int32_t property_grid_changing_decision{1};
    char property_grid_changing_property[128]{};
    char property_grid_changing_value[128]{};
    uint32_t property_grid_event_kind{};
    char property_grid_event_property[128]{};
    uint64_t property_grid_event_owner_cleanup_panel{};
    uint64_t property_grid_event_owner_cleanup_binding{};
    int32_t property_grid_event_owner_cleanup_result{-2};
    SelectionObserverStats selection_observer_primary{};
    SelectionObserverStats selection_observer_cleanup{};
    uint64_t selection_observer_cleanup_token{};
    int32_t selection_observer_cleanup_result{-2};
};

struct DocumentViewResult
{
    uint64_t frame_window{};
    int32_t document_path_length{-1};
    int32_t document_modified{-1};
    bool document_identity_ok{};
    bool selection_mutation_ok{};
    bool document_focus_ok{};
    bool document_focus_items_ok{};
    bool canvas_item_candidate_ok{};
    bool selection_ok{};
    bool document_ops_ok{};
    bool document_summary_ok{};
    bool document_builtin_field_value_ok{};
    bool project_netclasses_ok{};
    bool view_coordinates_ok{};
    bool view_invalids_ok{};
    bool view_state_ok{};
    bool view_state_invalids_ok{};
    bool view_navigation_ok{};
    bool view_navigation_invalids_ok{};
    bool view_layer_ops_ok{};
    bool view_layer_invalids_ok{};
    bool selection_probe_identity_ready{};
    std::string selection_probe_document_uuid;
    std::string selection_probe_sheet_path;
    std::string selection_probe_item_uuid;
    char selection_details[1024]{};
    char document_summary_details[1536]{};
};

struct ActionDescriptorSmokeResult
{
    bool ok{};
    int32_t count{-1};
    int32_t descriptor_result{-1};
    bool invalids_ok{};
};

struct WindowSmokeResult
{
    int32_t top_level_initial{-1};
    uint64_t window_observer{};
    uint64_t dialog{};
    int32_t dialog_shown{-1};
    int32_t dialog_hidden{-1};
    bool dialog_enumerated{};
    int32_t dialog_destroyed{-1};
    int32_t stale_dialog_handle{};
    uint64_t destroy_probe{};
    int32_t destroy_probe_result{-1};
    int32_t stale_destroy_probe{};
    int32_t expired_destroy_event_handle{};
    uint64_t panel{};
    uint64_t notebook{};
    uint64_t page{};
    int32_t page_added{-1};
    int32_t page_count{-1};
    int notebook_ops_ok{};
    char class_name[128]{};
    int32_t class_read{-1};
    int native_controls_ok{};
    int text_control_ok{};
    int check_box_ok{};
    int choice_control_ok{};
    int common_window_ops_ok{};
    int sizer_replacement_ok{};
    int sizer_owner_destroyed_ok{};
    int sizer_ownership_ok{};
    int native_previews_ok{};
    uint64_t new_root_sizer{};
    uint64_t new_nested_sizer{};
    uint64_t new_deep_sizer{};
    uint64_t late_sizer{};
    int32_t panel_destroyed{-1};
};

struct AuiSmokeResult
{
    uint64_t manager{};
    int32_t pane_added{-1};
    int32_t aui_updated{-1};
    int aui_enumeration_ok{};
    int32_t pane_count{-1};
    int32_t enumerated_panes{};
    int aui_floating_ok{};
    bool pane_serialization_ok{};
    bool pane_maximize_ok{};
    bool pane_advanced_invalids_ok{};
    int32_t pane_detached{-1};
    int aui_ops_ok{};
    int aui_owner_lifetime_ok{};
    int32_t window_observer_removed{-1};
};

struct MenuSmokeResult
{
    uint64_t menu{};
    int32_t menu_attached{-1};
    int32_t shutdown_detached_item{-1};
    int menu_ops_ok{};
    bool menu_replace_ops_ok{};
    bool menu_replace_invalids_ok{};
    bool menu_replace_cleanup_ok{};
    bool menu_owner_destroy_ok{};
    bool menu_lifetime_ok{};
    uint64_t menu_binding{};
    int32_t menu_callback_count{};
    int menu_dispatch_ok{};
    int32_t menu_unbound{-1};
};

struct CanvasInputSmokeResult
{
    bool subscription_registered{};
    bool hit_test_ok{};
    bool pointer_move_seen{};
    bool pointer_coordinates_ok{};
    bool mouse_move_generated{};
    bool right_click_generated{};
    bool key_generated{};
    bool right_down_seen{};
    bool right_down_passthrough_seen{};
    bool right_up_passthrough_seen{};
    bool right_click_passthrough_reached_native{};
    bool popup_timer_started{};
    bool popup_timer_fired{};
    int32_t popup_result{-2};
    bool right_down_consumed{};
    bool key_down_seen{};
    bool key_down_consumed{};
    bool unsubscribe_ok{};
    int32_t stale_unsubscribe_result{-2};
    bool motion_after_unsubscribe_reached_native{};
    bool callbacks_stopped{};
    bool input_ops_ok{};
};

struct ModalPropertiesSmokeResult
{
    bool item_found{};
    bool observer_registered{};
    bool input_dispatched{};
    int32_t first_click_selection_count{-1};
    bool first_click_contains_target{};
    bool first_click_target_selected{};
    bool second_click_timer_started{};
    bool second_click_callback_entered{};
    bool second_click_canvas_available{};
    bool second_click_mouse_click_sent{};
    bool second_click_mouse_down_seen{};
    bool second_click_mouse_up_seen{};
    bool second_click_event_filter_seen{};
    bool second_click_event_object_is_gl_child{};
    bool second_click_event_position_matched{};
    bool second_click_parent_event_seen{};
    bool second_click_parent_event_is_gl_child{};
    bool second_click_parent_event_position_matched{};
    bool second_click_parent_monitor_registered{};
    bool second_click_parent_monitor_removed{};
    int32_t second_click_event_filter_id{-1};
    int32_t second_click_system_dclick_ms{-1};
    int32_t second_click_system_dclick_x{-1};
    int32_t second_click_system_dclick_y{-1};
    int64_t second_click_callback_delta_ms{-1};
    int32_t second_click_event_filter_x{-1};
    int32_t second_click_event_filter_y{-1};
    bool dialog_seen{};
    bool dialog_class_matched{};
    bool top_level_dialog_found{};
    bool notebook_found{};
    bool notebook_identity_matched{};
    int32_t page_count_before{-1};
    int32_t page_added{-1};
    int32_t page_count_after{-1};
    int32_t page_selection{-1};
    bool page_label_matched{};
    int32_t restored_selection{-1};
    bool dialog_destroyed{};
    int32_t dialog_stale{-999};
    int32_t notebook_stale{-999};
    int32_t page_stale{-999};
    int32_t observer_removed{-1};
    bool watchdog_fired{};
    bool close_timer_started{};
    bool close_quasi_modal_observed{};
    bool close_end_dialog_shim_called{};
    bool fixture_selection_preserved{};
};

struct PropertyGridSmokeResult
{
    uint64_t property_grid{};
    int32_t property_result{};
    int32_t property_typed_result{};
    int32_t property_attributes_result{};
    int32_t property_categories_result{};
    int32_t property_grid_events_result{};
    int32_t property_grid_changing_result{};
    int32_t property_grid_event_bind_valid{};
    int32_t property_grid_native_grid_found{};
    int32_t property_grid_event_target_found{};
    int32_t property_grid_event_property_found{};
    int32_t property_grid_event_process_result{};
    int32_t property_grid_event_callback_count_delta{};
    int32_t property_grid_event_callback_grid_match{};
    int32_t property_grid_event_callback_kind_match{};
    int32_t property_grid_event_callback_property_match{};
    int32_t property_grid_event_unbound{};
    int32_t property_grid_event_callbacks_stopped{};
    int32_t property_grid_panel_observer{};
    int32_t property_grid_owner_binding{};
};

SmokeRuntime& runtime();
void record(const char* event, uint32_t editor_kind, const char* details = "");
void on_native_property_grid_event(uint64_t grid, uint32_t event_kind, const char* property_name, void* user_data);
int32_t on_native_property_grid_changing_event(uint64_t grid, const char* property_name, const char* proposed_value,
                                               void* user_data);
void on_native_window_event(uint64_t window, uint32_t event_kind, void* user_data);
void on_native_symbol_editor_window_event(uint64_t window, uint32_t event_kind, void* user_data);
void on_native_selection_event(uint64_t editor_frame, uint32_t event_kind, int32_t selection_count, void* user_data);
#if defined(KUA_SMOKE_WITH_WX)
bool selection_contains(const SELECTION&, const EDA_ITEM*);
bool wait_for_selection_observer_counts(const SelectionObserverStats&, const SelectionObserverStats&,
                                        int expected_primary_changes, int expected_secondary_changes,
                                        int32_t expected_primary_count, int32_t expected_secondary_count);
void pump_selection_events_for(int milliseconds);
#endif
void on_menu_command(void* user_data);

bool run_canvas_item_candidate_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t editor_frame,
                                     const char* document_uuid, const char* expected_sheet_path, bool prerequisites_ok);
DocumentViewResult run_document_view_smoke(SmokeRuntime&, const KUA_EditorContext*);
ActionDescriptorSmokeResult run_action_descriptor_smoke(SmokeRuntime&, uint64_t editor_frame);
bool run_selection_mutation_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t editor_frame,
                                  const char* document_uuid, const char* expected_document_uuid,
                                  const char* expected_sheet_path, bool prerequisites_ok, bool* document_focus_ok,
                                  bool* document_focus_items_ok, std::string* document_item_uuid,
                                  std::string* document_item_class);
WindowSmokeResult run_window_controls_smoke(SmokeRuntime&, uint64_t);
AuiSmokeResult run_aui_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t, const WindowSmokeResult&);
MenuSmokeResult run_menu_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t);
CanvasInputSmokeResult run_canvas_input_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t);
PropertyGridSmokeResult run_property_grid_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t);
ModalPropertiesSmokeResult run_modal_properties_smoke(SmokeRuntime&, const KUA_EditorContext*, uint64_t);
void finish_window_smoke(SmokeRuntime&, uint64_t, WindowSmokeResult&);

} // namespace kua::smoke

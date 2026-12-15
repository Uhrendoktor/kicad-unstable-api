#include "kicad_unstable_api/extension_api.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

_Static_assert(KUA_EXTENSION_ABI_V1 == 1u, "Unexpected extension ABI version");
_Static_assert(KUA_EDITOR_SCHEMATIC == 1 && KUA_EDITOR_PCB == 2 && KUA_EDITOR_SYMBOL_EDITOR == 3,
               "Editor kind values must remain stable and append-only");
_Static_assert(sizeof(((KUA_HostApi*) 0)->abi_version) == sizeof(uint32_t),
               "Host ABI version must be uint32_t");
_Static_assert(offsetof(KUA_HostApi, overlay_create) >
                   offsetof(KUA_HostApi, post_to_gui),
               "Overlay functions must remain appended to the host API");
_Static_assert(offsetof(KUA_HostApi, ui_window_create) >
                   offsetof(KUA_HostApi, overlay_rectangle),
               "Native UI bindings must be appended after overlay calls");
_Static_assert(offsetof(KUA_HostApi, ui_aui_add_pane) >
                   offsetof(KUA_HostApi, ui_menu_unbind),
               "AUI operations must follow menu operations");
_Static_assert(offsetof(KUA_HostApi, ui_window_get_top_level_windows) >
                   offsetof(KUA_HostApi, ui_property_grid_delete),
               "Window lifecycle calls must append after the existing host ABI");
_Static_assert(offsetof(KUA_HostApi, ui_window_observe) >
                   offsetof(KUA_HostApi, ui_window_get_top_level_windows),
               "Window observer registration must follow enumeration");
_Static_assert(offsetof(KUA_HostApi, ui_window_unobserve) >
                   offsetof(KUA_HostApi, ui_window_observe),
               "Window observer teardown must follow observer registration");
_Static_assert(offsetof(KUA_HostApi, ui_text_ctrl_set_value) >
                   offsetof(KUA_HostApi, ui_window_unobserve),
               "Native control operations must append after window lifecycle methods");
_Static_assert(offsetof(KUA_HostApi, ui_check_box_set_value) >
                   offsetof(KUA_HostApi, ui_text_ctrl_get_value),
               "Checkbox methods must follow text-control methods");
_Static_assert(offsetof(KUA_HostApi, ui_choice_append) >
                   offsetof(KUA_HostApi, ui_check_box_get_value),
               "Choice methods must follow checkbox methods");
_Static_assert(offsetof(KUA_HostApi, ui_window_enable) >
                   offsetof(KUA_HostApi, ui_choice_get_string_selection),
               "Common window methods must follow choice methods");
_Static_assert(offsetof(KUA_HostApi, ui_window_get_position) >
                   offsetof(KUA_HostApi, ui_window_set_position),
               "Window geometry methods must remain in append-only order");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_get_menu_count) >
                   offsetof(KUA_HostApi, ui_window_get_position),
               "Menu operations must append after the existing window API");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_get_menu) >
                   offsetof(KUA_HostApi, ui_menu_bar_get_menu_count),
               "Menu-bar lookup methods must stay ordered");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_insert) >
                   offsetof(KUA_HostApi, ui_menu_bar_get_menu),
               "Menu-bar insertion must follow lookup");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_set_label) >
                   offsetof(KUA_HostApi, ui_menu_bar_insert),
               "Menu-bar label setter must follow insertion");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_get_label) >
                   offsetof(KUA_HostApi, ui_menu_bar_set_label),
               "Menu-bar label getter must follow setter");
_Static_assert(offsetof(KUA_HostApi, ui_menu_get_item_count) >
                   offsetof(KUA_HostApi, ui_menu_bar_get_label),
               "Menu item methods must follow menu-bar methods");
_Static_assert(offsetof(KUA_HostApi, ui_menu_insert) >
                   offsetof(KUA_HostApi, ui_menu_get_item_count),
               "Menu insertion must follow menu count");
_Static_assert(offsetof(KUA_HostApi, ui_menu_append_separator) >
                   offsetof(KUA_HostApi, ui_menu_insert),
               "Menu separator append must follow item insertion");
_Static_assert(offsetof(KUA_HostApi, ui_menu_insert_separator) >
                   offsetof(KUA_HostApi, ui_menu_append_separator),
               "Menu separator insertion must follow append");
_Static_assert(offsetof(KUA_HostApi, ui_menu_enable) >
                   offsetof(KUA_HostApi, ui_menu_insert_separator),
               "Menu item state methods must follow construction");
_Static_assert(offsetof(KUA_HostApi, ui_menu_check) >
                   offsetof(KUA_HostApi, ui_menu_enable),
               "Menu check method order changed");
_Static_assert(offsetof(KUA_HostApi, ui_menu_is_enabled) >
                   offsetof(KUA_HostApi, ui_menu_check),
               "Menu enabled query order changed");
_Static_assert(offsetof(KUA_HostApi, ui_menu_is_checked) >
                   offsetof(KUA_HostApi, ui_menu_is_enabled),
               "Menu checked query order changed");
_Static_assert(offsetof(KUA_HostApi, ui_menu_set_label) >
                   offsetof(KUA_HostApi, ui_menu_is_checked),
               "Menu label setter order changed");
_Static_assert(offsetof(KUA_HostApi, ui_menu_get_label) >
                   offsetof(KUA_HostApi, ui_menu_set_label),
               "Menu label getter ordering changed");
_Static_assert(offsetof(KUA_HostApi, ui_notebook_get_page) >
                   offsetof(KUA_HostApi, ui_menu_get_label),
               "Notebook page APIs must append after the menu API");
_Static_assert(offsetof(KUA_HostApi, ui_notebook_get_selection) >
                   offsetof(KUA_HostApi, ui_notebook_get_page),
               "Notebook selection getter must follow page lookup");
_Static_assert(offsetof(KUA_HostApi, ui_notebook_set_page_text) >
                   offsetof(KUA_HostApi, ui_notebook_get_selection),
               "Notebook page label setter must follow selection lookup");
_Static_assert(offsetof(KUA_HostApi, ui_notebook_delete_page) >
                   offsetof(KUA_HostApi, ui_notebook_set_page_text),
               "Notebook page deletion ordering changed");
_Static_assert(offsetof(KUA_HostApi, ui_aui_get_pane_state) >
                   offsetof(KUA_HostApi, ui_notebook_delete_page),
               "AUI pane state must append after notebook page operations");
_Static_assert(offsetof(KUA_HostApi, ui_aui_insert_pane) >
                   offsetof(KUA_HostApi, ui_aui_get_pane_state),
               "AUI pane insertion must follow pane state lookup");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_show) >
                   offsetof(KUA_HostApi, ui_aui_insert_pane),
               "AUI pane visibility must follow insertion");
_Static_assert(offsetof(KUA_HostApi, ui_aui_save_perspective) >
                   offsetof(KUA_HostApi, ui_aui_pane_show),
               "AUI perspective save must follow pane operations");
_Static_assert(offsetof(KUA_HostApi, ui_aui_load_perspective) >
                   offsetof(KUA_HostApi, ui_aui_save_perspective),
               "AUI perspective load ordering changed");
_Static_assert(offsetof(KUA_HostApi, ui_menu_destroy) >
                   offsetof(KUA_HostApi, ui_aui_load_perspective),
               "Menu lifecycle destroy must append after all prior APIs");
_Static_assert(offsetof(KUA_HostApi, ui_aui_get_pane_count) >
                   offsetof(KUA_HostApi, ui_menu_destroy),
               "AUI pane enumeration must append after all existing APIs");
_Static_assert(offsetof(KUA_HostApi, ui_aui_get_pane_window) >
                   offsetof(KUA_HostApi, ui_aui_get_pane_count),
               "AUI pane window lookup must follow pane count");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_bool) >
                   offsetof(KUA_HostApi, ui_aui_get_pane_window),
               "Typed property-grid methods must append after AUI enumeration");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_bool) >
                   offsetof(KUA_HostApi, ui_property_grid_set_bool),
               "Property-grid bool getter must follow bool setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_int) >
                   offsetof(KUA_HostApi, ui_property_grid_get_bool),
               "Property-grid integer setter must follow bool getter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_int) >
                   offsetof(KUA_HostApi, ui_property_grid_set_int),
               "Property-grid integer getter must follow integer setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_float) >
                   offsetof(KUA_HostApi, ui_property_grid_get_int),
               "Property-grid float setter must follow integer getter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_float) >
                   offsetof(KUA_HostApi, ui_property_grid_set_float),
               "Property-grid float getter must follow float setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_label) >
                   offsetof(KUA_HostApi, ui_property_grid_get_float),
               "Property-grid label setter must follow float getter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_label) >
                   offsetof(KUA_HostApi, ui_property_grid_set_label),
               "Property-grid label getter must follow label setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_help) >
                   offsetof(KUA_HostApi, ui_property_grid_get_label),
               "Property-grid help setter must follow label getter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_help) >
                   offsetof(KUA_HostApi, ui_property_grid_set_help),
               "Property-grid help getter must follow help setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_set_attribute_string) >
                   offsetof(KUA_HostApi, ui_property_grid_get_help),
               "Property-grid attributes must append after typed values");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_attribute_string) >
                   offsetof(KUA_HostApi, ui_property_grid_set_attribute_string),
               "Property-grid string attribute getter must follow setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_attribute_bool) >
                   offsetof(KUA_HostApi, ui_property_grid_set_attribute_bool),
               "Property-grid bool attribute getter must follow setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_attribute_int) >
                   offsetof(KUA_HostApi, ui_property_grid_set_attribute_int),
               "Property-grid integer attribute getter must follow setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_attribute_float) >
                   offsetof(KUA_HostApi, ui_property_grid_set_attribute_float),
               "Property-grid float attribute getter must follow setter");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_clear_attribute) >
                   offsetof(KUA_HostApi, ui_property_grid_get_attribute_float),
               "Property-grid attribute clearing must follow typed getters");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_append_category) >
                   offsetof(KUA_HostApi, ui_property_grid_clear_attribute),
               "Property-grid category creation must append after attribute operations");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_append_string_in_category) >
                   offsetof(KUA_HostApi, ui_property_grid_append_category),
               "Property-grid string child append must follow category creation");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_append_bool_in_category) >
                   offsetof(KUA_HostApi, ui_property_grid_append_string_in_category),
               "Property-grid bool child append must follow string child append");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_append_int_in_category) >
                   offsetof(KUA_HostApi, ui_property_grid_append_bool_in_category),
               "Property-grid integer child append must follow bool child append");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_append_float_in_category) >
                   offsetof(KUA_HostApi, ui_property_grid_append_int_in_category),
               "Property-grid float child append must follow integer child append");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_insert_string_before) >
                   offsetof(KUA_HostApi, ui_property_grid_append_float_in_category),
               "Property-grid relative insert API must append after category operations");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_insert_bool_before) >
                   offsetof(KUA_HostApi, ui_property_grid_insert_string_before),
               "Property-grid bool insert must follow string insert");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_insert_int_before) >
                   offsetof(KUA_HostApi, ui_property_grid_insert_bool_before),
               "Property-grid integer insert must follow bool insert");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_insert_float_before) >
                   offsetof(KUA_HostApi, ui_property_grid_insert_int_before),
               "Property-grid float insert must follow integer insert");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_get_property_index) >
                   offsetof(KUA_HostApi, ui_property_grid_insert_float_before),
               "Property-grid sibling index query must follow typed inserts");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_bind_event) >
                   offsetof(KUA_HostApi, ui_property_grid_get_property_index),
               "Property-grid event binding must append after insertion APIs");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_unbind_event) >
                   offsetof(KUA_HostApi, ui_property_grid_bind_event),
               "Property-grid event unbind must follow bind");
_Static_assert(offsetof(KUA_HostApi, ui_view_to_world) >
                   offsetof(KUA_HostApi, ui_property_grid_unbind_event),
               "GAL VIEW coordinate conversion must append after all prior host APIs");
_Static_assert(offsetof(KUA_HostApi, ui_view_to_screen) >
                   offsetof(KUA_HostApi, ui_view_to_world),
               "GAL VIEW screen conversion must follow world conversion");
_Static_assert(offsetof(KUA_HostApi, ui_view_get_scale) >
                   offsetof(KUA_HostApi, ui_view_to_screen),
               "GAL VIEW scale query must append after coordinate conversion");
_Static_assert(offsetof(KUA_HostApi, ui_view_get_center) >
                   offsetof(KUA_HostApi, ui_view_get_scale),
               "GAL VIEW center query must follow scale query");
_Static_assert(offsetof(KUA_HostApi, ui_view_get_screen_pixel_size) >
                   offsetof(KUA_HostApi, ui_view_get_center),
               "GAL VIEW pixel-size query must follow center query");
_Static_assert(offsetof(KUA_HostApi, ui_view_get_viewport) >
                   offsetof(KUA_HostApi, ui_view_get_screen_pixel_size),
               "GAL VIEW viewport query must follow pixel-size query");
_Static_assert(offsetof(KUA_HostApi, ui_view_refresh) >
                   offsetof(KUA_HostApi, ui_view_get_viewport),
               "GAL VIEW refresh must follow read-only state queries");
_Static_assert(offsetof(KUA_HostApi, overlay_segment) >
                   offsetof(KUA_HostApi, ui_view_refresh),
               "Additional GAL overlay primitives must append after existing VIEW APIs");
_Static_assert(offsetof(KUA_HostApi, overlay_arc) >
                   offsetof(KUA_HostApi, overlay_segment),
               "GAL overlay arc must follow segment");
_Static_assert(offsetof(KUA_HostApi, overlay_polygon) >
                   offsetof(KUA_HostApi, overlay_arc),
               "GAL overlay polygon must follow arc");
_Static_assert(offsetof(KUA_HostApi, overlay_polyline) >
                   offsetof(KUA_HostApi, overlay_polygon),
               "GAL overlay polyline must follow polygon");
_Static_assert(offsetof(KUA_HostApi, overlay_bitmap_text) >
                   offsetof(KUA_HostApi, overlay_polyline),
               "GAL overlay bitmap text must follow polyline");
_Static_assert(offsetof(KUA_HostApi, ui_view_set_layer_visible) >
                   offsetof(KUA_HostApi, overlay_bitmap_text),
               "GAL VIEW layer visibility must follow overlay primitives");
_Static_assert(offsetof(KUA_HostApi, ui_view_set_layer_display_only) >
                   offsetof(KUA_HostApi, ui_view_set_layer_visible),
               "GAL VIEW display-only setter must follow visibility setter");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_get_details) >
                   offsetof(KUA_HostApi, ui_view_set_layer_display_only),
               "AUI pane details must append after existing GAL APIs");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_get_caption) >
                   offsetof(KUA_HostApi, ui_aui_pane_get_details),
               "AUI caption getter must follow pane details");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_caption) >
                   offsetof(KUA_HostApi, ui_aui_pane_get_caption),
               "AUI caption setter must follow getter");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_sizes) >
                   offsetof(KUA_HostApi, ui_aui_pane_set_caption),
               "AUI size setter must follow caption setter");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_floating_geometry) >
                   offsetof(KUA_HostApi, ui_aui_pane_set_sizes),
               "AUI floating geometry setter must follow size setter");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_flags) >
                   offsetof(KUA_HostApi, ui_aui_pane_set_floating_geometry),
               "AUI flag setter must follow floating geometry setter");
_Static_assert(offsetof(KUA_HostApi, ui_menu_append_submenu) >
                   offsetof(KUA_HostApi, ui_aui_pane_set_flags),
               "Menu append-submenu must append after all prior host APIs");
_Static_assert(offsetof(KUA_HostApi, ui_menu_insert_submenu) >
                   offsetof(KUA_HostApi, ui_menu_append_submenu),
               "Menu insert-submenu must follow append-submenu");
 _Static_assert(offsetof(KUA_HostApi, ui_document_get_path) >
                   offsetof(KUA_HostApi, ui_menu_insert_submenu),
               "Document path query must append after menu operations");
 _Static_assert(offsetof(KUA_HostApi, ui_document_is_modified) >
                   offsetof(KUA_HostApi, ui_document_get_path),
               "Document modified query must follow path query");
_Static_assert(offsetof(KUA_HostApi, ui_schematic_get_current_sheet_path) >
                   offsetof(KUA_HostApi, ui_document_is_modified),
               "Schematic sheet-path query must append after document state");
_Static_assert(offsetof(KUA_HostApi, ui_board_get_item_counts) >
                   offsetof(KUA_HostApi, ui_schematic_get_current_sheet_path),
               "PCB board counts must follow schematic sheet-path query");
_Static_assert(offsetof(KUA_HostApi, ui_selection_get_count) >
                   offsetof(KUA_HostApi, ui_menu_insert_submenu),
               "Selection count must append after all prior host APIs");
_Static_assert(offsetof(KUA_HostApi, ui_selection_get_item_identity) >
                   offsetof(KUA_HostApi, ui_selection_get_count),
               "Selection item identity must follow selection count");
_Static_assert(offsetof(KUA_HostApi, ui_view_set_scale) >
                   offsetof(KUA_HostApi, ui_selection_get_item_identity),
               "View scale setter must append after selection identity");
_Static_assert(offsetof(KUA_HostApi, ui_view_set_center) >
                   offsetof(KUA_HostApi, ui_view_set_scale),
               "View center setter must follow view scale setter");
_Static_assert(offsetof(KUA_HostApi, ui_aui_save_pane_info) >
                   offsetof(KUA_HostApi, ui_view_set_center),
               "AUI pane-info save must append after view navigation");
_Static_assert(offsetof(KUA_HostApi, ui_aui_load_pane_info) >
                   offsetof(KUA_HostApi, ui_aui_save_pane_info),
               "AUI pane-info load must follow save");
_Static_assert(offsetof(KUA_HostApi, ui_aui_maximize_pane) >
                   offsetof(KUA_HostApi, ui_aui_load_pane_info),
               "AUI pane maximize must follow pane-info load");
_Static_assert(offsetof(KUA_HostApi, ui_aui_restore_pane) >
                   offsetof(KUA_HostApi, ui_aui_maximize_pane),
               "AUI pane restore must follow maximize");
_Static_assert(offsetof(KUA_HostApi, ui_aui_restore_maximized_pane) >
                   offsetof(KUA_HostApi, ui_aui_restore_pane),
               "AUI restore-maximized must follow pane restore");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_apply_preset) >
                   offsetof(KUA_HostApi, ui_aui_restore_maximized_pane),
               "AUI preset must append after existing manager methods");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_icon) >
                   offsetof(KUA_HostApi, ui_aui_pane_apply_preset),
               "AUI icon setter must follow preset");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_clear_icon) >
                   offsetof(KUA_HostApi, ui_aui_pane_set_icon),
               "AUI icon clear must follow icon setter");
_Static_assert(offsetof(KUA_HostApi, ui_menu_bar_replace) >
                   offsetof(KUA_HostApi, ui_aui_pane_clear_icon),
               "Menu-bar replacement must append after current APIs");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_bind_changing_event) >
                   offsetof(KUA_HostApi, ui_menu_bar_replace),
               "Vetoable property-grid callback must append to the host ABI");
_Static_assert(offsetof(KUA_HostApi, ui_property_grid_delete) >
                   offsetof(KUA_HostApi, ui_property_grid_get_string),
               "Property grid methods must be appended in order");
_Static_assert(offsetof(KUA_HostApi, ui_menu_get_item_details) > offsetof(KUA_HostApi, ui_selection_unobserve),
               "Menu item snapshots must append after the existing host API");
_Static_assert(offsetof(KUA_HostApi, ui_aui_pane_set_dock_location) > offsetof(KUA_HostApi, ui_menu_get_item_details),
               "AUI pane redocking must append after menu item snapshots");
_Static_assert(offsetof(KUA_HostApi, ui_document_get_identity) > offsetof(KUA_HostApi, ui_aui_pane_set_dock_location),
               "Document identity must append after all existing host APIs");
_Static_assert(offsetof(KUA_HostApi, ui_selection_get_item_bounds) > offsetof(KUA_HostApi, ui_document_get_identity),
               "Selected-item bounds must append after document identity");
_Static_assert(offsetof(KUA_HostApi, ui_view_fit_bounds) > offsetof(KUA_HostApi, ui_selection_get_item_bounds),
               "GAL view fit-bounds operation must append after the existing host API");
_Static_assert(offsetof(KUA_ExtensionApi, shutdown) >
                   offsetof(KUA_ExtensionApi, on_editor_reset),
               "Extension lifecycle fields are out of order");

static void noop_callback(void* user_data)
{
    (void) user_data;
}

static int32_t post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    if (!callback)
        return 0;

    callback(user_data);
    return 1;
}

static uint64_t overlay_create(void* frame, void* canvas, void* view)
{
    (void) frame;
    (void) canvas;
    (void) view;
    return 7u;
}

static int32_t approve_property_grid_change(uint64_t grid, const char* property_name,
                                             const char* proposed_value, void* user_data)
{
    (void) grid;
    (void) property_name;
    (void) proposed_value;
    (void) user_data;
    return 1;
}

static uint64_t bind_property_grid_changing_event(
    uint64_t grid, KUA_UiPropertyGridChangingCallback callback, void* user_data)
{
    (void) user_data;
    return grid != 0 && callback != NULL ? grid : 0;
}

static uint64_t open_symbol_editor(uint64_t eeschema_frame) { return eeschema_frame == 7u ? 9u : 0u; }

static int32_t query_unique_item_candidate(uint64_t editor_frame, double world_x, double world_y, int32_t accuracy_iu,
                                           char* item_uuid, uint32_t item_uuid_capacity, char* item_class,
                                           uint32_t item_class_capacity, char* document_uuid,
                                           uint32_t document_uuid_capacity, char* sheet_path,
                                           uint32_t sheet_path_capacity, int32_t* view_layer, int32_t* has_bounds,
                                           double* left, double* top, double* right, double* bottom,
                                           uint32_t* candidate_count)
{
    (void)world_x;
    (void)world_y;
    (void)accuracy_iu;
    (void)item_uuid;
    (void)item_uuid_capacity;
    (void)item_class;
    (void)item_class_capacity;
    (void)document_uuid;
    (void)document_uuid_capacity;
    (void)sheet_path;
    (void)sheet_path_capacity;
    (void)view_layer;
    (void)has_bounds;
    (void)left;
    (void)top;
    (void)right;
    (void)bottom;
    if (editor_frame != 7u || candidate_count == NULL)
        return -1;
    *candidate_count = 0u;
    return 0;
}

static int32_t focus_items(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                           const char* const* item_uuids, uint32_t item_count, double margin_fraction)
{
    return editor_frame == 7u && document_uuid != NULL && sheet_path != NULL && item_uuids != NULL &&
                   item_count == 2u && item_uuids[0] != NULL && item_uuids[1] != NULL && margin_fraction == 0.12
               ? 1
               : -1;
}

static int32_t get_builtin_field_value(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                          const char* item_uuid, uint32_t field_kind, int32_t* field_found,
                                          char* buffer, uint32_t capacity)
{
    static const char value[] = "value";
    const size_t value_length = sizeof(value) - 1u;

    if (editor_frame != 7u || document_uuid == NULL || sheet_path == NULL || item_uuid == NULL ||
        field_found == NULL || (!buffer && capacity != 0u) || field_kind != KUA_UI_DOCUMENT_FIELD_VALUE)
        return -1;

    if (buffer && capacity > 0u) {
        const size_t copied = value_length < (size_t) capacity - 1u ? value_length : (size_t) capacity - 1u;
        memcpy(buffer, value, copied);
        buffer[copied] = '\0';
    }

    *field_found = 1;
    return (int32_t) value_length;
}

static void extension_shutdown(void)
{
}

_Static_assert(offsetof(KUA_HostApi, ui_menu_popup) > offsetof(KUA_HostApi, ui_view_fit_bounds),
               "Native popup-menu presentation must append after existing host calls");
_Static_assert(offsetof(KUA_HostApi, ui_canvas_input_subscribe) > offsetof(KUA_HostApi, ui_menu_popup),
               "Canvas input subscriptions must append after existing host calls");
_Static_assert(offsetof(KUA_HostApi, ui_canvas_input_unsubscribe) > offsetof(KUA_HostApi, ui_canvas_input_subscribe),
               "Canvas input unsubscription must follow subscription");
_Static_assert(offsetof(KUA_HostApi, ui_selection_set_item_selected) >
                   offsetof(KUA_HostApi, ui_canvas_input_unsubscribe),
               "Selection mutation must append after all current host APIs");
_Static_assert(offsetof(KUA_HostApi, ui_selection_clear) > offsetof(KUA_HostApi, ui_selection_set_item_selected),
               "Selection clear must append after selection mutation");
_Static_assert(offsetof(KUA_HostApi, ui_symbol_editor_open) > offsetof(KUA_HostApi, ui_selection_clear),
               "Symbol Editor open must append after selection mutation");
_Static_assert(offsetof(KUA_HostApi, ui_document_focus_item) > offsetof(KUA_HostApi, ui_symbol_editor_open),
               "Document focus must append after Symbol Editor open");
_Static_assert(offsetof(KUA_HostApi, ui_document_focus_items) > offsetof(KUA_HostApi, ui_document_focus_item),
               "Multi-item focus must append after single-item focus");
_Static_assert(offsetof(KUA_HostApi, ui_document_get_item_class) > offsetof(KUA_HostApi, ui_document_focus_items),
               "Document item class lookup must append after focus APIs");
_Static_assert(offsetof(KUA_HostApi, ui_action_get_count) > offsetof(KUA_HostApi, ui_document_focus_items),
               "Native action discovery must append after document focus operations");
_Static_assert(offsetof(KUA_HostApi, ui_action_get_descriptor) > offsetof(KUA_HostApi, ui_action_get_count),
               "Native action descriptor retrieval must follow action count");
_Static_assert(offsetof(KUA_HostApi, ui_canvas_query_unique_item_candidate) >
                   offsetof(KUA_HostApi, ui_action_get_descriptor),
               "GAL item candidate query must append after action descriptor retrieval");
_Static_assert(offsetof(KUA_HostApi, ui_document_get_item_bounds) >
                   offsetof(KUA_HostApi, ui_canvas_query_unique_item_candidate),
               "Document item bounds lookup must append after the existing host API");
_Static_assert(offsetof(KUA_HostApi, ui_document_get_builtin_field_value) >
                   offsetof(KUA_HostApi, ui_document_get_item_bounds),
               "Built-in document field reads must append after item bounds");
_Static_assert(KUA_UI_DOCUMENT_FIELD_REFERENCE == 1 && KUA_UI_DOCUMENT_FIELD_VALUE == 2 &&
                   KUA_UI_DOCUMENT_FIELD_FOOTPRINT == 3 && KUA_UI_DOCUMENT_FIELD_DATASHEET == 4 &&
                   KUA_UI_DOCUMENT_FIELD_DESCRIPTION == 5,
               "KUA built-in document field identifiers must remain stable");
_Static_assert(offsetof(KUA_UiActionDescriptor, struct_size) == 0,
               "Action descriptor must begin with caller-visible size");
_Static_assert(KUA_UI_ACTION_SCOPE_CONTEXT == 1 && KUA_UI_ACTION_SCOPE_ACTIVE == 2 && KUA_UI_ACTION_SCOPE_GLOBAL == 3,
               "Native action scope values must match the pinned KiCad enum");

int main(void)
{
    KUA_HostApi host = { 0 };
    KUA_EditorContext editor = { 0 };
    KUA_ExtensionApi extension = { 0 };

    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.struct_size = (uint32_t) sizeof(host);
    host.post_to_gui = &post_to_gui;
    host.overlay_create = &overlay_create;
    host.ui_property_grid_bind_changing_event = &bind_property_grid_changing_event;
    host.ui_symbol_editor_open = &open_symbol_editor;
    host.ui_document_focus_items = &focus_items;
    host.ui_canvas_query_unique_item_candidate = &query_unique_item_candidate;
    host.ui_document_get_builtin_field_value = &get_builtin_field_value;

    editor.struct_size = (uint32_t) sizeof(editor);
    editor.editor_kind = KUA_EDITOR_SCHEMATIC;

    extension.abi_version = KUA_EXTENSION_ABI_V1;
    extension.struct_size = (uint32_t) sizeof(extension);
    extension.shutdown = &extension_shutdown;

    if (host.overlay_create(NULL, NULL, NULL) != 7u)
        return 1;

    if (host.ui_property_grid_bind_changing_event(
            7u, &approve_property_grid_change, NULL) != 7u)
        return 4;

    if (host.ui_symbol_editor_open(7u) != 9u || host.ui_symbol_editor_open(0u) != 0u)
        return 5;

    {
        const char* item_uuids[] = {"11111111-1111-1111-1111-111111111111", "22222222-2222-2222-2222-222222222222"};
        if (host.ui_document_focus_items(7u, "document", "sheet", item_uuids, 2u, 0.12) != 1)
            return 6;
    }

    {
        uint32_t candidate_count = 99u;
        if (host.ui_canvas_query_unique_item_candidate(7u, 0.0, 0.0, 1, NULL, 0u, NULL, 0u, NULL, 0u, NULL, 0u, NULL,
                                                       NULL, NULL, NULL, NULL, NULL, &candidate_count) != 0 ||
            candidate_count != 0u)
            return 7;
    }

    {
        int32_t field_found = 77;
        char field_value[16] = {0};
        char short_value[2] = {'x', 'x'};
        if (host.ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                      KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, NULL, 0u) != 5 ||
            field_found != 1)
            return 8;
        field_found = 77;
        if (host.ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                      KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                      sizeof(field_value)) != 5 ||
            field_found != 1 || strcmp(field_value, "value") != 0)
            return 9;
        field_found = 77;
        if (host.ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                      KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, short_value,
                                                      sizeof(short_value)) != 5 ||
            field_found != 1 || short_value[0] != 'v' || short_value[1] != '\0')
            return 10;
        field_found = 77;
        if (host.ui_document_get_builtin_field_value(0u, "document", "sheet", "item",
                                                      KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                      sizeof(field_value)) != -1 ||
            field_found != 77)
            return 11;
    }

    if (host.post_to_gui(&noop_callback, NULL) != 1)
        return 2;

    extension.shutdown();

    return host.abi_version == KUA_EXTENSION_ABI_V1 &&
                   editor.editor_kind == KUA_EDITOR_SCHEMATIC &&
                   extension.abi_version == KUA_EXTENSION_ABI_V1
               ? 0
               : 3;
}

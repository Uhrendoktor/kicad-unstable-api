#include "kicad_unstable_api/extension_api.h"
#include <array>
#include <cstddef>
#include <cstdint>
#if defined(_WIN32)
#  define TEST_EXPORT __declspec(dllexport)
#else
#  define TEST_EXPORT __attribute__((visibility("default")))
#endif
namespace
{
enum Metric { Initialize, WindowCreated, Reset, Shutdown, GuiCallback, EditorKind, OverlayApi, MetricCount };
std::array<int, MetricCount> metrics{};
const KUA_HostApi* host_api{};
void callback(void*) { ++metrics[GuiCallback]; }
int32_t accept_property_grid_change(uint64_t, const char*, const char*, void*) { return 1; }
int initialize(const KUA_HostApi* host)
{
    ++metrics[Initialize];
    host_api = host;
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        (host->editor_kind != KUA_EDITOR_SCHEMATIC && host->editor_kind != KUA_EDITOR_PCB) ||
        !host->post_to_gui || host->struct_size < sizeof(KUA_HostApi) ||
        !host->overlay_create || !host->overlay_destroy || !host->overlay_clear ||
        !host->overlay_set_style || !host->overlay_line || !host->overlay_circle ||
        !host->overlay_rectangle || !host->ui_window_get_handle || !host->ui_window_create ||
        !host->ui_window_destroy || !host->ui_window_get_children ||
        !host->ui_window_get_top_level_windows || !host->ui_window_observe ||
        !host->ui_window_unobserve ||
        !host->ui_text_ctrl_set_value || !host->ui_text_ctrl_get_value ||
        !host->ui_check_box_set_value || !host->ui_check_box_get_value ||
        !host->ui_choice_append || !host->ui_choice_clear || !host->ui_choice_get_count ||
        !host->ui_choice_set_selection || !host->ui_choice_get_selection ||
        !host->ui_choice_get_string_selection || !host->ui_window_enable ||
        !host->ui_window_raise || !host->ui_window_set_focus ||
        !host->ui_window_set_size || !host->ui_window_get_size ||
        !host->ui_window_set_position || !host->ui_window_get_position ||
        !host->ui_notebook_add_page || !host->ui_menu_bar_get || !host->ui_menu_create ||
        !host->ui_menu_destroy || !host->ui_menu_append_submenu ||
        !host->ui_menu_insert_submenu ||
        !host->ui_menu_bar_get_menu_count || !host->ui_menu_bar_get_menu ||
        !host->ui_menu_bar_insert || !host->ui_menu_bar_replace || !host->ui_menu_bar_set_label ||
        !host->ui_menu_bar_get_label || !host->ui_menu_get_item_count ||
        !host->ui_menu_insert || !host->ui_menu_append_separator ||
        !host->ui_menu_insert_separator || !host->ui_menu_enable || !host->ui_menu_check ||
        !host->ui_menu_is_enabled || !host->ui_menu_is_checked ||
        !host->ui_menu_set_label || !host->ui_menu_get_label ||
        !host->ui_notebook_get_page || !host->ui_notebook_get_selection ||
        !host->ui_notebook_set_page_text || !host->ui_notebook_delete_page ||
        !host->ui_aui_get_manager || !host->ui_aui_add_pane ||
        !host->ui_aui_get_pane_state || !host->ui_aui_insert_pane ||
        !host->ui_aui_pane_show || !host->ui_aui_save_perspective ||
        !host->ui_aui_load_perspective || !host->ui_aui_pane_get_details ||
        !host->ui_aui_pane_get_caption || !host->ui_aui_pane_set_caption ||
        !host->ui_aui_pane_set_sizes || !host->ui_aui_pane_set_floating_geometry ||
        !host->ui_aui_pane_set_flags ||
        !host->ui_aui_save_pane_info || !host->ui_aui_load_pane_info ||
        !host->ui_aui_maximize_pane || !host->ui_aui_restore_pane ||
        !host->ui_aui_restore_maximized_pane ||
        !host->ui_aui_pane_apply_preset || !host->ui_aui_pane_set_icon ||
        !host->ui_aui_pane_clear_icon ||
        !host->ui_properties_get_panel || !host->ui_properties_get_grid ||
        !host->ui_property_grid_append_string || !host->ui_property_grid_delete ||
        !host->ui_property_grid_bind_changing_event ||
        !host->ui_view_to_world || !host->ui_view_to_screen ||
        !host->ui_view_get_scale || !host->ui_view_get_center ||
        !host->ui_view_get_screen_pixel_size || !host->ui_view_get_viewport ||
        !host->ui_view_refresh || !host->overlay_segment || !host->overlay_arc ||
        !host->overlay_polygon || !host->overlay_polyline || !host->overlay_bitmap_text ||
        !host->ui_view_set_layer_visible || !host->ui_view_set_layer_display_only ||
         !host->ui_document_get_path || !host->ui_document_is_modified ||
        !host->ui_schematic_get_current_sheet_path || !host->ui_board_get_item_counts ||
        !host->ui_selection_get_count || !host->ui_selection_get_item_identity ||
        !host->ui_view_set_scale || !host->ui_view_set_center)
        return 0;
    uint64_t invalid_counts[4]{};
    if (host->ui_schematic_get_current_sheet_path(0, nullptr, 0) != -1 ||
        host->ui_schematic_get_current_sheet_path(0, nullptr, 1) != -1 ||
        host->ui_board_get_item_counts(0, &invalid_counts[0], &invalid_counts[1],
                                      &invalid_counts[2], &invalid_counts[3]) != -1 ||
        host->ui_board_get_item_counts(0, nullptr, &invalid_counts[1],
                                      &invalid_counts[2], &invalid_counts[3]) != -1 ||
        host->ui_selection_get_count(0) != -1 ||
        host->ui_selection_get_item_identity(0, 0, nullptr, 0, nullptr, 0,
                                             nullptr, 0, nullptr, 0) != -1 ||
        host->ui_view_set_scale(0, 1.0) != -1 ||
        host->ui_view_set_center(0, 0.0, 0.0) != -1)
        return 0;
    if (host->overlay_create(nullptr, nullptr, nullptr) != 0 ||
        host->overlay_destroy(0) != -1 || host->overlay_clear(0) != -1 ||
        host->overlay_set_style(0, 0,0,0,1, 0,0,0,1, 1, 1,0) != -1 ||
        host->overlay_line(0, 0,0,1,1) != -1 ||
        host->overlay_circle(0, 0,0,1) != -1 ||
        host->overlay_rectangle(0, 0,0,1,1) != -1 ||
        host->overlay_segment(0, 0,0,1,1,1) != -1 ||
        host->overlay_arc(0, 0,0,1,0,90) != -1 ||
        host->overlay_polygon(0, nullptr, 3) != -1 ||
        host->overlay_polyline(0, nullptr, 2) != -1 ||
        host->overlay_bitmap_text(0, "test", 0, 0, 0, 10, 10) != -1 ||
        host->ui_window_get_handle(nullptr) != 0 ||
        host->ui_window_create(0, KUA_UI_WINDOW_PANEL, -1, "", 0) != 0 ||
        host->ui_window_destroy(0) != -1 ||
        host->ui_window_get_children(0, nullptr, 0) != -1 ||
        host->ui_window_get_top_level_windows(0, nullptr, 0) != -1 ||
        host->ui_window_observe(0, nullptr, nullptr) != 0 ||
        host->ui_window_unobserve(0) != -1 ||
        host->ui_text_ctrl_set_value(0, "") != -1 ||
        host->ui_text_ctrl_get_value(0, nullptr, 0) != -1 ||
        host->ui_check_box_set_value(0, 1) != -1 ||
        host->ui_check_box_get_value(0) != -1 ||
        host->ui_choice_append(0, "") != -1 ||
        host->ui_choice_clear(0) != -1 ||
        host->ui_choice_get_count(0) != -1 ||
        host->ui_choice_set_selection(0, 0) != -1 ||
        host->ui_choice_get_selection(0) != -1 ||
        host->ui_choice_get_string_selection(0, nullptr, 0) != -1 ||
        host->ui_window_enable(0, 1) != -1 ||
        host->ui_window_raise(0) != -1 ||
        host->ui_window_set_focus(0) != -1 ||
        host->ui_window_set_size(0, 1, 1) != -1 ||
        host->ui_window_get_size(0, nullptr, nullptr) != -1 ||
        host->ui_window_set_position(0, 1, 1) != -1 ||
        host->ui_window_get_position(0, nullptr, nullptr) != -1 ||
        host->ui_notebook_add_page(0, 0, "", 0) != -1 ||
        host->ui_menu_create(0) != 0 ||
        host->ui_menu_destroy(0) != -1 ||
        host->ui_menu_append_submenu(0, 0, 61000, "submenu", "") != -1 ||
        host->ui_menu_insert_submenu(0, 0, 0, 61000, "submenu", "") != -1 ||
        host->ui_menu_bar_get_menu_count(0) != -1 ||
        host->ui_menu_bar_get_menu(0, 0) != 0 ||
        host->ui_menu_bar_insert(0, 0, 0, "") != -1 ||
         host->ui_menu_bar_replace(0, 0, 0, "", nullptr) != -1 ||
        host->ui_menu_bar_set_label(0, 0, "") != -1 ||
        host->ui_menu_bar_get_label(0, 0, nullptr, 0) != -1 ||
        host->ui_menu_get_item_count(0) != -1 ||
        host->ui_menu_insert(0, 0, 1, "", "", KUA_UI_MENU_NORMAL) != -1 ||
        host->ui_menu_append_separator(0) != -1 ||
        host->ui_menu_insert_separator(0, 0) != -1 ||
        host->ui_menu_enable(0, 1, 1) != -1 ||
        host->ui_menu_check(0, 1, 1) != -1 ||
        host->ui_menu_is_enabled(0, 1) != -1 ||
        host->ui_menu_is_checked(0, 1) != -1 ||
        host->ui_menu_set_label(0, 1, "") != -1 ||
        host->ui_menu_get_label(0, 1, nullptr, 0) != -1 ||
        host->ui_notebook_get_page(0, 0) != 0 ||
        host->ui_notebook_get_selection(0) != -1 ||
        host->ui_notebook_set_page_text(0, 0, "") != -1 ||
        host->ui_notebook_delete_page(0, 0) != -1 ||
        host->ui_aui_get_manager(0) != 0 ||
        host->ui_aui_add_pane(0, 0, nullptr) != -1 ||
        host->ui_aui_get_pane_state(0, 0, nullptr) != -1 ||
        host->ui_aui_insert_pane(0, 0, 0, KUA_AUI_INSERT_PANE) != -1 ||
        host->ui_aui_pane_show(0, 0, 1) != -1 ||
        host->ui_aui_pane_get_details(0, 0, nullptr) != -1 ||
        host->ui_aui_pane_get_caption(0, 0, nullptr, 0) != -1 ||
        host->ui_aui_pane_set_caption(0, 0, "caption") != -1 ||
        host->ui_aui_pane_set_sizes(0, 0, 100, 100, 10, 10, 200, 200) != -1 ||
        host->ui_aui_pane_set_floating_geometry(0, 0, 10, 20, 300, 200) != -1 ||
        host->ui_aui_pane_set_flags(0, 0, KUA_AUI_CLOSE_BUTTON, KUA_AUI_CLOSE_BUTTON) != -1 ||
        host->ui_aui_save_pane_info(0, 0, nullptr, 0) != -1 ||
        host->ui_aui_load_pane_info(0, 0, nullptr) != -1 ||
        host->ui_aui_maximize_pane(0, 0) != -1 ||
        host->ui_aui_restore_pane(0, 0) != -1 ||
        host->ui_aui_restore_maximized_pane(0) != -1 ||
        host->ui_aui_pane_apply_preset(0, 0, KUA_AUI_PANE_PRESET_DEFAULT) != -1 ||
        host->ui_aui_pane_apply_preset(0, 0, 99u) != -1 ||
        host->ui_aui_pane_set_icon(0, 0, nullptr, 1, 1, 4) != -1 ||
        host->ui_aui_pane_set_icon(0, 0, reinterpret_cast<const uint8_t*>("1234"), 1, 1, 3) != -1 ||
        host->ui_aui_pane_set_icon(0, 0, reinterpret_cast<const uint8_t*>("1234"), 0, 1, 4) != -1 ||
        host->ui_aui_pane_set_icon(0, 0, reinterpret_cast<const uint8_t*>("1234"), 257, 1, 1028) != -1 ||
        host->ui_aui_pane_clear_icon(0, 0) != -1 ||
        host->ui_aui_save_perspective(0, nullptr, 0) != -1 ||
        host->ui_aui_load_perspective(0, "", 1) != -1 ||
        host->ui_properties_get_panel(0) != 0 ||
        host->ui_properties_get_grid(0) != 0 ||
        host->ui_property_grid_append_string(0, "", "", "") != -1 ||
        host->ui_property_grid_bind_changing_event(0, nullptr, nullptr) != 0 ||
        host->ui_property_grid_bind_changing_event(0, &accept_property_grid_change, nullptr) != 0 ||
        host->ui_view_to_world(0, 1, 0.0, 0.0, nullptr, nullptr) != -1 ||
        host->ui_view_to_screen(0, 1, 0.0, 0.0, nullptr, nullptr) != -1 ||
        host->ui_view_get_scale(0, nullptr) != -1 ||
        host->ui_view_get_center(0, nullptr, nullptr) != -1 ||
        host->ui_view_get_screen_pixel_size(0, nullptr, nullptr) != -1 ||
        host->ui_view_get_viewport(0, nullptr, nullptr, nullptr, nullptr) != -1 ||
        host->ui_view_refresh(0) != -1 ||
        host->ui_view_set_layer_visible(0, 0, 1) != -1 ||
        host->ui_view_set_layer_display_only(0, 0, 1) != -1 ||
         host->ui_document_get_path(0, nullptr, 0) != -1 ||
         host->ui_document_get_path(0, nullptr, 1) != -1 ||
         host->ui_document_is_modified(0) != -1)
        return 0;
    metrics[OverlayApi] = 1;
    metrics[EditorKind] = static_cast<int>(host->editor_kind);
    host->post_to_gui(&callback, nullptr);
    return 1;
}
void on_window(const KUA_EditorContext* context)
{
    if (context && context->editor_kind == static_cast<uint32_t>(metrics[EditorKind]) &&
        context->class_id == 123 &&
        context->frame == reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234)) &&
        context->struct_size >= sizeof(KUA_EditorContext) && !context->canvas && !context->view)
        ++metrics[WindowCreated];
}
void on_reset(uint32_t editor_kind)
{
    if (editor_kind == static_cast<uint32_t>(metrics[EditorKind]))
        ++metrics[Reset];
}
void shutdown() { ++metrics[Shutdown]; }
const KUA_ExtensionApi api{KUA_EXTENSION_ABI_V1, sizeof(KUA_ExtensionApi), "test.extension",
                           &initialize, &on_window, &on_reset, &shutdown};
}
extern "C" KUA_EXTENSION_EXPORT const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi)
{
    return requested_abi == KUA_EXTENSION_ABI_V1 ? &api : nullptr;
}
extern "C" KUA_EXTENSION_EXPORT int KUA_TestExtensionMetric(int index)
{
    if (index < 0 || index >= MetricCount)
        return -1;
    return metrics[static_cast<size_t>(index)];
}

extern "C" KUA_EXTENSION_EXPORT int KUA_TestPostAfterShutdown()
{
    if (!host_api || !host_api->post_to_gui)
        return -1;
    return host_api->post_to_gui(&callback, nullptr);
}

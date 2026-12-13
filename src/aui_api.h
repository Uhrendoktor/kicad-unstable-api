#pragma once

#include <cstdint>
#include "kicad_unstable_api/extension_api.h"

namespace kua::proxy_internal
{

// Resolvers return borrowed native objects, valid only during the current
// synchronous GUI-thread call. The proxy runtime remains their owner.
bool resolve_aui_manager_access(uint64_t manager_handle, void** manager);
int32_t resolve_aui_pane_access(uint64_t manager_handle, uint64_t window_handle,
                                void** manager, void** pane);
// Resolve borrowed windows associated with an AUI manager; the pair form also requires
// both windows to be descendants of that manager's managed window.
int32_t resolve_aui_window_access(uint64_t manager_handle, uint64_t window_handle, void** manager, void** window);
int32_t resolve_aui_window_pair_access(uint64_t manager_handle, uint64_t window_handle,
                                       uint64_t reference_window_handle, void** manager, void** window,
                                       void** reference_window);

// Stateful AUI operations use borrowed handles validated by the proxy registry.
int32_t ui_aui_add_pane(uint64_t manager_handle, uint64_t window_handle, const KUA_AuiPaneOptions* options);
int32_t ui_aui_detach_pane(uint64_t manager_handle, uint64_t window_handle);
int32_t ui_aui_insert_pane(uint64_t manager_handle, uint64_t window_handle, uint64_t insert_location_window_handle,
                           uint32_t insert_level);
int32_t ui_aui_pane_show(uint64_t manager_handle, uint64_t window_handle, int32_t shown);

int32_t ui_aui_update(uint64_t manager_handle);

int32_t ui_aui_get_pane_state(uint64_t manager_handle, uint64_t window_handle,
                              KUA_AuiPaneState* state);

int32_t ui_aui_pane_get_details(uint64_t manager_handle, uint64_t window_handle,
                                KUA_AuiPaneDetails* details);

int32_t ui_aui_pane_get_caption(uint64_t manager_handle, uint64_t window_handle,
                                char* buffer, uint32_t capacity);

int32_t ui_aui_pane_set_caption(uint64_t manager_handle, uint64_t window_handle,
                                const char* caption);

int32_t ui_aui_pane_set_sizes(uint64_t manager_handle, uint64_t window_handle,
                              int32_t best_width, int32_t best_height,
                              int32_t min_width, int32_t min_height,
                              int32_t max_width, int32_t max_height);

int32_t ui_aui_pane_set_floating_geometry(uint64_t manager_handle, uint64_t window_handle,
                                          int32_t x, int32_t y,
                                          int32_t width, int32_t height);

int32_t ui_aui_pane_set_flags(uint64_t manager_handle, uint64_t window_handle,
                              uint32_t flag_mask, uint32_t flag_values);
int32_t ui_aui_pane_set_dock_location(uint64_t manager_handle, uint64_t window_handle,
                                      uint32_t direction, int32_t layer, int32_t row,
                                      int32_t position);

int32_t ui_aui_save_pane_info(uint64_t manager_handle, uint64_t window_handle,
                               char* buffer, uint32_t capacity);

int32_t ui_aui_load_pane_info(uint64_t manager_handle, uint64_t window_handle,
                              const char* serialized_info);

int32_t ui_aui_maximize_pane(uint64_t manager_handle, uint64_t window_handle);

int32_t ui_aui_restore_pane(uint64_t manager_handle, uint64_t window_handle);

int32_t ui_aui_restore_maximized_pane(uint64_t manager_handle);

int32_t ui_aui_pane_apply_preset(uint64_t manager_handle, uint64_t window_handle,
                                        uint32_t preset);

int32_t ui_aui_pane_set_icon(uint64_t manager_handle, uint64_t window_handle,
                             const uint8_t* rgba_pixels, uint32_t width,
                             uint32_t height, uint32_t byte_count);

int32_t ui_aui_pane_clear_icon(uint64_t manager_handle, uint64_t window_handle);

int32_t ui_aui_get_pane_count(uint64_t manager_handle);

int32_t ui_aui_save_perspective(uint64_t manager_handle, char* buffer, uint32_t capacity);

int32_t ui_aui_load_perspective(uint64_t manager_handle, const char* perspective, int32_t update);

} // namespace kua::proxy_internal

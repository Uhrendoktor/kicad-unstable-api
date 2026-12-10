#pragma once

#include <cstdint>

namespace kua::proxy_internal
{

// Resolvers return borrowed native menu objects that are valid only for the
// current synchronous GUI-thread call. The proxy runtime owns all handles.
void* resolve_menu_handle(uint64_t menu_handle);
void* resolve_menu_bar_handle(uint64_t menu_bar_handle);

int32_t ui_menu_append(uint64_t menu_handle, int32_t id, const char* label,
                       const char* help, uint32_t kind);

int32_t ui_menu_bar_get_menu_count(uint64_t menu_bar_handle);

int32_t ui_menu_bar_set_label(uint64_t menu_bar_handle, uint32_t index, const char* title);

int32_t ui_menu_bar_get_label(uint64_t menu_bar_handle, uint32_t index,
                              char* buffer, uint32_t capacity);

int32_t ui_menu_get_item_count(uint64_t menu_handle);

int32_t ui_menu_insert(uint64_t menu_handle, uint32_t index, int32_t id,
                       const char* label, const char* help, uint32_t kind);

int32_t ui_menu_append_separator(uint64_t menu_handle);

int32_t ui_menu_insert_separator(uint64_t menu_handle, uint32_t index);

int32_t ui_menu_enable(uint64_t menu_handle, int32_t id, int32_t enabled);

int32_t ui_menu_check(uint64_t menu_handle, int32_t id, int32_t checked);

int32_t ui_menu_is_enabled(uint64_t menu_handle, int32_t id);

int32_t ui_menu_is_checked(uint64_t menu_handle, int32_t id);

int32_t ui_menu_set_label(uint64_t menu_handle, int32_t id, const char* label);

int32_t ui_menu_get_label(uint64_t menu_handle, int32_t id,
                          char* buffer, uint32_t capacity);

} // namespace kua::proxy_internal

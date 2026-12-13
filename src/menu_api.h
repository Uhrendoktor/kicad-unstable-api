#pragma once

#include <cstdint>

class wxMenu;
class wxMenuBar;

namespace kua::proxy_internal
{

// Resolvers return borrowed native menu objects that are valid only for the
// current synchronous GUI-thread call. The proxy runtime owns all handles.
wxMenu* resolve_menu_handle(uint64_t menu_handle);
wxMenuBar* resolve_menu_bar_handle(uint64_t menu_bar_handle);

bool native_menu_can_attach_submenu(wxMenu* parent, wxMenu* submenu, int32_t id);
bool native_menu_can_attach_to_bar(wxMenu* menu);
int32_t native_menu_append_submenu(wxMenu* parent, wxMenu* submenu, int32_t id, const char* label, const char* help);
int32_t native_menu_insert_submenu(wxMenu* parent, uint32_t index, wxMenu* submenu, int32_t id, const char* label,
                                   const char* help);
int32_t native_menu_bar_append(wxMenuBar* bar, wxMenu* menu, const char* title);
int32_t native_menu_bar_insert(wxMenuBar* bar, uint32_t index, wxMenu* menu, const char* title);
wxMenu* native_menu_bar_remove(wxMenuBar* bar, uint32_t index);
wxMenu* native_menu_bar_get_menu(wxMenuBar* bar, uint32_t index);
int32_t native_menu_bar_replace(wxMenuBar* bar, uint32_t index, wxMenu* menu, const char* title,
                                wxMenu** displaced_menu);

int32_t ui_menu_append(uint64_t menu_handle, int32_t id, const char* label, const char* help, uint32_t kind);

int32_t ui_menu_bar_get_menu_count(uint64_t menu_bar_handle);

int32_t ui_menu_bar_set_label(uint64_t menu_bar_handle, uint32_t index, const char* title);

int32_t ui_menu_bar_get_label(uint64_t menu_bar_handle, uint32_t index, char* buffer, uint32_t capacity);

int32_t ui_menu_get_item_count(uint64_t menu_handle);

int32_t ui_menu_insert(uint64_t menu_handle, uint32_t index, int32_t id, const char* label, const char* help,
                       uint32_t kind);

int32_t ui_menu_append_separator(uint64_t menu_handle);

int32_t ui_menu_insert_separator(uint64_t menu_handle, uint32_t index);

int32_t ui_menu_enable(uint64_t menu_handle, int32_t id, int32_t enabled);

int32_t ui_menu_check(uint64_t menu_handle, int32_t id, int32_t checked);

int32_t ui_menu_is_enabled(uint64_t menu_handle, int32_t id);

int32_t ui_menu_is_checked(uint64_t menu_handle, int32_t id);

int32_t ui_menu_set_label(uint64_t menu_handle, int32_t id, const char* label);

int32_t ui_menu_get_label(uint64_t menu_handle, int32_t id, char* buffer, uint32_t capacity);

int32_t ui_menu_get_item_details(uint64_t menu_handle, uint32_t index,
                                 int32_t* item_id, uint32_t* kind,
                                 int32_t* enabled, int32_t* checked, int32_t* has_submenu,
                                 char* label, uint32_t label_capacity,
                                 char* help, uint32_t help_capacity);

} // namespace kua::proxy_internal

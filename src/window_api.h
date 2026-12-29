#pragma once

#include <cstdint>

class wxNotebook;
class wxSizer;
class wxWindow;

namespace kua::proxy_internal
{

// Return a borrowed wxWindow owned by the proxy runtime. The pointer is valid
// only for the current synchronous GUI-thread call; handle ownership stays here.
void* resolve_window_access(uint64_t window_handle);

// Native construction/mutation helpers operate only on pointers already
// resolved by the proxy. They never register, retain or destroy KUA handles.
wxWindow* create_native_window(wxWindow* parent, uint32_t kind, int32_t id, const char* text, int32_t style);

int32_t native_notebook_add_page(wxNotebook* notebook, wxWindow* page, const char* label, int32_t select);
int32_t native_notebook_insert_page(wxNotebook* notebook, uint32_t index, wxWindow* page, const char* label,
                                    int32_t select);
int32_t native_notebook_remove_page(wxNotebook* notebook, uint32_t index);
int32_t native_notebook_delete_page(wxNotebook* notebook, uint32_t index);

int32_t ui_window_show(uint64_t handle, int32_t show);

int32_t ui_window_get_class_name(uint64_t handle, char* buffer, uint32_t capacity);

int32_t ui_window_set_text(uint64_t handle, const char* text);

int32_t ui_text_ctrl_set_value(uint64_t handle, const char* value);

int32_t ui_text_ctrl_get_value(uint64_t handle, char* buffer, uint32_t capacity);

int32_t ui_check_box_set_value(uint64_t handle, int32_t checked);

int32_t ui_check_box_get_value(uint64_t handle);

int32_t ui_choice_append(uint64_t handle, const char* item);

int32_t ui_choice_clear(uint64_t handle);

int32_t ui_choice_get_count(uint64_t handle);

int32_t ui_choice_set_selection(uint64_t handle, int32_t selection);

int32_t ui_choice_get_selection(uint64_t handle);

int32_t ui_choice_get_string_selection(uint64_t handle, char* buffer, uint32_t capacity);

int32_t ui_list_ctrl_append_column(uint64_t handle, const char* heading, int32_t width);
int32_t ui_list_ctrl_insert_item(uint64_t handle, uint32_t index, const char* text);
int32_t ui_list_ctrl_set_item_text(uint64_t handle, uint32_t row, uint32_t column, const char* text);
int32_t ui_list_ctrl_get_item_text(uint64_t handle, uint32_t row, uint32_t column, char* buffer, uint32_t capacity);
int32_t ui_list_ctrl_delete_item(uint64_t handle, uint32_t row);
int32_t ui_list_ctrl_delete_all_items(uint64_t handle);
int32_t ui_list_ctrl_get_item_count(uint64_t handle);
int32_t ui_list_ctrl_set_item_selected(uint64_t handle, uint32_t row, int32_t selected);
int32_t ui_list_ctrl_get_selected_item(uint64_t handle);

int32_t ui_window_enable(uint64_t handle, int32_t enabled);

int32_t ui_window_raise(uint64_t handle);

int32_t ui_window_set_focus(uint64_t handle);

int32_t ui_window_set_size(uint64_t handle, int32_t width, int32_t height);

int32_t ui_window_get_size(uint64_t handle, int32_t* width, int32_t* height);

int32_t ui_window_set_position(uint64_t handle, int32_t x, int32_t y);

int32_t ui_window_get_position(uint64_t handle, int32_t* x, int32_t* y);

int32_t ui_window_layout(uint64_t handle);

int32_t ui_notebook_get_page_count(uint64_t notebook_handle);

int32_t ui_notebook_set_selection(uint64_t notebook_handle, int32_t index);

int32_t ui_notebook_get_page_text(uint64_t notebook_handle, uint32_t index, char* buffer, uint32_t capacity);

int32_t ui_notebook_get_selection(uint64_t notebook_handle);

int32_t ui_notebook_set_page_text(uint64_t notebook_handle, uint32_t index, const char* text);

} // namespace kua::proxy_internal

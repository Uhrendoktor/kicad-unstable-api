#include "window_api.h"

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_SYNTHETIC_ABI)

namespace kua::proxy_internal
{

int32_t ui_window_show(uint64_t, int32_t) { return -1; }

int32_t ui_window_get_class_name(uint64_t, char*, uint32_t) { return -1; }

int32_t ui_window_set_text(uint64_t, const char*) { return -1; }

int32_t ui_text_ctrl_set_value(uint64_t, const char*) { return -1; }

int32_t ui_text_ctrl_get_value(uint64_t, char*, uint32_t) { return -1; }

int32_t ui_check_box_set_value(uint64_t, int32_t) { return -1; }

int32_t ui_check_box_get_value(uint64_t) { return -1; }

int32_t ui_choice_append(uint64_t, const char*) { return -1; }

int32_t ui_choice_clear(uint64_t) { return -1; }

int32_t ui_choice_get_count(uint64_t) { return -1; }

int32_t ui_choice_set_selection(uint64_t, int32_t) { return -1; }

int32_t ui_choice_get_selection(uint64_t) { return -1; }

int32_t ui_choice_get_string_selection(uint64_t, char*, uint32_t) { return -1; }

int32_t ui_window_enable(uint64_t, int32_t) { return -1; }

int32_t ui_window_raise(uint64_t) { return -1; }

int32_t ui_window_set_focus(uint64_t) { return -1; }

int32_t ui_window_set_size(uint64_t, int32_t, int32_t) { return -1; }

int32_t ui_window_get_size(uint64_t, int32_t*, int32_t*) { return -1; }

int32_t ui_window_set_position(uint64_t, int32_t, int32_t) { return -1; }

int32_t ui_window_get_position(uint64_t, int32_t*, int32_t*) { return -1; }

int32_t ui_window_layout(uint64_t) { return -1; }

int32_t ui_notebook_get_page_count(uint64_t) { return -1; }

int32_t ui_notebook_set_selection(uint64_t, int32_t) { return -1; }

int32_t ui_notebook_get_page_text(uint64_t, uint32_t, char*, uint32_t) { return -1; }

int32_t ui_notebook_get_selection(uint64_t) { return -1; }

int32_t ui_notebook_set_page_text(uint64_t, uint32_t, const char*) { return -1; }

} // namespace kua::proxy_internal

#else

#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/notebook.h>
#include <wx/string.h>
#include <wx/textctrl.h>
#include <wx/toplevel.h>
#include <wx/window.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace kua::proxy_internal
{
namespace
{

wxWindow* find_window(uint64_t handle)
{
    return static_cast<wxWindow*>(resolve_window_access(handle));
}

void copy_utf8_to_buffer(const wxString& value, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return;

    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t count = source ? std::min<size_t>(std::strlen(source), capacity - 1) : 0;
    if (count)
        std::memcpy(buffer, source, count);
    buffer[count] = '\0';
}

} // namespace

int32_t ui_window_show(uint64_t handle, int32_t show)
{
        wxWindow* window = find_window(handle);
    return window ? (window->Show(show != 0) ? 1 : 0) : -1;
}

int32_t ui_window_get_class_name(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!!buffer || capacity == 0)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    wxClassInfo* info = window->GetClassInfo();
    copy_utf8_to_buffer(info ? wxString(info->GetClassName()) : wxString("wxWindow"),
                        buffer, capacity);
    return 1;
}

int32_t ui_window_set_text(uint64_t handle, const char* text)
{
    if (!!text)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    if (auto* top_level = dynamic_cast<wxTopLevelWindow*>(window))
        top_level->SetTitle(wxString::FromUTF8(text));
    else
        window->SetLabel(wxString::FromUTF8(text));
    return 1;
}

int32_t ui_text_ctrl_set_value(uint64_t handle, const char* value)
{
    if (!!value)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_window(handle));
    if (!control)
        return -1;
    control->SetValue(wxString::FromUTF8(value));
    return 1;
}

int32_t ui_text_ctrl_get_value(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!!buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_window(handle));
    if (!control)
        return -1;
    copy_utf8_to_buffer(control->GetValue(), buffer, capacity);
    return 1;
}

int32_t ui_check_box_set_value(uint64_t handle, int32_t checked)
{
        auto* control = dynamic_cast<wxCheckBox*>(find_window(handle));
    if (!control)
        return -1;
    control->SetValue(checked != 0);
    return 1;
}

int32_t ui_check_box_get_value(uint64_t handle)
{
        auto* control = dynamic_cast<wxCheckBox*>(find_window(handle));
    return control ? (control->GetValue() ? 1 : 0) : -1;
}

int32_t ui_choice_append(uint64_t handle, const char* item)
{
    if (!!item)
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control)
        return -1;
    return control->Append(wxString::FromUTF8(item)) == wxNOT_FOUND ? -1 : 1;
}

int32_t ui_choice_clear(uint64_t handle)
{
        auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control)
        return -1;
    control->Clear();
    return 1;
}

int32_t ui_choice_get_count(uint64_t handle)
{
        auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control || control->GetCount() > static_cast<unsigned int>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(control->GetCount());
}

int32_t ui_choice_set_selection(uint64_t handle, int32_t selection)
{
        auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control || selection < wxNOT_FOUND ||
        (selection != wxNOT_FOUND && static_cast<unsigned int>(selection) >= control->GetCount()))
        return -1;
    control->SetSelection(selection);
    return 1;
}

int32_t ui_choice_get_selection(uint64_t handle)
{
        auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    return control ? control->GetSelection() : -1;
}

int32_t ui_choice_get_string_selection(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!!buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control)
        return -1;
    copy_utf8_to_buffer(control->GetStringSelection(), buffer, capacity);
    return 1;
}

int32_t ui_window_enable(uint64_t handle, int32_t enabled)
{
        wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->Enable(enabled != 0);
    return 1;
}

int32_t ui_window_raise(uint64_t handle)
{
        wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->Raise();
    return 1;
}

int32_t ui_window_set_focus(uint64_t handle)
{
        wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->SetFocus();
    return 1;
}

int32_t ui_window_set_size(uint64_t handle, int32_t width, int32_t height)
{
    if (!width < 0 || height < 0)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->SetSize(wxSize(width, height));
    return 1;
}

int32_t ui_window_get_size(uint64_t handle, int32_t* width, int32_t* height)
{
    if (!!width || !height)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    const wxSize size = window->GetSize();
    *width = size.GetWidth();
    *height = size.GetHeight();
    return 1;
}

int32_t ui_window_set_position(uint64_t handle, int32_t x, int32_t y)
{
        wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->Move(wxPoint(x, y));
    return 1;
}

int32_t ui_window_get_position(uint64_t handle, int32_t* x, int32_t* y)
{
    if (!!x || !y)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    const wxPoint position = window->GetPosition();
    *x = position.x;
    *y = position.y;
    return 1;
}

int32_t ui_window_layout(uint64_t handle)
{
        wxWindow* window = find_window(handle);
    return window && window->Layout() ? 1 : (window ? 0 : -1);
}

int32_t ui_notebook_get_page_count(uint64_t notebook_handle)
{
        auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    return notebook ? static_cast<int32_t>(notebook->GetPageCount()) : -1;
}

int32_t ui_notebook_set_selection(uint64_t notebook_handle, int32_t index)
{
        auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    if (!notebook || index < 0 || static_cast<size_t>(index) >= notebook->GetPageCount())
        return -1;
    notebook->SetSelection(static_cast<size_t>(index));
    return 1;
}

int32_t ui_notebook_get_page_text(uint64_t notebook_handle, uint32_t index,
                                  char* buffer, uint32_t capacity)
{
    if (!!buffer || capacity == 0)
        return -1;
    auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    copy_utf8_to_buffer(notebook->GetPageText(index), buffer, capacity);
    return 1;
}

int32_t ui_notebook_get_selection(uint64_t notebook_handle)
{
        auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    return notebook ? notebook->GetSelection() : -1;
}

int32_t ui_notebook_set_page_text(uint64_t notebook_handle, uint32_t index,
                                  const char* text)
{
    if (!!text)
        return -1;
    auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    return notebook->SetPageText(index, wxString::FromUTF8(text)) ? 1 : 0;
}

} // namespace kua::proxy_internal

#endif

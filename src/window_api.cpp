#include "window_api.h"
#include "output_range_overlap.h"
#include "utf8_buffer.h"

#include "kicad_unstable_api/extension_api.h"


#include <wx/checkbox.h>
#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/frame.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/choice.h>
#include <wx/listctrl.h>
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

wxWindow* find_window(uint64_t handle) { return static_cast<wxWindow*>(resolve_window_access(handle)); }

bool valid_notebook_page(wxNotebook* notebook, wxWindow* page, const char* label)
{
    return notebook && page && label && page->GetParent() == notebook;
}

} // namespace

wxWindow* create_native_window(wxWindow* parent, uint32_t kind, int32_t id, const char* text, int32_t style)
{
    if (!parent)
        return nullptr;

    const wxWindowID window_id = id == -1 ? wxID_ANY : id;
    const wxString label = wxString::FromUTF8(text ? text : "");

    switch (kind) {
    case KUA_UI_WINDOW_PANEL:
        return new wxPanel(parent, window_id);
    case KUA_UI_WINDOW_DIALOG:
        return new wxDialog(parent, window_id, label, wxDefaultPosition, wxDefaultSize, style);
    case KUA_UI_WINDOW_FRAME:
        return new wxFrame(parent, window_id, label, wxDefaultPosition, wxDefaultSize, style);
    case KUA_UI_WINDOW_NOTEBOOK:
        return new wxNotebook(parent, window_id, wxDefaultPosition, wxDefaultSize, style);
    case KUA_UI_WINDOW_STATIC_TEXT:
        return new wxStaticText(parent, window_id, label);
    case KUA_UI_WINDOW_BUTTON:
        return new wxButton(parent, window_id, label);
    case KUA_UI_WINDOW_TEXT_CTRL:
        return new wxTextCtrl(parent, window_id, label);
    case KUA_UI_WINDOW_CHECK_BOX:
        return new wxCheckBox(parent, window_id, label);
    case KUA_UI_WINDOW_CHOICE:
        return new wxChoice(parent, window_id);
    case KUA_UI_WINDOW_LIST_CTRL: {
        const long list_style = style == 0 ? (wxLC_REPORT | wxLC_SINGLE_SEL) : static_cast<long>(style);
        // KUA's row/column operations require report mode and an owned item store.
        // Virtual list controls need a plugin-owned data callback and are deliberately rejected.
        if ((list_style & wxLC_REPORT) == 0 || (list_style & wxLC_VIRTUAL) != 0)
            return nullptr;
        return new wxListCtrl(parent, window_id, wxDefaultPosition, wxDefaultSize, list_style);
    }
    default:
        return nullptr;
    }
}

int32_t native_notebook_add_page(wxNotebook* notebook, wxWindow* page, const char* label, int32_t select)
{
    if (!valid_notebook_page(notebook, page, label))
        return -1;

    return notebook->AddPage(page, wxString::FromUTF8(label), select != 0) ? 1 : 0;
}

int32_t native_notebook_insert_page(wxNotebook* notebook, uint32_t index, wxWindow* page, const char* label,
                                    int32_t select)
{
    if (!valid_notebook_page(notebook, page, label) || index > notebook->GetPageCount())
        return -1;

    return notebook->InsertPage(index, page, wxString::FromUTF8(label), select != 0) ? 1 : 0;
}

int32_t native_notebook_remove_page(wxNotebook* notebook, uint32_t index)
{
    if (!notebook || index >= notebook->GetPageCount())
        return -1;

    return notebook->RemovePage(index) ? 1 : 0;
}

int32_t native_notebook_delete_page(wxNotebook* notebook, uint32_t index)
{
    if (!notebook || index >= notebook->GetPageCount())
        return -1;

    return notebook->DeletePage(index) ? 1 : 0;
}

int32_t ui_window_show(uint64_t handle, int32_t show)
{
    wxWindow* window = find_window(handle);
    return window ? (window->Show(show != 0) ? 1 : 0) : -1;
}

int32_t ui_window_get_class_name(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    wxClassInfo* info = window->GetClassInfo();
    detail::write_utf8_truncated(info ? wxString(info->GetClassName()) : wxString("wxWindow"), buffer, capacity);
    return 1;
}

int32_t ui_window_set_text(uint64_t handle, const char* text)
{
    if (!text)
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
    if (!value)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_window(handle));
    if (!control)
        return -1;
    control->SetValue(wxString::FromUTF8(value));
    return 1;
}

int32_t ui_text_ctrl_get_value(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_window(handle));
    if (!control)
        return -1;
    detail::write_utf8_truncated(control->GetValue(), buffer, capacity);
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
    if (!item)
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
    if (!buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_window(handle));
    if (!control)
        return -1;
    detail::write_utf8_truncated(control->GetStringSelection(), buffer, capacity);
    return 1;
}

int32_t ui_list_ctrl_append_column(uint64_t handle, const char* heading, int32_t width)
{
    if (!heading || (width <= 0 && width != wxLIST_AUTOSIZE && width != wxLIST_AUTOSIZE_USEHEADER))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long column =
        control->InsertColumn(control->GetColumnCount(), wxString::FromUTF8(heading), wxLIST_FORMAT_LEFT, width);
    return column >= 0 && column <= std::numeric_limits<int32_t>::max() ? static_cast<int32_t>(column) : -1;
}

int32_t ui_list_ctrl_insert_item(uint64_t handle, uint32_t index, const char* text)
{
    if (!text || static_cast<uint64_t>(index) > static_cast<uint64_t>(std::numeric_limits<long>::max()))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0 || control->GetColumnCount() == 0)
        return -1;

    const long item_count = control->GetItemCount();
    if (item_count < 0 || static_cast<uint64_t>(index) > static_cast<uint64_t>(item_count))
        return -1;

    const long row = control->InsertItem(static_cast<long>(index), wxString::FromUTF8(text));
    return row >= 0 && row <= std::numeric_limits<int32_t>::max() ? static_cast<int32_t>(row) : -1;
}

int32_t ui_list_ctrl_set_item_text(uint64_t handle, uint32_t row, uint32_t column, const char* text)
{
    if (!text || static_cast<uint64_t>(row) > static_cast<uint64_t>(std::numeric_limits<long>::max()) ||
        static_cast<uint64_t>(column) > static_cast<uint64_t>(std::numeric_limits<int>::max()))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long item_count = control->GetItemCount();
    if (item_count < 0 || static_cast<long>(row) >= item_count || static_cast<int>(column) >= control->GetColumnCount())
        return -1;

    return control->SetItem(static_cast<long>(row), static_cast<int>(column), wxString::FromUTF8(text)) ? 1 : 0;
}

int32_t ui_list_ctrl_get_item_text(uint64_t handle, uint32_t row, uint32_t column, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0 ||
        static_cast<uint64_t>(row) > static_cast<uint64_t>(std::numeric_limits<long>::max()) ||
        static_cast<uint64_t>(column) > static_cast<uint64_t>(std::numeric_limits<int>::max()))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long item_count = control->GetItemCount();
    if (item_count < 0 || static_cast<long>(row) >= item_count || static_cast<int>(column) >= control->GetColumnCount())
        return -1;

    detail::write_utf8_truncated(control->GetItemText(static_cast<long>(row), static_cast<int>(column)), buffer,
                                 capacity);
    return 1;
}

int32_t ui_list_ctrl_delete_item(uint64_t handle, uint32_t row)
{
    if (static_cast<uint64_t>(row) > static_cast<uint64_t>(std::numeric_limits<long>::max()))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long item_count = control->GetItemCount();
    if (item_count < 0 || static_cast<long>(row) >= item_count)
        return -1;

    return control->DeleteItem(static_cast<long>(row)) ? 1 : 0;
}

int32_t ui_list_ctrl_delete_all_items(uint64_t handle)
{
    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;
    return control->DeleteAllItems() ? 1 : 0;
}

int32_t ui_list_ctrl_get_item_count(uint64_t handle)
{
    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long count = control->GetItemCount();
    return count >= 0 && count <= std::numeric_limits<int32_t>::max() ? static_cast<int32_t>(count) : -1;
}

int32_t ui_list_ctrl_set_item_selected(uint64_t handle, uint32_t row, int32_t selected)
{
    if ((selected != 0 && selected != 1) ||
        static_cast<uint64_t>(row) > static_cast<uint64_t>(std::numeric_limits<long>::max()))
        return -1;

    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long item_count = control->GetItemCount();
    if (item_count < 0 || static_cast<long>(row) >= item_count)
        return -1;

    return control->SetItemState(static_cast<long>(row), selected ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED)
               ? 1
               : 0;
}

int32_t ui_list_ctrl_get_selected_item(uint64_t handle)
{
    auto* control = dynamic_cast<wxListCtrl*>(find_window(handle));
    if (!control || (control->GetWindowStyleFlag() & wxLC_REPORT) == 0 ||
        (control->GetWindowStyleFlag() & wxLC_VIRTUAL) != 0)
        return -1;

    const long selected = control->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return selected >= 0 && selected <= std::numeric_limits<int32_t>::max() ? static_cast<int32_t>(selected) : -1;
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
    if (width < 0 || height < 0)
        return -1;
    wxWindow* window = find_window(handle);
    if (!window)
        return -1;
    window->SetSize(wxSize(width, height));
    return 1;
}

int32_t ui_window_get_size(uint64_t handle, int32_t* width, int32_t* height)
{
    if (!width || !height || detail::output_ranges_overlap(width, sizeof(*width), height, sizeof(*height)))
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
    if (!x || !y || detail::output_ranges_overlap(x, sizeof(*x), y, sizeof(*y)))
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

int32_t ui_notebook_get_page_text(uint64_t notebook_handle, uint32_t index, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    detail::write_utf8_truncated(notebook->GetPageText(index), buffer, capacity);
    return 1;
}

int32_t ui_notebook_get_selection(uint64_t notebook_handle)
{
    auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    return notebook ? notebook->GetSelection() : -1;
}

int32_t ui_notebook_set_page_text(uint64_t notebook_handle, uint32_t index, const char* text)
{
    if (!text)
        return -1;
    auto* notebook = wxDynamicCast(find_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    return notebook->SetPageText(index, wxString::FromUTF8(text)) ? 1 : 0;
}

} // namespace kua::proxy_internal


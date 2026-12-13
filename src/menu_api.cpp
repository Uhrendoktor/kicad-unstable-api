#include "menu_api.h"
#include "utf8_buffer.h"

#include "kicad_unstable_api/extension_api.h"


#include <wx/menu.h>
#include <wx/menuitem.h>
#include <wx/string.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace kua::proxy_internal
{
namespace
{

wxMenu* find_menu(uint64_t menu_handle) { return resolve_menu_handle(menu_handle); }

wxMenuBar* find_menu_bar(uint64_t menu_bar_handle) { return resolve_menu_bar_handle(menu_bar_handle); }

bool output_ranges_overlap(const void* first, size_t first_size,
                           const void* second, size_t second_size)
{
    if (!first || !second || first_size == 0 || second_size == 0)
        return false;

    const std::uintptr_t first_begin = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t second_begin = reinterpret_cast<std::uintptr_t>(second);
    const std::uintptr_t maximum = std::numeric_limits<std::uintptr_t>::max();

    if (first_size > maximum - first_begin || second_size > maximum - second_begin)
        return true;

    const std::uintptr_t first_end = first_begin + first_size;
    const std::uintptr_t second_end = second_begin + second_size;
    return first_begin < second_end && second_begin < first_end;
}

std::string wx_to_utf8(const wxString& value)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    return utf8.data() ? std::string(utf8.data()) : std::string();
}

} // namespace

int32_t ui_menu_append(uint64_t menu_handle, int32_t id, const char* label, const char* help, uint32_t kind)
{
    if (!label)
        return -1;
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;
    wxItemKind item_kind = wxITEM_NORMAL;
    if (kind == KUA_UI_MENU_CHECK)
        item_kind = wxITEM_CHECK;
    else if (kind == KUA_UI_MENU_RADIO)
        item_kind = wxITEM_RADIO;
    else if (kind != KUA_UI_MENU_NORMAL)
        return -1;
    menu->Append(id, wxString::FromUTF8(label), wxString::FromUTF8(help ? help : ""), item_kind);
    return 1;
}

int32_t ui_menu_bar_get_menu_count(uint64_t menu_bar_handle)
{
    auto* bar = find_menu_bar(menu_bar_handle);
    if (!bar)
        return -1;
    const size_t count = bar->GetMenuCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max()) ? -1 : static_cast<int32_t>(count);
}

int32_t ui_menu_bar_set_label(uint64_t menu_bar_handle, uint32_t index, const char* title)
{
    if (!title)
        return -1;
    auto* bar = find_menu_bar(menu_bar_handle);
    if (!bar)
        return -1;

    if (index >= bar->GetMenuCount())
        return -1;
    bar->SetMenuLabel(index, wxString::FromUTF8(title));
    return 1;
}

int32_t ui_menu_bar_get_label(uint64_t menu_bar_handle, uint32_t index, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* bar = find_menu_bar(menu_bar_handle);
    if (!bar)
        return -1;

    if (index >= bar->GetMenuCount())
        return -1;
    detail::write_utf8_truncated(bar->GetMenuLabel(index), buffer, capacity);
    return 1;
}

int32_t ui_menu_get_item_count(uint64_t menu_handle)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;
    const size_t count = menu->GetMenuItemCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max()) ? -1 : static_cast<int32_t>(count);
}

int32_t ui_menu_insert(uint64_t menu_handle, uint32_t index, int32_t id, const char* label, const char* help,
                       uint32_t kind)
{
    if (!label)
        return -1;
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    if (index > menu->GetMenuItemCount())
        return -1;
    wxItemKind item_kind = wxITEM_NORMAL;
    if (kind == KUA_UI_MENU_CHECK)
        item_kind = wxITEM_CHECK;
    else if (kind == KUA_UI_MENU_RADIO)
        item_kind = wxITEM_RADIO;
    else if (kind != KUA_UI_MENU_NORMAL)
        return -1;
    return menu->Insert(index, id, wxString::FromUTF8(label), wxString::FromUTF8(help ? help : ""), item_kind) ? 1 : 0;
}

int32_t ui_menu_append_separator(uint64_t menu_handle)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;
    return menu->AppendSeparator() ? 1 : 0;
}

int32_t ui_menu_insert_separator(uint64_t menu_handle, uint32_t index)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    if (index > menu->GetMenuItemCount())
        return -1;
    return menu->InsertSeparator(index) ? 1 : 0;
}

int32_t ui_menu_enable(uint64_t menu_handle, int32_t id, int32_t enabled)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    if (!menu->FindItem(id))
        return -1;
    menu->Enable(id, enabled != 0);
    return 1;
}

int32_t ui_menu_check(uint64_t menu_handle, int32_t id, int32_t checked)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    wxMenuItem* item = menu->FindItem(id);
    if (!item || !item->IsCheckable())
        return -1;
    menu->Check(id, checked != 0);
    return menu->IsChecked(id) == (checked != 0) ? 1 : 0;
}

int32_t ui_menu_is_enabled(uint64_t menu_handle, int32_t id)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    return menu->FindItem(id) ? (menu->IsEnabled(id) ? 1 : 0) : -1;
}

int32_t ui_menu_is_checked(uint64_t menu_handle, int32_t id)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    wxMenuItem* item = menu->FindItem(id);
    return item && item->IsCheckable() ? (menu->IsChecked(id) ? 1 : 0) : -1;
}

int32_t ui_menu_set_label(uint64_t menu_handle, int32_t id, const char* label)
{
    if (!label)
        return -1;
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    if (!menu->FindItem(id))
        return -1;
    menu->SetLabel(id, wxString::FromUTF8(label));
    return 1;
}

int32_t ui_menu_get_label(uint64_t menu_handle, int32_t id, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;

    if (!menu->FindItem(id))
        return -1;
    detail::write_utf8_truncated(menu->GetLabel(id), buffer, capacity);
    return 1;
}

int32_t ui_menu_get_item_details(uint64_t menu_handle, uint32_t index,
                                 int32_t* item_id, uint32_t* kind,
                                 int32_t* enabled, int32_t* checked, int32_t* has_submenu,
                                 char* label, uint32_t label_capacity,
                                 char* help, uint32_t help_capacity)
{
    if (!item_id || !kind || !enabled || !checked || !has_submenu ||
        !label || label_capacity == 0 || !help || help_capacity == 0)
        return -1;

    const void* scalar_outputs[] = { item_id, kind, enabled, checked, has_submenu };
    const size_t scalar_sizes[] = {
        sizeof(*item_id), sizeof(*kind), sizeof(*enabled), sizeof(*checked), sizeof(*has_submenu)
    };

    for (size_t i = 0; i < 5; ++i)
    {
        for (size_t j = i + 1; j < 5; ++j)
        {
            if (output_ranges_overlap(scalar_outputs[i], scalar_sizes[i], scalar_outputs[j], scalar_sizes[j]))
                return -1;
        }

        if (output_ranges_overlap(scalar_outputs[i], scalar_sizes[i], label, label_capacity) ||
            output_ranges_overlap(scalar_outputs[i], scalar_sizes[i], help, help_capacity))
            return -1;
    }

    if (output_ranges_overlap(label, label_capacity, help, help_capacity))
        return -1;

    wxMenu* menu = find_menu(menu_handle);
    if (!menu || index >= menu->GetMenuItemCount())
        return -1;

    wxMenuItem* item = menu->FindItemByPosition(index);
    if (!item)
        return -1;

    const std::string label_text = wx_to_utf8(item->GetItemLabelText());
    const std::string help_text = wx_to_utf8(item->GetHelp());

    // Preflight both buffers before writing any result so failure is all-or-nothing.
    if (label_text.size() >= label_capacity || help_text.size() >= help_capacity)
        return -1;

    uint32_t item_kind = KUA_UI_MENU_NORMAL;
    if (item->IsSeparator())
        item_kind = KUA_UI_MENU_SEPARATOR;
    else if (item->GetKind() == wxITEM_CHECK)
        item_kind = KUA_UI_MENU_CHECK;
    else if (item->GetKind() == wxITEM_RADIO)
        item_kind = KUA_UI_MENU_RADIO;
    else if (item->GetKind() != wxITEM_NORMAL)
        return -1;

    const int32_t item_enabled = item->IsEnabled() ? 1 : 0;
    const int32_t item_checked = item->IsCheckable() && item->IsChecked() ? 1 : 0;
    const int32_t item_has_submenu = item->GetSubMenu() ? 1 : 0;

    // The capacity check above makes these copies infallible.
    detail::write_string_exact(label_text, label, label_capacity);
    detail::write_string_exact(help_text, help, help_capacity);
    *item_id = item->GetId();
    *kind = item_kind;
    *enabled = item_enabled;
    *checked = item_checked;
    *has_submenu = item_has_submenu;
    return 1;
}

bool native_menu_can_attach_submenu(wxMenu* parent, wxMenu* submenu, int32_t id)
{
    return parent && submenu && parent != submenu && !submenu->IsAttached() && !submenu->GetParent() &&
           !parent->FindChildItem(id);
}

bool native_menu_can_attach_to_bar(wxMenu* menu) { return menu && !menu->IsAttached() && !menu->GetParent(); }

int32_t native_menu_append_submenu(wxMenu* parent, wxMenu* submenu, int32_t id, const char* label, const char* help)
{
    if (!parent || !submenu || !label)
        return -1;

    wxMenuItem* item = parent->Append(id, wxString::FromUTF8(label), submenu, wxString::FromUTF8(help ? help : ""));
    return item ? 1 : 0;
}

int32_t native_menu_insert_submenu(wxMenu* parent, uint32_t index, wxMenu* submenu, int32_t id, const char* label,
                                   const char* help)
{
    if (!parent || !submenu || !label)
        return -1;
    if (index > parent->GetMenuItemCount())
        return -1;

    wxMenuItem* item =
        parent->Insert(index, id, wxString::FromUTF8(label), submenu, wxString::FromUTF8(help ? help : ""));
    return item ? 1 : 0;
}

int32_t native_menu_bar_append(wxMenuBar* bar, wxMenu* menu, const char* title)
{
    if (!bar || !menu || !title)
        return -1;
    return bar->Append(menu, wxString::FromUTF8(title)) ? 1 : 0;
}

int32_t native_menu_bar_insert(wxMenuBar* bar, uint32_t index, wxMenu* menu, const char* title)
{
    if (!bar || !menu || !title)
        return -1;
    if (index > bar->GetMenuCount())
        return -1;
    return bar->Insert(index, menu, wxString::FromUTF8(title)) ? 1 : 0;
}

wxMenu* native_menu_bar_remove(wxMenuBar* bar, uint32_t index) { return bar ? bar->Remove(index) : nullptr; }

wxMenu* native_menu_bar_get_menu(wxMenuBar* bar, uint32_t index)
{
    return bar && index < bar->GetMenuCount() ? bar->GetMenu(index) : nullptr;
}

int32_t native_menu_bar_replace(wxMenuBar* bar, uint32_t index, wxMenu* menu, const char* title,
                                wxMenu** displaced_menu)
{
    if (!bar || !menu || !title || !displaced_menu)
        return -1;
    if (index >= bar->GetMenuCount())
        return -1;

    // wxMenuBar::Replace transfers the previous menu back to the caller.
    wxMenu* displaced = bar->Replace(index, menu, wxString::FromUTF8(title));
    if (!displaced)
        return 0;

    // The base wxMenuBar implementation does not apply the title argument.
    bar->SetMenuLabel(index, wxString::FromUTF8(title));
    *displaced_menu = displaced;
    return 1;
}

} // namespace kua::proxy_internal


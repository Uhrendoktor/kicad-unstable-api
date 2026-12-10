#include "menu_api.h"

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_SYNTHETIC_ABI)

namespace kua::proxy_internal
{

int32_t ui_menu_append(uint64_t, int32_t, const char*, const char*, uint32_t) { return -1; }

int32_t ui_menu_bar_get_menu_count(uint64_t) { return -1; }

int32_t ui_menu_bar_set_label(uint64_t, uint32_t, const char*) { return -1; }

int32_t ui_menu_bar_get_label(uint64_t, uint32_t, char*, uint32_t) { return -1; }

int32_t ui_menu_get_item_count(uint64_t) { return -1; }

int32_t ui_menu_insert(uint64_t, uint32_t, int32_t, const char*, const char*, uint32_t) { return -1; }

int32_t ui_menu_append_separator(uint64_t) { return -1; }

int32_t ui_menu_insert_separator(uint64_t, uint32_t) { return -1; }

int32_t ui_menu_enable(uint64_t, int32_t, int32_t) { return -1; }

int32_t ui_menu_check(uint64_t, int32_t, int32_t) { return -1; }

int32_t ui_menu_is_enabled(uint64_t, int32_t) { return -1; }

int32_t ui_menu_is_checked(uint64_t, int32_t) { return -1; }

int32_t ui_menu_set_label(uint64_t, int32_t, const char*) { return -1; }

int32_t ui_menu_get_label(uint64_t, int32_t, char*, uint32_t) { return -1; }

} // namespace kua::proxy_internal

#else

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

wxMenu* find_menu(uint64_t menu_handle)
{
    return static_cast<wxMenu*>(resolve_menu_handle(menu_handle));
}

wxMenuBar* find_menu_bar(uint64_t menu_bar_handle)
{
    return static_cast<wxMenuBar*>(resolve_menu_bar_handle(menu_bar_handle));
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

int32_t ui_menu_append(uint64_t menu_handle, int32_t id, const char* label,
                       const char* help, uint32_t kind)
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
    menu->Append(id, wxString::FromUTF8(label),
        wxString::FromUTF8(help ? help : ""), item_kind);
    return 1;
}

int32_t ui_menu_bar_get_menu_count(uint64_t menu_bar_handle)
{
    auto* bar = find_menu_bar(menu_bar_handle);
    if (!bar)
        return -1;
    const size_t count = bar->GetMenuCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max())
        ? -1 : static_cast<int32_t>(count);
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

int32_t ui_menu_bar_get_label(uint64_t menu_bar_handle, uint32_t index,
                              char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* bar = find_menu_bar(menu_bar_handle);
    if (!bar)
        return -1;
    
    if (index >= bar->GetMenuCount())
        return -1;
    copy_utf8_to_buffer(bar->GetMenuLabel(index), buffer, capacity);
    return 1;
}

int32_t ui_menu_get_item_count(uint64_t menu_handle)
{
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;
    const size_t count = menu->GetMenuItemCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max())
        ? -1 : static_cast<int32_t>(count);
}

int32_t ui_menu_insert(uint64_t menu_handle, uint32_t index, int32_t id,
                       const char* label, const char* help, uint32_t kind)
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
    return menu->Insert(index, id, wxString::FromUTF8(label),
                        wxString::FromUTF8(help ? help : ""), item_kind) ? 1 : 0;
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

int32_t ui_menu_get_label(uint64_t menu_handle, int32_t id,
                          char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    auto* menu = find_menu(menu_handle);
    if (!menu)
        return -1;
    
    if (!menu->FindItem(id))
        return -1;
    copy_utf8_to_buffer(menu->GetLabel(id), buffer, capacity);
    return 1;
}

} // namespace kua::proxy_internal

#endif

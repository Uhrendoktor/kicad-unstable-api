#include "property_grid_api.h"

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_SYNTHETIC_ABI)

namespace kua::proxy_internal
{

int32_t ui_property_grid_append_string(uint64_t, const char*, const char*, const char*) { return -1; }
int32_t ui_property_grid_append_bool(uint64_t, const char*, const char*, int32_t) { return -1; }
int32_t ui_property_grid_append_int(uint64_t, const char*, const char*, int64_t) { return -1; }
int32_t ui_property_grid_append_float(uint64_t, const char*, const char*, double) { return -1; }
int32_t ui_property_grid_set_string(uint64_t, const char*, const char*) { return -1; }
int32_t ui_property_grid_get_string(uint64_t, const char*, char*, uint32_t) { return -1; }
int32_t ui_property_grid_delete(uint64_t, const char*) { return -1; }
int32_t ui_property_grid_set_bool(uint64_t, const char*, int32_t) { return -1; }
int32_t ui_property_grid_get_bool(uint64_t, const char*, int32_t*) { return -1; }
int32_t ui_property_grid_set_int(uint64_t, const char*, int64_t) { return -1; }
int32_t ui_property_grid_get_int(uint64_t, const char*, int64_t*) { return -1; }
int32_t ui_property_grid_set_float(uint64_t, const char*, double) { return -1; }
int32_t ui_property_grid_get_float(uint64_t, const char*, double*) { return -1; }
int32_t ui_property_grid_set_label(uint64_t, const char*, const char*) { return -1; }
int32_t ui_property_grid_get_label(uint64_t, const char*, char*, uint32_t) { return -1; }
int32_t ui_property_grid_set_help(uint64_t, const char*, const char*) { return -1; }
int32_t ui_property_grid_get_help(uint64_t, const char*, char*, uint32_t) { return -1; }
int32_t ui_property_grid_set_attribute_string(uint64_t, const char*, const char*, const char*) { return -1; }
int32_t ui_property_grid_get_attribute_string(uint64_t, const char*, const char*, char*, uint32_t) { return -1; }
int32_t ui_property_grid_set_attribute_bool(uint64_t, const char*, const char*, int32_t) { return -1; }
int32_t ui_property_grid_get_attribute_bool(uint64_t, const char*, const char*, int32_t*) { return -1; }
int32_t ui_property_grid_set_attribute_int(uint64_t, const char*, const char*, int64_t) { return -1; }
int32_t ui_property_grid_get_attribute_int(uint64_t, const char*, const char*, int64_t*) { return -1; }
int32_t ui_property_grid_set_attribute_float(uint64_t, const char*, const char*, double) { return -1; }
int32_t ui_property_grid_get_attribute_float(uint64_t, const char*, const char*, double*) { return -1; }
int32_t ui_property_grid_clear_attribute(uint64_t, const char*, const char*) { return -1; }
int32_t ui_property_grid_append_category(uint64_t, const char*, const char*) { return -1; }
int32_t ui_property_grid_append_string_in_category(uint64_t, const char*, const char*, const char*, const char*) { return -1; }
int32_t ui_property_grid_append_bool_in_category(uint64_t, const char*, const char*, const char*, int32_t) { return -1; }
int32_t ui_property_grid_append_int_in_category(uint64_t, const char*, const char*, const char*, int64_t) { return -1; }
int32_t ui_property_grid_append_float_in_category(uint64_t, const char*, const char*, const char*, double) { return -1; }
int32_t ui_property_grid_insert_string_before(uint64_t, const char*, const char*, const char*, const char*) { return -1; }
int32_t ui_property_grid_insert_bool_before(uint64_t, const char*, const char*, const char*, int32_t) { return -1; }
int32_t ui_property_grid_insert_int_before(uint64_t, const char*, const char*, const char*, int64_t) { return -1; }
int32_t ui_property_grid_insert_float_before(uint64_t, const char*, const char*, const char*, double) { return -1; }
int32_t ui_property_grid_get_property_index(uint64_t, const char*) { return -1; }

} // namespace kua::proxy_internal

#else

#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>


namespace kua::proxy_internal
{

void PropertyGridEventHandler::on_property_grid_event(wxPropertyGridEvent& event)
{
    const auto keep_alive = shared_from_this();
    if (callback && gui_thread_callbacks_enabled())
    {
        // GetPropertyName() returns wxString by value. In a UTF-8 wxWidgets
        // build, utf8_str() is a non-owning view into that string, so keep the
        // source wxString alive until the extension callback has copied the data.
        const wxString property_name = event.GetPropertyName();
        const wxScopedCharBuffer property_name_utf8 = property_name.utf8_str();
        callback(grid_handle, event_kind,
                 property_name_utf8.data() ? property_name_utf8.data() : "", user_data);
    }
    (void)keep_alive;
    event.Skip();
}

void PropertyGridEventHandler::on_property_grid_changing_event(wxPropertyGridEvent& event)
{
    const auto keep_alive = shared_from_this();
    if (changing_callback && gui_thread_callbacks_enabled())
    {
        const wxString property_name = event.GetPropertyName();
        const wxVariant pending_value = event.GetValue();
        const wxString proposed_value = pending_value.MakeString();
        const wxScopedCharBuffer property_name_utf8 = property_name.utf8_str();
        const wxScopedCharBuffer proposed_value_utf8 = proposed_value.utf8_str();

        int32_t decision = 0;
        try
        {
            decision = changing_callback(
                grid_handle,
                property_name_utf8.data() ? property_name_utf8.data() : "",
                proposed_value_utf8.data() ? proposed_value_utf8.data() : "",
                user_data);
        }
        catch (...)
        {
            // A failed extension callback must not commit an unvalidated value.
            decision = 0;
        }

        if (decision == 1)
        {
            event.Skip();
        }
        else if (event.CanVeto())
        {
            event.Veto();
        }
        // Do not Skip a non-vetoable rejection: consume the event rather
        // than allowing the property's default handler to commit the edit.
    }
    else
    {
        event.Skip();
    }
    (void)keep_alive;
}

bool bind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                              PropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

#define KUA_BIND_PROPERTY_GRID_EVENT(KIND, WX_EVENT, HANDLER) \\
    case KIND: \\
        event_target->Bind(WX_EVENT, &PropertyGridEventHandler::HANDLER, handler); \\
        return true
    switch (event_kind)
    {
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_SELECTED, wxEVT_PG_SELECTED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_CHANGED, wxEVT_PG_CHANGED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_HIGHLIGHTED, wxEVT_PG_HIGHLIGHTED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_RIGHT_CLICK, wxEVT_PG_RIGHT_CLICK,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_PAGE_CHANGED, wxEVT_PG_PAGE_CHANGED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED, wxEVT_PG_ITEM_COLLAPSED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_EXPANDED, wxEVT_PG_ITEM_EXPANDED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_DOUBLE_CLICK, wxEVT_PG_DOUBLE_CLICK,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN, wxEVT_PG_LABEL_EDIT_BEGIN,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING, wxEVT_PG_LABEL_EDIT_ENDING,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG, wxEVT_PG_COL_BEGIN_DRAG,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING, wxEVT_PG_COL_DRAGGING,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG, wxEVT_PG_COL_END_DRAG,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(kUiPropertyGridChangingEvent, wxEVT_PG_CHANGING,
                                     on_property_grid_changing_event);
        default:
            return false;
    }
#undef KUA_BIND_PROPERTY_GRID_EVENT
}

bool unbind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                                PropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

#define KUA_UNBIND_PROPERTY_GRID_EVENT(KIND, WX_EVENT, HANDLER) \\
    case KIND: \\
        return event_target->Unbind(WX_EVENT, &PropertyGridEventHandler::HANDLER, handler)
    switch (event_kind)
    {
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_SELECTED, wxEVT_PG_SELECTED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_CHANGED, wxEVT_PG_CHANGED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_HIGHLIGHTED, wxEVT_PG_HIGHLIGHTED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_RIGHT_CLICK, wxEVT_PG_RIGHT_CLICK,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_PAGE_CHANGED, wxEVT_PG_PAGE_CHANGED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED, wxEVT_PG_ITEM_COLLAPSED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_EXPANDED, wxEVT_PG_ITEM_EXPANDED,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_DOUBLE_CLICK, wxEVT_PG_DOUBLE_CLICK,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN, wxEVT_PG_LABEL_EDIT_BEGIN,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING, wxEVT_PG_LABEL_EDIT_ENDING,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG, wxEVT_PG_COL_BEGIN_DRAG,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING, wxEVT_PG_COL_DRAGGING,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG, wxEVT_PG_COL_END_DRAG,
                                       on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(kUiPropertyGridChangingEvent, wxEVT_PG_CHANGING,
                                       on_property_grid_changing_event);
        default:
            return false;
    }
#undef KUA_UNBIND_PROPERTY_GRID_EVENT
}

namespace
{

wxPropertyGrid* find_grid(uint64_t grid_handle)
{
    if (!gui_thread_callbacks_enabled())
        return nullptr;
    return static_cast<wxPropertyGrid*>(resolve_property_grid_handle(grid_handle));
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

int32_t ui_property_grid_append_string(uint64_t grid_handle, const char* label,
                                       const char* name, const char* value)
{
    if (!gui_thread_callbacks_enabled() || !label || !name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    grid->Append(new wxStringProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                                      wxString::FromUTF8(value)));
    return 1;
}

int32_t ui_property_grid_append_bool(uint64_t grid_handle, const char* label,
                                     const char* name, int32_t value)
{
    if (!gui_thread_callbacks_enabled() || !label || !name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    grid->Append(
        new wxBoolProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value != 0));
    return 1;
}

int32_t ui_property_grid_append_int(uint64_t grid_handle, const char* label,
                                    const char* name, int64_t value)
{
    if (!gui_thread_callbacks_enabled() || !label || !name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    grid->Append(
        new wxIntProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                          static_cast<long>(value)));
    return 1;
}

int32_t ui_property_grid_append_float(uint64_t grid_handle, const char* label,
                                      const char* name, double value)
{
    if (!gui_thread_callbacks_enabled() || !label || !name || !std::isfinite(value))
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    grid->Append(
        new wxFloatProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value));
    return 1;
}

int32_t ui_property_grid_set_string(uint64_t grid_handle, const char* name, const char* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    grid->SetPropertyValue(
        wxString::FromUTF8(name), wxString::FromUTF8(value));
    return 1;
}

int32_t ui_property_grid_get_string(uint64_t grid_handle, const char* name,
                                    char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !name || !buffer || capacity == 0)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyValueAsString(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_delete(uint64_t grid_handle, const char* name)
{
    if (!gui_thread_callbacks_enabled() || !name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    const wxString property_name = wxString::FromUTF8(name);
    if (!grid->GetProperty(property_name))
        return 0;
    grid->DeleteProperty(property_name);
    return 1;
}

int32_t ui_property_grid_set_bool(uint64_t grid_handle, const char* name, int32_t value)
{
    if (!gui_thread_callbacks_enabled() || !name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("bool"))
        return 0;
    grid->SetPropertyValue(property, value != 0);
    return 1;
}

int32_t ui_property_grid_get_bool(uint64_t grid_handle, const char* name, int32_t* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("bool"))
        return 0;
    *value = current.GetBool() ? 1 : 0;
    return 1;
}

int32_t ui_property_grid_set_int(uint64_t grid_handle, const char* name, int64_t value)
{
    if (!gui_thread_callbacks_enabled() || !name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("long"))
        return 0;
    grid->SetPropertyValue(property, static_cast<long>(value));
    return 1;
}

int32_t ui_property_grid_get_int(uint64_t grid_handle, const char* name, int64_t* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("long"))
        return 0;
    *value = static_cast<int64_t>(current.GetLong());
    return 1;
}

int32_t ui_property_grid_set_float(uint64_t grid_handle, const char* name, double value)
{
    if (!gui_thread_callbacks_enabled() || !name || !std::isfinite(value))
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("double"))
        return 0;
    grid->SetPropertyValue(property, value);
    return 1;
}

int32_t ui_property_grid_get_float(uint64_t grid_handle, const char* name, double* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant current = grid->GetPropertyValue(property);
    if (!current.IsType("double"))
        return 0;
    *value = current.GetDouble();
    return 1;
}

int32_t ui_property_grid_set_label(uint64_t grid_handle, const char* name, const char* label)
{
    if (!gui_thread_callbacks_enabled() || !name || !label)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyLabel(property, wxString::FromUTF8(label));
    return 1;
}

int32_t ui_property_grid_get_label(uint64_t grid_handle, const char* name,
                                   char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !name || !buffer || capacity == 0)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyLabel(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_set_help(uint64_t grid_handle, const char* name, const char* help)
{
    if (!gui_thread_callbacks_enabled() || !name || !help)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyHelpString(property, wxString::FromUTF8(help));
    return 1;
}

int32_t ui_property_grid_get_help(uint64_t grid_handle, const char* name,
                                  char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !name || !buffer || capacity == 0)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyHelpString(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_set_attribute_string(uint64_t grid_handle, const char* name,
                                              const char* attribute, const char* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute),
                               wxVariant(wxString::FromUTF8(value)));
    return 1;
}

int32_t ui_property_grid_get_attribute_string(uint64_t grid_handle, const char* name,
                                              const char* attribute, char* buffer,
                                              uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute ||
        !buffer || capacity == 0)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant value = grid->GetPropertyAttribute(property, wxString::FromUTF8(attribute));
    if (!value.IsType("string"))
        return 0;
    copy_utf8_to_buffer(value.GetString(), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_set_attribute_bool(uint64_t grid_handle, const char* name,
                                            const char* attribute, int32_t value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant(value != 0));
    return 1;
}

int32_t ui_property_grid_get_attribute_bool(uint64_t grid_handle, const char* name,
                                            const char* attribute, int32_t* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant variant = grid->GetPropertyAttribute(property, wxString::FromUTF8(attribute));
    if (!variant.IsType("bool"))
        return 0;
    *value = variant.GetBool() ? 1 : 0;
    return 1;
}

int32_t ui_property_grid_set_attribute_int(uint64_t grid_handle, const char* name,
                                           const char* attribute, int64_t value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute),
                               wxVariant(static_cast<long>(value)));
    return 1;
}

int32_t ui_property_grid_get_attribute_int(uint64_t grid_handle, const char* name,
                                           const char* attribute, int64_t* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant variant = grid->GetPropertyAttribute(property, wxString::FromUTF8(attribute));
    if (!variant.IsType("long"))
        return 0;
    *value = static_cast<int64_t>(variant.GetLong());
    return 1;
}

int32_t ui_property_grid_set_attribute_float(uint64_t grid_handle, const char* name,
                                             const char* attribute, double value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute || !std::isfinite(value))
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant(value));
    return 1;
}

int32_t ui_property_grid_get_attribute_float(uint64_t grid_handle, const char* name,
                                             const char* attribute, double* value)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    const wxVariant variant = grid->GetPropertyAttribute(property, wxString::FromUTF8(attribute));
    if (!variant.IsType("double"))
        return 0;
    *value = variant.GetDouble();
    return 1;
}

int32_t ui_property_grid_clear_attribute(uint64_t grid_handle, const char* name,
                                         const char* attribute)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name || !attribute || !*attribute)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant());
    return 1;
}

int32_t ui_property_grid_append_category(uint64_t grid_handle, const char* label,
                                         const char* name)
{
    if (!gui_thread_callbacks_enabled() || !label || !name || !*name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    const wxString property_name = wxString::FromUTF8(name);
    if (grid->GetProperty(property_name))
        return -1;
    wxPGProperty* category = grid->Append(
        new wxPropertyCategory(wxString::FromUTF8(label), property_name));
    return category && category->IsCategory() ? 1 : -1;
}

int32_t ui_property_grid_append_string_in_category(uint64_t grid_handle, const char* category_name,
                                                    const char* label, const char* name,
                                                    const char* value)
{
    if (!gui_thread_callbacks_enabled() || !category_name || !*category_name ||
        !label || !name || !*name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* parent = grid->GetProperty(wxString::FromUTF8(category_name));
    if (!parent || !parent->IsCategory() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* property = grid->AppendIn(parent,
        new wxStringProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                             wxString::FromUTF8(value)));
    if (!property)
        return -1;
    grid->Refresh();
    return 1;
}

int32_t ui_property_grid_append_bool_in_category(uint64_t grid_handle, const char* category_name,
                                                 const char* label, const char* name, int32_t value)
{
    if (!gui_thread_callbacks_enabled() || !category_name || !*category_name ||
        !label || !name || !*name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* parent = grid->GetProperty(wxString::FromUTF8(category_name));
    if (!parent || !parent->IsCategory() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* property = grid->AppendIn(parent,
        new wxBoolProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value != 0));
    if (!property)
        return -1;
    grid->Refresh();
    return 1;
}

int32_t ui_property_grid_append_int_in_category(uint64_t grid_handle, const char* category_name,
                                                const char* label, const char* name, int64_t value)
{
    if (!gui_thread_callbacks_enabled() || !category_name || !*category_name ||
        !label || !name || !*name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* parent = grid->GetProperty(wxString::FromUTF8(category_name));
    if (!parent || !parent->IsCategory() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* property = grid->AppendIn(parent,
        new wxIntProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                          static_cast<long>(value)));
    if (!property)
        return -1;
    grid->Refresh();
    return 1;
}

int32_t ui_property_grid_append_float_in_category(uint64_t grid_handle, const char* category_name,
                                                  const char* label, const char* name, double value)
{
    if (!gui_thread_callbacks_enabled() || !category_name || !*category_name ||
        !label || !name || !*name || !std::isfinite(value))
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* parent = grid->GetProperty(wxString::FromUTF8(category_name));
    if (!parent || !parent->IsCategory() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* property = grid->AppendIn(parent,
        new wxFloatProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value));
    if (!property)
        return -1;
    grid->Refresh();
    return 1;
}

int32_t ui_property_grid_get_property_index(uint64_t grid_handle, const char* name)
{
    if (!gui_thread_callbacks_enabled() || !name || !*name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property || !property->GetParent() ||
        property->GetIndexInParent() > static_cast<unsigned int>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(property->GetIndexInParent());
}


int32_t ui_property_grid_insert_string_before(uint64_t grid_handle, const char* before_name,
                                              const char* label, const char* name,
                                              const char* value)
{
    if (!gui_thread_callbacks_enabled() || !before_name || !*before_name ||
        !label || !name || !*name || !value)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* before = grid->GetProperty(wxString::FromUTF8(before_name));
    if (!before || !before->GetParent() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* inserted = grid->Insert(before,
        new wxStringProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                             wxString::FromUTF8(value)));
    return inserted ? 1 : -1;
}

int32_t ui_property_grid_insert_bool_before(uint64_t grid_handle, const char* before_name,
                                            const char* label, const char* name, int32_t value)
{
    if (!gui_thread_callbacks_enabled() || !before_name || !*before_name ||
        !label || !name || !*name)
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* before = grid->GetProperty(wxString::FromUTF8(before_name));
    if (!before || !before->GetParent() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* inserted = grid->Insert(before,
        new wxBoolProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value != 0));
    return inserted ? 1 : -1;
}

int32_t ui_property_grid_insert_int_before(uint64_t grid_handle, const char* before_name,
                                           const char* label, const char* name, int64_t value)
{
    if (!gui_thread_callbacks_enabled() || !before_name || !*before_name ||
        !label || !name || !*name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* before = grid->GetProperty(wxString::FromUTF8(before_name));
    if (!before || !before->GetParent() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* inserted = grid->Insert(before,
        new wxIntProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                          static_cast<long>(value)));
    return inserted ? 1 : -1;
}

int32_t ui_property_grid_insert_float_before(uint64_t grid_handle, const char* before_name,
                                             const char* label, const char* name, double value)
{
    if (!gui_thread_callbacks_enabled() || !before_name || !*before_name ||
        !label || !name || !*name || !std::isfinite(value))
        return -1;
        auto* grid = find_grid(grid_handle);
    if (!grid)
        return -1;
    wxPGProperty* before = grid->GetProperty(wxString::FromUTF8(before_name));
    if (!before || !before->GetParent() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* inserted = grid->Insert(before,
        new wxFloatProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value));
    return inserted ? 1 : -1;
}



} // namespace kua::proxy_internal

#endif

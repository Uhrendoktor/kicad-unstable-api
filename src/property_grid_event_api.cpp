#include "property_grid_api.h"
#include "callback_guard.h"

#include <wx/propgrid/propgrid.h>
#include <wx/string.h>

namespace kua::proxy_internal
{

void PropertyGridEventHandler::on_property_grid_event(wxPropertyGridEvent& event)
{
    const auto keep_alive = shared_from_this();
    if (callback && gui_thread_callbacks_enabled()) {
        // GetPropertyName() returns wxString by value. In a UTF-8 wxWidgets
        // build, utf8_str() is a non-owning view into that string, so keep the
        // source wxString alive until the extension callback has copied the data.
        const wxString property_name = event.GetPropertyName();
        const wxScopedCharBuffer property_name_utf8 = property_name.utf8_str();
        detail::invoke_extension_callback("PropertyGrid event", callback, grid_handle, event_kind,
                                          property_name_utf8.data() ? property_name_utf8.data() : "", user_data);
    }
    (void)keep_alive;
    event.Skip();
}

void PropertyGridEventHandler::on_property_grid_changing_event(wxPropertyGridEvent& event)
{
    const auto keep_alive = shared_from_this();
    if (changing_callback && gui_thread_callbacks_enabled()) {
        const wxString property_name = event.GetPropertyName();
        const wxVariant pending_value = event.GetValue();
        const wxString proposed_value = pending_value.MakeString();
        const wxScopedCharBuffer property_name_utf8 = property_name.utf8_str();
        const wxScopedCharBuffer proposed_value_utf8 = proposed_value.utf8_str();

        // A throwing callback returns zero from the guard and therefore vetoes
        // the change rather than committing a value the extension did not accept.
        const int32_t decision =
            detail::invoke_extension_callback("PropertyGrid changing event", changing_callback, grid_handle,
                                              property_name_utf8.data() ? property_name_utf8.data() : "",
                                              proposed_value_utf8.data() ? proposed_value_utf8.data() : "", user_data);

        if (decision == 1) {
            event.Skip();
        } else if (event.CanVeto()) {
            event.Veto();
        }
        // Do not Skip a non-vetoable rejection: consume the event rather
        // than allowing the property's default handler to commit the edit.
    } else {
        event.Skip();
    }
    (void)keep_alive;
}

// The proxy passes the panel event target only after validating the grid, owner and editor frame.
bool bind_property_grid_event(wxWindow* event_target, uint32_t event_kind, PropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

#define KUA_BIND_PROPERTY_GRID_EVENT(KIND, WX_EVENT, HANDLER)                                                          \
    case KIND:                                                                                                         \
        event_target->Bind(WX_EVENT, &PropertyGridEventHandler::HANDLER, handler);                                     \
        return true
    switch (event_kind) {
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_SELECTED, wxEVT_PG_SELECTED, on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_CHANGED, wxEVT_PG_CHANGED, on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_HIGHLIGHTED, wxEVT_PG_HIGHLIGHTED, on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_RIGHT_CLICK, wxEVT_PG_RIGHT_CLICK, on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_PAGE_CHANGED, wxEVT_PG_PAGE_CHANGED, on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED, wxEVT_PG_ITEM_COLLAPSED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_ITEM_EXPANDED, wxEVT_PG_ITEM_EXPANDED,
                                     on_property_grid_event);
        KUA_BIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_DOUBLE_CLICK, wxEVT_PG_DOUBLE_CLICK, on_property_grid_event);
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
        KUA_BIND_PROPERTY_GRID_EVENT(kUiPropertyGridChangingEvent, wxEVT_PG_CHANGING, on_property_grid_changing_event);
    default:
        return false;
    }
#undef KUA_BIND_PROPERTY_GRID_EVENT
}

bool unbind_property_grid_event(wxWindow* event_target, uint32_t event_kind, PropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

#define KUA_UNBIND_PROPERTY_GRID_EVENT(KIND, WX_EVENT, HANDLER)                                                        \
    case KIND:                                                                                                         \
        return event_target->Unbind(WX_EVENT, &PropertyGridEventHandler::HANDLER, handler)
    switch (event_kind) {
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_SELECTED, wxEVT_PG_SELECTED, on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_CHANGED, wxEVT_PG_CHANGED, on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_HIGHLIGHTED, wxEVT_PG_HIGHLIGHTED, on_property_grid_event);
        KUA_UNBIND_PROPERTY_GRID_EVENT(KUA_UI_PROPERTY_GRID_RIGHT_CLICK, wxEVT_PG_RIGHT_CLICK, on_property_grid_event);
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

} // namespace kua::proxy_internal

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_SYNTHETIC_ABI)
#  include "synthetic_kiface.hpp"
#else
#  include <kiway.h>
#  include <eda_draw_frame.h>
#  include <base_screen.h>
#  if defined(KUA_BUILD_EDITOR_PCB)
#    include <board.h>
#    include <pcb_base_frame.h>
#  else
#    include <sch_screen.h>
#    include <sch_edit_frame.h>
#    include <sch_sheet_path.h>
#  endif
#  include <wx/app.h>
#  include <wx/thread.h>
#  include <wx/weakref.h>
#  include <wx/dialog.h>
#  include <wx/frame.h>
#  include <wx/panel.h>
#  include <wx/notebook.h>
#  include <wx/button.h>
#  include <wx/textctrl.h>
#  include <wx/checkbox.h>
#  include <wx/choice.h>
#  include <wx/stattext.h>
#  include <wx/sizer.h>
#  include <wx/menu.h>
#  include <wx/eventfilter.h>
#  include <wx/event.h>
#  include <wx/aui/aui.h>
#  include <wx/propgrid/propgrid.h>
#  include <wx/propgrid/advprops.h>
#  include <widgets/properties_panel.h>
#  include <view/view.h>
#  include <view/view_overlay.h>
#  include <geometry/eda_angle.h>
#  include <gal/color4d.h>
#  include <wx/string.h>
#  include <wx/image.h>
#  include <wx/bitmap.h>
#  include <tool/selection.h>
#  include <tool/tools_holder.h>
#  include <eda_item.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <cstring>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#  define NOMINMAX
#  include <windows.h>
using KUA_ModuleHandle = HMODULE;
#else
#  include <dlfcn.h>
using KUA_ModuleHandle = void*;
#endif

#if defined(_WIN32)
#  define KUA_EXPORT __declspec(dllexport)
#else
#  define KUA_EXPORT __attribute__((visibility("default")))
#endif

extern "C" KUA_EXPORT KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program);

namespace
{
#if defined(KUA_BUILD_EDITOR_PCB)
constexpr uint32_t kEditorKind = KUA_EDITOR_PCB;
#else
constexpr uint32_t kEditorKind = KUA_EDITOR_SCHEMATIC;
#endif

bool is_primary_editor_frame(int class_id)
{
#if defined(KUA_SYNTHETIC_ABI)
    // The synthetic harness models the primary editor frame with class ID 123.
    return class_id == 123;
#elif defined(KUA_BUILD_EDITOR_PCB)
    return class_id == FRAME_PCB_EDITOR;
#else
    return class_id == FRAME_SCH;
#endif
}

struct LoadedExtension
{
    KUA_ModuleHandle handle{};
    const KUA_ExtensionApi* api{};
};

std::vector<LoadedExtension> g_extensions;
KUA_HostApi g_host_api{};
KUA_ModuleHandle g_original_handle{};
KIFACE* g_original_kiface{};
bool g_extensions_initialized = false;
bool g_extensions_shutdown = false;
std::atomic<bool> g_gui_callbacks_enabled{true};

#if !defined(KUA_SYNTHETIC_ABI)
bool on_gui_thread();
struct OverlayState
{
    void* frame{};
    EDA_DRAW_PANEL_GAL* canvas{};
    KIGFX::VIEW* view{};
    std::shared_ptr<KIGFX::VIEW_OVERLAY> overlay;
};

std::unordered_map<uint64_t, std::unique_ptr<OverlayState>> g_overlays;
uint64_t g_next_overlay_handle = 1;
struct EditorFrameState { EDA_DRAW_PANEL_GAL* canvas{}; KIGFX::VIEW* view{}; };
std::unordered_map<void*, EditorFrameState> g_editor_frames;

enum class UiHandleKind { Window, Sizer, MenuBar, Menu, AuiManager, PropertyGrid };

// Private event kind used only to share lifetime-safe binding-token cleanup.
constexpr uint32_t kUiPropertyGridChangingEvent = 0xFFFFFFFFu;

struct UiHandleEntry
{
    UiHandleKind kind{};
    void* pointer{};
    void* frame{};
    wxWindow* owner_window{};
    wxSizer* parent_sizer{};
    bool menu_owned{};
    bool menu_attached{};
    uint64_t menu_parent{};
};

struct KuaMenuEventHandler : public wxEvtHandler
{
    KUA_GuiCallback callback{};
    void* user_data{};

    void on_menu(wxCommandEvent&)
    {
        if (callback)
            callback(user_data);
    }
};

struct MenuBindingEntry
{
    wxWindow* frame{};
    int id{};
    std::unique_ptr<KuaMenuEventHandler> handler;
};

struct KuaPropertyGridEventHandler : public wxEvtHandler,
                                     public std::enable_shared_from_this<KuaPropertyGridEventHandler>
{
    uint64_t grid_handle{};
    uint32_t event_kind{};
    KUA_UiPropertyGridEventCallback callback{};
    KUA_UiPropertyGridChangingCallback changing_callback{};
    void* user_data{};

    void on_property_grid_event(wxPropertyGridEvent& event)
    {
        const auto keep_alive = shared_from_this();
        if (callback && g_gui_callbacks_enabled.load(std::memory_order_acquire))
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

    void on_property_grid_changing_event(wxPropertyGridEvent& event)
    {
        const auto keep_alive = shared_from_this();
        if (changing_callback && g_gui_callbacks_enabled.load(std::memory_order_acquire))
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
                event.Skip();
            else if (event.CanVeto())
                event.Veto();
            else
                event.Skip();
        }
        else
        {
            event.Skip();
        }
        (void)keep_alive;
    }
};

struct PropertyGridBindingEntry
{
    wxPropertyGrid* grid{};
    wxWindow* owner_window{};
    wxWindow* frame{};
    uint32_t event_kind{};
    std::shared_ptr<KuaPropertyGridEventHandler> handler;
};

struct WindowObserverEntry
{
    wxWindow* frame{};
    KUA_UiWindowEventCallback callback{};
    void* user_data{};
};

std::unordered_map<uint64_t, UiHandleEntry> g_ui_handles;
std::unordered_map<uint64_t, MenuBindingEntry> g_menu_bindings;
std::unordered_map<uint64_t, PropertyGridBindingEntry> g_property_grid_bindings;
std::unordered_map<uint64_t, WindowObserverEntry> g_window_observers;
std::unordered_set<wxWindow*> g_watched_ui_windows;
uint64_t g_next_ui_handle = 1;
bool g_window_event_filter_installed = false;

bool on_gui_thread();
void forget_ui_handles_for_frame(void* frame);

uint64_t register_ui_handle(void* pointer, UiHandleKind kind, void* frame,
                            wxWindow* owner_window = nullptr)
{
    if (!pointer)
        return 0;

    for (auto& [handle, entry] : g_ui_handles)
    {
        if (entry.pointer == pointer && entry.kind == kind)
        {
            if (!entry.frame)
                entry.frame = frame;
            if (!entry.owner_window)
                entry.owner_window = owner_window;
            return handle;
        }
    }

    uint64_t handle = g_next_ui_handle++;
    if (handle == 0)
        handle = g_next_ui_handle++;
    g_ui_handles.emplace(handle, UiHandleEntry{kind, pointer, frame, owner_window,
                                                nullptr, false, false, 0});
    return handle;
}

UiHandleEntry* find_ui_handle(uint64_t handle, UiHandleKind kind)
{
    const auto it = g_ui_handles.find(handle);
    if (it == g_ui_handles.end() || it->second.kind != kind)
        return nullptr;
    return &it->second;
}

wxWindow* find_ui_window(uint64_t handle)
{
    UiHandleEntry* entry = find_ui_handle(handle, UiHandleKind::Window);
    return entry ? static_cast<wxWindow*>(entry->pointer) : nullptr;
}

void remove_menu_bindings_for_window(wxWindow* frame)
{
    if (!frame)
        return;

    for (auto it = g_menu_bindings.begin(); it != g_menu_bindings.end();)
    {
        if (it->second.frame == frame)
        {
            frame->Unbind(wxEVT_MENU, &KuaMenuEventHandler::on_menu,
                          it->second.handler.get(), it->second.id, it->second.id);
            it = g_menu_bindings.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

bool bind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                              KuaPropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

    switch (event_kind)
    {
        case KUA_UI_PROPERTY_GRID_SELECTED:
            event_target->Bind(wxEVT_PG_SELECTED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_CHANGED:
            event_target->Bind(wxEVT_PG_CHANGED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_HIGHLIGHTED:
            event_target->Bind(wxEVT_PG_HIGHLIGHTED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_RIGHT_CLICK:
            event_target->Bind(wxEVT_PG_RIGHT_CLICK, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_PAGE_CHANGED:
            event_target->Bind(wxEVT_PG_PAGE_CHANGED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED:
            event_target->Bind(wxEVT_PG_ITEM_COLLAPSED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_ITEM_EXPANDED:
            event_target->Bind(wxEVT_PG_ITEM_EXPANDED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_DOUBLE_CLICK:
            event_target->Bind(wxEVT_PG_DOUBLE_CLICK, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN:
            event_target->Bind(wxEVT_PG_LABEL_EDIT_BEGIN, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING:
            event_target->Bind(wxEVT_PG_LABEL_EDIT_ENDING, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG:
            event_target->Bind(wxEVT_PG_COL_BEGIN_DRAG, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING:
            event_target->Bind(wxEVT_PG_COL_DRAGGING, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG:
            event_target->Bind(wxEVT_PG_COL_END_DRAG, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
            return true;
        case kUiPropertyGridChangingEvent:
            event_target->Bind(wxEVT_PG_CHANGING,
                               &KuaPropertyGridEventHandler::on_property_grid_changing_event, handler);
            return true;
        default:
            return false;
    }
}

bool unbind_property_grid_event(wxWindow* event_target, uint32_t event_kind,
                                KuaPropertyGridEventHandler* handler)
{
    if (!event_target || !handler)
        return false;

    switch (event_kind)
    {
        case KUA_UI_PROPERTY_GRID_SELECTED:
            return event_target->Unbind(wxEVT_PG_SELECTED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_CHANGED:
            return event_target->Unbind(wxEVT_PG_CHANGED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_HIGHLIGHTED:
            return event_target->Unbind(wxEVT_PG_HIGHLIGHTED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_RIGHT_CLICK:
            return event_target->Unbind(wxEVT_PG_RIGHT_CLICK, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_PAGE_CHANGED:
            return event_target->Unbind(wxEVT_PG_PAGE_CHANGED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_ITEM_COLLAPSED:
            return event_target->Unbind(wxEVT_PG_ITEM_COLLAPSED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_ITEM_EXPANDED:
            return event_target->Unbind(wxEVT_PG_ITEM_EXPANDED, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_DOUBLE_CLICK:
            return event_target->Unbind(wxEVT_PG_DOUBLE_CLICK, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_LABEL_EDIT_BEGIN:
            return event_target->Unbind(wxEVT_PG_LABEL_EDIT_BEGIN, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_LABEL_EDIT_ENDING:
            return event_target->Unbind(wxEVT_PG_LABEL_EDIT_ENDING, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_COLUMN_BEGIN_DRAG:
            return event_target->Unbind(wxEVT_PG_COL_BEGIN_DRAG, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_COLUMN_DRAGGING:
            return event_target->Unbind(wxEVT_PG_COL_DRAGGING, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case KUA_UI_PROPERTY_GRID_COLUMN_END_DRAG:
            return event_target->Unbind(wxEVT_PG_COL_END_DRAG, &KuaPropertyGridEventHandler::on_property_grid_event, handler);
        case kUiPropertyGridChangingEvent:
            return event_target->Unbind(wxEVT_PG_CHANGING,
                                        &KuaPropertyGridEventHandler::on_property_grid_changing_event, handler);
        default:
            return false;
    }
}

void remove_property_grid_bindings_for_window(wxWindow* window)
{
    if (!window)
        return;
    for (auto it = g_property_grid_bindings.begin(); it != g_property_grid_bindings.end();)
    {
        const auto& binding = it->second;
        if (static_cast<wxWindow*>(binding.grid) == window ||
            binding.owner_window == window || binding.frame == window)
        {
            unbind_property_grid_event(binding.owner_window, binding.event_kind, binding.handler.get());
            it = g_property_grid_bindings.erase(it);
        }
        else
            ++it;
    }
}

void clear_window_observers_for_frame(wxWindow* frame);

void erase_menu_descendant_handles(uint64_t parent_menu_handle)
{
    std::vector<uint64_t> children;
    for (const auto& [handle, entry] : g_ui_handles)
    {
        if (entry.kind == UiHandleKind::Menu &&
            entry.menu_parent == parent_menu_handle)
            children.push_back(handle);
    }

    for (uint64_t child_handle : children)
    {
        erase_menu_descendant_handles(child_handle);
        g_ui_handles.erase(child_handle);
    }
}

void destroy_owned_detached_menu(uint64_t menu_handle, UiHandleEntry& entry)
{
    if (entry.kind != UiHandleKind::Menu || !entry.menu_owned ||
        entry.menu_attached || !entry.pointer)
        return;

    auto* menu = static_cast<wxMenu*>(entry.pointer);
    if (!menu->IsAttached() && !menu->GetParent())
    {
        erase_menu_descendant_handles(menu_handle);
        delete menu;
    }
}

void invalidate_ui_owner_handles(wxWindow* owner_window)
{
    if (!owner_window)
        return;

    remove_property_grid_bindings_for_window(owner_window);
    // A native owner may destroy non-window members (for example a
    // wxAuiManager stored in the managed wxWindow) before its base wxWindow
    // destructor emits wxEVT_DESTROY. Revoke those borrowed handles before
    // invoking extension observers; retain the window's own handle so the
    // DESTROYING callback can inspect the native window itself.
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();)
    {
        const bool is_owner_window_handle =
            it->second.kind == UiHandleKind::Window &&
            it->second.pointer == owner_window;

        if (it->second.owner_window == owner_window && !is_owner_window_handle)
        {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        }
        else
            ++it;
    }
}

void invalidate_ui_window(wxWindow* window, bool destroying = false)
{
    if (!window)
        return;

    remove_property_grid_bindings_for_window(window);
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();)
    {
        if ((it->second.kind == UiHandleKind::Window && it->second.pointer == window) ||
            (it->second.kind == UiHandleKind::PropertyGrid && it->second.pointer == window) ||
            it->second.owner_window == window)
        {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        }
        else
            ++it;
    }

    remove_menu_bindings_for_window(window);
    clear_window_observers_for_frame(window);
    if (destroying)
        g_watched_ui_windows.erase(window);
}

void install_ui_window_destroy_hook(wxWindow* window)
{
    if (!window || !g_watched_ui_windows.insert(window).second)
        return;

    window->Bind(wxEVT_DESTROY, [window](wxWindowDestroyEvent& event) {
        // wxWindowDestroyEvent derives from wxCommandEvent and can propagate
        // through parent handlers. This hook is installed on every registered
        // window, so only invalidate the window that the event actually names;
        // otherwise a child's destroy event would invalidate its editor parent.
        if (event.GetWindow() != window)
        {
            event.Skip();
            return;
        }

        invalidate_ui_window(window, true);
        if (g_editor_frames.find(window) != g_editor_frames.end())
        {
            g_editor_frames.erase(window);
            forget_ui_handles_for_frame(window);
        }
        event.Skip();
    });
}

uint64_t register_ui_window(wxWindow* window, void* frame)
{
    if (!window)
        return 0;
    const uint64_t handle = register_ui_handle(window, UiHandleKind::Window, frame, window);
    if (handle)
        install_ui_window_destroy_hook(window);
    return handle;
}

void forget_ui_handles_for_frame(void* frame)
{
    remove_menu_bindings_for_window(static_cast<wxWindow*>(frame));
    remove_property_grid_bindings_for_window(static_cast<wxWindow*>(frame));
    clear_window_observers_for_frame(static_cast<wxWindow*>(frame));

    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();)
    {
        if (it->second.frame == frame)
        {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        }
        else
            ++it;
    }
}

void forget_ui_window_tree(wxWindow* window)
{
    if (!window)
        return;

    const wxWindowList& children = window->GetChildren();
    std::vector<wxWindow*> child_windows;
    for (wxWindowList::compatibility_iterator node = children.GetFirst(); node; node = node->GetNext())
        child_windows.push_back(node->GetData());

    invalidate_ui_window(window);
    for (wxWindow* child : child_windows)
        forget_ui_window_tree(child);
}

bool window_belongs_to_editor(wxWindow* window, wxWindow* editor_frame)
{
    for (wxWindow* current = window; current; current = current->GetParent())
    {
        if (current == editor_frame)
            return true;
    }
    return false;
}

class KuaWindowEventFilter final : public wxEventFilter
{
public:
    int FilterEvent(wxEvent& event) override
    {
        uint32_t event_kind = 0;
        bool destroying = false;

        if (event.GetEventType() == wxEVT_SHOW)
        {
            auto* show_event = dynamic_cast<wxShowEvent*>(&event);
            if (!show_event)
                return Event_Skip;
            event_kind = show_event->IsShown() ? KUA_UI_WINDOW_SHOWN : KUA_UI_WINDOW_HIDDEN;
        }
        else if (event.GetEventType() == wxEVT_DESTROY)
        {
            event_kind = KUA_UI_WINDOW_DESTROYING;
            destroying = true;
        }
        else
        {
            return Event_Skip;
        }

        auto* window = dynamic_cast<wxWindow*>(event.GetEventObject());
        if (!window || !on_gui_thread())
            return Event_Skip;

        std::vector<WindowObserverEntry> observers;
        observers.reserve(g_window_observers.size());
        for (const auto& [handle, observer] : g_window_observers)
        {
            (void)handle;
            if (window_belongs_to_editor(window, observer.frame))
                observers.push_back(observer);
        }

        // wxWidgets emits wxEVT_DESTROY from the base wxWindow destructor,
        // after a derived window's members have already been destroyed. Revoke
        // handles to owner-bound native members before extension callbacks.
        if (destroying)
            invalidate_ui_owner_handles(window);

        for (const WindowObserverEntry& observer : observers)
        {
            const uint64_t window_handle = destroying
                ? register_ui_handle(window, UiHandleKind::Window, observer.frame, window)
                : register_ui_window(window, observer.frame);
            if (observer.callback && window_handle)
                observer.callback(window_handle, event_kind, observer.user_data);
        }

        if (destroying)
            invalidate_ui_window(window, true);

        return Event_Skip;
    }
};

KuaWindowEventFilter g_window_event_filter;

void clear_window_observers_for_frame(wxWindow* frame)
{
    if (!frame)
        return;

    for (auto it = g_window_observers.begin(); it != g_window_observers.end();)
    {
        if (it->second.frame == frame)
            it = g_window_observers.erase(it);
        else
            ++it;
    }

    // Do not remove the filter from inside FilterEvent(): wxWidgets iterates
    // the filter linked list while invoking it. With no observers it continues
    // native handle invalidation, but emits no plugin callbacks, until shutdown.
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

int32_t copy_utf8_with_length(const wxString& value, char* buffer, uint32_t capacity)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }

    return static_cast<int32_t>(length);
}

uint64_t ui_window_get_handle(void* borrowed_window)
{
    if (!on_gui_thread() || !borrowed_window)
        return 0;

    auto* window = static_cast<wxWindow*>(borrowed_window);
    for (const auto& [frame, state] : g_editor_frames)
    {
        (void)state;
        auto* editor_frame = static_cast<wxWindow*>(frame);
        if (window_belongs_to_editor(window, editor_frame))
            return register_ui_window(window, frame);
    }

    return 0;
}

uint64_t ui_window_create(uint64_t parent_handle, uint32_t kind, int32_t id,
                          const char* text, int32_t style)
{
    if (!on_gui_thread())
        return 0;

    wxWindow* parent = find_ui_window(parent_handle);
    if (!parent)
        return 0;

    const wxWindowID window_id = id == -1 ? wxID_ANY : id;
    const wxString label = wxString::FromUTF8(text ? text : "");
    wxWindow* window = nullptr;

    switch (kind)
    {
    case KUA_UI_WINDOW_PANEL:
        window = new wxPanel(parent, window_id);
        break;
    case KUA_UI_WINDOW_DIALOG:
        window = new wxDialog(parent, window_id, label, wxDefaultPosition, wxDefaultSize, style);
        break;
    case KUA_UI_WINDOW_FRAME:
        window = new wxFrame(parent, window_id, label, wxDefaultPosition, wxDefaultSize, style);
        break;
    case KUA_UI_WINDOW_NOTEBOOK:
        window = new wxNotebook(parent, window_id, wxDefaultPosition, wxDefaultSize, style);
        break;
    case KUA_UI_WINDOW_STATIC_TEXT:
        window = new wxStaticText(parent, window_id, label);
        break;
    case KUA_UI_WINDOW_BUTTON:
        window = new wxButton(parent, window_id, label);
        break;
    case KUA_UI_WINDOW_TEXT_CTRL:
        window = new wxTextCtrl(parent, window_id, label);
        break;
    case KUA_UI_WINDOW_CHECK_BOX:
        window = new wxCheckBox(parent, window_id, label);
        break;
    case KUA_UI_WINDOW_CHOICE:
        window = new wxChoice(parent, window_id);
        break;
    default:
        return 0;
    }

    if (!window)
        return 0;

    return register_ui_window(window, g_ui_handles[parent_handle].frame);
}

int32_t ui_window_destroy(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;

    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;

    forget_ui_window_tree(window);
    return window->Destroy() ? 1 : 0;
}

int32_t ui_window_show(uint64_t handle, int32_t show)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    return window ? (window->Show(show != 0) ? 1 : 0) : -1;
}

int32_t ui_window_get_children(uint64_t parent_handle, uint64_t* handles, uint32_t capacity)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* parent = find_ui_window(parent_handle);
    if (!parent)
        return -1;

    const wxWindowList& children = parent->GetChildren();
    int32_t count = 0;
    for (wxWindowList::compatibility_iterator node = children.GetFirst(); node; node = node->GetNext())
    {
        if (handles && static_cast<uint32_t>(count) < capacity)
            handles[count] = register_ui_window(node->GetData(), g_ui_handles[parent_handle].frame);
        ++count;
    }
    return count;
}

int32_t ui_window_get_top_level_windows(uint64_t editor_frame_handle,
                                            uint64_t* handles, uint32_t capacity)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* editor_frame = find_ui_window(editor_frame_handle);
    if (!editor_frame)
        return -1;

    int32_t count = 0;
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst();
         node; node = node->GetNext())
    {
        wxWindow* window = node->GetData();
        if (!window_belongs_to_editor(window, editor_frame))
            continue;
        if (handles && static_cast<uint32_t>(count) < capacity)
            handles[count] = register_ui_window(window, editor_frame);
        ++count;
    }
    return count;
}

uint64_t ui_window_observe(uint64_t editor_frame_handle,
                           KUA_UiWindowEventCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;
    wxWindow* frame = find_ui_window(editor_frame_handle);
    if (!frame)
        return 0;

    uint64_t observer = g_next_ui_handle++;
    if (observer == 0)
        observer = g_next_ui_handle++;
    const bool first_observer = g_window_observers.empty();
    g_window_observers.emplace(observer, WindowObserverEntry{frame, callback, user_data});
    if (first_observer && !g_window_event_filter_installed)
    {
        wxEvtHandler::AddFilter(&g_window_event_filter);
        g_window_event_filter_installed = true;
    }
    return observer;
}

int32_t ui_window_unobserve(uint64_t observer)
{
    if (!on_gui_thread())
        return -1;
    const auto it = g_window_observers.find(observer);
    if (it == g_window_observers.end())
        return -1;
    g_window_observers.erase(it);
    // The filter remains installed and becomes a no-op until host shutdown.
    return 1;
}

int32_t ui_window_get_class_name(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    wxClassInfo* info = window->GetClassInfo();
    copy_utf8_to_buffer(info ? wxString(info->GetClassName()) : wxString("wxWindow"),
                        buffer, capacity);
    return 1;
}

int32_t ui_window_set_text(uint64_t handle, const char* text)
{
    if (!on_gui_thread() || !text)
        return -1;
    wxWindow* window = find_ui_window(handle);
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
    if (!on_gui_thread() || !value)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_ui_window(handle));
    if (!control)
        return -1;
    control->SetValue(wxString::FromUTF8(value));
    return 1;
}

int32_t ui_text_ctrl_get_value(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxTextCtrl*>(find_ui_window(handle));
    if (!control)
        return -1;
    copy_utf8_to_buffer(control->GetValue(), buffer, capacity);
    return 1;
}

int32_t ui_check_box_set_value(uint64_t handle, int32_t checked)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxCheckBox*>(find_ui_window(handle));
    if (!control)
        return -1;
    control->SetValue(checked != 0);
    return 1;
}

int32_t ui_check_box_get_value(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxCheckBox*>(find_ui_window(handle));
    return control ? (control->GetValue() ? 1 : 0) : -1;
}

int32_t ui_choice_append(uint64_t handle, const char* item)
{
    if (!on_gui_thread() || !item)
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    if (!control)
        return -1;
    return control->Append(wxString::FromUTF8(item)) == wxNOT_FOUND ? -1 : 1;
}

int32_t ui_choice_clear(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    if (!control)
        return -1;
    control->Clear();
    return 1;
}

int32_t ui_choice_get_count(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    if (!control || control->GetCount() > static_cast<unsigned int>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(control->GetCount());
}

int32_t ui_choice_set_selection(uint64_t handle, int32_t selection)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    if (!control || selection < wxNOT_FOUND ||
        (selection != wxNOT_FOUND && static_cast<unsigned int>(selection) >= control->GetCount()))
        return -1;
    control->SetSelection(selection);
    return 1;
}

int32_t ui_choice_get_selection(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    return control ? control->GetSelection() : -1;
}

int32_t ui_choice_get_string_selection(uint64_t handle, char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    auto* control = dynamic_cast<wxChoice*>(find_ui_window(handle));
    if (!control)
        return -1;
    copy_utf8_to_buffer(control->GetStringSelection(), buffer, capacity);
    return 1;
}

int32_t ui_window_enable(uint64_t handle, int32_t enabled)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    window->Enable(enabled != 0);
    return 1;
}

int32_t ui_window_raise(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    window->Raise();
    return 1;
}

int32_t ui_window_set_focus(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    window->SetFocus();
    return 1;
}

int32_t ui_window_set_size(uint64_t handle, int32_t width, int32_t height)
{
    if (!on_gui_thread() || width < 0 || height < 0)
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    window->SetSize(wxSize(width, height));
    return 1;
}

int32_t ui_window_get_size(uint64_t handle, int32_t* width, int32_t* height)
{
    if (!on_gui_thread() || !width || !height)
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    const wxSize size = window->GetSize();
    *width = size.GetWidth();
    *height = size.GetHeight();
    return 1;
}

int32_t ui_window_set_position(uint64_t handle, int32_t x, int32_t y)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    window->Move(wxPoint(x, y));
    return 1;
}

int32_t ui_window_get_position(uint64_t handle, int32_t* x, int32_t* y)
{
    if (!on_gui_thread() || !x || !y)
        return -1;
    wxWindow* window = find_ui_window(handle);
    if (!window)
        return -1;
    const wxPoint position = window->GetPosition();
    *x = position.x;
    *y = position.y;
    return 1;
}
uint64_t ui_sizer_create(uint32_t kind, int32_t orientation,
                         int32_t rows, int32_t cols, int32_t vgap, int32_t hgap)
{
    if (!on_gui_thread())
        return 0;
    wxSizer* sizer = nullptr;
    if (kind == KUA_UI_SIZER_BOX)
        sizer = new wxBoxSizer(orientation);
    else if (kind == KUA_UI_SIZER_FLEX_GRID && rows >= 0 && cols >= 0 && vgap >= 0 && hgap >= 0)
        sizer = new wxFlexGridSizer(rows, cols, vgap, hgap);
    return register_ui_handle(sizer, UiHandleKind::Sizer, nullptr);
}

bool ui_sizer_contains(wxSizer* root, wxSizer* target)
{
    if (!root || !target)
        return false;
    if (root == target)
        return true;

    const wxSizerItemList& children = root->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (item && item->IsSizer() && ui_sizer_contains(item->GetSizer(), target))
            return true;
    }
    return false;
}

void set_sizer_owner_recursive(wxSizer* sizer, wxWindow* owner_window, void* frame)
{
    if (!sizer)
        return;

    for (auto& [handle, entry] : g_ui_handles)
    {
        (void)handle;
        if (entry.kind == UiHandleKind::Sizer && entry.pointer == sizer)
        {
            entry.owner_window = owner_window;
            entry.frame = frame;
            break;
        }
    }

    const wxSizerItemList& children = sizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (item && item->IsSizer())
            set_sizer_owner_recursive(item->GetSizer(), owner_window, frame);
    }
}

void forget_ui_sizer_tree_handles(wxSizer* sizer)
{
    if (!sizer)
        return;

    std::vector<wxSizer*> child_sizers;
    const wxSizerItemList& children = sizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (item && item->IsSizer())
            child_sizers.push_back(item->GetSizer());
    }

    for (wxSizer* child : child_sizers)
        forget_ui_sizer_tree_handles(child);

    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();)
    {
        if (it->second.kind == UiHandleKind::Sizer && it->second.pointer == sizer)
            it = g_ui_handles.erase(it);
        else
            ++it;
    }
}

bool ui_sizer_windows_belong_to(wxSizer* sizer, wxWindow* owner_window)
{
    if (!sizer || !owner_window)
        return false;

    const wxSizerItemList& children = sizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst();
         node; node = node->GetNext())
    {
        wxSizerItem* item = node->GetData();
        if (!item)
            continue;

        if (item->IsWindow())
        {
            if (!window_belongs_to_editor(item->GetWindow(), owner_window))
                return false;
        }
        else if (item->IsSizer() &&
                 !ui_sizer_windows_belong_to(item->GetSizer(), owner_window))
        {
            return false;
        }
    }
    return true;
}

int32_t ui_sizer_add(uint64_t sizer_handle, uint64_t child_handle,
                     int32_t proportion, int32_t flags, int32_t border)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* sizer_entry = find_ui_handle(sizer_handle, UiHandleKind::Sizer);
    if (!sizer_entry)
        return -1;
    auto child_it = g_ui_handles.find(child_handle);
    if (child_it == g_ui_handles.end())
        return -1;
    UiHandleEntry* child_entry = &child_it->second;
    auto* sizer = static_cast<wxSizer*>(sizer_entry->pointer);
    if (!sizer)
        return -1;

    if (child_entry->kind == UiHandleKind::Window)
    {
        auto* child_window = static_cast<wxWindow*>(child_entry->pointer);
        // wxWindow permits membership in only one sizer. Check before calling
        // Add(): wxSizer::DoInsert() can continue after SetContainingSizer()
        // rejects a second owner, so relying on wxWidgets alone is unsafe.
        if (!child_window || child_window->GetContainingSizer())
            return -1;

        if (sizer_entry->owner_window &&
            !window_belongs_to_editor(child_window, sizer_entry->owner_window))
            return -1;

        sizer->Add(child_window, proportion, flags, border);
    }
    else if (child_entry->kind == UiHandleKind::Sizer)
    {
        auto* child_sizer = static_cast<wxSizer*>(child_entry->pointer);
        // Sizer trees are single-parent. Track that relation even before the
        // root is attached to a window; owner_window alone cannot detect an
        // unattached nested sizer being inserted into a second parent.
        if (!child_sizer || child_entry->owner_window || child_entry->parent_sizer ||
            ui_sizer_contains(sizer, child_sizer) ||
            ui_sizer_contains(child_sizer, sizer))
            return -1;

        if (!sizer->Add(child_sizer, proportion, flags, border))
            return -1;

        child_entry->parent_sizer = sizer;
        if (sizer_entry->owner_window)
            set_sizer_owner_recursive(child_sizer, sizer_entry->owner_window,
                                      sizer_entry->frame);
    }
    else
    {
        return -1;
    }

    return 1;
}

int32_t ui_window_set_sizer(uint64_t window_handle, uint64_t sizer_handle)
{
    if (!on_gui_thread())
        return -1;

    wxWindow* window = find_ui_window(window_handle);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    UiHandleEntry* sizer_entry = find_ui_handle(sizer_handle, UiHandleKind::Sizer);
    if (!window || !window_entry || !sizer_entry)
        return -1;

    auto* new_sizer = static_cast<wxSizer*>(sizer_entry->pointer);
    // Only an unattached root can be installed on a window. A nested sizer
    // must remain owned by its parent sizer, and an existing root cannot be
    // transferred to a second window without first being explicitly detached.
    if (!new_sizer || sizer_entry->parent_sizer ||
        (sizer_entry->owner_window && sizer_entry->owner_window != window))
        return -1;

    wxSizer* old_sizer = window->GetSizer();
    if (old_sizer == new_sizer)
        return 1;

    // SetSizer() deletes the old root by default. Neither tree may contain the
    // other during replacement, otherwise deleting the old root would leave
    // an item in the new tree pointing at freed memory.
    if (old_sizer && (ui_sizer_contains(old_sizer, new_sizer) ||
                      ui_sizer_contains(new_sizer, old_sizer)))
        return -1;

    // wxWidgets asserts that every sizer-managed window is a descendant of
    // the window owning the root. Check the complete tree before SetSizer()
    // so an invalid attachment is reported as an API failure, not an assert.
    if (!ui_sizer_windows_belong_to(new_sizer, window))
        return -1;

    if (old_sizer)
        forget_ui_sizer_tree_handles(old_sizer);

    window->SetSizer(new_sizer);
    set_sizer_owner_recursive(new_sizer, window, window_entry->frame);
    return 1;
}

int32_t ui_window_layout(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* window = find_ui_window(handle);
    return window && window->Layout() ? 1 : (window ? 0 : -1);
}

int32_t ui_notebook_add_page(uint64_t notebook_handle, uint64_t page_handle,
                             const char* label, int32_t select)
{
    if (!on_gui_thread() || !label)
        return -1;
    auto* notebook = dynamic_cast<wxNotebook*>(find_ui_window(notebook_handle));
    wxWindow* page = find_ui_window(page_handle);
    if (!notebook || !page)
        return -1;
    return notebook->AddPage(page, wxString::FromUTF8(label), select != 0) ? 1 : 0;
}

int32_t ui_notebook_insert_page(uint64_t notebook_handle, uint32_t index, uint64_t page_handle,
                                const char* label, int32_t select)
{
    if (!on_gui_thread() || !label)
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    wxWindow* page = find_ui_window(page_handle);
    if (!notebook || !page)
        return -1;
    return notebook->InsertPage(index, page, wxString::FromUTF8(label), select != 0) ? 1 : 0;
}

int32_t ui_notebook_remove_page(uint64_t notebook_handle, uint32_t index)
{
    if (!on_gui_thread())
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    return notebook ? (notebook->RemovePage(index) ? 1 : 0) : -1;
}

int32_t ui_notebook_get_page_count(uint64_t notebook_handle)
{
    if (!on_gui_thread())
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    return notebook ? static_cast<int32_t>(notebook->GetPageCount()) : -1;
}

int32_t ui_notebook_set_selection(uint64_t notebook_handle, int32_t index)
{
    if (!on_gui_thread())
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    if (!notebook || index < 0 || static_cast<size_t>(index) >= notebook->GetPageCount())
        return -1;
    notebook->SetSelection(static_cast<size_t>(index));
    return 1;
}

int32_t ui_notebook_get_page_text(uint64_t notebook_handle, uint32_t index,
                                  char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    copy_utf8_to_buffer(notebook->GetPageText(index), buffer, capacity);
    return 1;
}

uint64_t ui_notebook_get_page(uint64_t notebook_handle, uint32_t index)
{
    if (!on_gui_thread())
        return 0;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    UiHandleEntry* entry = find_ui_handle(notebook_handle, UiHandleKind::Window);
    if (!notebook || !entry || index >= notebook->GetPageCount())
        return 0;
    return register_ui_window(notebook->GetPage(index), entry->frame);
}

int32_t ui_notebook_get_selection(uint64_t notebook_handle)
{
    if (!on_gui_thread())
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    return notebook ? notebook->GetSelection() : -1;
}

int32_t ui_notebook_set_page_text(uint64_t notebook_handle, uint32_t index,
                                  const char* text)
{
    if (!on_gui_thread() || !text)
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    return notebook->SetPageText(index, wxString::FromUTF8(text)) ? 1 : 0;
}

int32_t ui_notebook_delete_page(uint64_t notebook_handle, uint32_t index)
{
    if (!on_gui_thread())
        return -1;
    auto* notebook = wxDynamicCast(find_ui_window(notebook_handle), wxNotebook);
    if (!notebook || index >= notebook->GetPageCount())
        return -1;
    return notebook->DeletePage(index) ? 1 : 0;
}

uint64_t ui_menu_bar_get(uint64_t frame_handle)
{
    if (!on_gui_thread())
        return 0;
    wxWindow* window = find_ui_window(frame_handle);
    auto* frame = dynamic_cast<wxFrame*>(window);
    return frame ? register_ui_handle(frame->GetMenuBar(), UiHandleKind::MenuBar,
                                      g_ui_handles[frame_handle].frame, frame) : 0;
}

uint64_t ui_menu_create(uint64_t frame_handle)
{
    if (!on_gui_thread() || !find_ui_window(frame_handle))
        return 0;
    const uint64_t handle = register_ui_handle(
        new wxMenu(), UiHandleKind::Menu,
        g_ui_handles[frame_handle].frame, find_ui_window(frame_handle));
    if (UiHandleEntry* entry = find_ui_handle(handle, UiHandleKind::Menu))
        entry->menu_owned = true;
    return handle;
}

UiHandleEntry* find_menu_handle_by_pointer(wxMenu* menu, uint64_t* handle_out)
{
    if (!menu || !handle_out)
        return nullptr;

    for (auto& [handle, entry] : g_ui_handles)
    {
        if (entry.kind == UiHandleKind::Menu && entry.pointer == menu)
        {
            *handle_out = handle;
            return &entry;
        }
    }

    return nullptr;
}

int32_t ui_menu_destroy(uint64_t menu_handle)
{
    if (!on_gui_thread())
        return -1;
    auto it = g_ui_handles.find(menu_handle);
    if (it == g_ui_handles.end() || it->second.kind != UiHandleKind::Menu ||
        !it->second.menu_owned || !it->second.pointer)
        return -1;

    auto* menu = static_cast<wxMenu*>(it->second.pointer);
    if (it->second.menu_attached || it->second.menu_parent != 0 ||
        menu->IsAttached() || menu->GetParent())
    {
        it->second.menu_attached = true;
        return -1;
    }

    erase_menu_descendant_handles(menu_handle);
    delete menu;
    g_ui_handles.erase(it);
    return 1;
}

int32_t ui_menu_append(uint64_t menu_handle, int32_t id, const char* label,
                       const char* help, uint32_t kind)
{
    if (!on_gui_thread() || !label)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    wxItemKind item_kind = wxITEM_NORMAL;
    if (kind == KUA_UI_MENU_CHECK)
        item_kind = wxITEM_CHECK;
    else if (kind == KUA_UI_MENU_RADIO)
        item_kind = wxITEM_RADIO;
    else if (kind != KUA_UI_MENU_NORMAL)
        return -1;
    static_cast<wxMenu*>(entry->pointer)->Append(id, wxString::FromUTF8(label),
        wxString::FromUTF8(help ? help : ""), item_kind);
    return 1;
}

int32_t ui_menu_delete(uint64_t menu_handle, int32_t id)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry || !entry->pointer)
        return -1;

    auto* menu = static_cast<wxMenu*>(entry->pointer);
    wxMenuItem* item = menu->FindChildItem(id);
    if (!item)
        return -1;

    wxMenu* submenu = item->GetSubMenu();
    if (!submenu)
        return menu->Delete(item) ? 1 : -1;

    uint64_t submenu_handle = 0;
    UiHandleEntry* submenu_entry = find_menu_handle_by_pointer(submenu, &submenu_handle);
    if (submenu_entry && submenu_entry->menu_owned &&
        submenu_entry->menu_parent == menu_handle)
    {
        if (!menu->Delete(item))
            return -1;

        submenu_entry->menu_parent = 0;
        submenu_entry->menu_attached = false;
        return 1;
    }

    if (submenu_entry)
    {
        erase_menu_descendant_handles(submenu_handle);
        g_ui_handles.erase(submenu_handle);
    }

    return menu->Destroy(item) ? 1 : -1;
}

int32_t valid_submenu_label(const char* label, const char* help)
{
    constexpr size_t kMaxMenuTextBytes = 4096;
    return label && std::strlen(label) <= kMaxMenuTextBytes &&
           (!help || std::strlen(help) <= kMaxMenuTextBytes);
}

int32_t validate_submenu_attach(uint64_t parent_menu_handle, uint64_t submenu_handle,
                                int32_t id, const char* label, const char* help,
                                UiHandleEntry** parent_entry_out,
                                UiHandleEntry** submenu_entry_out)
{
    if (!valid_submenu_label(label, help) || id == wxID_ANY || id == wxID_SEPARATOR ||
        parent_menu_handle == submenu_handle || !parent_entry_out || !submenu_entry_out)
        return -1;

    UiHandleEntry* parent_entry = find_ui_handle(parent_menu_handle, UiHandleKind::Menu);
    UiHandleEntry* submenu_entry = find_ui_handle(submenu_handle, UiHandleKind::Menu);
    if (!parent_entry || !submenu_entry || !parent_entry->pointer ||
        !submenu_entry->pointer || parent_entry->frame != submenu_entry->frame ||
        !submenu_entry->menu_owned || submenu_entry->menu_attached ||
        submenu_entry->menu_parent != 0)
        return -1;

    // Walk the tracked parent chain so a root cannot be attached beneath one
    // of its own descendants (which would create a native menu ownership cycle).
    size_t nesting_depth = 0;
    for (uint64_t ancestor = parent_menu_handle; ancestor != 0;)
    {
        if (ancestor == submenu_handle || ++nesting_depth > 64)
            return -1;

        auto ancestor_it = g_ui_handles.find(ancestor);
        if (ancestor_it == g_ui_handles.end())
            break;

        ancestor = ancestor_it->second.menu_parent;
    }

    auto* parent_menu = static_cast<wxMenu*>(parent_entry->pointer);
    auto* submenu = static_cast<wxMenu*>(submenu_entry->pointer);
    if (parent_menu == submenu || submenu->IsAttached() || submenu->GetParent() ||
        parent_menu->FindChildItem(id))
        return -1;

    *parent_entry_out = parent_entry;
    *submenu_entry_out = submenu_entry;
    return 1;
}

int32_t ui_menu_append_submenu(uint64_t parent_menu_handle, uint64_t submenu_handle,
                               int32_t id, const char* label, const char* help)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* parent_entry = nullptr;
    UiHandleEntry* submenu_entry = nullptr;
    if (validate_submenu_attach(parent_menu_handle, submenu_handle, id, label, help,
                                &parent_entry, &submenu_entry) < 0)
        return -1;

    auto* parent_menu = static_cast<wxMenu*>(parent_entry->pointer);
    auto* submenu = static_cast<wxMenu*>(submenu_entry->pointer);
    wxMenuItem* item = parent_menu->Append(id, wxString::FromUTF8(label), submenu,
                                           wxString::FromUTF8(help ? help : ""));
    if (!item)
        return 0;

    submenu_entry->menu_parent = parent_menu_handle;
    submenu_entry->menu_attached = true;
    return 1;
}

int32_t ui_menu_insert_submenu(uint64_t parent_menu_handle, uint32_t index,
                               uint64_t submenu_handle, int32_t id,
                               const char* label, const char* help)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* parent_entry = nullptr;
    UiHandleEntry* submenu_entry = nullptr;
    if (validate_submenu_attach(parent_menu_handle, submenu_handle, id, label, help,
                                &parent_entry, &submenu_entry) < 0)
        return -1;

    auto* parent_menu = static_cast<wxMenu*>(parent_entry->pointer);
    if (index > parent_menu->GetMenuItemCount())
        return -1;

    auto* submenu = static_cast<wxMenu*>(submenu_entry->pointer);
    wxMenuItem* item = parent_menu->Insert(index, id, wxString::FromUTF8(label),
                                           submenu, wxString::FromUTF8(help ? help : ""));
    if (!item)
        return 0;

    submenu_entry->menu_parent = parent_menu_handle;
    submenu_entry->menu_attached = true;
    return 1;
}

int32_t ui_menu_bar_append(uint64_t menu_bar_handle, uint64_t menu_handle, const char* title)
{
    if (!on_gui_thread() || !title)
        return -1;
    UiHandleEntry* bar = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    UiHandleEntry* menu = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!bar || !menu || bar->frame != menu->frame)
        return -1;
    auto* native_menu = static_cast<wxMenu*>(menu->pointer);
    if (native_menu->IsAttached() || native_menu->GetParent() ||
        menu->menu_parent != 0)
        return -1;
    const bool ok = static_cast<wxMenuBar*>(bar->pointer)->Append(
        native_menu, wxString::FromUTF8(title));
    if (ok)
        menu->menu_attached = true;
    return ok ? 1 : 0;
}

int32_t ui_menu_bar_remove(uint64_t menu_bar_handle, uint32_t index)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* bar = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!bar)
        return -1;
    wxMenu* menu = static_cast<wxMenuBar*>(bar->pointer)->Remove(index);
    if (!menu)
        return 0;

    const uint64_t menu_handle =
        register_ui_handle(menu, UiHandleKind::Menu, bar->frame, bar->owner_window);
    if (UiHandleEntry* removed = find_ui_handle(menu_handle, UiHandleKind::Menu))
    {
        removed->menu_owned = true;
        removed->menu_attached = false;
    }
    return 1;
}

int32_t ui_menu_bar_get_menu_count(uint64_t menu_bar_handle)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!entry)
        return -1;
    const size_t count = static_cast<wxMenuBar*>(entry->pointer)->GetMenuCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max())
        ? -1 : static_cast<int32_t>(count);
}

uint64_t ui_menu_bar_get_menu(uint64_t menu_bar_handle, uint32_t index)
{
    if (!on_gui_thread())
        return 0;
    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!entry)
        return 0;
    auto* bar = static_cast<wxMenuBar*>(entry->pointer);
    if (index >= bar->GetMenuCount())
        return 0;
    wxMenu* menu = bar->GetMenu(index);
    void* frame = entry->frame;
    wxWindow* owner_window = entry->owner_window;
    const uint64_t handle = menu
        ? register_ui_handle(menu, UiHandleKind::Menu, frame, owner_window) : 0;
    if (UiHandleEntry* menu_entry = find_ui_handle(handle, UiHandleKind::Menu))
        menu_entry->menu_attached = true;
    return handle;
}

int32_t ui_menu_bar_insert(uint64_t menu_bar_handle, uint32_t index,
                           uint64_t menu_handle, const char* title)
{
    if (!on_gui_thread() || !title)
        return -1;
    UiHandleEntry* bar_entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    UiHandleEntry* menu_entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!bar_entry || !menu_entry || bar_entry->frame != menu_entry->frame)
        return -1;
    auto* bar = static_cast<wxMenuBar*>(bar_entry->pointer);
    auto* native_menu = static_cast<wxMenu*>(menu_entry->pointer);
    if (index > bar->GetMenuCount() || native_menu->IsAttached() ||
        native_menu->GetParent() || menu_entry->menu_parent != 0)
        return -1;
    const bool inserted = bar->Insert(index, native_menu, wxString::FromUTF8(title));
    if (inserted)
        menu_entry->menu_attached = true;
    return inserted ? 1 : 0;
}

int32_t ui_menu_bar_replace(uint64_t menu_bar_handle, uint32_t index,
                            uint64_t menu_handle, const char* title,
                            uint64_t* replaced_menu_handle)
{
    if (!on_gui_thread() || !title || !replaced_menu_handle)
        return -1;

    UiHandleEntry* bar_entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    UiHandleEntry* menu_entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!bar_entry || !menu_entry || bar_entry->frame != menu_entry->frame)
        return -1;

    auto* bar = static_cast<wxMenuBar*>(bar_entry->pointer);
    auto* native_menu = static_cast<wxMenu*>(menu_entry->pointer);
    if (!bar || !native_menu || index >= bar->GetMenuCount() ||
        native_menu->IsAttached() || native_menu->GetParent() ||
        menu_entry->menu_parent != 0)
        return -1;

    // wxMenuBar::Replace transfers the previous menu back to the caller.
    wxMenu* displaced_menu = bar->Replace(
        index, native_menu, wxString::FromUTF8(title));
    if (!displaced_menu)
        return 0;

    // The base wxMenuBar implementation does not apply the title argument.
    bar->SetMenuLabel(index, wxString::FromUTF8(title));
    menu_entry->menu_attached = true;

    // Registration can rehash g_ui_handles, so copy the owner values first.
    void* owning_frame = bar_entry->frame;
    wxWindow* owner_window = bar_entry->owner_window;
    const uint64_t displaced_handle =
        register_ui_handle(displaced_menu, UiHandleKind::Menu,
                           owning_frame, owner_window);
    UiHandleEntry* displaced_entry =
        find_ui_handle(displaced_handle, UiHandleKind::Menu);
    if (!displaced_handle || !displaced_entry)
        return -1;

    displaced_entry->menu_owned = true;
    displaced_entry->menu_attached = false;
    displaced_entry->menu_parent = 0;
    *replaced_menu_handle = displaced_handle;
    return 1;
}

int32_t ui_menu_bar_set_label(uint64_t menu_bar_handle, uint32_t index, const char* title)
{
    if (!on_gui_thread() || !title)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!entry)
        return -1;
    auto* bar = static_cast<wxMenuBar*>(entry->pointer);
    if (index >= bar->GetMenuCount())
        return -1;
    bar->SetMenuLabel(index, wxString::FromUTF8(title));
    return 1;
}

int32_t ui_menu_bar_get_label(uint64_t menu_bar_handle, uint32_t index,
                              char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!entry)
        return -1;
    auto* bar = static_cast<wxMenuBar*>(entry->pointer);
    if (index >= bar->GetMenuCount())
        return -1;
    copy_utf8_to_buffer(bar->GetMenuLabel(index), buffer, capacity);
    return 1;
}

int32_t ui_menu_get_item_count(uint64_t menu_handle)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    const size_t count = static_cast<wxMenu*>(entry->pointer)->GetMenuItemCount();
    return count > static_cast<size_t>(std::numeric_limits<int32_t>::max())
        ? -1 : static_cast<int32_t>(count);
}

int32_t ui_menu_insert(uint64_t menu_handle, uint32_t index, int32_t id,
                       const char* label, const char* help, uint32_t kind)
{
    if (!on_gui_thread() || !label)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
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
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    return static_cast<wxMenu*>(entry->pointer)->AppendSeparator() ? 1 : 0;
}

int32_t ui_menu_insert_separator(uint64_t menu_handle, uint32_t index)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    if (index > menu->GetMenuItemCount())
        return -1;
    return menu->InsertSeparator(index) ? 1 : 0;
}

int32_t ui_menu_enable(uint64_t menu_handle, int32_t id, int32_t enabled)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    if (!menu->FindItem(id))
        return -1;
    menu->Enable(id, enabled != 0);
    return 1;
}

int32_t ui_menu_check(uint64_t menu_handle, int32_t id, int32_t checked)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    wxMenuItem* item = menu->FindItem(id);
    if (!item || !item->IsCheckable())
        return -1;
    menu->Check(id, checked != 0);
    return menu->IsChecked(id) == (checked != 0) ? 1 : 0;
}

int32_t ui_menu_is_enabled(uint64_t menu_handle, int32_t id)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    return menu->FindItem(id) ? (menu->IsEnabled(id) ? 1 : 0) : -1;
}

int32_t ui_menu_is_checked(uint64_t menu_handle, int32_t id)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    wxMenuItem* item = menu->FindItem(id);
    return item && item->IsCheckable() ? (menu->IsChecked(id) ? 1 : 0) : -1;
}

int32_t ui_menu_set_label(uint64_t menu_handle, int32_t id, const char* label)
{
    if (!on_gui_thread() || !label)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    if (!menu->FindItem(id))
        return -1;
    menu->SetLabel(id, wxString::FromUTF8(label));
    return 1;
}

int32_t ui_menu_get_label(uint64_t menu_handle, int32_t id,
                          char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry)
        return -1;
    auto* menu = static_cast<wxMenu*>(entry->pointer);
    if (!menu->FindItem(id))
        return -1;
    copy_utf8_to_buffer(menu->GetLabel(id), buffer, capacity);
    return 1;
}

uint64_t ui_menu_bind(uint64_t frame_handle, int32_t id, KUA_GuiCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;
    wxWindow* frame = find_ui_window(frame_handle);
    if (!frame)
        return 0;

    for (const auto& [binding, entry] : g_menu_bindings)
    {
        (void)binding;
        if (entry.frame == frame && entry.id == id)
            return 0;
    }

    auto handler = std::make_unique<KuaMenuEventHandler>();
    handler->callback = callback;
    handler->user_data = user_data;
    frame->Bind(wxEVT_MENU, &KuaMenuEventHandler::on_menu, handler.get(), id, id);

    uint64_t binding = g_next_ui_handle++;
    if (binding == 0)
        binding = g_next_ui_handle++;
    g_menu_bindings.emplace(binding, MenuBindingEntry{frame, id, std::move(handler)});
    return binding;
}

int32_t ui_menu_unbind(uint64_t binding)
{
    if (!on_gui_thread())
        return -1;
    const auto it = g_menu_bindings.find(binding);
    if (it == g_menu_bindings.end())
        return -1;
    if (!it->second.frame->Unbind(wxEVT_MENU, &KuaMenuEventHandler::on_menu,
                                  it->second.handler.get(), it->second.id, it->second.id))
        return -1;
    g_menu_bindings.erase(it);
    return 1;
}

uint64_t ui_aui_get_manager(uint64_t window_handle)
{
    if (!on_gui_thread())
        return 0;
    wxWindow* window = find_ui_window(window_handle);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    if (!window || !window_entry || !window_entry->frame)
        return 0;

    wxAuiManager* manager = wxAuiManager::GetManager(window);
    wxWindow* managed_window = manager ? manager->GetManagedWindow() : nullptr;
    auto* editor_frame = static_cast<wxWindow*>(window_entry->frame);
    if (!manager || !managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return 0;

    // The manager is tied to its managed window, which may be a child of the
    // KiCad frame. Ensure native destruction invalidates this handle even when
    // that managed window was never wrapped through another KUA call.
    install_ui_window_destroy_hook(managed_window);
    return register_ui_handle(manager, UiHandleKind::AuiManager,
                              window_entry->frame, managed_window);
}

int32_t ui_aui_add_pane(uint64_t manager_handle, uint64_t window_handle,
                        const KUA_AuiPaneOptions* options)
{
    if (!on_gui_thread() || !options ||
        options->struct_size < sizeof(KUA_AuiPaneOptions) || !options->name)
        return -1;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    wxWindow* window = find_ui_window(window_handle);
    if (!manager_entry || !window)
        return -1;

    wxAuiPaneInfo pane;
    pane.Name(wxString::FromUTF8(options->name))
        .Caption(wxString::FromUTF8(options->caption ? options->caption : options->name))
        .Layer(options->layer).Row(options->row).Position(options->position);

    switch (options->direction)
    {
    case KUA_AUI_LEFT: pane.Left(); break;
    case KUA_AUI_RIGHT: pane.Right(); break;
    case KUA_AUI_TOP: pane.Top(); break;
    case KUA_AUI_BOTTOM: pane.Bottom(); break;
    case KUA_AUI_CENTER: pane.CenterPane(); break;
    case KUA_AUI_FLOATING: pane.Float(); break;
    default: return -1;
    }

    if (options->best_width > 0 && options->best_height > 0)
        pane.BestSize(options->best_width, options->best_height);
    if (options->min_width > 0 && options->min_height > 0)
        pane.MinSize(options->min_width, options->min_height);

    pane.CloseButton((options->flags & KUA_AUI_CLOSE_BUTTON) != 0)
        .PinButton((options->flags & KUA_AUI_PIN_BUTTON) != 0)
        .CaptionVisible((options->flags & KUA_AUI_CAPTION_VISIBLE) != 0)
        .PaneBorder((options->flags & KUA_AUI_PANE_BORDER) != 0)
        .Movable((options->flags & KUA_AUI_MOVABLE) != 0)
        .Resizable((options->flags & KUA_AUI_RESIZABLE) != 0)
        .Floatable((options->flags & KUA_AUI_FLOATABLE) != 0)
        .Dockable((options->flags & KUA_AUI_DOCKABLE) != 0)
        .MaximizeButton((options->flags & KUA_AUI_MAXIMIZE_BUTTON) != 0)
        .MinimizeButton((options->flags & KUA_AUI_MINIMIZE_BUTTON) != 0)
        .Gripper((options->flags & KUA_AUI_GRIPPER) != 0)
        .GripperTop((options->flags & KUA_AUI_GRIPPER_TOP) != 0)
        .DestroyOnClose((options->flags & KUA_AUI_DESTROY_ON_CLOSE) != 0)
        .DockFixed((options->flags & KUA_AUI_DOCK_FIXED) != 0);

    if (options->flags & KUA_AUI_TOP_DOCKABLE)
        pane.TopDockable();
    if (options->flags & KUA_AUI_BOTTOM_DOCKABLE)
        pane.BottomDockable();
    if (options->flags & KUA_AUI_LEFT_DOCKABLE)
        pane.LeftDockable();
    if (options->flags & KUA_AUI_RIGHT_DOCKABLE)
        pane.RightDockable();

    return static_cast<wxAuiManager*>(manager_entry->pointer)->AddPane(window, pane) ? 1 : 0;
}

int32_t ui_aui_detach_pane(uint64_t manager_handle, uint64_t window_handle)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* manager = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    wxWindow* window = find_ui_window(window_handle);
    if (!manager || !window)
        return -1;
    return static_cast<wxAuiManager*>(manager->pointer)->DetachPane(window) ? 1 : 0;
}

int32_t ui_aui_update(uint64_t manager_handle)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* manager = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    if (!manager)
        return -1;
    static_cast<wxAuiManager*>(manager->pointer)->Update();
    return 1;
}

int32_t ui_aui_get_pane_state(uint64_t manager_handle, uint64_t window_handle,
                              KUA_AuiPaneState* state)
{
    if (!on_gui_thread() || !state || state->struct_size < sizeof(KUA_AuiPaneState))
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    wxWindow* window = find_ui_window(window_handle);
    auto* manager = manager_entry
        ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* editor_frame = manager_entry
        ? static_cast<wxWindow*>(manager_entry->frame) : nullptr;
    if (!manager_entry || !window_entry || !window || !manager ||
        !managed_window || !editor_frame ||
        manager_entry->frame != window_entry->frame ||
        manager->GetManagedWindow() != managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return -1;

    // GetPane is the authoritative membership test. A floating pane is
    // reparented outside managed_window but remains part of this manager.
    const wxAuiPaneInfo& pane = manager->GetPane(window);
    if (!pane.IsOk())
        return 0;

    state->is_ok = pane.IsOk() ? 1 : 0;
    state->is_shown = pane.IsShown() ? 1 : 0;
    state->is_docked = pane.IsDocked() ? 1 : 0;
    state->is_floating = pane.IsFloating() ? 1 : 0;
    state->is_fixed = pane.IsFixed() ? 1 : 0;
    state->is_movable = pane.IsMovable() ? 1 : 0;
    state->is_resizable = pane.IsResizable() ? 1 : 0;
    state->is_floatable = pane.IsFloatable() ? 1 : 0;
    state->is_dockable = pane.IsDockable() ? 1 : 0;
    if (pane.IsFloating())
        state->direction = KUA_AUI_FLOATING;
    else
    {
        switch (pane.dock_direction)
        {
        case wxAUI_DOCK_LEFT: state->direction = KUA_AUI_LEFT; break;
        case wxAUI_DOCK_RIGHT: state->direction = KUA_AUI_RIGHT; break;
        case wxAUI_DOCK_TOP: state->direction = KUA_AUI_TOP; break;
        case wxAUI_DOCK_BOTTOM: state->direction = KUA_AUI_BOTTOM; break;
        case wxAUI_DOCK_CENTER: state->direction = KUA_AUI_CENTER; break;
        default: state->direction = -1; break;
        }
    }
    state->layer = pane.dock_layer;
    state->row = pane.dock_row;
    state->position = pane.dock_pos;
    return 1;
}

int32_t find_aui_pane(uint64_t manager_handle, uint64_t window_handle,
                      wxAuiPaneInfo** pane_out)
{
    if (!on_gui_thread() || !pane_out)
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    wxWindow* window = find_ui_window(window_handle);
    auto* manager = manager_entry
        ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* editor_frame = manager_entry
        ? static_cast<wxWindow*>(manager_entry->frame) : nullptr;

    if (!manager_entry || !window_entry || !window || !manager ||
        !managed_window || !editor_frame ||
        manager_entry->frame != window_entry->frame ||
        manager->GetManagedWindow() != managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return -1;

    wxAuiPaneInfo& pane = manager->GetPane(window);
    if (!pane.IsOk())
        return 0;

    *pane_out = &pane;
    return 1;
}

int32_t valid_aui_size_pair(int32_t width, int32_t height)
{
    return (width == -1 && height == -1) || (width >= 0 && height >= 0);
}

int32_t ui_aui_pane_get_details(uint64_t manager_handle, uint64_t window_handle,
                                KUA_AuiPaneDetails* details)
{
    constexpr uint32_t kBaseDetailsSize = offsetof(KUA_AuiPaneDetails, is_toolbar);
    if (!details || details->struct_size < kBaseDetailsSize)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    details->best_width = pane->best_size.GetWidth();
    details->best_height = pane->best_size.GetHeight();
    details->min_width = pane->min_size.GetWidth();
    details->min_height = pane->min_size.GetHeight();
    details->max_width = pane->max_size.GetWidth();
    details->max_height = pane->max_size.GetHeight();
    details->floating_x = pane->floating_pos.x;
    details->floating_y = pane->floating_pos.y;
    details->floating_width = pane->floating_size.GetWidth();
    details->floating_height = pane->floating_size.GetHeight();
    details->is_maximized = pane->IsMaximized() ? 1 : 0;
    details->caption_visible = pane->HasCaption() ? 1 : 0;
    details->has_gripper = pane->HasGripper() ? 1 : 0;
    details->gripper_top = pane->HasGripperTop() ? 1 : 0;
    details->pane_border = pane->HasBorder() ? 1 : 0;
    details->close_button = pane->HasCloseButton() ? 1 : 0;
    details->maximize_button = pane->HasMaximizeButton() ? 1 : 0;
    details->minimize_button = pane->HasMinimizeButton() ? 1 : 0;
    details->pin_button = pane->HasPinButton() ? 1 : 0;
    details->destroy_on_close = pane->IsDestroyOnClose() ? 1 : 0;
    details->dock_fixed = pane->HasFlag(wxAuiPaneInfo::optionDockFixed) ? 1 : 0;
    details->top_dockable = pane->IsTopDockable() ? 1 : 0;
    details->bottom_dockable = pane->IsBottomDockable() ? 1 : 0;
    details->left_dockable = pane->IsLeftDockable() ? 1 : 0;
    details->right_dockable = pane->IsRightDockable() ? 1 : 0;
    if (details->struct_size >=
        offsetof(KUA_AuiPaneDetails, is_toolbar) + sizeof(details->is_toolbar))
        details->is_toolbar = pane->IsToolbar() ? 1 : 0;
    if (details->struct_size >=
        offsetof(KUA_AuiPaneDetails, has_icon) + sizeof(details->has_icon))
        details->has_icon = pane->icon.IsOk() ? 1 : 0;
    return 1;
}

int32_t ui_aui_pane_get_caption(uint64_t manager_handle, uint64_t window_handle,
                                char* buffer, uint32_t capacity)
{
    if (!buffer && capacity != 0)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    const wxScopedCharBuffer utf8 = pane->caption.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }
    return static_cast<int32_t>(length);
}

int32_t ui_aui_pane_set_caption(uint64_t manager_handle, uint64_t window_handle,
                                const char* caption)
{
    constexpr size_t kMaxCaptionBytes = 4096;
    if (!caption || std::strlen(caption) > kMaxCaptionBytes)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->Caption(wxString::FromUTF8(caption));
    return 1;
}

int32_t ui_aui_pane_set_sizes(uint64_t manager_handle, uint64_t window_handle,
                              int32_t best_width, int32_t best_height,
                              int32_t min_width, int32_t min_height,
                              int32_t max_width, int32_t max_height)
{
    if (!valid_aui_size_pair(best_width, best_height) ||
        !valid_aui_size_pair(min_width, min_height) ||
        !valid_aui_size_pair(max_width, max_height))
        return -1;

    if (min_width >= 0 && max_width >= 0 &&
        (min_width > max_width || min_height > max_height))
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->BestSize(best_width, best_height)
        .MinSize(min_width, min_height)
        .MaxSize(max_width, max_height);
    return 1;
}

int32_t ui_aui_pane_set_floating_geometry(uint64_t manager_handle, uint64_t window_handle,
                                          int32_t x, int32_t y,
                                          int32_t width, int32_t height)
{
    if (!valid_aui_size_pair(width, height))
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->FloatingPosition(x, y).FloatingSize(width, height);
    return 1;
}

int32_t ui_aui_pane_set_flags(uint64_t manager_handle, uint64_t window_handle,
                              uint32_t flag_mask, uint32_t flag_values)
{
    constexpr uint32_t kKnownFlags =
        KUA_AUI_CLOSE_BUTTON | KUA_AUI_PIN_BUTTON | KUA_AUI_CAPTION_VISIBLE |
        KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE | KUA_AUI_RESIZABLE |
        KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE | KUA_AUI_MAXIMIZE_BUTTON |
        KUA_AUI_MINIMIZE_BUTTON | KUA_AUI_GRIPPER | KUA_AUI_GRIPPER_TOP |
        KUA_AUI_DESTROY_ON_CLOSE | KUA_AUI_DOCK_FIXED | KUA_AUI_TOP_DOCKABLE |
        KUA_AUI_BOTTOM_DOCKABLE | KUA_AUI_LEFT_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;

    if ((flag_mask & ~kKnownFlags) != 0 || (flag_values & ~flag_mask) != 0)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    auto set = [&](uint32_t flag, auto method)
    {
        if (flag_mask & flag)
            (pane->*method)((flag_values & flag) != 0);
    };

    set(KUA_AUI_CLOSE_BUTTON, &wxAuiPaneInfo::CloseButton);
    set(KUA_AUI_PIN_BUTTON, &wxAuiPaneInfo::PinButton);
    set(KUA_AUI_CAPTION_VISIBLE, &wxAuiPaneInfo::CaptionVisible);
    set(KUA_AUI_PANE_BORDER, &wxAuiPaneInfo::PaneBorder);
    set(KUA_AUI_MOVABLE, &wxAuiPaneInfo::Movable);
    set(KUA_AUI_RESIZABLE, &wxAuiPaneInfo::Resizable);
    set(KUA_AUI_FLOATABLE, &wxAuiPaneInfo::Floatable);
    set(KUA_AUI_MAXIMIZE_BUTTON, &wxAuiPaneInfo::MaximizeButton);
    set(KUA_AUI_MINIMIZE_BUTTON, &wxAuiPaneInfo::MinimizeButton);
    set(KUA_AUI_GRIPPER, &wxAuiPaneInfo::Gripper);
    set(KUA_AUI_GRIPPER_TOP, &wxAuiPaneInfo::GripperTop);
    set(KUA_AUI_DESTROY_ON_CLOSE, &wxAuiPaneInfo::DestroyOnClose);
    set(KUA_AUI_DOCK_FIXED, &wxAuiPaneInfo::DockFixed);

    if (flag_mask & KUA_AUI_DOCKABLE)
        pane->Dockable((flag_values & KUA_AUI_DOCKABLE) != 0);

    set(KUA_AUI_TOP_DOCKABLE, &wxAuiPaneInfo::TopDockable);
    set(KUA_AUI_BOTTOM_DOCKABLE, &wxAuiPaneInfo::BottomDockable);
    set(KUA_AUI_LEFT_DOCKABLE, &wxAuiPaneInfo::LeftDockable);
    set(KUA_AUI_RIGHT_DOCKABLE, &wxAuiPaneInfo::RightDockable);
    return 1;
}

int32_t ui_aui_save_pane_info(uint64_t manager_handle, uint64_t window_handle,
                               char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || (!buffer && capacity != 0))
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    if (!manager)
        return -1;
    const wxString serialized = manager->SavePaneInfo(*pane);
    const wxScopedCharBuffer utf8 = serialized.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }
    return static_cast<int32_t>(length);
}

int32_t ui_aui_load_pane_info(uint64_t manager_handle, uint64_t window_handle,
                              const char* serialized_info)
{
    constexpr size_t kMaxSerializedPaneInfoBytes = 16384;
    if (!on_gui_thread() || !serialized_info)
        return -1;
    size_t length = 0;
    while (length <= kMaxSerializedPaneInfoBytes && serialized_info[length] != '\0')
        ++length;
    if (length == 0 || length > kMaxSerializedPaneInfoBytes)
        return -1;
    const std::string serialized_bytes(serialized_info, length);
    // Validate the full key set emitted by wxAuiManager::SavePaneInfo before
    // calling LoadPaneInfo, which has no error return.
    if (serialized_bytes.rfind("name=", 0) != 0)
        return -1;
    const char* required_fields[] = {
        "caption=", "state=", "dir=", "layer=", "row=", "pos=", "prop=",
        "bestw=", "besth=", "minw=", "minh=", "maxw=", "maxh=",
        "floatx=", "floaty=", "floatw=", "floath="
    };
    for (const char* field : required_fields)
    {
        const std::string marker = std::string(";") + field;
        if (serialized_bytes.find(marker) == std::string::npos)
            return -1;
    }
    const wxString serialized = wxString::FromUTF8(serialized_info);
    if (serialized.empty())
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    if (!manager)
        return -1;
    // Load into a value copy first. Native LoadPaneInfo preserves the window
    // pointer but may change the pane name, which must remain unique per manager.
    wxAuiPaneInfo candidate = *pane;
    wxWindow* const original_window = pane->window;
    manager->LoadPaneInfo(serialized, candidate);
    if (!candidate.IsOk() || candidate.window != original_window || candidate.name.empty())
        return -1;
    const wxAuiPaneInfoArray& all_panes = manager->GetAllPanes();
    for (size_t i = 0; i < all_panes.GetCount(); ++i)
    {
        const wxAuiPaneInfo& other = all_panes.Item(i);
        if (other.IsOk() && other.window != original_window && other.name == candidate.name)
            return -1;
    }
    *pane = candidate;
    manager->Update();
    return 1;
}

int32_t ui_aui_maximize_pane(uint64_t manager_handle, uint64_t window_handle)
{
    if (!on_gui_thread())
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    if (!manager)
        return -1;
    manager->MaximizePane(*pane);
    manager->Update();
    return 1;
}

int32_t ui_aui_restore_pane(uint64_t manager_handle, uint64_t window_handle)
{
    if (!on_gui_thread())
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    if (!manager)
        return -1;
    manager->RestorePane(*pane);
    manager->Update();
    return 1;
}

int32_t ui_aui_restore_maximized_pane(uint64_t manager_handle)
{
    if (!on_gui_thread())
        return -1;
    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    if (!manager)
        return -1;
    manager->RestoreMaximizedPane();
    manager->Update();
    return 1;
}

int32_t ui_aui_pane_apply_preset(uint64_t manager_handle, uint64_t window_handle,
                                        uint32_t preset)
{
    if (preset > KUA_AUI_PANE_PRESET_CENTER)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    switch (preset)
    {
    case KUA_AUI_PANE_PRESET_DEFAULT:
        pane->DefaultPane();
        break;
    case KUA_AUI_PANE_PRESET_TOOLBAR:
        pane->ToolbarPane();
        break;
    case KUA_AUI_PANE_PRESET_CENTER:
        pane->CenterPane();
        break;
    default:
        return -1;
    }

    return 1;
}

int32_t ui_aui_pane_set_icon(uint64_t manager_handle, uint64_t window_handle,
                             const uint8_t* rgba_pixels, uint32_t width,
                             uint32_t height, uint32_t byte_count)
{
    if (!on_gui_thread() || !rgba_pixels || width == 0 || height == 0 ||
        width > 256 || height > 256)
        return -1;

    const uint64_t expected_bytes = static_cast<uint64_t>(width) *
                                    static_cast<uint64_t>(height) * 4u;
    if (expected_bytes > 256u * 256u * 4u || expected_bytes != byte_count)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    wxImage image(static_cast<int>(width), static_cast<int>(height), false);
    if (!image.IsOk())
        return -1;

    unsigned char* rgb = image.GetData();
    if (!rgb)
        return -1;

    image.InitAlpha();
    unsigned char* alpha = image.GetAlpha();
    if (!alpha)
        return -1;

    for (uint64_t pixel = 0; pixel < static_cast<uint64_t>(width) * height; ++pixel)
    {
        const uint64_t source = pixel * 4u;
        const uint64_t destination = pixel * 3u;
        rgb[destination] = rgba_pixels[source];
        rgb[destination + 1] = rgba_pixels[source + 1];
        rgb[destination + 2] = rgba_pixels[source + 2];
        alpha[pixel] = rgba_pixels[source + 3];
    }

    wxBitmap bitmap(image);
    if (!bitmap.IsOk())
        return -1;

    const wxBitmapBundle bundle = wxBitmapBundle::FromBitmap(bitmap);
    if (!bundle.IsOk())
        return -1;

    pane->Icon(bundle);
    return 1;
}

int32_t ui_aui_pane_clear_icon(uint64_t manager_handle, uint64_t window_handle)
{
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->Icon(wxBitmapBundle());
    return 1;
}

int32_t ui_aui_get_pane_count(uint64_t manager_handle)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry
        ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* editor_frame = manager_entry
        ? static_cast<wxWindow*>(manager_entry->frame) : nullptr;
    if (!manager || !managed_window || !editor_frame ||
        manager->GetManagedWindow() != managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return -1;

    const size_t count = manager->GetAllPanes().GetCount();
    if (count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    return static_cast<int32_t>(count);
}

uint64_t ui_aui_get_pane_window(uint64_t manager_handle, uint32_t index)
{
    if (!on_gui_thread())
        return 0;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry
        ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* editor_frame = manager_entry
        ? static_cast<wxWindow*>(manager_entry->frame) : nullptr;
    if (!manager || !managed_window || !editor_frame ||
        manager->GetManagedWindow() != managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return 0;

    const wxAuiPaneInfoArray& panes = manager->GetAllPanes();
    if (index >= panes.GetCount())
        return 0;

    const wxAuiPaneInfo& pane = panes.Item(index);
    wxWindow* window = pane.window;
    if (!pane.IsOk() || !window)
        return 0;

    // Floating AUI panes are reparented into wxAuiFloatingFrame, so pane
    // membership must come from the manager's array rather than the current
    // wxWindow parent chain.
    const uint64_t window_handle = register_ui_window(window, manager_entry->frame);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    if (!window_entry || window_entry->frame != manager_entry->frame)
        return 0;

    // The returned handle is borrowed and its normal wxEVT_DESTROY hook
    // invalidates it when the native pane window is destroyed.
    return window_handle;
}

int32_t ui_aui_insert_pane(uint64_t manager_handle, uint64_t window_handle,
                           uint64_t insert_location_window_handle, uint32_t insert_level)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    UiHandleEntry* location_entry =
        find_ui_handle(insert_location_window_handle, UiHandleKind::Window);
    wxWindow* window = find_ui_window(window_handle);
    wxWindow* location = find_ui_window(insert_location_window_handle);
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    if (!manager_entry || !window_entry || !location_entry || !window || !location ||
        !managed_window || manager_entry->frame != window_entry->frame ||
        manager_entry->frame != location_entry->frame ||
        window == location ||
        !window_belongs_to_editor(window, managed_window) ||
        !window_belongs_to_editor(location, managed_window))
        return -1;

    int native_insert_level = wxAUI_INSERT_PANE;
    switch (insert_level)
    {
    case KUA_AUI_INSERT_PANE: native_insert_level = wxAUI_INSERT_PANE; break;
    case KUA_AUI_INSERT_ROW: native_insert_level = wxAUI_INSERT_ROW; break;
    case KUA_AUI_INSERT_DOCK: native_insert_level = wxAUI_INSERT_DOCK; break;
    default: return -1;
    }

    auto* manager = static_cast<wxAuiManager*>(manager_entry->pointer);
    const wxAuiPaneInfo& insert_location = manager->GetPane(location);
    if (!insert_location.IsOk())
        return -1;

    // InsertPane adjusts the manager's internal pane array and may reallocate it.
    // Pass a value copy rather than a reference into that array: wxAuiManager
    // reads the location again after shifting panes.
    wxAuiPaneInfo insert_location_snapshot = insert_location;
    // wxAuiManager::InsertPane uses the copied PaneInfo in AddPane when the
    // destination window is not already managed. Point that copy at the
    // destination (not the reference pane) and supply a manager-unique name;
    // otherwise AddPane sees the reference pane's existing window/name and
    // rejects the new pane as a duplicate. For an existing destination pane,
    // InsertPane uses this same snapshot only for its docking coordinates.
    insert_location_snapshot.window = window;
    insert_location_snapshot.name =
        wxString::Format("KUA_AuiPane_%llx",
                         static_cast<unsigned long long>(window_handle));
    return manager->InsertPane(window, insert_location_snapshot, native_insert_level) ? 1 : 0;
}

int32_t ui_aui_pane_show(uint64_t manager_handle, uint64_t window_handle, int32_t shown)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    wxWindow* window = find_ui_window(window_handle);
    auto* managed_window = manager_entry
        ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    if (!manager_entry || !window_entry || !window || !managed_window ||
        manager_entry->frame != window_entry->frame ||
        !window_belongs_to_editor(window, managed_window))
        return -1;

    wxAuiPaneInfo& pane = static_cast<wxAuiManager*>(manager_entry->pointer)->GetPane(window);
    if (!pane.IsOk())
        return -1;
    pane.Show(shown != 0);
    return 1;
}

int32_t ui_aui_save_perspective(uint64_t manager_handle, char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || (!buffer && capacity != 0))
        return -1;
    UiHandleEntry* entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    if (!entry)
        return -1;

    const wxString perspective = static_cast<wxAuiManager*>(entry->pointer)->SavePerspective();
    const wxScopedCharBuffer utf8 = perspective.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }
    return static_cast<int32_t>(length);
}

int32_t ui_aui_load_perspective(uint64_t manager_handle, const char* perspective, int32_t update)
{
    if (!on_gui_thread() || !perspective)
        return -1;
    UiHandleEntry* entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    if (!entry)
        return -1;
    return static_cast<wxAuiManager*>(entry->pointer)->LoadPerspective(
        wxString::FromUTF8(perspective), update != 0) ? 1 : 0;
}

uint64_t ui_properties_get_panel(uint64_t frame_handle)
{
    if (!on_gui_thread())
        return 0;

    wxWindow* window = find_ui_window(frame_handle);
    UiHandleEntry* frame_entry = find_ui_handle(frame_handle, UiHandleKind::Window);

    // The editor-frame registry is populated only for the primary Eeschema /
    // PCB Editor frame after its KIFACE class-ID check. Use that identity proof
    // instead of RTTI: EDA_DRAW_FRAME does not export its typeinfo from KiCad's
    // hidden-visibility common library, so dynamic_cast would leave an
    // unresolved ELF relocation in this separately loaded KIFACE module.
    if (!window || !frame_entry || g_editor_frames.find(window) == g_editor_frames.end())
        return 0;

    auto* frame = static_cast<EDA_DRAW_FRAME*>(window);
    PROPERTIES_PANEL* panel = frame->GetPropertiesPanel();
    return panel ? register_ui_window(panel, frame_entry->frame) : 0;
}

uint64_t ui_properties_get_grid(uint64_t panel_handle)
{
    if (!on_gui_thread())
        return 0;

    wxWindow* window = find_ui_window(panel_handle);
    UiHandleEntry* panel_entry = find_ui_handle(panel_handle, UiHandleKind::Window);

    if (!window || !panel_entry ||
        g_editor_frames.find(panel_entry->frame) == g_editor_frames.end())
        return 0;

    // A valid panel is exactly the object returned by the registered editor
    // frame. This proves its type without referring to hidden PROPERTIES_PANEL
    // RTTI; only then is the downcast and native property-grid call performed.
    auto* frame = static_cast<EDA_DRAW_FRAME*>(panel_entry->frame);
    if (frame->GetPropertiesPanel() != window)
        return 0;

    auto* panel = static_cast<PROPERTIES_PANEL*>(window);
    wxPropertyGrid* grid = panel->GetPropertyGrid();
    if (!grid)
        return 0;
    install_ui_window_destroy_hook(grid);
    return register_ui_handle(grid, UiHandleKind::PropertyGrid,
                              panel_entry->frame, panel);
}

int32_t ui_property_grid_append_string(uint64_t grid_handle, const char* label,
                                       const char* name, const char* value)
{
    if (!on_gui_thread() || !label || !name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    grid->Append(new wxStringProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                                      wxString::FromUTF8(value)));
    return 1;
}

int32_t ui_property_grid_append_bool(uint64_t grid_handle, const char* label,
                                     const char* name, int32_t value)
{
    if (!on_gui_thread() || !label || !name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    static_cast<wxPropertyGrid*>(entry->pointer)->Append(
        new wxBoolProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value != 0));
    return 1;
}

int32_t ui_property_grid_append_int(uint64_t grid_handle, const char* label,
                                    const char* name, int64_t value)
{
    if (!on_gui_thread() || !label || !name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    static_cast<wxPropertyGrid*>(entry->pointer)->Append(
        new wxIntProperty(wxString::FromUTF8(label), wxString::FromUTF8(name),
                          static_cast<long>(value)));
    return 1;
}

int32_t ui_property_grid_append_float(uint64_t grid_handle, const char* label,
                                      const char* name, double value)
{
    if (!on_gui_thread() || !label || !name || !std::isfinite(value))
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    static_cast<wxPropertyGrid*>(entry->pointer)->Append(
        new wxFloatProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value));
    return 1;
}

int32_t ui_property_grid_set_string(uint64_t grid_handle, const char* name, const char* value)
{
    if (!on_gui_thread() || !name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    static_cast<wxPropertyGrid*>(entry->pointer)->SetPropertyValue(
        wxString::FromUTF8(name), wxString::FromUTF8(value));
    return 1;
}

int32_t ui_property_grid_get_string(uint64_t grid_handle, const char* name,
                                    char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !name || !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyValueAsString(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_delete(uint64_t grid_handle, const char* name)
{
    if (!on_gui_thread() || !name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    const wxString property_name = wxString::FromUTF8(name);
    if (!grid->GetProperty(property_name))
        return 0;
    grid->DeleteProperty(property_name);
    return 1;
}

int32_t ui_property_grid_set_bool(uint64_t grid_handle, const char* name, int32_t value)
{
    if (!on_gui_thread() || !name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !std::isfinite(value))
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !label)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyLabel(property, wxString::FromUTF8(label));
    return 1;
}

int32_t ui_property_grid_get_label(uint64_t grid_handle, const char* name,
                                   char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !name || !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyLabel(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_set_help(uint64_t grid_handle, const char* name, const char* help)
{
    if (!on_gui_thread() || !name || !help)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyHelpString(property, wxString::FromUTF8(help));
    return 1;
}

int32_t ui_property_grid_get_help(uint64_t grid_handle, const char* name,
                                  char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || !name || !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    copy_utf8_to_buffer(grid->GetPropertyHelpString(property), buffer, capacity);
    return 1;
}

int32_t ui_property_grid_set_attribute_string(uint64_t grid_handle, const char* name,
                                              const char* attribute, const char* value)
{
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute ||
        !buffer || capacity == 0)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant(value != 0));
    return 1;
}

int32_t ui_property_grid_get_attribute_bool(uint64_t grid_handle, const char* name,
                                            const char* attribute, int32_t* value)
{
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute || !std::isfinite(value))
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant(value));
    return 1;
}

int32_t ui_property_grid_get_attribute_float(uint64_t grid_handle, const char* name,
                                             const char* attribute, double* value)
{
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name || !attribute || !*attribute)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property)
        return -1;
    grid->SetPropertyAttribute(property, wxString::FromUTF8(attribute), wxVariant());
    return 1;
}

int32_t ui_property_grid_append_category(uint64_t grid_handle, const char* label,
                                         const char* name)
{
    if (!on_gui_thread() || !label || !name || !*name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !category_name || !*category_name ||
        !label || !name || !*name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !category_name || !*category_name ||
        !label || !name || !*name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !category_name || !*category_name ||
        !label || !name || !*name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !category_name || !*category_name ||
        !label || !name || !*name || !std::isfinite(value))
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !name || !*name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* property = grid->GetProperty(wxString::FromUTF8(name));
    if (!property || !property->GetParent() ||
        property->GetIndexInParent() > static_cast<unsigned int>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(property->GetIndexInParent());
}

uint64_t ui_property_grid_bind_event(uint64_t grid_handle, uint32_t event_kind,
                                     KUA_UiPropertyGridEventCallback callback,
                                     void* user_data)
{
    if (!on_gui_thread() || !callback || event_kind == kUiPropertyGridChangingEvent)
        return 0;

    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry || !entry->frame || !entry->owner_window)
        return 0;

    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    auto* frame = static_cast<wxWindow*>(entry->frame);
    auto* owner_window = static_cast<wxWindow*>(entry->owner_window);
    if (!grid || !frame || !owner_window ||
        g_editor_frames.find(frame) == g_editor_frames.end() ||
        !window_belongs_to_editor(owner_window, frame))
        return 0;

    auto handler = std::make_shared<KuaPropertyGridEventHandler>();
    handler->grid_handle = grid_handle;
    handler->event_kind = event_kind;
    handler->callback = callback;
    handler->user_data = user_data;
    // wxPropertyGrid sends its public events to m_eventObject, which KiCad's
    // PROPERTIES_PANEL owns and binds to, rather than to the grid child itself.
    if (!bind_property_grid_event(owner_window, event_kind, handler.get()))
        return 0;

    uint64_t binding_handle = g_next_ui_handle++;
    if (binding_handle == 0)
        binding_handle = g_next_ui_handle++;

    g_property_grid_bindings.emplace(
        binding_handle,
        PropertyGridBindingEntry{grid, owner_window, frame, event_kind, std::move(handler)});
    return binding_handle;
}

uint64_t ui_property_grid_bind_changing_event(
    uint64_t grid_handle, KUA_UiPropertyGridChangingCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;

    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry || !entry->frame || !entry->owner_window)
        return 0;

    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    auto* frame = static_cast<wxWindow*>(entry->frame);
    auto* owner_window = static_cast<wxWindow*>(entry->owner_window);
    if (!grid || !frame || !owner_window ||
        g_editor_frames.find(frame) == g_editor_frames.end() ||
        !window_belongs_to_editor(owner_window, frame))
        return 0;

    auto handler = std::make_shared<KuaPropertyGridEventHandler>();
    handler->grid_handle = grid_handle;
    handler->event_kind = kUiPropertyGridChangingEvent;
    handler->changing_callback = callback;
    handler->user_data = user_data;
    // wxPropertyGrid sends its public events to the native Properties-panel
    // event target, not directly to the grid child.
    if (!bind_property_grid_event(owner_window, kUiPropertyGridChangingEvent, handler.get()))
        return 0;

    uint64_t binding_handle = g_next_ui_handle++;
    if (binding_handle == 0)
        binding_handle = g_next_ui_handle++;

    g_property_grid_bindings.emplace(
        binding_handle,
        PropertyGridBindingEntry{grid, owner_window, frame,
                                 kUiPropertyGridChangingEvent, std::move(handler)});
    return binding_handle;
}

int32_t ui_property_grid_unbind_event(uint64_t binding_handle)
{
    // Unbinding remains valid during KIFACE teardown after ordinary callbacks
    // have been disabled; it only removes a native handler and never calls extension code.
    if (!wxIsMainThread())
        return -1;

    const auto it = g_property_grid_bindings.find(binding_handle);
    if (it == g_property_grid_bindings.end())
        return -1;

    const auto binding = it->second;
    const bool removed = unbind_property_grid_event(
        binding.owner_window, binding.event_kind, binding.handler.get());

    // Erasing is safe even if this call is made from the callback itself:
    // the handler takes a shared keep-alive reference before invoking extension code.
    g_property_grid_bindings.erase(it);
    return removed ? 1 : -1;
}

int32_t ui_property_grid_insert_string_before(uint64_t grid_handle, const char* before_name,
                                              const char* label, const char* name,
                                              const char* value)
{
    if (!on_gui_thread() || !before_name || !*before_name ||
        !label || !name || !*name || !value)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !before_name || !*before_name ||
        !label || !name || !*name)
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !before_name || !*before_name ||
        !label || !name || !*name ||
        value < std::numeric_limits<long>::min() || value > std::numeric_limits<long>::max())
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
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
    if (!on_gui_thread() || !before_name || !*before_name ||
        !label || !name || !*name || !std::isfinite(value))
        return -1;
    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry)
        return -1;
    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    wxPGProperty* before = grid->GetProperty(wxString::FromUTF8(before_name));
    if (!before || !before->GetParent() || grid->GetProperty(wxString::FromUTF8(name)))
        return -1;
    wxPGProperty* inserted = grid->Insert(before,
        new wxFloatProperty(wxString::FromUTF8(label), wxString::FromUTF8(name), value));
    return inserted ? 1 : -1;
}

std::string wx_string_to_utf8(const wxString& value)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    return utf8.data() ? std::string(utf8.data()) : std::string();
}

bool copy_string_exact(const std::string& value, char* buffer, uint32_t capacity)
{
    if (!buffer || capacity == 0 || value.size() >= capacity)
        return false;
    if (!value.empty())
        std::memcpy(buffer, value.data(), value.size());
    buffer[value.size()] = '\0';
    return true;
}


bool resolve_selection_editor_frame(uint64_t editor_frame_handle, EDA_DRAW_FRAME** frame_out)
{
    if (!on_gui_thread() || !frame_out)
        return false;

    UiHandleEntry* entry = find_ui_handle(editor_frame_handle, UiHandleKind::Window);
    if (!entry || !entry->pointer || entry->pointer != entry->frame ||
        g_editor_frames.find(entry->frame) == g_editor_frames.end())
        return false;

    *frame_out = static_cast<EDA_DRAW_FRAME*>(static_cast<wxWindow*>(entry->pointer));
    return *frame_out != nullptr;
}

bool get_selection_document_identity(EDA_DRAW_FRAME* draw_frame,
                                     std::string* document_uuid,
                                     std::string* sheet_path)
{
    if (!draw_frame || !document_uuid || !sheet_path)
        return false;

#if defined(KUA_BUILD_EDITOR_PCB)
    auto* editor_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = editor_frame->GetBoard();
    if (!board)
        return false;
    *document_uuid = board->m_Uuid.AsStdString();
    sheet_path->clear();
#else
    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    if (!schematic_screen)
        return false;

    const auto& sheet_instances = schematic_screen->GetSheetInstances();

    // The root sheet has no serialized instance entry; its screen UUID is the
    // root document UUID and the complete one-element KIID path.
    if (sheet_instances.empty())
    {
        const KIID& root_uuid = schematic_screen->GetUuid();
        *document_uuid = wx_string_to_utf8(root_uuid.AsString());
        KIID_PATH root_path;
        root_path.push_back(root_uuid);
        *sheet_path = wx_string_to_utf8(root_path.AsString());
        return !document_uuid->empty();
    }

    const KIID_PATH& first_path = sheet_instances.front().m_Path;
    if (first_path.empty())
        return false;

    // The first KIID in each stored sheet-instance path is the root UUID.
    *document_uuid = wx_string_to_utf8(first_path.front().AsString());

    // A shared screen may have several valid sheet-instance paths. Report an
    // empty sheet path instead of returning an arbitrary instance.
    if (sheet_instances.size() == 1)
        *sheet_path = wx_string_to_utf8(first_path.AsString());
    else
        sheet_path->clear();
#endif

    return !document_uuid->empty();
}

int32_t ui_selection_get_count(uint64_t editor_frame_handle)
{
    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string document_uuid;
    std::string sheet_path;
    if (!get_selection_document_identity(draw_frame, &document_uuid, &sheet_path))
        return -1;

    const size_t count = draw_frame->GetCurrentSelection().GetSize();
    if (count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(count);
}

int32_t ui_selection_get_item_identity(
    uint64_t editor_frame_handle, uint32_t index,
    char* item_uuid, uint32_t item_uuid_capacity,
    char* item_class, uint32_t item_class_capacity,
    char* document_uuid, uint32_t document_uuid_capacity,
    char* sheet_path, uint32_t sheet_path_capacity)
{
    if (!on_gui_thread() || !item_uuid || item_uuid_capacity == 0 ||
        !item_class || item_class_capacity == 0 ||
        !document_uuid || document_uuid_capacity == 0 ||
        !sheet_path || sheet_path_capacity == 0)
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    SELECTION& selection = draw_frame->GetCurrentSelection();
    if (index >= selection.GetSize())
        return -1;
    EDA_ITEM* item = selection[index];
    if (!item)
        return -1;

    std::string document_uuid_value;
    std::string sheet_path_value;
    if (!get_selection_document_identity(draw_frame, &document_uuid_value, &sheet_path_value))
        return -1;

    const std::string item_uuid_value = item->m_Uuid.AsStdString();
    const std::string item_class_value = wx_string_to_utf8(item->GetClass());
    // Preflight every capacity before writing any output field.
    if (item_uuid_value.empty() || item_class_value.empty() ||
        item_uuid_value.size() >= item_uuid_capacity ||
        item_class_value.size() >= item_class_capacity ||
        document_uuid_value.size() >= document_uuid_capacity ||
        sheet_path_value.size() >= sheet_path_capacity)
        return -1;

    if (!copy_string_exact(item_uuid_value, item_uuid, item_uuid_capacity) ||
        !copy_string_exact(item_class_value, item_class, item_class_capacity) ||
        !copy_string_exact(document_uuid_value, document_uuid, document_uuid_capacity) ||
        !copy_string_exact(sheet_path_value, sheet_path, sheet_path_capacity))
        return -1;
    return 1;
}

bool on_gui_thread()
{
    return wxIsMainThread() && g_gui_callbacks_enabled.load(std::memory_order_acquire);
}

OverlayState* find_overlay(uint64_t handle)
{
    const auto it = g_overlays.find(handle);
    return it == g_overlays.end() ? nullptr : it->second.get();
}

void destroy_overlays_for_frame(void* frame)
{
    for (auto it = g_overlays.begin(); it != g_overlays.end();)
    {
        OverlayState& state = *it->second;
        if (state.frame != frame)
        {
            ++it;
            continue;
        }
        if (state.view && state.overlay)
            state.view->Remove(state.overlay.get());
        if (state.canvas)
            state.canvas->Refresh(false);
        it = g_overlays.erase(it);
    }
}

void destroy_owned_submenus_for_shutdown()
{
    std::vector<uint64_t> submenu_handles;
    for (const auto& [handle, entry] : g_ui_handles)
    {
        if (entry.kind == UiHandleKind::Menu && entry.menu_owned &&
            entry.menu_parent != 0)
            submenu_handles.push_back(handle);
    }

    auto depth = [](uint64_t handle, const auto& self) -> size_t
    {
        auto it = g_ui_handles.find(handle);
        if (it == g_ui_handles.end() || it->second.menu_parent == 0)
            return 0;
        return 1 + self(it->second.menu_parent, self);
    };
    std::sort(submenu_handles.begin(), submenu_handles.end(),
              [&](uint64_t a, uint64_t b) { return depth(a, depth) > depth(b, depth); });

    for (uint64_t submenu_handle : submenu_handles)
    {
        auto submenu_it = g_ui_handles.find(submenu_handle);
        if (submenu_it == g_ui_handles.end())
            continue;

        const uint64_t parent_handle = submenu_it->second.menu_parent;
        auto parent_it = g_ui_handles.find(parent_handle);
        auto* frame = static_cast<wxWindow*>(submenu_it->second.frame);
        const bool frame_is_live = frame &&
                                   g_editor_frames.find(frame) != g_editor_frames.end() &&
                                   !frame->IsBeingDeleted();
        auto* parent_menu = parent_it != g_ui_handles.end() &&
                            parent_it->second.kind == UiHandleKind::Menu &&
                            parent_it->second.pointer && frame_is_live
            ? static_cast<wxMenu*>(parent_it->second.pointer) : nullptr;
        auto* submenu = static_cast<wxMenu*>(submenu_it->second.pointer);

        if (parent_menu && submenu)
        {
            wxMenuItem* submenu_item = nullptr;
            for (size_t index = 0; index < parent_menu->GetMenuItemCount(); ++index)
            {
                wxMenuItem* item = parent_menu->FindItemByPosition(index);
                if (item && item->GetSubMenu() == submenu)
                {
                    submenu_item = item;
                    break;
                }
            }

            if (submenu_item)
            {
                erase_menu_descendant_handles(submenu_handle);
                parent_menu->Destroy(submenu_item);
            }
        }

        // If a native owner already destroyed the parent, do not dereference the
        // possibly stale submenu pointer; only revoke the KUA handle.
        g_ui_handles.erase(submenu_handle);
    }
}

void destroy_owned_menus_for_shutdown()
{
    destroy_owned_submenus_for_shutdown();
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();)
    {
        UiHandleEntry& entry = it->second;
        if (entry.kind != UiHandleKind::Menu || !entry.menu_owned)
        {
            ++it;
            continue;
        }

        auto* menu = static_cast<wxMenu*>(entry.pointer);
        if (entry.menu_attached)
        {
            erase_menu_descendant_handles(it->first);
            auto* frame = static_cast<wxWindow*>(entry.frame);
            const bool frame_is_live = frame && g_editor_frames.find(frame) != g_editor_frames.end() &&
                                       !frame->IsBeingDeleted();
            auto* native_frame = frame_is_live ? dynamic_cast<wxFrame*>(frame) : nullptr;
            wxMenuBar* bar = native_frame ? native_frame->GetMenuBar() : nullptr;
            if (bar)
            {
                for (size_t index = 0; index < bar->GetMenuCount(); ++index)
                {
                    if (bar->GetMenu(index) == menu)
                    {
                        wxMenu* detached = bar->Remove(index);
                        if (detached)
                            delete detached;
                        break;
                    }
                }
            }
            // If the menu is not present in a live bar, its pointer may already
            // have been destroyed by native frame teardown. Do not dereference it.
        }
        else if (menu && !menu->IsAttached() && !menu->GetParent())
        {
            erase_menu_descendant_handles(it->first);
            delete menu;
        }
        it = g_ui_handles.erase(it);
    }
}

void destroy_all_overlays()
{
    for (auto& entry : g_overlays)
    {
        OverlayState& state = *entry.second;
        if (state.view && state.overlay)
            state.view->Remove(state.overlay.get());
        if (state.canvas)
            state.canvas->Refresh(false);
    }
    g_overlays.clear();
    std::unordered_set<wxWindow*> property_grid_frames;
    for (const auto& [binding, entry] : g_property_grid_bindings)
    {
        (void)binding;
        property_grid_frames.insert(entry.frame);
    }
    for (wxWindow* frame : property_grid_frames)
        remove_property_grid_bindings_for_window(frame);
    g_property_grid_bindings.clear();

    std::unordered_set<wxWindow*> menu_frames;
    for (const auto& [binding, entry] : g_menu_bindings)
    {
        (void)binding;
        menu_frames.insert(entry.frame);
    }
    for (wxWindow* frame : menu_frames)
        remove_menu_bindings_for_window(frame);
    destroy_owned_menus_for_shutdown();
    if (g_window_event_filter_installed)
    {
        wxEvtHandler::RemoveFilter(&g_window_event_filter);
        g_window_event_filter_installed = false;
    }
    g_window_observers.clear();
    g_watched_ui_windows.clear();
    g_editor_frames.clear();
    g_ui_handles.clear();
    g_menu_bindings.clear();
}
#endif

void log_message(int level, const char* message)
{
    std::fprintf(stderr, "[kicad-unstable-api:%d] %s\n", level, message ? message : "");
    std::fflush(stderr);
}

#if defined(KUA_SYNTHETIC_ABI)
int post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    if (!callback || !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return 0;
    callback(user_data);
    return 1;
}
#else
struct DeferredCall
{
    KUA_GuiCallback callback{};
    void* user_data{};
};

int post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    if (!callback || !wxTheApp ||
        !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return 0;

    auto* deferred = new DeferredCall{callback, user_data};
    wxTheApp->CallAfter([deferred]() {
        if (g_gui_callbacks_enabled.load(std::memory_order_acquire))
            deferred->callback(deferred->user_data);
        delete deferred;
    });
    return 1;
}
#endif

#if defined(KUA_SYNTHETIC_ABI)
uint64_t overlay_create(void*, void*, void*) { return 0; }
int32_t overlay_destroy(uint64_t) { return -1; }
int32_t overlay_clear(uint64_t) { return -1; }
int32_t overlay_set_style(uint64_t, double, double, double, double, double, double, double, double,
                          double, int32_t, int32_t) { return -1; }
int32_t overlay_line(uint64_t, double, double, double, double) { return -1; }
int32_t overlay_circle(uint64_t, double, double, double) { return -1; }
int32_t overlay_rectangle(uint64_t, double, double, double, double) { return -1; }
int32_t overlay_segment(uint64_t, double, double, double, double, double) { return -1; }
int32_t overlay_arc(uint64_t, double, double, double, double, double) { return -1; }
int32_t overlay_polygon(uint64_t, const double*, uint32_t) { return -1; }
int32_t overlay_polyline(uint64_t, const double*, uint32_t) { return -1; }
int32_t overlay_bitmap_text(uint64_t, const char*, int32_t, int32_t, double, int32_t, int32_t) { return -1; }
uint64_t ui_window_get_handle(void*) { return 0; }
int32_t ui_window_get_top_level_windows(uint64_t, uint64_t*, uint32_t) { return -1; }
uint64_t ui_window_observe(uint64_t, KUA_UiWindowEventCallback, void*) { return 0; }
int32_t ui_window_unobserve(uint64_t) { return -1; }
uint64_t ui_window_create(uint64_t, uint32_t, int32_t, const char*, int32_t) { return 0; }
int32_t ui_window_destroy(uint64_t) { return -1; }
int32_t ui_window_show(uint64_t, int32_t) { return -1; }
int32_t ui_window_get_children(uint64_t, uint64_t*, uint32_t) { return -1; }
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
uint64_t ui_sizer_create(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t) { return 0; }
int32_t ui_sizer_add(uint64_t, uint64_t, int32_t, int32_t, int32_t) { return -1; }
int32_t ui_window_set_sizer(uint64_t, uint64_t) { return -1; }
int32_t ui_window_layout(uint64_t) { return -1; }
int32_t ui_notebook_add_page(uint64_t, uint64_t, const char*, int32_t) { return -1; }
int32_t ui_notebook_insert_page(uint64_t, uint32_t, uint64_t, const char*, int32_t) { return -1; }
int32_t ui_notebook_remove_page(uint64_t, uint32_t) { return -1; }
int32_t ui_notebook_get_page_count(uint64_t) { return -1; }
int32_t ui_notebook_set_selection(uint64_t, int32_t) { return -1; }
int32_t ui_notebook_get_page_text(uint64_t, uint32_t, char*, uint32_t) { return -1; }
uint64_t ui_notebook_get_page(uint64_t, uint32_t) { return 0; }
int32_t ui_notebook_get_selection(uint64_t) { return -1; }
int32_t ui_notebook_set_page_text(uint64_t, uint32_t, const char*) { return -1; }
int32_t ui_notebook_delete_page(uint64_t, uint32_t) { return -1; }
uint64_t ui_menu_bar_get(uint64_t) { return 0; }
uint64_t ui_menu_create(uint64_t) { return 0; }
int32_t ui_menu_destroy(uint64_t) { return -1; }
int32_t ui_menu_append(uint64_t, int32_t, const char*, const char*, uint32_t) { return -1; }
int32_t ui_menu_delete(uint64_t, int32_t) { return -1; }
int32_t ui_menu_append_submenu(uint64_t, uint64_t, int32_t, const char*, const char*) { return -1; }
int32_t ui_menu_insert_submenu(uint64_t, uint32_t, uint64_t, int32_t, const char*, const char*) { return -1; }
int32_t ui_menu_bar_append(uint64_t, uint64_t, const char*) { return -1; }
int32_t ui_menu_bar_remove(uint64_t, uint32_t) { return -1; }
int32_t ui_menu_bar_get_menu_count(uint64_t) { return -1; }
uint64_t ui_menu_bar_get_menu(uint64_t, uint32_t) { return 0; }
int32_t ui_menu_bar_insert(uint64_t, uint32_t, uint64_t, const char*) { return -1; }
int32_t ui_menu_bar_replace(uint64_t, uint32_t, uint64_t, const char*,
                            uint64_t*) { return -1; }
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
uint64_t ui_menu_bind(uint64_t, int32_t, KUA_GuiCallback, void*) { return 0; }
int32_t ui_menu_unbind(uint64_t) { return -1; }
uint64_t ui_aui_get_manager(uint64_t) { return 0; }
int32_t ui_aui_add_pane(uint64_t, uint64_t, const KUA_AuiPaneOptions*) { return -1; }
int32_t ui_aui_detach_pane(uint64_t, uint64_t) { return -1; }
int32_t ui_aui_update(uint64_t) { return -1; }
int32_t ui_aui_get_pane_state(uint64_t, uint64_t, KUA_AuiPaneState*) { return -1; }
int32_t ui_aui_insert_pane(uint64_t, uint64_t, uint64_t, uint32_t) { return -1; }
int32_t ui_aui_pane_show(uint64_t, uint64_t, int32_t) { return -1; }
int32_t ui_aui_pane_get_details(uint64_t, uint64_t, KUA_AuiPaneDetails*) { return -1; }
int32_t ui_aui_pane_get_caption(uint64_t, uint64_t, char*, uint32_t) { return -1; }
int32_t ui_aui_pane_set_caption(uint64_t, uint64_t, const char*) { return -1; }
int32_t ui_aui_pane_set_sizes(uint64_t, uint64_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) { return -1; }
int32_t ui_aui_pane_set_floating_geometry(uint64_t, uint64_t, int32_t, int32_t, int32_t, int32_t) { return -1; }
int32_t ui_aui_pane_set_flags(uint64_t, uint64_t, uint32_t, uint32_t) { return -1; }
int32_t ui_aui_pane_apply_preset(uint64_t, uint64_t, uint32_t) { return -1; }
int32_t ui_aui_pane_set_icon(uint64_t, uint64_t, const uint8_t*, uint32_t,
                             uint32_t, uint32_t) { return -1; }
int32_t ui_aui_pane_clear_icon(uint64_t, uint64_t) { return -1;}
int32_t ui_aui_save_pane_info(uint64_t, uint64_t, char*, uint32_t) { return -1; }
int32_t ui_aui_load_pane_info(uint64_t, uint64_t, const char*) { return -1; }
int32_t ui_aui_maximize_pane(uint64_t, uint64_t) { return -1; }
int32_t ui_aui_restore_pane(uint64_t, uint64_t) { return -1; }
int32_t ui_aui_restore_maximized_pane(uint64_t) { return -1; }
int32_t ui_aui_save_perspective(uint64_t, char*, uint32_t) { return -1; }
int32_t ui_aui_load_perspective(uint64_t, const char*, int32_t) { return -1; }
int32_t ui_aui_get_pane_count(uint64_t) { return -1; }
uint64_t ui_aui_get_pane_window(uint64_t, uint32_t) { return 0; }
uint64_t ui_properties_get_panel(uint64_t) { return 0; }
uint64_t ui_properties_get_grid(uint64_t) { return 0; }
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
uint64_t ui_property_grid_bind_event(uint64_t, uint32_t, KUA_UiPropertyGridEventCallback, void*) { return 0; }
uint64_t ui_property_grid_bind_changing_event(uint64_t, KUA_UiPropertyGridChangingCallback, void*) { return 0; }
int32_t ui_property_grid_unbind_event(uint64_t) { return -1; }
int32_t ui_view_to_world(uint64_t, int32_t, double, double, double*, double*) { return -1; }
int32_t ui_view_to_screen(uint64_t, int32_t, double, double, double*, double*) { return -1; }
int32_t ui_view_get_scale(uint64_t, double*) { return -1; }
int32_t ui_view_get_center(uint64_t, double*, double*) { return -1; }
int32_t ui_view_get_screen_pixel_size(uint64_t, int32_t*, int32_t*) { return -1; }
int32_t ui_view_get_viewport(uint64_t, double*, double*, double*, double*) { return -1; }
int32_t ui_view_refresh(uint64_t) { return -1; }
int32_t ui_view_set_layer_visible(uint64_t, int32_t, int32_t) { return -1; }
int32_t ui_view_set_layer_display_only(uint64_t, int32_t, int32_t) { return -1; }
int32_t ui_document_get_path(uint64_t, char*, uint32_t) { return -1; }
int32_t ui_document_is_modified(uint64_t) { return -1; }
int32_t ui_schematic_get_current_sheet_path(uint64_t, char*, uint32_t) { return -1; }
int32_t ui_board_get_item_counts(uint64_t, uint64_t*, uint64_t*, uint64_t*, uint64_t*) { return -1; }
int32_t ui_selection_get_count(uint64_t) { return -1; }
int32_t ui_selection_get_item_identity(uint64_t, uint32_t, char*, uint32_t,
                                        char*, uint32_t, char*, uint32_t,
                                        char*, uint32_t) { return -1; }
int32_t ui_view_set_scale(uint64_t, double) { return -1; }
int32_t ui_view_set_center(uint64_t, double, double) { return -1; }
#else
uint64_t overlay_create(void* frame, void* canvas, void* view)
{
    if (!on_gui_thread() || !frame || !canvas || !view)
        return 0;
    const auto frame_it = g_editor_frames.find(frame);
    if (frame_it == g_editor_frames.end() || frame_it->second.canvas != canvas ||
        frame_it->second.view != view)
        return 0;
    auto state = std::make_unique<OverlayState>();
    state->frame = frame;
    state->canvas = static_cast<EDA_DRAW_PANEL_GAL*>(canvas);
    state->view = static_cast<KIGFX::VIEW*>(view);
    state->overlay = state->view->MakeOverlay();
    if (!state->overlay)
        return 0;
    uint64_t handle = g_next_overlay_handle++;
    if (handle == 0)
        handle = g_next_overlay_handle++;
    g_overlays.emplace(handle, std::move(state));
    return handle;
}

int32_t overlay_destroy(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    const auto it = g_overlays.find(handle);
    if (it == g_overlays.end())
        return -1;
    OverlayState& state = *it->second;
    if (state.view && state.overlay)
        state.view->Remove(state.overlay.get());
    if (state.canvas)
        state.canvas->Refresh(false);
    g_overlays.erase(it);
    return 1;
}

int32_t overlay_clear(uint64_t handle)
{
    if (!on_gui_thread())
        return -1;
    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay)
        return -1;
    state->overlay->Clear();
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_set_style(uint64_t handle, double sr, double sg, double sb, double sa,
                          double fr, double fg, double fb, double fa, double width,
                          int32_t stroke, int32_t fill)
{
    if (!on_gui_thread() || width < 0.0 ||
        sr < 0.0 || sr > 1.0 || sg < 0.0 || sg > 1.0 || sb < 0.0 || sb > 1.0 || sa < 0.0 || sa > 1.0 ||
        fr < 0.0 || fr > 1.0 || fg < 0.0 || fg > 1.0 || fb < 0.0 || fb > 1.0 || fa < 0.0 || fa > 1.0)
        return -1;
    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay)
        return -1;
    state->overlay->SetStrokeColor(KIGFX::COLOR4D(sr, sg, sb, sa));
    state->overlay->SetFillColor(KIGFX::COLOR4D(fr, fg, fb, fa));
    state->overlay->SetLineWidth(width);
    state->overlay->SetIsStroke(stroke != 0);
    state->overlay->SetIsFill(fill != 0);
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_line(uint64_t handle, double x1, double y1, double x2, double y2)
{
    if (!on_gui_thread())
        return -1;
    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay)
        return -1;
    state->overlay->Line(VECTOR2D(x1, y1), VECTOR2D(x2, y2));
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_circle(uint64_t handle, double cx, double cy, double radius)
{
    if (!on_gui_thread() || radius < 0.0)
        return -1;
    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay)
        return -1;
    state->overlay->Circle(VECTOR2D(cx, cy), radius);
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_rectangle(uint64_t handle, double x1, double y1, double x2, double y2)
{
    if (!on_gui_thread())
        return -1;
    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay)
        return -1;
    state->overlay->Rectangle(VECTOR2D(x1, y1), VECTOR2D(x2, y2));
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_segment(uint64_t handle, double x1, double y1,
                        double x2, double y2, double width)
{
    if (!on_gui_thread() || !std::isfinite(x1) || !std::isfinite(y1) ||
        !std::isfinite(x2) || !std::isfinite(y2) ||
        !std::isfinite(width) || width < 0.0)
        return -1;

    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay || !state->canvas)
        return -1;

    state->overlay->Segment(VECTOR2D(x1, y1), VECTOR2D(x2, y2), width);
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_arc(uint64_t handle, double center_x, double center_y,
                    double radius, double start_degrees, double end_degrees)
{
    if (!on_gui_thread() || !std::isfinite(center_x) || !std::isfinite(center_y) ||
        !std::isfinite(radius) || radius < 0.0 ||
        !std::isfinite(start_degrees) || !std::isfinite(end_degrees))
        return -1;

    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay || !state->canvas)
        return -1;

    state->overlay->Arc(VECTOR2D(center_x, center_y), radius,
                        EDA_ANGLE(start_degrees, DEGREES_T),
                        EDA_ANGLE(end_degrees, DEGREES_T));
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_polygon(uint64_t handle, const double* xy_pairs, uint32_t point_count)
{
    constexpr uint32_t kMaxOverlayPoints = 4096;
    if (!on_gui_thread() || !xy_pairs || point_count < 3 ||
        point_count > kMaxOverlayPoints)
        return -1;

    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay || !state->canvas)
        return -1;

    std::vector<VECTOR2D> points;
    points.reserve(point_count);
    for (uint32_t i = 0; i < point_count; ++i)
    {
        const double x = xy_pairs[2 * i];
        const double y = xy_pairs[2 * i + 1];
        if (!std::isfinite(x) || !std::isfinite(y))
            return -1;
        points.emplace_back(x, y);
    }

    state->overlay->Polygon(points.data(), static_cast<int>(points.size()));
    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_polyline(uint64_t handle, const double* xy_pairs, uint32_t point_count)
{
    constexpr uint32_t kMaxOverlayPoints = 4096;
    if (!on_gui_thread() || !xy_pairs || point_count < 2 ||
        point_count > kMaxOverlayPoints)
        return -1;

    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay || !state->canvas)
        return -1;

    std::vector<VECTOR2D> points;
    points.reserve(point_count);
    for (uint32_t i = 0; i < point_count; ++i)
    {
        const double x = xy_pairs[2 * i];
        const double y = xy_pairs[2 * i + 1];
        if (!std::isfinite(x) || !std::isfinite(y))
            return -1;
        points.emplace_back(x, y);
    }

    // VIEW_OVERLAY::Polyline uses integer SHAPE_LINE_CHAIN coordinates. Preserve
    // KUA's double-IU precision using the equivalent sequence of native Line calls.
    state->overlay->SetIsStroke(true);
    state->overlay->SetIsFill(false);
    for (size_t i = 1; i < points.size(); ++i)
        state->overlay->Line(points[i - 1], points[i]);

    state->canvas->Refresh(false);
    return 1;
}

int32_t overlay_bitmap_text(uint64_t handle, const char* utf8_text,
                            int32_t x, int32_t y, double angle_degrees,
                            int32_t glyph_width, int32_t glyph_height)
{
    constexpr size_t kMaxOverlayTextBytes = 4096;
    if (!on_gui_thread() || !utf8_text || !std::isfinite(angle_degrees) ||
        glyph_width <= 0 || glyph_height <= 0 ||
        std::strlen(utf8_text) > kMaxOverlayTextBytes)
        return -1;

    OverlayState* state = find_overlay(handle);
    if (!state || !state->overlay || !state->canvas)
        return -1;

    state->overlay->SetGlyphSize(VECTOR2I(glyph_width, glyph_height));
    state->overlay->BitmapText(wxString::FromUTF8(utf8_text), VECTOR2I(x, y),
                               EDA_ANGLE(angle_degrees, DEGREES_T));
    state->canvas->Refresh(false);
    return 1;
}

bool find_editor_view(uint64_t editor_frame_handle, KIGFX::VIEW** view,
                      EDA_DRAW_PANEL_GAL** canvas = nullptr)
{
    if (!view)
        return false;

    UiHandleEntry* frame_entry =
        find_ui_handle(editor_frame_handle, UiHandleKind::Window);
    auto* frame = frame_entry ? static_cast<wxWindow*>(frame_entry->pointer) : nullptr;
    if (!frame || frame_entry->frame != frame || frame_entry->owner_window != frame)
        return false;

    const auto frame_state = g_editor_frames.find(frame);
    if (frame_state == g_editor_frames.end() || !frame_state->second.canvas ||
        !frame_state->second.view ||
        frame_state->second.canvas->GetView() != frame_state->second.view)
        return false;

    *view = frame_state->second.view;
    if (canvas)
        *canvas = frame_state->second.canvas;
    return true;
}

bool find_editor_screen(uint64_t editor_frame_handle, EDA_DRAW_FRAME** draw_frame,
                        BASE_SCREEN** screen)
{
    if (!draw_frame || !screen)
        return false;

    UiHandleEntry* frame_entry =
        find_ui_handle(editor_frame_handle, UiHandleKind::Window);
    auto* frame = frame_entry ? static_cast<wxWindow*>(frame_entry->pointer) : nullptr;
    if (!frame || frame_entry->frame != frame || frame_entry->owner_window != frame ||
        g_editor_frames.find(frame) == g_editor_frames.end())
        return false;

    auto* native_frame = static_cast<EDA_DRAW_FRAME*>(frame);
    BASE_SCREEN* native_screen = native_frame->GetScreen();
    if (!native_screen)
        return false;

    *draw_frame = native_frame;
    *screen = native_screen;
    return true;
}

int32_t ui_document_get_path(uint64_t editor_frame_handle, char* buffer, uint32_t capacity)
{
    if (!on_gui_thread() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

    wxString path;
#if defined(KUA_BUILD_EDITOR_PCB)
    // The PCB editor class ID proves this native frame type.
    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(frame);
    BOARD* board = pcb_frame->GetBoard();
    if (board)
        path = board->GetFileName();
#else
    // The active schematic screen owns the current schematic file name.
    auto* schematic_screen = static_cast<SCH_SCREEN*>(screen);
    path = schematic_screen->GetFileName();
#endif

    // An empty path is valid for a new, unsaved document.
    return copy_utf8_with_length(path, buffer, capacity);
}

int32_t ui_document_is_modified(uint64_t editor_frame_handle)
{
    if (!on_gui_thread())
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

    (void) frame;
    return screen->IsContentModified() ? 1 : 0;
}


int32_t ui_schematic_get_current_sheet_path(uint64_t editor_frame_handle, char* buffer,
                                            uint32_t capacity)
{
    if (!on_gui_thread() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

#if defined(KUA_BUILD_EDITOR_PCB)
    (void) frame;
    (void) screen;
    return -1;
#else
    (void) frame;
    auto* schematic_screen = static_cast<SCH_SCREEN*>(screen);
    const auto& sheet_instances = schematic_screen->GetSheetInstances();

    // The root sheet's empty instance is intentionally omitted by the file
    // parser. Its stable KIID path is the root screen UUID by itself.
    // Non-root shared screens can represent several paths, so do not guess.
    KIID_PATH unique_path;
    if (sheet_instances.empty())
    {
        unique_path.push_back(schematic_screen->GetUuid());
    }
    else if (sheet_instances.size() == 1)
    {
        unique_path = sheet_instances.front().m_Path;
    }
    else
    {
        return -1;
    }

    if (unique_path.empty())
        return -1;

    const wxString path = unique_path.AsString();
    return copy_utf8_with_length(path, buffer, capacity);
#endif
}

int32_t ui_board_get_item_counts(uint64_t editor_frame_handle,
                                 uint64_t* footprint_count,
                                 uint64_t* track_item_count,
                                 uint64_t* drawing_count,
                                 uint64_t* zone_count)
{
    if (!on_gui_thread() || !footprint_count || !track_item_count || !drawing_count ||
        !zone_count || footprint_count == track_item_count ||
        footprint_count == drawing_count || footprint_count == zone_count ||
        track_item_count == drawing_count || track_item_count == zone_count ||
        drawing_count == zone_count)
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

#if defined(KUA_BUILD_EDITOR_PCB)
    (void) screen;
    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(frame);
    BOARD* board = pcb_frame->GetBoard();
    if (!board)
        return -1;

    const uint64_t footprints = static_cast<uint64_t>(board->Footprints().size());
    const uint64_t tracks = static_cast<uint64_t>(board->Tracks().size());
    const uint64_t drawings = static_cast<uint64_t>(board->Drawings().size());
    const uint64_t zones = static_cast<uint64_t>(board->Zones().size());

    *footprint_count = footprints;
    *track_item_count = tracks;
    *drawing_count = drawings;
    *zone_count = zones;
    return 1;
#else
    (void) frame;
    (void) screen;
    return -1;
#endif
}

int32_t ui_view_to_world(uint64_t editor_frame_handle, int32_t absolute,
                         double screen_x, double screen_y,
                         double* world_x, double* world_y)
{
    if (!on_gui_thread() || !world_x || !world_y ||
        (absolute != 0 && absolute != 1) ||
        !std::isfinite(screen_x) || !std::isfinite(screen_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D world = view->ToWorld(VECTOR2D(screen_x, screen_y), absolute != 0);
    if (!std::isfinite(world.x) || !std::isfinite(world.y))
        return -1;

    *world_x = world.x;
    *world_y = world.y;
    return 1;
}

int32_t ui_view_to_screen(uint64_t editor_frame_handle, int32_t absolute,
                          double world_x, double world_y,
                          double* screen_x, double* screen_y)
{
    if (!on_gui_thread() || !screen_x || !screen_y ||
        (absolute != 0 && absolute != 1) ||
        !std::isfinite(world_x) || !std::isfinite(world_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D screen = view->ToScreen(VECTOR2D(world_x, world_y), absolute != 0);
    if (!std::isfinite(screen.x) || !std::isfinite(screen.y))
        return -1;

    *screen_x = screen.x;
    *screen_y = screen.y;
    return 1;
}

int32_t ui_view_get_scale(uint64_t editor_frame_handle, double* scale)
{
    if (!on_gui_thread() || !scale)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const double value = view->GetScale();
    if (!std::isfinite(value) || value <= 0.0)
        return -1;

    *scale = value;
    return 1;
}

int32_t ui_view_get_center(uint64_t editor_frame_handle, double* center_x,
                           double* center_y)
{
    if (!on_gui_thread() || !center_x || !center_y || center_x == center_y)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D center = view->GetCenter();
    if (!std::isfinite(center.x) || !std::isfinite(center.y))
        return -1;

    *center_x = center.x;
    *center_y = center.y;
    return 1;
}

int32_t ui_view_get_screen_pixel_size(uint64_t editor_frame_handle,
                                      int32_t* width, int32_t* height)
{
    if (!on_gui_thread() || !width || !height || width == height)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2I size = view->GetScreenPixelSize();
    if (size.x < 0 || size.y < 0)
        return -1;

    *width = size.x;
    *height = size.y;
    return 1;
}

int32_t ui_view_get_viewport(uint64_t editor_frame_handle, double* left,
                             double* top, double* right, double* bottom)
{
    if (!on_gui_thread() || !left || !top || !right || !bottom ||
        left == top || left == right || left == bottom ||
        top == right || top == bottom || right == bottom)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const BOX2D viewport = view->GetViewport();
    const double l = viewport.GetLeft();
    const double t = viewport.GetTop();
    const double r = viewport.GetRight();
    const double b = viewport.GetBottom();
    if (!std::isfinite(l) || !std::isfinite(t) ||
        !std::isfinite(r) || !std::isfinite(b) || r < l || b < t)
        return -1;

    *left = l;
    *top = t;
    *right = r;
    *bottom = b;
    return 1;
}

int32_t ui_view_refresh(uint64_t editor_frame_handle)
{
    if (!on_gui_thread())
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_scale(uint64_t editor_frame_handle, double scale)
{
    if (!on_gui_thread() || !std::isfinite(scale) || scale <= 0.0)
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // Preserve native VIEW min/max scale clamping and anchor-at-center behavior.
    view->SetScale(scale);
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_center(uint64_t editor_frame_handle, double center_x, double center_y)
{
    if (!on_gui_thread() || !std::isfinite(center_x) || !std::isfinite(center_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // VIEW applies its native drawing-boundary clamping.
    view->SetCenter(VECTOR2D(center_x, center_y));
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_layer_visible(uint64_t editor_frame_handle, int32_t layer,
                                  int32_t visible)
{
    if (!on_gui_thread() || (visible != 0 && visible != 1))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // KiCad's setter is a void operation and intentionally ignores unknown layer IDs.
    view->SetLayerVisible(layer, visible != 0);
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_layer_display_only(uint64_t editor_frame_handle, int32_t layer,
                                       int32_t display_only)
{
    if (!on_gui_thread() || (display_only != 0 && display_only != 1))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // KiCad's setter is a void operation and intentionally ignores unknown layer IDs.
    view->SetLayerDisplayOnly(layer, display_only != 0);
    canvas->Refresh(false);
    return 1;
}
#endif

KUA_HostApi make_host_api()
{
    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.struct_size = sizeof(KUA_HostApi);
    #if defined(KUA_KICAD_ABI_TAG)
    host.host_build_tag = KUA_KICAD_ABI_TAG;
#else
    host.host_build_tag = "kicad-unstable-api/synthetic-test-build";
#endif
    host.editor_kind = kEditorKind;
    host.log = &log_message;
    host.post_to_gui = &post_to_gui;
    host.overlay_create = &overlay_create;
    host.overlay_destroy = &overlay_destroy;
    host.overlay_clear = &overlay_clear;
    host.overlay_set_style = &overlay_set_style;
    host.overlay_line = &overlay_line;
    host.overlay_circle = &overlay_circle;
    host.overlay_rectangle = &overlay_rectangle;
    host.ui_window_get_handle = &ui_window_get_handle;
    host.ui_window_create = &ui_window_create;
    host.ui_window_destroy = &ui_window_destroy;
    host.ui_window_show = &ui_window_show;
    host.ui_window_get_children = &ui_window_get_children;
    host.ui_window_get_top_level_windows = &ui_window_get_top_level_windows;
    host.ui_window_observe = &ui_window_observe;
    host.ui_window_unobserve = &ui_window_unobserve;
    host.ui_text_ctrl_set_value = &ui_text_ctrl_set_value;
    host.ui_text_ctrl_get_value = &ui_text_ctrl_get_value;
    host.ui_check_box_set_value = &ui_check_box_set_value;
    host.ui_check_box_get_value = &ui_check_box_get_value;
    host.ui_choice_append = &ui_choice_append;
    host.ui_choice_clear = &ui_choice_clear;
    host.ui_choice_get_count = &ui_choice_get_count;
    host.ui_choice_set_selection = &ui_choice_set_selection;
    host.ui_choice_get_selection = &ui_choice_get_selection;
    host.ui_choice_get_string_selection = &ui_choice_get_string_selection;
    host.ui_window_enable = &ui_window_enable;
    host.ui_window_raise = &ui_window_raise;
    host.ui_window_set_focus = &ui_window_set_focus;
    host.ui_window_set_size = &ui_window_set_size;
    host.ui_window_get_size = &ui_window_get_size;
    host.ui_window_set_position = &ui_window_set_position;
    host.ui_window_get_position = &ui_window_get_position;
    host.ui_window_get_class_name = &ui_window_get_class_name;
    host.ui_window_set_text = &ui_window_set_text;
    host.ui_sizer_create = &ui_sizer_create;
    host.ui_sizer_add = &ui_sizer_add;
    host.ui_window_set_sizer = &ui_window_set_sizer;
    host.ui_window_layout = &ui_window_layout;
    host.ui_notebook_add_page = &ui_notebook_add_page;
    host.ui_notebook_insert_page = &ui_notebook_insert_page;
    host.ui_notebook_remove_page = &ui_notebook_remove_page;
    host.ui_notebook_get_page_count = &ui_notebook_get_page_count;
    host.ui_notebook_set_selection = &ui_notebook_set_selection;
    host.ui_notebook_get_page_text = &ui_notebook_get_page_text;
    host.ui_menu_bar_get = &ui_menu_bar_get;
    host.ui_menu_create = &ui_menu_create;
    host.ui_menu_destroy = &ui_menu_destroy;
    host.ui_menu_append = &ui_menu_append;
    host.ui_menu_delete = &ui_menu_delete;
    host.ui_menu_bar_append = &ui_menu_bar_append;
    host.ui_menu_bar_remove = &ui_menu_bar_remove;
    host.ui_menu_bar_get_menu_count = &ui_menu_bar_get_menu_count;
    host.ui_menu_bar_get_menu = &ui_menu_bar_get_menu;
    host.ui_menu_bar_insert = &ui_menu_bar_insert;
    host.ui_menu_bar_replace = &ui_menu_bar_replace;
    host.ui_menu_bar_set_label = &ui_menu_bar_set_label;
    host.ui_menu_bar_get_label = &ui_menu_bar_get_label;
    host.ui_menu_get_item_count = &ui_menu_get_item_count;
    host.ui_menu_insert = &ui_menu_insert;
    host.ui_menu_append_separator = &ui_menu_append_separator;
    host.ui_menu_insert_separator = &ui_menu_insert_separator;
    host.ui_menu_enable = &ui_menu_enable;
    host.ui_menu_check = &ui_menu_check;
    host.ui_menu_is_enabled = &ui_menu_is_enabled;
    host.ui_menu_is_checked = &ui_menu_is_checked;
    host.ui_menu_set_label = &ui_menu_set_label;
    host.ui_menu_get_label = &ui_menu_get_label;
    host.ui_menu_bind = &ui_menu_bind;
    host.ui_menu_unbind = &ui_menu_unbind;
    host.ui_aui_get_manager = &ui_aui_get_manager;
    host.ui_aui_add_pane = &ui_aui_add_pane;
    host.ui_aui_detach_pane = &ui_aui_detach_pane;
    host.ui_aui_update = &ui_aui_update;
    host.ui_aui_get_pane_state = &ui_aui_get_pane_state;
    host.ui_aui_insert_pane = &ui_aui_insert_pane;
    host.ui_aui_pane_show = &ui_aui_pane_show;
    host.ui_aui_save_perspective = &ui_aui_save_perspective;
    host.ui_aui_load_perspective = &ui_aui_load_perspective;
    host.ui_aui_get_pane_count = &ui_aui_get_pane_count;
    host.ui_aui_get_pane_window = &ui_aui_get_pane_window;
    host.ui_properties_get_panel = &ui_properties_get_panel;
    host.ui_properties_get_grid = &ui_properties_get_grid;
    host.ui_property_grid_append_string = &ui_property_grid_append_string;
    host.ui_property_grid_append_bool = &ui_property_grid_append_bool;
    host.ui_property_grid_append_int = &ui_property_grid_append_int;
    host.ui_property_grid_append_float = &ui_property_grid_append_float;
    host.ui_property_grid_set_string = &ui_property_grid_set_string;
    host.ui_property_grid_get_string = &ui_property_grid_get_string;
    host.ui_property_grid_delete = &ui_property_grid_delete;
    host.ui_property_grid_set_bool = &ui_property_grid_set_bool;
    host.ui_property_grid_get_bool = &ui_property_grid_get_bool;
    host.ui_property_grid_set_int = &ui_property_grid_set_int;
    host.ui_property_grid_get_int = &ui_property_grid_get_int;
    host.ui_property_grid_set_float = &ui_property_grid_set_float;
    host.ui_property_grid_get_float = &ui_property_grid_get_float;
    host.ui_property_grid_set_label = &ui_property_grid_set_label;
    host.ui_property_grid_get_label = &ui_property_grid_get_label;
    host.ui_property_grid_set_help = &ui_property_grid_set_help;
    host.ui_property_grid_get_help = &ui_property_grid_get_help;
    host.ui_property_grid_set_attribute_string = &ui_property_grid_set_attribute_string;
    host.ui_property_grid_get_attribute_string = &ui_property_grid_get_attribute_string;
    host.ui_property_grid_set_attribute_bool = &ui_property_grid_set_attribute_bool;
    host.ui_property_grid_get_attribute_bool = &ui_property_grid_get_attribute_bool;
    host.ui_property_grid_set_attribute_int = &ui_property_grid_set_attribute_int;
    host.ui_property_grid_get_attribute_int = &ui_property_grid_get_attribute_int;
    host.ui_property_grid_set_attribute_float = &ui_property_grid_set_attribute_float;
    host.ui_property_grid_get_attribute_float = &ui_property_grid_get_attribute_float;
    host.ui_property_grid_clear_attribute = &ui_property_grid_clear_attribute;
    host.ui_property_grid_append_category = &ui_property_grid_append_category;
    host.ui_property_grid_append_string_in_category = &ui_property_grid_append_string_in_category;
    host.ui_property_grid_append_bool_in_category = &ui_property_grid_append_bool_in_category;
    host.ui_property_grid_append_int_in_category = &ui_property_grid_append_int_in_category;
    host.ui_property_grid_append_float_in_category = &ui_property_grid_append_float_in_category;
    host.ui_property_grid_insert_string_before = &ui_property_grid_insert_string_before;
    host.ui_property_grid_insert_bool_before = &ui_property_grid_insert_bool_before;
    host.ui_property_grid_insert_int_before = &ui_property_grid_insert_int_before;
    host.ui_property_grid_insert_float_before = &ui_property_grid_insert_float_before;
    host.ui_property_grid_get_property_index = &ui_property_grid_get_property_index;
    host.ui_property_grid_bind_event = &ui_property_grid_bind_event;
    host.ui_property_grid_unbind_event = &ui_property_grid_unbind_event;
    host.ui_notebook_get_page = &ui_notebook_get_page;
    host.ui_notebook_get_selection = &ui_notebook_get_selection;
    host.ui_notebook_set_page_text = &ui_notebook_set_page_text;
    host.ui_notebook_delete_page = &ui_notebook_delete_page;
    host.ui_view_to_world = &ui_view_to_world;
    host.ui_view_to_screen = &ui_view_to_screen;
    host.ui_view_get_scale = &ui_view_get_scale;
    host.ui_view_get_center = &ui_view_get_center;
    host.ui_view_get_screen_pixel_size = &ui_view_get_screen_pixel_size;
    host.ui_view_get_viewport = &ui_view_get_viewport;
    host.ui_view_refresh = &ui_view_refresh;
    host.overlay_segment = &overlay_segment;
    host.overlay_arc = &overlay_arc;
    host.overlay_polygon = &overlay_polygon;
    host.overlay_polyline = &overlay_polyline;
    host.overlay_bitmap_text = &overlay_bitmap_text;
    host.ui_view_set_layer_visible = &ui_view_set_layer_visible;
    host.ui_view_set_layer_display_only = &ui_view_set_layer_display_only;
    host.ui_aui_pane_get_details = &ui_aui_pane_get_details;
    host.ui_aui_pane_get_caption = &ui_aui_pane_get_caption;
    host.ui_aui_pane_set_caption = &ui_aui_pane_set_caption;
    host.ui_aui_pane_set_sizes = &ui_aui_pane_set_sizes;
    host.ui_aui_pane_set_floating_geometry = &ui_aui_pane_set_floating_geometry;
    host.ui_aui_pane_set_flags = &ui_aui_pane_set_flags;
    host.ui_aui_pane_apply_preset = &ui_aui_pane_apply_preset;
    host.ui_aui_pane_set_icon = &ui_aui_pane_set_icon;
    host.ui_aui_pane_clear_icon = &ui_aui_pane_clear_icon;
    host.ui_aui_save_pane_info = &ui_aui_save_pane_info;
    host.ui_aui_load_pane_info = &ui_aui_load_pane_info;
    host.ui_aui_maximize_pane = &ui_aui_maximize_pane;
    host.ui_aui_restore_pane = &ui_aui_restore_pane;
    host.ui_aui_restore_maximized_pane = &ui_aui_restore_maximized_pane;
    host.ui_menu_append_submenu = &ui_menu_append_submenu;
    host.ui_menu_insert_submenu = &ui_menu_insert_submenu;
    host.ui_document_get_path = &ui_document_get_path;
    host.ui_document_is_modified = &ui_document_is_modified;
    host.ui_schematic_get_current_sheet_path = &ui_schematic_get_current_sheet_path;
    host.ui_board_get_item_counts = &ui_board_get_item_counts;
    host.ui_selection_get_count = &ui_selection_get_count;
    host.ui_selection_get_item_identity = &ui_selection_get_item_identity;
    host.ui_view_set_scale = &ui_view_set_scale;
    host.ui_view_set_center = &ui_view_set_center;
    host.ui_property_grid_bind_changing_event = &ui_property_grid_bind_changing_event;
    return host;
}

std::filesystem::path current_module_path()
{
#if defined(_WIN32)
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&KIFACE_1), &module))
        return {};
    std::wstring buffer(32768, L'\0');
    DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size())
        return {};
    buffer.resize(length);
    return std::filesystem::path(buffer);
#else
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&KIFACE_1), &info) == 0 || !info.dli_fname)
        return {};
    return std::filesystem::absolute(info.dli_fname);
#endif
}

KUA_ModuleHandle open_module(const std::filesystem::path& path)
{
#if defined(_WIN32)
    return LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
#else
    return dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
#endif
}

void* find_symbol(KUA_ModuleHandle handle, const char* name)
{
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(handle, name));
#else
    return dlsym(handle, name);
#endif
}

std::filesystem::path original_module_path(const std::filesystem::path& proxy_path)
{
    const auto parent = proxy_path.parent_path();
    const auto extension = proxy_path.extension();
    const auto stem = proxy_path.stem().string();
    return parent / (stem + ".original" + extension.string());
}

bool load_original(KIFACE_GETTER_FUNC** getter_out, int* version, int kiway_version,
                   PGM_BASE* program)
{
    const auto proxy_path = current_module_path();
    if (proxy_path.empty())
    {
        log_message(3, "Cannot resolve the loaded proxy module path.");
        return false;
    }

    if (std::getenv("KUA_SMOKE_LOG"))
        log_message(1, ("Proxy KIFACE_1 entered: " + proxy_path.string()).c_str());

    const auto original_path = original_module_path(proxy_path);
    if (std::getenv("KUA_SMOKE_LOG"))
        log_message(1, ("Opening preserved KiCad KIFACE: " + original_path.string()).c_str());
    g_original_handle = open_module(original_path);
    if (!g_original_handle)
    {
        log_message(3, ("Cannot load preserved original KIFACE: " + original_path.string()).c_str());
        return false;
    }

    auto* symbol = find_symbol(g_original_handle, "KIFACE_1");
    if (!symbol)
    {
        log_message(3, "Preserved original module does not export KIFACE_1.");
        return false;
    }

    auto getter = reinterpret_cast<KIFACE_GETTER_FUNC*>(symbol);
    g_original_kiface = getter(version, kiway_version, program);
    if (!g_original_kiface)
    {
        log_message(3, "Original KIFACE_1 returned a null interface.");
        return false;
    }

    *getter_out = getter;
    return true;
}

class KIFACE_PROXY final : public KIFACE
{
public:
    explicit KIFACE_PROXY(KIFACE* original) : m_original(original) {}

    bool OnKifaceStart(PGM_BASE* program, int control_bits, KIWAY* kiway) override
    {
        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, "Proxy OnKifaceStart entered.");

        if (!m_original || !m_original->OnKifaceStart(program, control_bits, kiway))
        {
            if (std::getenv("KUA_SMOKE_LOG"))
                log_message(3, "Preserved original KIFACE OnKifaceStart failed.");
            return false;
        }

        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, "Preserved original KIFACE OnKifaceStart succeeded.");

        initialize_extensions(program, kiway);
        return true;
    }

    void OnKifaceEnd() override
    {
        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, "Smoke: KIFACE_PROXY::OnKifaceEnd entered.");
        shutdown_extensions();
        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, "Smoke: KIFACE_PROXY::OnKifaceEnd extension shutdown completed.");
        if (m_original)
            m_original->OnKifaceEnd();
    }

    void Reset() override
    {
        if (m_original)
            m_original->Reset();

        for (const auto& extension : g_extensions)
        {
            if (extension.api && extension.api->on_editor_reset)
                extension.api->on_editor_reset(kEditorKind);
        }
    }

    wxWindow* CreateKiWindow(wxWindow* parent, int class_id, KIWAY* kiway,
                             int control_bits = 0) override
    {
        if (!m_original)
            return nullptr;

        wxWindow* window = m_original->CreateKiWindow(parent, class_id, kiway, control_bits);
        if (window && is_primary_editor_frame(class_id))
        {
#if !defined(KUA_SYNTHETIC_ABI)
            window->Bind(wxEVT_CLOSE_WINDOW, [window](wxCloseEvent& event) {
                destroy_overlays_for_frame(window);
                event.Skip();
            });
#endif
            KUA_EditorContext context{};
            context.struct_size = sizeof(KUA_EditorContext);
            context.editor_kind = kEditorKind;
            context.class_id = class_id;
            context.frame = window;
            context.program = m_program;
            context.kiway = kiway;
#if !defined(KUA_SYNTHETIC_ABI)
            // The class ID filter above guarantees this is an EDA_DRAW_FRAME.
            // These accessors are inline/virtual in the exact KiCad headers.
            auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(window);
            auto* canvas = draw_frame->GetCanvas();
            context.canvas = canvas;
            context.view = canvas ? canvas->GetView() : nullptr;
            g_editor_frames[window] = {canvas, static_cast<KIGFX::VIEW*>(context.view)};
            register_ui_window(window, window);
            // EDA_BASE_FRAME creates its initial menu bar with CallAfter().
            // Queue extensions after that setup, while guarding the borrowed frame
            // against destruction before the callback runs.
            wxWeakRef<wxWindow> weak_window(window);
            window->CallAfter([this, weak_window, context]() {
                wxWindow* live_window = weak_window.get();
                if (!live_window || live_window->IsBeingDeleted() ||
                    !g_gui_callbacks_enabled.load(std::memory_order_acquire))
                    return;

                const auto frame_state = g_editor_frames.find(live_window);
                if (frame_state == g_editor_frames.end())
                    return;

                KUA_EditorContext live_context = context;
                live_context.frame = live_window;
                live_context.canvas = frame_state->second.canvas;
                live_context.view = frame_state->second.view;
                notify_window_created(live_context);
            });
#else
            notify_window_created(context);
#endif
        }
        return window;
    }

    void SaveFileAs(const wxString& source_project_base, const wxString& source_project_name,
                    const wxString& target_project_base, const wxString& target_project_name,
                    const wxString& source_file, wxString& errors) override
    {
        if (m_original)
            m_original->SaveFileAs(source_project_base, source_project_name, target_project_base,
                                   target_project_name, source_file, errors);
    }

    void* IfaceOrAddress(int data_id) override
    {
        return m_original ? m_original->IfaceOrAddress(data_id) : nullptr;
    }

    void GetActions(std::vector<TOOL_ACTION*>& actions) const override
    {
        if (m_original)
            m_original->GetActions(actions);
    }

    int HandleJob(JOB* job, REPORTER* reporter, PROGRESS_REPORTER* progress) override
    {
        return m_original ? m_original->HandleJob(job, reporter, progress) : 0;
    }

    bool HandleJobConfig(JOB* job, wxWindow* parent) override
    {
        return m_original ? m_original->HandleJobConfig(job, parent) : false;
    }

    bool HandleApiOpenDocument(const DOCUMENT_SPEC& spec, KICAD_API_SERVER* server,
                               wxString* error) override
    {
        return m_original ? m_original->HandleApiOpenDocument(spec, server, error) : false;
    }

    bool HandleApiCloseDocument(const DOCUMENT_SPEC& spec, KICAD_API_SERVER* server,
                                wxString* error) override
    {
        return m_original ? m_original->HandleApiCloseDocument(spec, server, error) : false;
    }

    void PreloadLibraries(KIWAY* kiway) override
    {
        if (m_original)
            m_original->PreloadLibraries(kiway);
    }

    void CancelPreload(bool block = true) override
    {
        if (m_original)
            m_original->CancelPreload(block);
    }

    void ProjectChanged() override
    {
        if (m_original)
            m_original->ProjectChanged();
    }

    void RegisterLibraryHandlers(KICAD_API_SERVER* server) override
    {
        if (m_original)
            m_original->RegisterLibraryHandlers(server);
    }

    bool LoadAllLibraries() override
    {
        return m_original ? m_original->LoadAllLibraries() : false;
    }

    void set_program(PGM_BASE* program) { m_program = program; }

private:
    void initialize_extensions(PGM_BASE* program, KIWAY* kiway)
    {
        if (g_extensions_initialized)
            return;
        g_extensions_initialized = true;

        const auto module_path = current_module_path();
        if (module_path.empty())
            return;

        const auto extension_dir = module_path.parent_path() / "kicad-unstable-api" / "extensions";
        std::error_code ec;
        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, ("Extension search directory: " + extension_dir.string()).c_str());
        if (!std::filesystem::is_directory(extension_dir, ec))
        {
            if (std::getenv("KUA_SMOKE_LOG"))
                log_message(2, ("Extension directory is unavailable: " + ec.message()).c_str());
            return;
        }

        g_host_api = make_host_api();
        for (const auto& entry : std::filesystem::directory_iterator(extension_dir, ec))
        {
            if (ec || !entry.is_regular_file())
                continue;

            const auto extension = entry.path().extension().string();
#if defined(_WIN32)
            const bool candidate = extension == ".dll";
#elif defined(__APPLE__)
            const bool candidate = extension == ".dylib";
#else
            const bool candidate = extension == ".so";
#endif
            if (!candidate)
                continue;

            KUA_ModuleHandle handle = open_module(entry.path());
            if (!handle)
            {
                log_message(2, ("Could not load extension " + entry.path().string()).c_str());
                continue;
            }

            auto get_api = reinterpret_cast<KUA_GetExtensionApi>(
                find_symbol(handle, "KUA_GetExtension"));
            if (!get_api)
            {
                log_message(2, "Extension is missing KUA_GetExtension.");
                continue;
            }

            const KUA_ExtensionApi* api = get_api(KUA_EXTENSION_ABI_V1);
            if (!api || api->abi_version != KUA_EXTENSION_ABI_V1 ||
                api->struct_size < sizeof(KUA_ExtensionApi) || !api->initialize)
            {
                log_message(2, "Extension ABI mismatch or incomplete descriptor.");
                continue;
            }

            if (api->initialize(&g_host_api) == 0)
            {
                log_message(2, ("Extension initialization failed: " +
                                std::string(api->extension_id ? api->extension_id : "<unnamed>")).c_str());
                continue;
            }

            g_extensions.push_back({handle, api});
            log_message(1, ("Loaded extension: " +
                            std::string(api->extension_id ? api->extension_id : "<unnamed>")).c_str());
        }

        (void)program;
        (void)kiway;
    }

    void notify_window_created(const KUA_EditorContext& context)
    {
        for (const auto& extension : g_extensions)
        {
            if (!extension.api || !extension.api->on_editor_window_created)
                continue;

            // Extensions are invoked synchronously on the GUI thread. Production
            // callers defer this until initial frame UI setup has completed and
            // retain a weak wxWindow reference for the duration of the callback.
            extension.api->on_editor_window_created(&context);
        }
    }

    void shutdown_extensions()
    {
        if (g_extensions_shutdown)
            return;

        if (std::getenv("KUA_SMOKE_LOG"))
            log_message(1, "Smoke: shutdown_extensions entered.");
#if !defined(KUA_SYNTHETIC_ABI)
        destroy_all_overlays();
#endif
        // Stop queued callbacks before extension-owned state is torn down. CallAfter
        // callbacks check this flag on the GUI thread before entering extension code.
        g_gui_callbacks_enabled.store(false, std::memory_order_release);
        g_extensions_shutdown = true;

        for (auto it = g_extensions.rbegin(); it != g_extensions.rend(); ++it)
        {
            if (it->api && it->api->shutdown)
            {
                if (std::getenv("KUA_SMOKE_LOG"))
                    log_message(1, "Smoke: invoking extension shutdown callback.");
                it->api->shutdown();
                if (std::getenv("KUA_SMOKE_LOG"))
                    log_message(1, "Smoke: extension shutdown callback returned.");
            }
        }
        // Keep native modules loaded until process exit. KiCad may still retain
        // RTTI/vtable references originating in an extension.
    }

    KIFACE* m_original{};
    PGM_BASE* m_program{};
};

KIFACE_PROXY* g_proxy{};
} // namespace

extern "C" KUA_EXPORT KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program)
{
    if (std::getenv("KUA_SMOKE_LOG"))
        log_message(1, "Proxy KIFACE_1 entry point was called.");

    KIFACE_GETTER_FUNC* unused_getter = nullptr;
    if (!load_original(&unused_getter, version, kiway_version, program))
        return nullptr;

    if (!g_proxy)
        g_proxy = new KIFACE_PROXY(g_original_kiface);
    g_proxy->set_program(program);
    return g_proxy;
}

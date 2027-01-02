/**
 * @page kua_platform_loader KIFACE proxy loading and installation boundary
 *
 * @brief Forward KiCad's existing KIFACE interface and expose the KUA host runtime.
 *
 * The proxy is loaded by the same KiCad mechanism as the original Eeschema
 * and PCB Editor KIFACE modules. It preserves the original module beside the
 * proxy, loads it by absolute path, resolves its KIFACE_1 entry point and
 * forwards the KIFACE interface while exposing KUA callbacks at editor
 * lifecycle boundaries.
 *
 * The original module handle remains alive for the process lifetime. The
 * proxy does not require a custom KiCad executable, command-line injection
 * or LD_PRELOAD. Installing it replaces the KIFACE files KiCad loads, so
 * installation must preserve recoverable backups and support rollback.
 *
 * Only the primary Eeschema and PCB Editor frames are exposed through the
 * editor API. Other KIWAY players and dialogs continue to be forwarded to
 * the original KIFACE but are not treated as primary editor contexts.
 *
 * Test installation only in a disposable KiCad install/build tree.
 *
 * @see KUA_HostApi
 * @see KUA_EditorContext
 */
#include "kicad_unstable_api/extension_api.h"
#include "callback_guard.h"
#include "editor_api.h"
#include "property_grid_api.h"
#include "aui_api.h"
#include "menu_api.h"
#include "window_api.h"
#include "kiface_adapter.h"
#include "overlay_api.h"
#include "sizer_api.h"
#include "selection_observer_api.h"
#include "ui_handle_registry.h"
#include "output_range_overlap.h"
#include "native_preview_bridge.h"
#include "editor_build_config.h"

#include <kiway.h>
#include <kiway_player.h>
#include <frame_type.h>
#include <eda_draw_frame.h>
#include <wx/app.h>
#include <wx/thread.h>
#include <wx/timer.h>
#include <wx/weakref.h>
#include <wx/dialog.h>
#include <wx/frame.h>
#include <wx/panel.h>
#include <wx/notebook.h>
#include <wx/button.h>
#include <wx/textctrl.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/stattext.h>
#include <wx/sizer.h>
#include <wx/menu.h>
#include <wx/eventfilter.h>
#include <wx/event.h>
#include <wx/utils.h>
#include <wx/aui/aui.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <widgets/properties_panel.h>
#include <class_draw_panel_gal.h>
#include <board.h>
#include <lib_id.h>
#include <tool/selection.h>
#include <view/view.h>
#include <view/view_overlay.h>
#include <geometry/eda_angle.h>
#include <gal/color4d.h>
#include <wx/string.h>
#include <wx/image.h>
#include <wx/bitmap.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <cstring>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#if defined(_WIN32)
#define KUA_EXPORT __declspec(dllexport)
#else
#define KUA_EXPORT __attribute__((visibility("default")))
#endif

extern "C" KUA_EXPORT KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program);

namespace
{
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
constexpr uint32_t kEditorKind = KUA_EDITOR_PCB;
#else
constexpr uint32_t kEditorKind = KUA_EDITOR_SCHEMATIC;
#endif

bool is_primary_editor_frame(int class_id)
{
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    return class_id == FRAME_PCB_EDITOR;
#else
    return class_id == FRAME_SCH;
#endif
}

std::atomic<bool> g_gui_callbacks_enabled{true};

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
struct EditorFrameState
{
    EDA_DRAW_PANEL_GAL* canvas{};
    KIGFX::VIEW* view{};
    PGM_BASE* program{};
    KIWAY* kiway{};
};
std::unordered_map<void*, EditorFrameState> g_editor_frames;

struct PreviewEntry
{
    KUA_PreviewKind kind{KUA_PREVIEW_SYMBOL};
    const KUA_NativePreviewBridgeV1* bridge{};
    void* state{};
    wxWindow* window{};
    void* frame{};
    uint64_t window_handle{};
};

// The native widget is owned by its wx parent. KiCad model, renderer and
// camera pointers are retained only in this private exact-build host record.
std::unordered_map<uint64_t, PreviewEntry> g_previews;

// Symbol Editor roots are KIWAY_PLAYER windows, not EDA_DRAW_FRAME instances.
std::unordered_set<wxWindow*> g_symbol_editor_frames;
std::unordered_map<wxWindow*, uint64_t> g_symbol_editor_root_handles;

struct KuaMenuEventHandler : public wxEvtHandler
{
    KUA_GuiCallback callback{};
    void* user_data{};

    void on_menu(wxCommandEvent&)
    {
        if (callback)
            kua::proxy_internal::detail::invoke_extension_callback("menu command", callback, user_data);
    }
};

struct MenuBindingEntry
{
    wxWindow* frame{};
    int id{};
    std::unique_ptr<KuaMenuEventHandler> handler;
};

using KuaPropertyGridEventHandler = kua::proxy_internal::PropertyGridEventHandler;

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

struct SelectionObserverEntry
{
    wxWindow* frame{};
    uint64_t editor_frame_handle{};
    KUA_UiSelectionEventCallback callback{};
    void* user_data{};
};

class KuaCanvasInputEventHandler;

struct CanvasInputSubscriptionEntry
{
    wxWindow* frame{};
    EDA_DRAW_PANEL_GAL* canvas{};
    uint64_t editor_frame_handle{};
    KUA_UiCanvasInputCallback callback{};
    void* user_data{};
};

using kua::proxy_internal::allocate_ui_token;
using kua::proxy_internal::find_ui_handle;
using kua::proxy_internal::find_ui_window;
using kua::proxy_internal::register_ui_handle;
using kua::proxy_internal::UiHandleEntry;
using kua::proxy_internal::UiHandleKind;

auto& g_ui_handles = kua::proxy_internal::ui_handle_registry().entries();
std::unordered_map<uint64_t, MenuBindingEntry> g_menu_bindings;
std::unordered_map<uint64_t, PropertyGridBindingEntry> g_property_grid_bindings;
std::unordered_map<uint64_t, WindowObserverEntry> g_window_observers;
std::unordered_map<uint64_t, SelectionObserverEntry> g_selection_observers;
std::unordered_map<uint64_t, CanvasInputSubscriptionEntry> g_canvas_input_subscriptions;
std::unordered_map<wxWindow*, std::shared_ptr<KuaCanvasInputEventHandler>> g_canvas_input_window_bindings;
std::unordered_set<wxWindow*> g_watched_ui_windows;
bool g_window_event_filter_installed = false;

bool on_gui_thread();
void forget_ui_handles_for_frame(void* frame);
void clear_selection_observers_for_frame(wxWindow* frame);
bool pause_selection_observers_for_frame(wxWindow* frame);
void resume_selection_observers_for_frame(wxWindow* frame);

class KuaSelectionObserverResumeTimer final : public wxTimer,
                                              public std::enable_shared_from_this<KuaSelectionObserverResumeTimer>
{
  public:
    void arm(wxWindow* frame)
    {
        m_frame = frame;
        Stop();
        StartOnce(250);
    }

    void Notify() override
    {
        const std::shared_ptr<KuaSelectionObserverResumeTimer> keep_alive = shared_from_this();
        wxWindow* live_frame = m_frame.get();
        if (!live_frame || live_frame->IsBeingDeleted() || !g_gui_callbacks_enabled.load(std::memory_order_acquire)) {
            Stop();
            return;
        }

        // Wait until Close() and any vetoing handlers have settled. Accepted
        // Destroy() requests are visible through the weak/deleting checks.
        resume_selection_observers_for_frame(live_frame);
        Stop();
    }

  private:
    wxWeakRef<wxWindow> m_frame;
};

std::unordered_map<wxWindow*, std::shared_ptr<KuaSelectionObserverResumeTimer>> g_selection_resume_timers;

void schedule_selection_observer_resume(wxWindow* frame)
{
    if (!frame || !wxTheApp)
        return;

    auto& timer = g_selection_resume_timers[frame];
    if (!timer)
        timer = std::make_shared<KuaSelectionObserverResumeTimer>();

    timer->arm(frame);
}

void cancel_selection_observer_resume(wxWindow* frame)
{
    const auto found = g_selection_resume_timers.find(frame);
    if (found == g_selection_resume_timers.end())
        return;

    found->second->Stop();
    g_selection_resume_timers.erase(found);
}
void dispatch_selection_observers(uint64_t editor_frame_handle, uint32_t event_kind);
void ensure_canvas_input_binding_for_window(wxWindow* window);
void ensure_canvas_input_bindings_for_tree(wxWindow* window);
void cleanup_canvas_input_window_bindings();
void mark_canvas_input_window_destroying(wxWindow* window);

wxNotebook* resolve_notebook_handle(uint64_t notebook_handle)
{
    return on_gui_thread() ? wxDynamicCast(find_ui_window(notebook_handle), wxNotebook) : nullptr;
}

bool resolve_notebook_page_access(uint64_t notebook_handle, uint64_t page_handle, wxNotebook** notebook,
                                  wxWindow** page)
{
    if (!notebook || !page || !on_gui_thread())
        return false;

    UiHandleEntry* notebook_entry = find_ui_handle(notebook_handle, UiHandleKind::Window);
    UiHandleEntry* page_entry = find_ui_handle(page_handle, UiHandleKind::Window);
    auto* native_notebook =
        notebook_entry ? wxDynamicCast(static_cast<wxWindow*>(notebook_entry->pointer), wxNotebook) : nullptr;
    auto* native_page = page_entry ? static_cast<wxWindow*>(page_entry->pointer) : nullptr;

    if (!native_notebook || !native_page || notebook_entry->frame != page_entry->frame)
        return false;

    *notebook = native_notebook;
    *page = native_page;
    return true;
}

void remove_menu_bindings_for_window(wxWindow* frame)
{
    if (!frame)
        return;

    for (auto it = g_menu_bindings.begin(); it != g_menu_bindings.end();) {
        if (it->second.frame == frame) {
            frame->Unbind(wxEVT_MENU, &KuaMenuEventHandler::on_menu, it->second.handler.get(), it->second.id,
                          it->second.id);
            it = g_menu_bindings.erase(it);
        } else {
            ++it;
        }
    }
}

void remove_property_grid_bindings_for_window(wxWindow* window)
{
    if (!window)
        return;
    for (auto it = g_property_grid_bindings.begin(); it != g_property_grid_bindings.end();) {
        const auto& binding = it->second;
        if (static_cast<wxWindow*>(binding.grid) == window || binding.owner_window == window ||
            binding.frame == window) {
            unbind_property_grid_event(binding.owner_window, binding.event_kind, binding.handler.get());
            it = g_property_grid_bindings.erase(it);
        } else
            ++it;
    }
}

void clear_window_observers_for_frame(wxWindow* frame);

void erase_menu_descendant_handles(uint64_t parent_menu_handle)
{
    std::vector<uint64_t> children;
    for (const auto& [handle, entry] : g_ui_handles) {
        if (entry.kind == UiHandleKind::Menu && entry.menu_parent == parent_menu_handle)
            children.push_back(handle);
    }

    for (uint64_t child_handle : children) {
        erase_menu_descendant_handles(child_handle);
        g_ui_handles.erase(child_handle);
    }
}

void destroy_owned_detached_menu(uint64_t menu_handle, UiHandleEntry& entry)
{
    if (entry.kind != UiHandleKind::Menu || !entry.menu_owned || entry.menu_attached || entry.menu_popup_active ||
        !entry.pointer)
        return;

    auto* menu = static_cast<wxMenu*>(entry.pointer);
    if (!menu->IsAttached() && !menu->GetParent()) {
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
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();) {
        const bool is_owner_window_handle =
            it->second.kind == UiHandleKind::Window && it->second.pointer == owner_window;

        if (it->second.owner_window == owner_window && !is_owner_window_handle) {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        } else
            ++it;
    }
}

void clear_canvas_input_subscriptions_for_frame(wxWindow* frame)
{
    if (!frame)
        return;

    for (auto it = g_canvas_input_subscriptions.begin(); it != g_canvas_input_subscriptions.end();) {
        if (it->second.frame == frame)
            it = g_canvas_input_subscriptions.erase(it);
        else
            ++it;
    }

    cleanup_canvas_input_window_bindings();
}

void clear_canvas_input_subscriptions_for_canvas(wxWindow* canvas)
{
    if (!canvas)
        return;

    for (auto it = g_canvas_input_subscriptions.begin(); it != g_canvas_input_subscriptions.end();) {
        if (static_cast<wxWindow*>(it->second.canvas) == canvas)
            it = g_canvas_input_subscriptions.erase(it);
        else
            ++it;
    }

    cleanup_canvas_input_window_bindings();
}

void invalidate_ui_window(wxWindow* window, bool destroying = false)
{
    if (!window)
        return;

    cancel_selection_observer_resume(window);
    for (auto it = g_previews.begin(); it != g_previews.end();) {
        if (it->second.window == window)
            it = g_previews.erase(it);
        else
            ++it;
    }
    clear_canvas_input_subscriptions_for_canvas(window);
    clear_canvas_input_subscriptions_for_frame(window);
    remove_property_grid_bindings_for_window(window);
    clear_selection_observers_for_frame(window);
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();) {
        if ((it->second.kind == UiHandleKind::Window && it->second.pointer == window) ||
            (it->second.kind == UiHandleKind::PropertyGrid && it->second.pointer == window) ||
            it->second.owner_window == window) {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        } else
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
        if (event.GetWindow() != window) {
            event.Skip();
            return;
        }

        invalidate_ui_window(window, true);
        const bool primary_editor = g_editor_frames.erase(window) != 0;
        const bool symbol_editor = g_symbol_editor_frames.erase(window) != 0;
        g_symbol_editor_root_handles.erase(window);
        if (primary_editor || symbol_editor)
            forget_ui_handles_for_frame(window);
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
    clear_selection_observers_for_frame(static_cast<wxWindow*>(frame));
    clear_canvas_input_subscriptions_for_frame(static_cast<wxWindow*>(frame));

    for (auto it = g_previews.begin(); it != g_previews.end();) {
        if (it->second.frame == frame)
            it = g_previews.erase(it);
        else
            ++it;
    }

    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();) {
        if (it->second.frame == frame) {
            destroy_owned_detached_menu(it->first, it->second);
            it = g_ui_handles.erase(it);
        } else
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
    for (wxWindow* current = window; current; current = current->GetParent()) {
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

        if (event.GetEventType() == wxEVT_SHOW) {
            auto* show_event = dynamic_cast<wxShowEvent*>(&event);
            if (!show_event)
                return Event_Skip;
            event_kind = show_event->IsShown() ? KUA_UI_WINDOW_SHOWN : KUA_UI_WINDOW_HIDDEN;
        } else if (event.GetEventType() == wxEVT_DESTROY) {
            event_kind = KUA_UI_WINDOW_DESTROYING;
            destroying = true;
        } else {
            return Event_Skip;
        }

        auto* window = dynamic_cast<wxWindow*>(event.GetEventObject());
        if (!window || !on_gui_thread())
            return Event_Skip;

        if (event_kind == KUA_UI_WINDOW_SHOWN)
            ensure_canvas_input_binding_for_window(window);

        std::vector<uint64_t> observers;
        observers.reserve(g_window_observers.size());
        for (const auto& [handle, observer] : g_window_observers) {
            if (window_belongs_to_editor(window, observer.frame))
                observers.push_back(handle);
        }

        // wxWidgets is still traversing this window's destroy-event handlers.
        // Mark its bound canvas handler now, but retain it until CallAfter runs.
        if (destroying)
            mark_canvas_input_window_destroying(window);

        // wxWidgets emits wxEVT_DESTROY from the base wxWindow destructor,
        // after a derived window's members have already been destroyed. Revoke
        // handles to owner-bound native members before extension callbacks.
        if (destroying)
            invalidate_ui_owner_handles(window);

        // An earlier callback can remove itself or another observer and free
        // its user_data. Recheck each token and retain no map references across callbacks.
        for (const uint64_t token : observers) {
            const auto current = g_window_observers.find(token);
            if (current == g_window_observers.end())
                continue;
            const WindowObserverEntry observer = current->second;
            const uint64_t window_handle =
                destroying ? register_ui_handle(window, UiHandleKind::Window, observer.frame, window)
                           : register_ui_window(window, observer.frame);
            if (observer.callback && window_handle)
                kua::proxy_internal::detail::invoke_extension_callback("window observer", observer.callback,
                                                                       window_handle, event_kind, observer.user_data);
        }

        if (destroying)
            invalidate_ui_window(window, true);

        return Event_Skip;
    }
};

KuaWindowEventFilter g_window_event_filter;

bool window_is_descendant_of(wxWindow* window, wxWindow* ancestor)
{
    for (wxWindow* current = window; current; current = current->GetParent()) {
        if (current == ancestor)
            return true;
    }
    return false;
}

uint32_t canvas_input_event_kind(wxEventType type)
{
    if (type == wxEVT_ENTER_WINDOW)
        return KUA_UI_CANVAS_POINTER_ENTER;
    if (type == wxEVT_LEAVE_WINDOW)
        return KUA_UI_CANVAS_POINTER_LEAVE;
    if (type == wxEVT_MOTION)
        return KUA_UI_CANVAS_POINTER_MOVE;
    if (type == wxEVT_LEFT_DOWN)
        return KUA_UI_CANVAS_LEFT_DOWN;
    if (type == wxEVT_LEFT_UP)
        return KUA_UI_CANVAS_LEFT_UP;
    if (type == wxEVT_LEFT_DCLICK)
        return KUA_UI_CANVAS_LEFT_DOUBLE_CLICK;
    if (type == wxEVT_MIDDLE_DOWN)
        return KUA_UI_CANVAS_MIDDLE_DOWN;
    if (type == wxEVT_MIDDLE_UP)
        return KUA_UI_CANVAS_MIDDLE_UP;
    if (type == wxEVT_MIDDLE_DCLICK)
        return KUA_UI_CANVAS_MIDDLE_DOUBLE_CLICK;
    if (type == wxEVT_RIGHT_DOWN)
        return KUA_UI_CANVAS_RIGHT_DOWN;
    if (type == wxEVT_RIGHT_UP)
        return KUA_UI_CANVAS_RIGHT_UP;
    if (type == wxEVT_RIGHT_DCLICK)
        return KUA_UI_CANVAS_RIGHT_DOUBLE_CLICK;
    if (type == wxEVT_MOUSEWHEEL)
        return KUA_UI_CANVAS_WHEEL;
    if (type == wxEVT_KEY_DOWN)
        return KUA_UI_CANVAS_KEY_DOWN;
    if (type == wxEVT_KEY_UP)
        return KUA_UI_CANVAS_KEY_UP;
    if (type == wxEVT_CHAR)
        return KUA_UI_CANVAS_KEY_CHAR;
    if (type == wxEVT_CHAR_HOOK)
        return KUA_UI_CANVAS_KEY_CHAR_HOOK;
    return 0;
}

void add_canvas_input_modifiers(KUA_UiCanvasInputEvent& output, bool shift, bool control, bool alt, bool meta)
{
    if (shift)
        output.modifiers |= KUA_UI_CANVAS_MOD_SHIFT;
    if (control)
        output.modifiers |= KUA_UI_CANVAS_MOD_CONTROL;
    if (alt)
        output.modifiers |= KUA_UI_CANVAS_MOD_ALT;
    if (meta)
        output.modifiers |= KUA_UI_CANVAS_MOD_META;
}

bool dispatch_canvas_input_event(wxWindow* source_window, wxEvent& event)
{
    if (!source_window || !g_gui_callbacks_enabled.load(std::memory_order_acquire) || !on_gui_thread())
        return false;

    const uint32_t event_kind = canvas_input_event_kind(event.GetEventType());
    if (!event_kind)
        return false;

    auto* mouse_event = dynamic_cast<wxMouseEvent*>(&event);
    auto* key_event = dynamic_cast<wxKeyEvent*>(&event);
    if (!mouse_event && !key_event)
        return false;

    struct CallbackSnapshot
    {
        uint64_t token{};
        wxWindow* frame{};
        EDA_DRAW_PANEL_GAL* canvas{};
        uint64_t editor_frame_handle{};
        KUA_UiCanvasInputCallback callback{};
        void* user_data{};
    };

    std::vector<CallbackSnapshot> callbacks;
    callbacks.reserve(g_canvas_input_subscriptions.size());
    for (const auto& [token, entry] : g_canvas_input_subscriptions) {
        if (entry.callback && window_is_descendant_of(source_window, static_cast<wxWindow*>(entry.canvas))) {
            callbacks.push_back(
                {token, entry.frame, entry.canvas, entry.editor_frame_handle, entry.callback, entry.user_data});
        }
    }

    if (callbacks.empty())
        return false;

    std::sort(callbacks.begin(), callbacks.end(),
              [](const CallbackSnapshot& left, const CallbackSnapshot& right) { return left.token < right.token; });

    const wxPoint screen_position =
        mouse_event ? source_window->ClientToScreen(mouse_event->GetPosition()) : wxGetMousePosition();

    bool consumed = false;
    for (const CallbackSnapshot& snapshot : callbacks) {
        const auto current = g_canvas_input_subscriptions.find(snapshot.token);
        if (current == g_canvas_input_subscriptions.end() || current->second.frame != snapshot.frame ||
            current->second.canvas != snapshot.canvas ||
            current->second.editor_frame_handle != snapshot.editor_frame_handle ||
            current->second.callback != snapshot.callback || current->second.user_data != snapshot.user_data)
            continue;

        const auto frame_state = g_editor_frames.find(snapshot.frame);
        wxWindow* frame = snapshot.frame;
        wxWindow* canvas = snapshot.canvas;
        if (frame_state == g_editor_frames.end() || frame->IsBeingDeleted() || canvas->IsBeingDeleted() ||
            frame_state->second.canvas != snapshot.canvas || !frame_state->second.view ||
            snapshot.canvas->GetView() != frame_state->second.view)
            continue;

        const wxPoint canvas_position = canvas->ScreenToClient(screen_position);
        const VECTOR2D world_position =
            frame_state->second.view->ToWorld(VECTOR2D(canvas_position.x, canvas_position.y), true);
        if (!std::isfinite(world_position.x) || !std::isfinite(world_position.y))
            continue;

        KUA_UiCanvasInputEvent payload{};

        payload.event_kind = event_kind;
        payload.screen_x = screen_position.x;
        payload.screen_y = screen_position.y;
        payload.canvas_x = canvas_position.x;
        payload.canvas_y = canvas_position.y;
        payload.world_x = world_position.x;
        payload.world_y = world_position.y;

        if (mouse_event) {
            add_canvas_input_modifiers(payload, mouse_event->ShiftDown(), mouse_event->ControlDown(),
                                       mouse_event->AltDown(), mouse_event->MetaDown());
            if (mouse_event->LeftIsDown())
                payload.buttons |= KUA_UI_CANVAS_BUTTON_LEFT;
            if (mouse_event->MiddleIsDown())
                payload.buttons |= KUA_UI_CANVAS_BUTTON_MIDDLE;
            if (mouse_event->RightIsDown())
                payload.buttons |= KUA_UI_CANVAS_BUTTON_RIGHT;
            if (event_kind == KUA_UI_CANVAS_WHEEL) {
                payload.wheel_rotation = mouse_event->GetWheelRotation();
                payload.wheel_delta = mouse_event->GetWheelDelta();
            }
        } else {
            add_canvas_input_modifiers(payload, key_event->ShiftDown(), key_event->ControlDown(), key_event->AltDown(),
                                       key_event->MetaDown());
            payload.key_code = key_event->GetKeyCode();
        }

        const int32_t callback_result = kua::proxy_internal::detail::invoke_extension_callback(
            "canvas input", snapshot.callback, snapshot.editor_frame_handle, &payload, snapshot.user_data);
        if (callback_result == 1)
            consumed = true;
    }

    return consumed;
}

class KuaCanvasInputEventHandler final
{
  public:
    explicit KuaCanvasInputEventHandler(wxWindow* window) : m_window(window)
    {
        if (!window)
            return;

        window->Bind(wxEVT_ENTER_WINDOW, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_LEAVE_WINDOW, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_MOTION, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_LEFT_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_LEFT_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_LEFT_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_MIDDLE_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_MIDDLE_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_MIDDLE_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_RIGHT_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_RIGHT_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_RIGHT_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_MOUSEWHEEL, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Bind(wxEVT_KEY_DOWN, &KuaCanvasInputEventHandler::on_key, this);
        window->Bind(wxEVT_KEY_UP, &KuaCanvasInputEventHandler::on_key, this);
        window->Bind(wxEVT_CHAR, &KuaCanvasInputEventHandler::on_key, this);
        window->Bind(wxEVT_CHAR_HOOK, &KuaCanvasInputEventHandler::on_key, this);
        window->Bind(wxEVT_DESTROY, &KuaCanvasInputEventHandler::on_destroy, this);
    }

    ~KuaCanvasInputEventHandler()
    {
        wxWindow* window = m_window;
        if (m_destroying || !window || window->IsBeingDeleted())
            return;

        window->Unbind(wxEVT_ENTER_WINDOW, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_LEAVE_WINDOW, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_MOTION, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_LEFT_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_LEFT_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_LEFT_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_MIDDLE_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_MIDDLE_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_MIDDLE_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_RIGHT_DOWN, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_RIGHT_UP, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_RIGHT_DCLICK, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_MOUSEWHEEL, &KuaCanvasInputEventHandler::on_mouse, this);
        window->Unbind(wxEVT_KEY_DOWN, &KuaCanvasInputEventHandler::on_key, this);
        window->Unbind(wxEVT_KEY_UP, &KuaCanvasInputEventHandler::on_key, this);
        window->Unbind(wxEVT_CHAR, &KuaCanvasInputEventHandler::on_key, this);
        window->Unbind(wxEVT_CHAR_HOOK, &KuaCanvasInputEventHandler::on_key, this);
        window->Unbind(wxEVT_DESTROY, &KuaCanvasInputEventHandler::on_destroy, this);
    }

    wxWindow* window() const { return m_window; }
    bool destroying() const { return m_destroying; }
    void mark_destroying()
    {
        m_destroying = true;
        m_window = nullptr;
    }

  private:
    void on_mouse(wxMouseEvent& event)
    {
        wxWindow* window = m_window;
        auto* event_window = dynamic_cast<wxWindow*>(event.GetEventObject());
        if (!window || (event_window && event_window != window)) {
            event.Skip();
            return;
        }

        const auto binding = g_canvas_input_window_bindings.find(window);
        const std::shared_ptr<KuaCanvasInputEventHandler> keep_alive =
            binding != g_canvas_input_window_bindings.end() ? binding->second : nullptr;
        (void)keep_alive;

        if (!dispatch_canvas_input_event(window, event))
            event.Skip();
    }

    void on_key(wxKeyEvent& event)
    {
        wxWindow* window = m_window;
        auto* event_window = dynamic_cast<wxWindow*>(event.GetEventObject());
        if (!window || (event_window && event_window != window)) {
            event.Skip();
            return;
        }

        const auto binding = g_canvas_input_window_bindings.find(window);
        const std::shared_ptr<KuaCanvasInputEventHandler> keep_alive =
            binding != g_canvas_input_window_bindings.end() ? binding->second : nullptr;
        (void)keep_alive;

        if (!dispatch_canvas_input_event(window, event))
            event.Skip();
    }

    void on_destroy(wxWindowDestroyEvent& event)
    {
        if (event.GetWindow() == m_window)
            m_window = nullptr;
        event.Skip();
    }

    wxWindow* m_window{};
    bool m_destroying{};
};

void ensure_canvas_input_binding_for_window(wxWindow* window)
{
    if (!window || window->IsBeingDeleted())
        return;

    bool belongs_to_subscribed_canvas = false;
    for (const auto& [token, subscription] : g_canvas_input_subscriptions) {
        (void)token;
        if (subscription.canvas && window_is_descendant_of(window, static_cast<wxWindow*>(subscription.canvas))) {
            belongs_to_subscribed_canvas = true;
            break;
        }
    }

    if (!belongs_to_subscribed_canvas)
        return;

    const auto it = g_canvas_input_window_bindings.find(window);
    if (it != g_canvas_input_window_bindings.end() && it->second && it->second->window() == window)
        return;

    g_canvas_input_window_bindings[window] = std::make_shared<KuaCanvasInputEventHandler>(window);
}

void ensure_canvas_input_bindings_for_tree(wxWindow* root)
{
    if (!root || root->IsBeingDeleted())
        return;

    ensure_canvas_input_binding_for_window(root);

    std::vector<wxWindow*> children;
    const wxWindowList& native_children = root->GetChildren();
    for (wxWindowList::compatibility_iterator node = native_children.GetFirst(); node; node = node->GetNext())
        children.push_back(node->GetData());

    for (wxWindow* child : children)
        ensure_canvas_input_bindings_for_tree(child);
}

void cleanup_canvas_input_window_bindings()
{
    for (auto it = g_canvas_input_window_bindings.begin(); it != g_canvas_input_window_bindings.end();) {
        if (it->second && it->second->destroying()) {
            ++it;
            continue;
        }

        wxWindow* window = it->second ? it->second->window() : nullptr;
        if (window && window->IsBeingDeleted()) {
            mark_canvas_input_window_destroying(window);
            ++it;
            continue;
        }

        bool still_needed = false;
        if (window) {
            for (const auto& [token, subscription] : g_canvas_input_subscriptions) {
                (void)token;
                if (subscription.canvas &&
                    window_is_descendant_of(window, static_cast<wxWindow*>(subscription.canvas))) {
                    still_needed = true;
                    break;
                }
            }
        }

        if (!still_needed)
            it = g_canvas_input_window_bindings.erase(it);
        else
            ++it;
    }
}

void mark_canvas_input_window_destroying(wxWindow* window)
{
    const auto it = g_canvas_input_window_bindings.find(window);
    if (it == g_canvas_input_window_bindings.end() || !it->second || it->second->destroying())
        return;

    it->second->mark_destroying();
    if (!wxTheApp)
        return;

    // wxWidgets is still dispatching this window's destroy event. Keep the
    // bound handler alive until the event loop has unwound that dispatch.
    wxTheApp->CallAfter([window]() {
        const auto pending = g_canvas_input_window_bindings.find(window);
        if (pending != g_canvas_input_window_bindings.end() && pending->second && pending->second->destroying())
            g_canvas_input_window_bindings.erase(pending);
    });
}

void clear_window_observers_for_frame(wxWindow* frame)
{
    if (!frame)
        return;

    for (auto it = g_window_observers.begin(); it != g_window_observers.end();) {
        if (it->second.frame == frame)
            it = g_window_observers.erase(it);
        else
            ++it;
    }

    // Do not remove the filter from inside FilterEvent(): wxWidgets iterates
    // the filter linked list while invoking it. With no observers it continues
    // native handle invalidation, but emits no plugin callbacks, until shutdown.
}

uint64_t ui_window_get_handle(void* borrowed_window)
{
    if (!on_gui_thread() || !borrowed_window)
        return 0;

    auto* window = static_cast<wxWindow*>(borrowed_window);
    const auto symbol_root = g_symbol_editor_root_handles.find(window);
    if (symbol_root != g_symbol_editor_root_handles.end())
        return symbol_root->second;

    for (const auto& [frame, state] : g_editor_frames) {
        (void)state;
        auto* editor_frame = static_cast<wxWindow*>(frame);
        if (window_belongs_to_editor(window, editor_frame))
            return register_ui_window(window, frame);
    }

    for (wxWindow* editor_frame : g_symbol_editor_frames) {
        if (window_belongs_to_editor(window, editor_frame))
            return register_ui_window(window, editor_frame);
    }

    return 0;
}

void* ui_window_get_native_window(uint64_t window_handle)
{
    if (!on_gui_thread())
        return nullptr;

    wxWindow* window = find_ui_window(window_handle);
    if (!window || window->IsBeingDeleted())
        return nullptr;

    return window;
}

uint64_t ui_symbol_editor_open(uint64_t eeschema_frame_handle)
{
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    (void)eeschema_frame_handle;
    return 0;
#else
    if (!on_gui_thread())
        return 0;

    UiHandleEntry* owner_entry = find_ui_handle(eeschema_frame_handle, UiHandleKind::Window);
    auto* owner_frame = owner_entry ? static_cast<wxWindow*>(owner_entry->pointer) : nullptr;
    if (!owner_frame || owner_entry->frame != owner_frame || owner_entry->owner_window != owner_frame)
        return 0;

    const auto owner_state = g_editor_frames.find(owner_frame);
    if (owner_state == g_editor_frames.end() || !owner_state->second.kiway)
        return 0;

    // Copy the KIWAY/program before Player() can re-enter CreateKiWindow() and
    // mutate the editor-root registries.
    KIWAY* const owning_kiway = owner_state->second.kiway;
    PGM_BASE* const owning_program = owner_state->second.program;

    try {
        KIWAY_PLAYER* const player = owning_kiway->Player(FRAME_SCH_SYMBOL_EDITOR, true);
        if (!player)
            return 0;

        wxWindow* const symbol_window = player;
        auto root = g_symbol_editor_root_handles.find(symbol_window);
        if (root == g_symbol_editor_root_handles.end()) {
            // Normally CreateKiWindow has already registered the player through
            // the KIFACE proxy. Keep a guarded fallback for pre-existing players.
            kua::proxy_internal::notify_editor_window_created(symbol_window, FRAME_SCH_SYMBOL_EDITOR, owning_program,
                                                              owning_kiway);
            root = g_symbol_editor_root_handles.find(symbol_window);
        }

        if (root == g_symbol_editor_root_handles.end() || !root->second)
            return 0;

        const uint64_t root_handle = root->second;
        symbol_window->Show(true);
        symbol_window->Raise();
        symbol_window->SetFocus();
        return root_handle;
    } catch (...) {
        return 0;
    }
#endif
}

bool valid_preview_identifier(const char* value)
{
    if (!value || !value[0])
        return false;
    size_t length = 0;
    while (length <= 255 && value[length] != '\0')
        ++length;
    return length > 0 && length <= 255;
}

bool valid_preview_path(const char* value)
{
    if (!value || !value[0])
        return false;
    size_t length = 0;
    while (length <= 4095 && value[length] != '\0')
        ++length;
    return length > 0 && length <= 4095;
}

uint64_t ui_symbol_editor_open_symbol(uint64_t frame, const char* library, const char* name, const char* file)
{
    if (!on_gui_thread() || kEditorKind != KUA_EDITOR_SCHEMATIC || !valid_preview_identifier(library) ||
        !valid_preview_identifier(name) || !valid_preview_path(file))
        return 0;

    const auto open = reinterpret_cast<KUA_OpenLibrarySymbol>(kua::proxy_internal::original_symbol_opener());
    if (!open)
        return 0;

    // Player creation and native library loading can both re-enter the host.
    // Copy caller data first and resolve live windows again after each call.
    try {
        const std::string nickname(library), item(name), path(file);
        const uint64_t root = ui_symbol_editor_open(frame);
        auto* window = root ? find_ui_window(root) : nullptr;
        if (!window || !find_ui_window(frame) || !g_symbol_editor_frames.count(window) ||
            open(window, nickname.c_str(), item.c_str(), path.c_str()) != 1)
            return 0;
        return find_ui_window(frame) && find_ui_window(root) == window ? root : 0;
    } catch (...) {
        return 0;
    }
}

PreviewEntry* find_preview(uint64_t preview_handle, KUA_PreviewKind expected_kind)
{
    const auto it = g_previews.find(preview_handle);
    if (it == g_previews.end() || it->second.kind != expected_kind || !it->second.bridge || !it->second.state ||
        !it->second.window || it->second.window->IsBeingDeleted())
        return nullptr;

    UiHandleEntry* window_entry = find_ui_handle(it->second.window_handle, UiHandleKind::Window);
    if (!window_entry || window_entry->pointer != it->second.window || window_entry->frame != it->second.frame)
        return nullptr;

    return &it->second;
}

void log_native_preview_lookup(const std::string& message)
{
    if (kua::proxy_internal::smoke_logging_enabled())
        kua::proxy_internal::log_runtime_message(1, message.c_str());
}

const KUA_NativePreviewBridgeV1* native_preview_bridge_for(KIWAY* kiway, KUA_PreviewKind kind)
{
    if (!kiway || !kua::proxy_internal::original_preview_getter()) {
        log_native_preview_lookup("native-preview-lookup|missing-kiway-or-caller-getter|kind=" +
                                  std::to_string(static_cast<uint32_t>(kind)));
        return nullptr;
    }

    const KIWAY::FACE_T face =
        (kind == KUA_PREVIEW_SYMBOL || kind == KUA_PREVIEW_SCHEMATIC) ? KIWAY::FACE_SCH : KIWAY::FACE_PCB;
    KIFACE* kiface = kiway->KiFACE(face, true);

    if (!kiface) {
        log_native_preview_lookup(
            "native-preview-lookup|target-face-unavailable|face=" + std::to_string(static_cast<int>(face)) +
            "|kind=" + std::to_string(static_cast<uint32_t>(kind)));
        return nullptr;
    }

    auto* bridge =
        static_cast<const KUA_NativePreviewBridgeV1*>(kiface->IfaceOrAddress(KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID));

    if (!bridge) {
        log_native_preview_lookup(
            "native-preview-lookup|service-not-exposed|face=" + std::to_string(static_cast<int>(face)) +
            "|kind=" + std::to_string(static_cast<uint32_t>(kind)));
        return nullptr;
    }

    if (bridge->abi_version != KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION ||
        bridge->struct_size < sizeof(KUA_NativePreviewBridgeV1) || !bridge->create || !bridge->fit ||
        !bridge->refresh || !bridge->get_viewport || !bridge->set_viewport || !bridge->destroy) {
        log_native_preview_lookup(
            "native-preview-lookup|invalid-bridge-contract|face=" + std::to_string(static_cast<int>(face)) +
            "|kind=" + std::to_string(static_cast<uint32_t>(kind)) + "|abi=" + std::to_string(bridge->abi_version) +
            "|size=" + std::to_string(bridge->struct_size));
        return nullptr;
    }

    const uint32_t expected_editor = (face == KIWAY::FACE_SCH) ? KUA_EDITOR_SCHEMATIC : KUA_EDITOR_PCB;

    if (bridge->editor_kind != expected_editor || (bridge->supported_kinds & KUA_NATIVE_PREVIEW_KIND_BIT(kind)) == 0) {
        log_native_preview_lookup(
            "native-preview-lookup|wrong-owner-or-kind|face=" + std::to_string(static_cast<int>(face)) +
            "|kind=" + std::to_string(static_cast<uint32_t>(kind)) + "|editor=" + std::to_string(bridge->editor_kind) +
            "|supported=" + std::to_string(bridge->supported_kinds));
        return nullptr;
    }

    switch (kind) {
    case KUA_PREVIEW_SYMBOL:
        return bridge->load_symbol ? bridge : nullptr;
    case KUA_PREVIEW_SCHEMATIC:
        return bridge->load_schematic ? bridge : nullptr;
    case KUA_PREVIEW_FOOTPRINT:
        return bridge->load_footprint ? bridge : nullptr;
    case KUA_PREVIEW_PCB_LAYOUT:
        return bridge->load_pcb_layout ? bridge : nullptr;
    default:
        return nullptr;
    }
}

int32_t ui_preview_create(uint64_t editor_frame_handle, uint64_t parent_handle, uint32_t preview_kind,
                          const KUA_PreviewOptions* options, uint64_t* preview_handle_out,
                          uint64_t* child_window_handle_out)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!preview_handle_out || !child_window_handle_out ||
        kua::proxy_internal::detail::output_ranges_overlap(preview_handle_out, sizeof(*preview_handle_out),
                                                           child_window_handle_out, sizeof(*child_window_handle_out)))
        return -1;

    if (options && (options->struct_size != sizeof(KUA_PreviewOptions) || options->flags != 0))
        return -1;

    if (preview_kind < KUA_PREVIEW_SYMBOL || preview_kind > KUA_PREVIEW_PCB_LAYOUT)
        return -1;

    kua::proxy_internal::EditorFrameAccess access{};
    if (!kua::proxy_internal::resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame ||
        !access.kiway)
        return -1;

    UiHandleEntry* parent_entry = find_ui_handle(parent_handle, UiHandleKind::Window);
    auto* parent = parent_entry ? static_cast<wxWindow*>(parent_entry->pointer) : nullptr;
    auto* editor_frame = static_cast<wxWindow*>(access.frame);

    if (!parent || parent->IsBeingDeleted() || parent_entry->frame != access.frame ||
        !window_belongs_to_editor(parent, editor_frame))
        return -1;

    try {
        const auto kind = static_cast<KUA_PreviewKind>(preview_kind);
        const KUA_NativePreviewBridgeV1* bridge = native_preview_bridge_for(access.kiway, kind);

        // A missing bridge is a valid unsupported result for prebuilt KiCad modules
        // or a source build that was not configured with the KUA CMake overlay.
        if (!bridge)
            return 0;

        void* native_state = nullptr;
        void* native_window_pointer = nullptr;
        const int32_t created =
            bridge->create(access.kiway, parent, preview_kind, options, &native_state, &native_window_pointer);

        if (created <= 0)
            return created;

        auto* window = static_cast<wxWindow*>(native_window_pointer);

        if (!native_state || !window || window->IsBeingDeleted() || window->GetParent() != parent) {
            if (native_state)
                bridge->destroy(native_state);
            else if (window && !window->IsBeingDeleted())
                window->Destroy();

            return -1;
        }

        const uint64_t window_handle = register_ui_window(window, access.frame);
        const uint64_t preview_handle = allocate_ui_token();

        if (!window_handle || !preview_handle) {
            forget_ui_window_tree(window);
            bridge->destroy(native_state);
            return -1;
        }

        try {
            const auto [it, inserted] = g_previews.emplace(
                preview_handle, PreviewEntry{kind, bridge, native_state, window, access.frame, window_handle});

            if (!inserted) {
                forget_ui_window_tree(window);
                bridge->destroy(native_state);
                return -1;
            }

            *preview_handle_out = it->first;
            *child_window_handle_out = window_handle;
            return 1;
        } catch (...) {
            forget_ui_window_tree(window);
            bridge->destroy(native_state);
            return -1;
        }
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_load_symbol(uint64_t preview_handle, const char* library_nickname, const char* symbol_name,
                               int32_t unit, uint32_t body_style)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!valid_preview_path(library_nickname) || !valid_preview_identifier(symbol_name) || unit < 1 ||
        (body_style != KUA_PREVIEW_SYMBOL_BODY_NORMAL && body_style != KUA_PREVIEW_SYMBOL_BODY_DEMORGAN))
        return -1;

    PreviewEntry* entry = find_preview(preview_handle, KUA_PREVIEW_SYMBOL);
    if (!entry || !entry->bridge->load_symbol)
        return -1;

    try {
        return entry->bridge->load_symbol(entry->state, library_nickname, symbol_name, unit, body_style);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_load_schematic(uint64_t preview_handle, const char* project_path, const char* schematic_path)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!valid_preview_path(project_path) || !valid_preview_path(schematic_path))
        return -1;

    PreviewEntry* entry = find_preview(preview_handle, KUA_PREVIEW_SCHEMATIC);
    if (!entry || !entry->bridge->load_schematic)
        return -1;

    try {
        return entry->bridge->load_schematic(entry->state, project_path, schematic_path);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_load_footprint(uint64_t preview_handle, const char* library_nickname, const char* footprint_name)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!valid_preview_identifier(library_nickname) || !valid_preview_identifier(footprint_name))
        return -1;

    PreviewEntry* entry = find_preview(preview_handle, KUA_PREVIEW_FOOTPRINT);
    if (!entry || !entry->bridge->load_footprint)
        return -1;

    try {
        return entry->bridge->load_footprint(entry->state, library_nickname, footprint_name);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_load_pcb_layout(uint64_t preview_handle, const char* project_path, const char* board_path)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!valid_preview_path(project_path) || !valid_preview_path(board_path))
        return -1;

    PreviewEntry* entry = find_preview(preview_handle, KUA_PREVIEW_PCB_LAYOUT);
    if (!entry || !entry->bridge->load_pcb_layout)
        return -1;

    try {
        return entry->bridge->load_pcb_layout(entry->state, project_path, board_path);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_fit(uint64_t preview_handle)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    const auto it = g_previews.find(preview_handle);
    if (it == g_previews.end() || !find_preview(preview_handle, it->second.kind))
        return -1;

    try {
        return it->second.bridge->fit(it->second.state);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_refresh(uint64_t preview_handle)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    const auto it = g_previews.find(preview_handle);
    if (it == g_previews.end() || !find_preview(preview_handle, it->second.kind))
        return -1;

    try {
        return it->second.bridge->refresh(it->second.state);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_get_viewport(uint64_t preview_handle, KUA_PreviewViewport* viewport)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!viewport || viewport->struct_size != sizeof(KUA_PreviewViewport))
        return -1;

    const auto it = g_previews.find(preview_handle);
    if (it == g_previews.end() || !find_preview(preview_handle, it->second.kind))
        return -1;

    try {
        return it->second.bridge->get_viewport(it->second.state, viewport);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_set_viewport(uint64_t preview_handle, const KUA_PreviewViewport* viewport)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    if (!viewport || viewport->struct_size != sizeof(KUA_PreviewViewport) || !std::isfinite(viewport->center_x_iu) ||
        !std::isfinite(viewport->center_y_iu) || !std::isfinite(viewport->scale) || viewport->scale <= 0.0)
        return -1;

    const auto it = g_previews.find(preview_handle);
    if (it == g_previews.end() || !find_preview(preview_handle, it->second.kind))
        return -1;

    try {
        return it->second.bridge->set_viewport(it->second.state, viewport);
    } catch (...) {
        return -1;
    }
}

int32_t ui_preview_destroy(uint64_t preview_handle)
{
    if (!on_gui_thread() || !kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    const auto it = g_previews.find(preview_handle);
    if (!preview_handle || it == g_previews.end())
        return -1;

    const PreviewEntry entry = it->second;
    g_previews.erase(it);

    if (!entry.window || entry.window->IsBeingDeleted() || !entry.bridge || !entry.bridge->destroy)
        return -1;

    forget_ui_window_tree(entry.window);
    return entry.bridge->destroy(entry.state);
}

uint64_t ui_window_create(uint64_t parent_handle, uint32_t kind, int32_t id, const char* text, int32_t style)
{
    if (!on_gui_thread())
        return 0;

    UiHandleEntry* parent_entry = find_ui_handle(parent_handle, UiHandleKind::Window);
    auto* parent = parent_entry ? static_cast<wxWindow*>(parent_entry->pointer) : nullptr;
    if (!parent)
        return 0;

    wxWindow* window = kua::proxy_internal::create_native_window(parent, kind, id, text, style);
    return window ? register_ui_window(window, parent_entry->frame) : 0;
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

int32_t ui_window_get_children(uint64_t parent_handle, uint64_t* handles, uint32_t capacity)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* parent = find_ui_window(parent_handle);
    if (!parent)
        return -1;

    const wxWindowList& children = parent->GetChildren();
    int32_t count = 0;
    for (wxWindowList::compatibility_iterator node = children.GetFirst(); node; node = node->GetNext()) {
        if (handles && static_cast<uint32_t>(count) < capacity)
            handles[count] = register_ui_window(node->GetData(), g_ui_handles[parent_handle].frame);
        ++count;
    }
    return count;
}

int32_t ui_window_get_top_level_windows(uint64_t editor_frame_handle, uint64_t* handles, uint32_t capacity)
{
    if (!on_gui_thread())
        return -1;
    wxWindow* editor_frame = find_ui_window(editor_frame_handle);
    if (!editor_frame)
        return -1;

    int32_t count = 0;
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
        wxWindow* window = node->GetData();
        if (!window_belongs_to_editor(window, editor_frame))
            continue;
        if (handles && static_cast<uint32_t>(count) < capacity)
            handles[count] = register_ui_window(window, editor_frame);
        ++count;
    }
    return count;
}

uint64_t ui_window_observe(uint64_t editor_frame_handle, KUA_UiWindowEventCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;
    wxWindow* frame = find_ui_window(editor_frame_handle);
    if (!frame)
        return 0;

    const uint64_t observer = allocate_ui_token();
    const bool first_observer = g_window_observers.empty();
    g_window_observers.emplace(observer, WindowObserverEntry{frame, callback, user_data});
    if (first_observer && !g_window_event_filter_installed) {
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

uint64_t ui_canvas_input_subscribe(uint64_t editor_frame_handle, KUA_UiCanvasInputCallback callback, void* user_data)
{
    if (!on_gui_thread() || !g_gui_callbacks_enabled.load(std::memory_order_acquire) || !callback)
        return 0;

    wxWindow* frame = find_ui_window(editor_frame_handle);
    if (!frame)
        return 0;

    const auto frame_state = g_editor_frames.find(frame);
    if (frame_state == g_editor_frames.end() || !frame_state->second.canvas || !frame_state->second.view ||
        frame->IsBeingDeleted() || frame_state->second.canvas->IsBeingDeleted() ||
        frame_state->second.canvas->GetView() != frame_state->second.view)
        return 0;

    EDA_DRAW_PANEL_GAL* canvas = frame_state->second.canvas;
    if (!register_ui_window(canvas, frame))
        return 0;

    const uint64_t token = allocate_ui_token();
    g_canvas_input_subscriptions.emplace(
        token, CanvasInputSubscriptionEntry{frame, canvas, editor_frame_handle, callback, user_data});
    ensure_canvas_input_bindings_for_tree(canvas);

    if (!g_window_event_filter_installed) {
        wxEvtHandler::AddFilter(&g_window_event_filter);
        g_window_event_filter_installed = true;
    }

    return token;
}

int32_t ui_canvas_input_unsubscribe(uint64_t subscription)
{
    if (!on_gui_thread())
        return -1;

    const auto it = g_canvas_input_subscriptions.find(subscription);
    if (it == g_canvas_input_subscriptions.end())
        return -1;

    g_canvas_input_subscriptions.erase(it);
    cleanup_canvas_input_window_bindings();
    return 1;
}

void clear_selection_observers_for_frame(wxWindow* frame)
{
    if (!frame)
        return;

    std::unordered_set<uint64_t> editor_frames;

    for (auto it = g_selection_observers.begin(); it != g_selection_observers.end();) {
        if (it->second.frame == frame) {
            editor_frames.insert(it->second.editor_frame_handle);
            it = g_selection_observers.erase(it);
        } else {
            ++it;
        }
    }

    for (uint64_t editor_frame_handle : editor_frames)
        kua::proxy_internal::release_native_selection_observer(editor_frame_handle);
}

bool pause_selection_observers_for_frame(wxWindow* frame)
{
    if (!frame)
        return false;

    std::unordered_set<uint64_t> editor_frames;
    for (const auto& [token, observer] : g_selection_observers) {
        (void)token;
        if (observer.frame == frame)
            editor_frames.insert(observer.editor_frame_handle);
    }

    for (uint64_t editor_frame_handle : editor_frames)
        kua::proxy_internal::pause_native_selection_observer(editor_frame_handle);

    return !editor_frames.empty();
}

void resume_selection_observers_for_frame(wxWindow* frame)
{
    if (!frame || frame->IsBeingDeleted() || !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return;

    std::unordered_set<uint64_t> editor_frames;
    for (const auto& [token, observer] : g_selection_observers) {
        (void)token;
        if (observer.frame == frame)
            editor_frames.insert(observer.editor_frame_handle);
    }

    auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(frame);
    for (uint64_t editor_frame_handle : editor_frames) {
        // ensure_native_selection_observer restarts a paused timer from a fresh
        // snapshot, so changes during the close attempt are not replayed.
        kua::proxy_internal::ensure_native_selection_observer(draw_frame, editor_frame_handle,
                                                              &dispatch_selection_observers);
    }
}

void dispatch_selection_observers(uint64_t editor_frame_handle, uint32_t event_kind)
{
    if (!on_gui_thread() || !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return;

    kua::proxy_internal::EditorFrameAccess access{};
    if (!kua::proxy_internal::resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return;

    auto* frame = static_cast<EDA_DRAW_FRAME*>(access.frame);
    const size_t native_count = frame->GetCurrentSelection().GetSize();
    if (native_count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return;
    const int32_t selection_count = static_cast<int32_t>(native_count);

    struct CallbackSnapshot
    {
        uint64_t token{};
        KUA_UiSelectionEventCallback callback{};
        void* user_data{};
    };

    std::vector<CallbackSnapshot> callbacks;
    callbacks.reserve(g_selection_observers.size());
    for (const auto& [token, observer] : g_selection_observers) {
        (void)token;
        if (observer.editor_frame_handle == editor_frame_handle && observer.callback)
            callbacks.push_back({token, observer.callback, observer.user_data});
    }

    // Snapshot before invoking extension code: callbacks may unobserve themselves
    // or other observers, or register additional observers reentrantly.
    for (const CallbackSnapshot& snapshot : callbacks) {
        // An earlier observer may have removed this token reentrantly.
        const auto current = g_selection_observers.find(snapshot.token);
        if (current == g_selection_observers.end() || current->second.callback != snapshot.callback ||
            current->second.user_data != snapshot.user_data)
            continue;

        kua::proxy_internal::detail::invoke_extension_callback("native selection observer", snapshot.callback,
                                                               editor_frame_handle, event_kind, selection_count,
                                                               snapshot.user_data);
    }
}

uint64_t ui_selection_observe(uint64_t editor_frame_handle, KUA_UiSelectionEventCallback callback, void* user_data)
{
    if (!callback || !on_gui_thread() || !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return 0;

    kua::proxy_internal::EditorFrameAccess access{};
    if (!kua::proxy_internal::resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return 0;

    auto* frame = static_cast<EDA_DRAW_FRAME*>(access.frame);
    if (!kua::proxy_internal::ensure_native_selection_observer(frame, editor_frame_handle,
                                                               &dispatch_selection_observers))
        return 0;

    const uint64_t token = allocate_ui_token();
    g_selection_observers.emplace(token, SelectionObserverEntry{frame, editor_frame_handle, callback, user_data});
    return token;
}

int32_t ui_selection_unobserve(uint64_t observer_token)
{
    if (!on_gui_thread())
        return -1;

    const auto it = g_selection_observers.find(observer_token);

    if (it == g_selection_observers.end())
        return -1;

    const uint64_t editor_frame_handle = it->second.editor_frame_handle;
    g_selection_observers.erase(it);

    const bool has_remaining_observers = std::any_of(
        g_selection_observers.begin(), g_selection_observers.end(),
        [editor_frame_handle](const auto& entry) { return entry.second.editor_frame_handle == editor_frame_handle; });

    if (!has_remaining_observers)
        kua::proxy_internal::release_native_selection_observer(editor_frame_handle);

    return 1;
}

uint64_t ui_sizer_create(uint32_t kind, int32_t orientation, int32_t rows, int32_t cols, int32_t vgap, int32_t hgap)
{
    if (!on_gui_thread())
        return 0;
    return register_ui_handle(kua::proxy_internal::create_native_sizer(kind, orientation, rows, cols, vgap, hgap),
                              UiHandleKind::Sizer, nullptr);
}

void set_sizer_owner_recursive(wxSizer* sizer, wxWindow* owner_window, void* frame)
{
    if (!sizer)
        return;

    for (auto& [handle, entry] : g_ui_handles) {
        (void)handle;
        if (entry.kind == UiHandleKind::Sizer && entry.pointer == sizer) {
            entry.owner_window = owner_window;
            entry.frame = frame;
            break;
        }
    }

    const wxSizerItemList& children = sizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst(); node; node = node->GetNext()) {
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
    for (wxSizerItemList::compatibility_iterator node = children.GetFirst(); node; node = node->GetNext()) {
        wxSizerItem* item = node->GetData();
        if (item && item->IsSizer())
            child_sizers.push_back(item->GetSizer());
    }

    for (wxSizer* child : child_sizers)
        forget_ui_sizer_tree_handles(child);

    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();) {
        if (it->second.kind == UiHandleKind::Sizer && it->second.pointer == sizer)
            it = g_ui_handles.erase(it);
        else
            ++it;
    }
}

int32_t ui_notebook_add_page(uint64_t notebook_handle, uint64_t page_handle, const char* label, int32_t select)
{
    wxNotebook* notebook = nullptr;
    wxWindow* page = nullptr;
    if (!resolve_notebook_page_access(notebook_handle, page_handle, &notebook, &page))
        return -1;

    return kua::proxy_internal::native_notebook_add_page(notebook, page, label, select);
}

int32_t ui_notebook_insert_page(uint64_t notebook_handle, uint32_t index, uint64_t page_handle, const char* label,
                                int32_t select)
{
    wxNotebook* notebook = nullptr;
    wxWindow* page = nullptr;
    if (!resolve_notebook_page_access(notebook_handle, page_handle, &notebook, &page))
        return -1;

    return kua::proxy_internal::native_notebook_insert_page(notebook, index, page, label, select);
}

int32_t ui_notebook_remove_page(uint64_t notebook_handle, uint32_t index)
{
    return kua::proxy_internal::native_notebook_remove_page(resolve_notebook_handle(notebook_handle), index);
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

int32_t ui_notebook_delete_page(uint64_t notebook_handle, uint32_t index)
{
    return kua::proxy_internal::native_notebook_delete_page(resolve_notebook_handle(notebook_handle), index);
}

uint64_t ui_menu_bar_get(uint64_t frame_handle)
{
    if (!on_gui_thread())
        return 0;
    wxWindow* window = find_ui_window(frame_handle);
    auto* frame = dynamic_cast<wxFrame*>(window);
    return frame
               ? register_ui_handle(frame->GetMenuBar(), UiHandleKind::MenuBar, g_ui_handles[frame_handle].frame, frame)
               : 0;
}

uint64_t ui_menu_create(uint64_t frame_handle)
{
    if (!on_gui_thread() || !find_ui_window(frame_handle))
        return 0;
    const uint64_t handle = register_ui_handle(new wxMenu(), UiHandleKind::Menu, g_ui_handles[frame_handle].frame,
                                               find_ui_window(frame_handle));
    if (UiHandleEntry* entry = find_ui_handle(handle, UiHandleKind::Menu))
        entry->menu_owned = true;
    return handle;
}

UiHandleEntry* find_menu_handle_by_pointer(wxMenu* menu, uint64_t* handle_out)
{
    if (!menu || !handle_out)
        return nullptr;

    for (auto& [handle, entry] : g_ui_handles) {
        if (entry.kind == UiHandleKind::Menu && entry.pointer == menu) {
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
    if (it == g_ui_handles.end() || it->second.kind != UiHandleKind::Menu || !it->second.menu_owned ||
        it->second.menu_popup_active || !it->second.pointer)
        return -1;

    auto* menu = static_cast<wxMenu*>(it->second.pointer);
    if (it->second.menu_attached || it->second.menu_parent != 0 || menu->IsAttached() || menu->GetParent()) {
        it->second.menu_attached = true;
        return -1;
    }

    erase_menu_descendant_handles(menu_handle);
    delete menu;
    g_ui_handles.erase(it);
    return 1;
}

int32_t ui_menu_popup(uint64_t window_handle, uint64_t menu_handle, int32_t x, int32_t y)
{
    if (!on_gui_thread() || !g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return -1;

    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    UiHandleEntry* menu_entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if ((x == -1) != (y == -1) || !window_entry || !menu_entry || !window_entry->pointer || !menu_entry->pointer ||
        window_entry->frame != menu_entry->frame || !menu_entry->menu_owned || menu_entry->menu_attached ||
        menu_entry->menu_parent != 0 || menu_entry->menu_popup_active)
        return -1;

    auto* window = static_cast<wxWindow*>(window_entry->pointer);
    auto* menu = static_cast<wxMenu*>(menu_entry->pointer);
    // Only a KUA-owned detached root menu can be shown. Borrowed menu-bar
    // menus and submenus remain under their native parent's ownership.
    if (menu->IsAttached() || menu->GetParent())
        return -1;

    // PopupMenu runs a nested GUI event loop. Keep the menu alive if its owner
    // is destroyed from that loop; the pointer is reclaimed when PopupMenu
    // returns and the frame-scoped handle has already been revoked.
    menu_entry->menu_popup_active = true;
    const bool shown = window->PopupMenu(menu, wxPoint(x, y));

    uint64_t live_handle = 0;
    UiHandleEntry* live_entry = find_menu_handle_by_pointer(menu, &live_handle);
    if (live_entry)
        live_entry->menu_popup_active = false;
    else
        delete menu;

    return shown ? 1 : 0;
}

int32_t ui_menu_delete(uint64_t menu_handle, int32_t id)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!entry || entry->menu_popup_active || !entry->pointer)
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
    if (submenu_entry && submenu_entry->menu_owned && submenu_entry->menu_parent == menu_handle) {
        if (!menu->Delete(item))
            return -1;

        submenu_entry->menu_parent = 0;
        submenu_entry->menu_attached = false;
        return 1;
    }

    if (submenu_entry) {
        erase_menu_descendant_handles(submenu_handle);
        g_ui_handles.erase(submenu_handle);
    }

    return menu->Destroy(item) ? 1 : -1;
}

int32_t valid_submenu_label(const char* label, const char* help)
{
    constexpr size_t kMaxMenuTextBytes = 4096;
    return label && std::strlen(label) <= kMaxMenuTextBytes && (!help || std::strlen(help) <= kMaxMenuTextBytes);
}

int32_t validate_submenu_attach(uint64_t parent_menu_handle, uint64_t submenu_handle, int32_t id, const char* label,
                                const char* help, UiHandleEntry** parent_entry_out, UiHandleEntry** submenu_entry_out)
{
    if (!valid_submenu_label(label, help) || id == wxID_ANY || id == wxID_SEPARATOR ||
        parent_menu_handle == submenu_handle || !parent_entry_out || !submenu_entry_out)
        return -1;

    UiHandleEntry* parent_entry = find_ui_handle(parent_menu_handle, UiHandleKind::Menu);
    UiHandleEntry* submenu_entry = find_ui_handle(submenu_handle, UiHandleKind::Menu);
    if (!parent_entry || !submenu_entry || !parent_entry->pointer || !submenu_entry->pointer ||
        parent_entry->frame != submenu_entry->frame || parent_entry->menu_popup_active ||
        submenu_entry->menu_popup_active || !submenu_entry->menu_owned || submenu_entry->menu_attached ||
        submenu_entry->menu_parent != 0)
        return -1;

    // Walk the tracked parent chain so a root cannot be attached beneath one
    // of its own descendants (which would create a native menu ownership cycle).
    size_t nesting_depth = 0;
    for (uint64_t ancestor = parent_menu_handle; ancestor != 0;) {
        if (ancestor == submenu_handle || ++nesting_depth > 64)
            return -1;

        auto ancestor_it = g_ui_handles.find(ancestor);
        if (ancestor_it == g_ui_handles.end())
            break;

        ancestor = ancestor_it->second.menu_parent;
    }

    auto* parent_menu = static_cast<wxMenu*>(parent_entry->pointer);
    auto* submenu = static_cast<wxMenu*>(submenu_entry->pointer);
    if (!kua::proxy_internal::native_menu_can_attach_submenu(parent_menu, submenu, id))
        return -1;

    *parent_entry_out = parent_entry;
    *submenu_entry_out = submenu_entry;
    return 1;
}

int32_t ui_menu_append_submenu(uint64_t parent_menu_handle, uint64_t submenu_handle, int32_t id, const char* label,
                               const char* help)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* parent_entry = nullptr;
    UiHandleEntry* submenu_entry = nullptr;
    if (validate_submenu_attach(parent_menu_handle, submenu_handle, id, label, help, &parent_entry, &submenu_entry) < 0)
        return -1;

    const int32_t result = kua::proxy_internal::native_menu_append_submenu(
        static_cast<wxMenu*>(parent_entry->pointer), static_cast<wxMenu*>(submenu_entry->pointer), id, label, help);
    if (result != 1)
        return result;

    submenu_entry->menu_parent = parent_menu_handle;
    submenu_entry->menu_attached = true;
    return 1;
}

int32_t ui_menu_insert_submenu(uint64_t parent_menu_handle, uint32_t index, uint64_t submenu_handle, int32_t id,
                               const char* label, const char* help)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* parent_entry = nullptr;
    UiHandleEntry* submenu_entry = nullptr;
    if (validate_submenu_attach(parent_menu_handle, submenu_handle, id, label, help, &parent_entry, &submenu_entry) < 0)
        return -1;

    const int32_t result =
        kua::proxy_internal::native_menu_insert_submenu(static_cast<wxMenu*>(parent_entry->pointer), index,
                                                        static_cast<wxMenu*>(submenu_entry->pointer), id, label, help);
    if (result != 1)
        return result;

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
    if (!bar || !menu || !bar->pointer || !menu->pointer || bar->frame != menu->frame)
        return -1;

    auto* native_menu = static_cast<wxMenu*>(menu->pointer);
    if (menu->menu_popup_active || !kua::proxy_internal::native_menu_can_attach_to_bar(native_menu) ||
        menu->menu_parent != 0)
        return -1;

    const int32_t result =
        kua::proxy_internal::native_menu_bar_append(static_cast<wxMenuBar*>(bar->pointer), native_menu, title);
    if (result == 1)
        menu->menu_attached = true;
    return result;
}

int32_t ui_menu_bar_remove(uint64_t menu_bar_handle, uint32_t index)
{
    if (!on_gui_thread())
        return -1;

    UiHandleEntry* bar = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!bar || !bar->pointer)
        return -1;

    wxMenu* menu = kua::proxy_internal::native_menu_bar_remove(static_cast<wxMenuBar*>(bar->pointer), index);
    if (!menu)
        return 0;

    // Registration can rehash the handle map; owner metadata is copied first.
    void* frame = bar->frame;
    wxWindow* owner_window = bar->owner_window;
    const uint64_t menu_handle = register_ui_handle(menu, UiHandleKind::Menu, frame, owner_window);
    if (UiHandleEntry* removed = find_ui_handle(menu_handle, UiHandleKind::Menu)) {
        removed->menu_owned = true;
        removed->menu_attached = false;
    }
    return menu_handle ? 1 : -1;
}

uint64_t ui_menu_bar_get_menu(uint64_t menu_bar_handle, uint32_t index)
{
    if (!on_gui_thread())
        return 0;

    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    if (!entry || !entry->pointer)
        return 0;

    wxMenu* menu = kua::proxy_internal::native_menu_bar_get_menu(static_cast<wxMenuBar*>(entry->pointer), index);
    if (!menu)
        return 0;

    // register_ui_handle may rehash g_ui_handles, so copy the owner first.
    void* frame = entry->frame;
    wxWindow* owner_window = entry->owner_window;
    const uint64_t handle = register_ui_handle(menu, UiHandleKind::Menu, frame, owner_window);
    if (UiHandleEntry* menu_entry = find_ui_handle(handle, UiHandleKind::Menu))
        menu_entry->menu_attached = true;
    return handle;
}

int32_t ui_menu_bar_insert(uint64_t menu_bar_handle, uint32_t index, uint64_t menu_handle, const char* title)
{
    if (!on_gui_thread() || !title)
        return -1;

    UiHandleEntry* bar_entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    UiHandleEntry* menu_entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!bar_entry || !menu_entry || !bar_entry->pointer || !menu_entry->pointer ||
        bar_entry->frame != menu_entry->frame)
        return -1;

    auto* native_menu = static_cast<wxMenu*>(menu_entry->pointer);
    if (menu_entry->menu_popup_active || !kua::proxy_internal::native_menu_can_attach_to_bar(native_menu) ||
        menu_entry->menu_parent != 0)
        return -1;

    const int32_t result = kua::proxy_internal::native_menu_bar_insert(static_cast<wxMenuBar*>(bar_entry->pointer),
                                                                       index, native_menu, title);
    if (result == 1)
        menu_entry->menu_attached = true;
    return result;
}

int32_t ui_menu_bar_replace(uint64_t menu_bar_handle, uint32_t index, uint64_t menu_handle, const char* title,
                            uint64_t* replaced_menu_handle)
{
    if (!on_gui_thread() || !title || !replaced_menu_handle)
        return -1;

    UiHandleEntry* bar_entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    UiHandleEntry* menu_entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    if (!bar_entry || !menu_entry || !bar_entry->pointer || !menu_entry->pointer ||
        bar_entry->frame != menu_entry->frame)
        return -1;

    auto* native_menu = static_cast<wxMenu*>(menu_entry->pointer);
    if (menu_entry->menu_popup_active || !kua::proxy_internal::native_menu_can_attach_to_bar(native_menu) ||
        menu_entry->menu_parent != 0)
        return -1;

    // Save these before registering the displaced menu because the registry may rehash.
    void* owning_frame = bar_entry->frame;
    wxWindow* owner_window = bar_entry->owner_window;
    wxMenu* displaced_menu = nullptr;
    const int32_t result = kua::proxy_internal::native_menu_bar_replace(static_cast<wxMenuBar*>(bar_entry->pointer),
                                                                        index, native_menu, title, &displaced_menu);
    if (result != 1)
        return result;

    menu_entry->menu_attached = true;
    const uint64_t displaced_handle =
        register_ui_handle(displaced_menu, UiHandleKind::Menu, owning_frame, owner_window);
    UiHandleEntry* displaced_entry = find_ui_handle(displaced_handle, UiHandleKind::Menu);
    if (!displaced_handle || !displaced_entry)
        return -1;

    displaced_entry->menu_owned = true;
    displaced_entry->menu_attached = false;
    displaced_entry->menu_parent = 0;
    *replaced_menu_handle = displaced_handle;
    return 1;
}

uint64_t ui_menu_bind(uint64_t frame_handle, int32_t id, KUA_GuiCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;
    wxWindow* frame = find_ui_window(frame_handle);
    if (!frame)
        return 0;

    for (const auto& [binding, entry] : g_menu_bindings) {
        (void)binding;
        if (entry.frame == frame && entry.id == id)
            return 0;
    }

    auto handler = std::make_unique<KuaMenuEventHandler>();
    handler->callback = callback;
    handler->user_data = user_data;
    frame->Bind(wxEVT_MENU, &KuaMenuEventHandler::on_menu, handler.get(), id, id);

    const uint64_t binding = allocate_ui_token();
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
    if (!it->second.frame->Unbind(wxEVT_MENU, &KuaMenuEventHandler::on_menu, it->second.handler.get(), it->second.id,
                                  it->second.id))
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
    if (!manager || !managed_window || !window_belongs_to_editor(managed_window, editor_frame))
        return 0;

    // The manager is tied to its managed window, which may be a child of the
    // KiCad frame. Ensure native destruction invalidates this handle even when
    // that managed window was never wrapped through another KUA call.
    install_ui_window_destroy_hook(managed_window);
    return register_ui_handle(manager, UiHandleKind::AuiManager, window_entry->frame, managed_window);
}

uint64_t ui_aui_get_pane_window(uint64_t manager_handle, uint32_t index)
{
    if (!on_gui_thread())
        return 0;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* manager = manager_entry ? static_cast<wxAuiManager*>(manager_entry->pointer) : nullptr;
    auto* managed_window = manager_entry ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* editor_frame = manager_entry ? static_cast<wxWindow*>(manager_entry->frame) : nullptr;
    if (!manager || !managed_window || !editor_frame || manager->GetManagedWindow() != managed_window ||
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

    if (!window || !panel_entry || g_editor_frames.find(panel_entry->frame) == g_editor_frames.end())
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
    return register_ui_handle(grid, UiHandleKind::PropertyGrid, panel_entry->frame, panel);
}

uint64_t ui_property_grid_bind_event(uint64_t grid_handle, uint32_t event_kind,
                                     KUA_UiPropertyGridEventCallback callback, void* user_data)
{
    if (!on_gui_thread() || !callback || event_kind == kua::proxy_internal::kUiPropertyGridChangingEvent)
        return 0;

    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry || !entry->frame || !entry->owner_window)
        return 0;

    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    auto* frame = static_cast<wxWindow*>(entry->frame);
    auto* owner_window = static_cast<wxWindow*>(entry->owner_window);
    if (!grid || !frame || !owner_window || g_editor_frames.find(frame) == g_editor_frames.end() ||
        !window_belongs_to_editor(owner_window, frame))
        return 0;

    auto handler = std::make_shared<KuaPropertyGridEventHandler>();
    handler->grid_handle = grid_handle;
    handler->event_kind = event_kind;
    handler->callback = callback;
    handler->user_data = user_data;
    // wxPropertyGrid sends its public events to m_eventObject, which KiCad's
    // PROPERTIES_PANEL owns and binds to, rather than to the grid child itself.
    if (!kua::proxy_internal::bind_property_grid_event(owner_window, event_kind, handler.get()))
        return 0;

    const uint64_t binding_handle = allocate_ui_token();

    g_property_grid_bindings.emplace(
        binding_handle, PropertyGridBindingEntry{grid, owner_window, frame, event_kind, std::move(handler)});
    return binding_handle;
}

uint64_t ui_property_grid_bind_changing_event(uint64_t grid_handle, KUA_UiPropertyGridChangingCallback callback,
                                              void* user_data)
{
    if (!on_gui_thread() || !callback)
        return 0;

    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    if (!entry || !entry->frame || !entry->owner_window)
        return 0;

    auto* grid = static_cast<wxPropertyGrid*>(entry->pointer);
    auto* frame = static_cast<wxWindow*>(entry->frame);
    auto* owner_window = static_cast<wxWindow*>(entry->owner_window);
    if (!grid || !frame || !owner_window || g_editor_frames.find(frame) == g_editor_frames.end() ||
        !window_belongs_to_editor(owner_window, frame))
        return 0;

    auto handler = std::make_shared<KuaPropertyGridEventHandler>();
    handler->grid_handle = grid_handle;
    handler->event_kind = kua::proxy_internal::kUiPropertyGridChangingEvent;
    handler->changing_callback = callback;
    handler->user_data = user_data;
    // wxPropertyGrid sends its public events to the native Properties-panel
    // event target, not directly to the grid child.
    if (!kua::proxy_internal::bind_property_grid_event(owner_window, kua::proxy_internal::kUiPropertyGridChangingEvent,
                                                       handler.get()))
        return 0;

    const uint64_t binding_handle = allocate_ui_token();

    g_property_grid_bindings.emplace(binding_handle,
                                     PropertyGridBindingEntry{grid, owner_window, frame,
                                                              kua::proxy_internal::kUiPropertyGridChangingEvent,
                                                              std::move(handler)});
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
    const bool removed = kua::proxy_internal::unbind_property_grid_event(binding.owner_window, binding.event_kind,
                                                                         binding.handler.get());

    // Erasing is safe even if this call is made from the callback itself:
    // the handler takes a shared keep-alive reference before invoking extension code.
    g_property_grid_bindings.erase(it);
    return removed ? 1 : -1;
}

bool on_gui_thread() { return wxIsMainThread() && g_gui_callbacks_enabled.load(std::memory_order_acquire); }

void destroy_overlays_for_frame(void* frame)
{
    for (auto it = g_overlays.begin(); it != g_overlays.end();) {
        OverlayState& state = *it->second;
        if (state.frame != frame) {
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

bool menu_has_active_popup_ancestor(uint64_t menu_handle)
{
    size_t depth = 0;
    for (uint64_t current = menu_handle; current != 0 && depth++ <= 64;) {
        const auto it = g_ui_handles.find(current);
        if (it == g_ui_handles.end() || it->second.kind != UiHandleKind::Menu)
            return false;
        if (it->second.menu_popup_active)
            return true;
        current = it->second.menu_parent;
    }
    return false;
}

void destroy_owned_submenus_for_shutdown()
{
    std::vector<uint64_t> submenu_handles;
    for (const auto& [handle, entry] : g_ui_handles) {
        if (entry.kind == UiHandleKind::Menu && entry.menu_owned && entry.menu_parent != 0)
            submenu_handles.push_back(handle);
    }

    auto depth = [](uint64_t handle, const auto& self) -> size_t {
        auto it = g_ui_handles.find(handle);
        if (it == g_ui_handles.end() || it->second.menu_parent == 0)
            return 0;
        return 1 + self(it->second.menu_parent, self);
    };
    std::sort(submenu_handles.begin(), submenu_handles.end(),
              [&](uint64_t a, uint64_t b) { return depth(a, depth) > depth(b, depth); });

    for (uint64_t submenu_handle : submenu_handles) {
        auto submenu_it = g_ui_handles.find(submenu_handle);
        if (submenu_it == g_ui_handles.end() || menu_has_active_popup_ancestor(submenu_handle))
            continue;

        const uint64_t parent_handle = submenu_it->second.menu_parent;
        auto parent_it = g_ui_handles.find(parent_handle);
        auto* frame = static_cast<wxWindow*>(submenu_it->second.frame);
        const bool frame_is_live =
            frame && g_editor_frames.find(frame) != g_editor_frames.end() && !frame->IsBeingDeleted();
        auto* parent_menu = parent_it != g_ui_handles.end() && parent_it->second.kind == UiHandleKind::Menu &&
                                    parent_it->second.pointer && frame_is_live
                                ? static_cast<wxMenu*>(parent_it->second.pointer)
                                : nullptr;
        auto* submenu = static_cast<wxMenu*>(submenu_it->second.pointer);

        if (parent_menu && submenu) {
            wxMenuItem* submenu_item = nullptr;
            for (size_t index = 0; index < parent_menu->GetMenuItemCount(); ++index) {
                wxMenuItem* item = parent_menu->FindItemByPosition(index);
                if (item && item->GetSubMenu() == submenu) {
                    submenu_item = item;
                    break;
                }
            }

            if (submenu_item) {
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
    for (auto it = g_ui_handles.begin(); it != g_ui_handles.end();) {
        UiHandleEntry& entry = it->second;
        if (entry.menu_popup_active) {
            ++it;
            continue;
        }
        if (entry.kind != UiHandleKind::Menu || !entry.menu_owned) {
            ++it;
            continue;
        }

        auto* menu = static_cast<wxMenu*>(entry.pointer);
        if (entry.menu_attached) {
            erase_menu_descendant_handles(it->first);
            auto* frame = static_cast<wxWindow*>(entry.frame);
            const bool frame_is_live =
                frame && g_editor_frames.find(frame) != g_editor_frames.end() && !frame->IsBeingDeleted();
            auto* native_frame = frame_is_live ? dynamic_cast<wxFrame*>(frame) : nullptr;
            wxMenuBar* bar = native_frame ? native_frame->GetMenuBar() : nullptr;
            if (bar) {
                for (size_t index = 0; index < bar->GetMenuCount(); ++index) {
                    if (bar->GetMenu(index) == menu) {
                        wxMenu* detached = bar->Remove(index);
                        if (detached)
                            delete detached;
                        break;
                    }
                }
            }
            // If the menu is not present in a live bar, its pointer may already
            // have been destroyed by native frame teardown. Do not dereference it.
        } else if (menu && !menu->IsAttached() && !menu->GetParent()) {
            erase_menu_descendant_handles(it->first);
            delete menu;
        }
        it = g_ui_handles.erase(it);
    }
}

void destroy_all_overlays()
{
    for (auto& entry : g_overlays) {
        OverlayState& state = *entry.second;
        if (state.view && state.overlay)
            state.view->Remove(state.overlay.get());
        if (state.canvas)
            state.canvas->Refresh(false);
    }
    g_overlays.clear();
    std::unordered_set<wxWindow*> property_grid_frames;
    for (const auto& [binding, entry] : g_property_grid_bindings) {
        (void)binding;
        property_grid_frames.insert(entry.frame);
    }
    for (wxWindow* frame : property_grid_frames)
        remove_property_grid_bindings_for_window(frame);
    g_property_grid_bindings.clear();

    std::unordered_set<wxWindow*> menu_frames;
    for (const auto& [binding, entry] : g_menu_bindings) {
        (void)binding;
        menu_frames.insert(entry.frame);
    }
    for (wxWindow* frame : menu_frames)
        remove_menu_bindings_for_window(frame);
    destroy_owned_menus_for_shutdown();
    g_canvas_input_subscriptions.clear();
    g_canvas_input_window_bindings.clear();
    if (g_window_event_filter_installed) {
        wxEvtHandler::RemoveFilter(&g_window_event_filter);
        g_window_event_filter_installed = false;
    }
    g_window_observers.clear();
    g_watched_ui_windows.clear();
    g_editor_frames.clear();
    g_symbol_editor_frames.clear();
    g_ui_handles.clear();
    g_menu_bindings.clear();
}

void log_message(int level, const char* message)
{
    std::fprintf(stderr, "[kicad-unstable-api:%d] %s\n", level, message ? message : "");
    std::fflush(stderr);
}

KUA_Status post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    if (!callback)
        return KUA_STATUS_INVALID_ARGUMENT;
    if (!wxTheApp)
        return KUA_STATUS_UNAVAILABLE;
    if (!g_gui_callbacks_enabled.load(std::memory_order_acquire))
        return KUA_STATUS_SHUTTING_DOWN;

    // wx owns the closure even if shutdown discards the queued event.
    // The extension still owns user_data until delivery or shutdown.
    try {
        wxTheApp->CallAfter([callback, user_data]() {
            if (g_gui_callbacks_enabled.load(std::memory_order_acquire))
                kua::proxy_internal::detail::invoke_extension_callback("post_to_gui", callback, user_data);
        });
    } catch (...) {
        return KUA_STATUS_INTERNAL_ERROR;
    }
    return KUA_STATUS_OK;
}

uint64_t overlay_create(uint64_t editor_window_handle)
{
    if (!on_gui_thread())
        return 0;

    wxWindow* frame = find_ui_window(editor_window_handle);
    if (!frame)
        return 0;

    const auto frame_it = g_editor_frames.find(frame);
    if (frame_it == g_editor_frames.end() || !frame_it->second.canvas || !frame_it->second.view)
        return 0;

    auto state = std::make_unique<OverlayState>();
    state->frame = frame;
    state->canvas = frame_it->second.canvas;
    state->view = frame_it->second.view;
    state->overlay = state->view->MakeOverlay();
    if (!state->overlay)
        return 0;

    const uint64_t handle = g_next_overlay_handle++;
    if (handle == 0)
        return 0;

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

int32_t ui_action_get_count(uint64_t editor_frame_handle)
{
    if (!kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    kua::proxy_internal::EditorFrameAccess access{};
    if (!kua::proxy_internal::resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return -1;

    return kua::proxy_internal::get_kiface_action_count();
}

int32_t ui_action_get_descriptor(uint64_t editor_frame_handle, uint32_t index, KUA_UiActionDescriptor* descriptor,
                                 char* action_name, uint32_t action_name_capacity, char* action_group,
                                 uint32_t action_group_capacity)
{
    if (!kua::proxy_internal::gui_thread_callbacks_enabled())
        return -1;

    kua::proxy_internal::EditorFrameAccess access{};
    if (!kua::proxy_internal::resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return -1;

    return kua::proxy_internal::get_kiface_action_descriptor(index, descriptor, action_name, action_name_capacity,
                                                             action_group, action_group_capacity);
}

KUA_HostApi make_host_api_internal()
{
#if defined(KUA_KICAD_ABI_TAG)
    constexpr const char* kHostBuildTag = KUA_KICAD_ABI_TAG;
#else
    constexpr const char* kHostBuildTag = "kicad-unstable-api/synthetic-test-build";
#endif

    static const KUA_CoreApi core_api = [kHostBuildTag] {
        KUA_CoreApi api{};
        api.abi_version = KUA_EXTENSION_ABI_V1;
        api.host_build_tag = kHostBuildTag;
        api.editor_kind = kEditorKind;
        api.log = &log_message;
        return api;
    }();

    static const KUA_DispatchApi dispatch_api = [] {
        KUA_DispatchApi api{};
        api.post_to_gui = &post_to_gui;
        return api;
    }();

    static const KUA_EditorApi editor_api = [] {
        KUA_EditorApi api{};
        api.ui_document_get_path = &kua::proxy_internal::ui_document_get_path;
        api.ui_schematic_get_root_path = &kua::proxy_internal::ui_schematic_get_root_path;
        api.ui_document_is_modified = &kua::proxy_internal::ui_document_is_modified;
        api.ui_schematic_get_current_sheet_path = &kua::proxy_internal::ui_schematic_get_current_sheet_path;
        api.ui_schematic_get_sheet_path_count = &kua::proxy_internal::ui_schematic_get_sheet_path_count;
        api.ui_schematic_get_sheet_path_at = &kua::proxy_internal::ui_schematic_get_sheet_path_at;
        api.ui_board_get_item_counts = &kua::proxy_internal::ui_board_get_item_counts;
        api.ui_selection_get_count = &kua::proxy_internal::ui_selection_get_count;
        api.ui_selection_get_item_identity = &kua::proxy_internal::ui_selection_get_item_identity;
        api.ui_selection_observe = &ui_selection_observe;
        api.ui_selection_unobserve = &ui_selection_unobserve;
        api.ui_document_get_identity = &kua::proxy_internal::ui_document_get_identity;
        api.ui_selection_get_item_bounds = &kua::proxy_internal::ui_selection_get_item_bounds;
        api.ui_selection_set_item_selected = &kua::proxy_internal::ui_selection_set_item_selected;
        api.ui_selection_clear = &kua::proxy_internal::ui_selection_clear;
        api.ui_symbol_editor_open = &ui_symbol_editor_open;
        api.ui_document_focus_item = &kua::proxy_internal::ui_document_focus_item;
        api.ui_document_focus_items = &kua::proxy_internal::ui_document_focus_items;
        api.ui_document_get_item_class = &kua::proxy_internal::ui_document_get_item_class;
        api.ui_action_get_count = &ui_action_get_count;
        api.ui_action_get_descriptor = &ui_action_get_descriptor;
        api.ui_document_get_item_bounds = &kua::proxy_internal::ui_document_get_item_bounds;
        api.ui_project_get_net_class_count = &kua::proxy_internal::ui_project_get_net_class_count;
        api.ui_project_get_net_class_name = &kua::proxy_internal::ui_project_get_net_class_name;
        api.ui_project_get_net_class_properties = &kua::proxy_internal::ui_project_get_net_class_properties;
        api.ui_symbol_editor_open_symbol = &ui_symbol_editor_open_symbol;
        api.ui_schematic_read_symbol = &kua::proxy_internal::ui_schematic_read_symbol;
        api.ui_document_get_builtin_field_value = &kua::proxy_internal::ui_document_get_builtin_field_value;
        return api;
    }();

    static const KUA_PreviewApi previews_api = [] {
        KUA_PreviewApi api{};
        api.ui_preview_create = &ui_preview_create;
        api.ui_preview_load_symbol = &ui_preview_load_symbol;
        api.ui_preview_load_schematic = &ui_preview_load_schematic;
        api.ui_preview_load_footprint = &ui_preview_load_footprint;
        api.ui_preview_load_pcb_layout = &ui_preview_load_pcb_layout;
        api.ui_preview_fit = &ui_preview_fit;
        api.ui_preview_refresh = &ui_preview_refresh;
        api.ui_preview_get_viewport = &ui_preview_get_viewport;
        api.ui_preview_set_viewport = &ui_preview_set_viewport;
        api.ui_preview_destroy = &ui_preview_destroy;
        return api;
    }();

    static const KUA_WindowsApi windows_api = [] {
        KUA_WindowsApi api{};
        api.ui_window_get_native_window = &ui_window_get_native_window;
        api.ui_window_get_handle = &ui_window_get_handle;
        api.ui_window_create = &ui_window_create;
        api.ui_window_destroy = &ui_window_destroy;
        api.ui_window_show = &kua::proxy_internal::ui_window_show;
        api.ui_window_get_children = &ui_window_get_children;
        api.ui_window_get_top_level_windows = &ui_window_get_top_level_windows;
        api.ui_window_observe = &ui_window_observe;
        api.ui_window_unobserve = &ui_window_unobserve;
        api.ui_text_ctrl_set_value = &kua::proxy_internal::ui_text_ctrl_set_value;
        api.ui_text_ctrl_get_value = &kua::proxy_internal::ui_text_ctrl_get_value;
        api.ui_check_box_set_value = &kua::proxy_internal::ui_check_box_set_value;
        api.ui_check_box_get_value = &kua::proxy_internal::ui_check_box_get_value;
        api.ui_choice_append = &kua::proxy_internal::ui_choice_append;
        api.ui_choice_clear = &kua::proxy_internal::ui_choice_clear;
        api.ui_choice_get_count = &kua::proxy_internal::ui_choice_get_count;
        api.ui_choice_set_selection = &kua::proxy_internal::ui_choice_set_selection;
        api.ui_choice_get_selection = &kua::proxy_internal::ui_choice_get_selection;
        api.ui_choice_get_string_selection = &kua::proxy_internal::ui_choice_get_string_selection;
        api.ui_window_enable = &kua::proxy_internal::ui_window_enable;
        api.ui_window_raise = &kua::proxy_internal::ui_window_raise;
        api.ui_window_set_focus = &kua::proxy_internal::ui_window_set_focus;
        api.ui_window_set_size = &kua::proxy_internal::ui_window_set_size;
        api.ui_window_get_size = &kua::proxy_internal::ui_window_get_size;
        api.ui_window_set_position = &kua::proxy_internal::ui_window_set_position;
        api.ui_window_get_position = &kua::proxy_internal::ui_window_get_position;
        api.ui_window_get_class_name = &kua::proxy_internal::ui_window_get_class_name;
        api.ui_window_set_text = &kua::proxy_internal::ui_window_set_text;
        api.ui_sizer_create = &ui_sizer_create;
        api.ui_sizer_add = &kua::proxy_internal::ui_sizer_add;
        api.ui_window_set_sizer = &kua::proxy_internal::ui_window_set_sizer;
        api.ui_window_layout = &kua::proxy_internal::ui_window_layout;
        api.ui_notebook_add_page = &ui_notebook_add_page;
        api.ui_notebook_insert_page = &ui_notebook_insert_page;
        api.ui_notebook_remove_page = &ui_notebook_remove_page;
        api.ui_notebook_get_page_count = &kua::proxy_internal::ui_notebook_get_page_count;
        api.ui_notebook_set_selection = &kua::proxy_internal::ui_notebook_set_selection;
        api.ui_notebook_get_page_text = &kua::proxy_internal::ui_notebook_get_page_text;
        api.ui_notebook_get_page = &ui_notebook_get_page;
        api.ui_notebook_get_selection = &kua::proxy_internal::ui_notebook_get_selection;
        api.ui_notebook_set_page_text = &kua::proxy_internal::ui_notebook_set_page_text;
        api.ui_notebook_delete_page = &ui_notebook_delete_page;
        api.ui_list_ctrl_append_column = &kua::proxy_internal::ui_list_ctrl_append_column;
        api.ui_list_ctrl_insert_item = &kua::proxy_internal::ui_list_ctrl_insert_item;
        api.ui_list_ctrl_set_item_text = &kua::proxy_internal::ui_list_ctrl_set_item_text;
        api.ui_list_ctrl_get_item_text = &kua::proxy_internal::ui_list_ctrl_get_item_text;
        api.ui_list_ctrl_delete_item = &kua::proxy_internal::ui_list_ctrl_delete_item;
        api.ui_list_ctrl_delete_all_items = &kua::proxy_internal::ui_list_ctrl_delete_all_items;
        api.ui_list_ctrl_get_item_count = &kua::proxy_internal::ui_list_ctrl_get_item_count;
        api.ui_list_ctrl_set_item_selected = &kua::proxy_internal::ui_list_ctrl_set_item_selected;
        api.ui_list_ctrl_get_selected_item = &kua::proxy_internal::ui_list_ctrl_get_selected_item;
        return api;
    }();

    static const KUA_MenusApi menus_api = [] {
        KUA_MenusApi api{};
        api.ui_menu_bar_get = &ui_menu_bar_get;
        api.ui_menu_create = &ui_menu_create;
        api.ui_menu_destroy = &ui_menu_destroy;
        api.ui_menu_append = &kua::proxy_internal::ui_menu_append;
        api.ui_menu_delete = &ui_menu_delete;
        api.ui_menu_bar_append = &ui_menu_bar_append;
        api.ui_menu_bar_remove = &ui_menu_bar_remove;
        api.ui_menu_bar_get_menu_count = &kua::proxy_internal::ui_menu_bar_get_menu_count;
        api.ui_menu_bar_get_menu = &ui_menu_bar_get_menu;
        api.ui_menu_bar_insert = &ui_menu_bar_insert;
        api.ui_menu_bar_replace = &ui_menu_bar_replace;
        api.ui_menu_bar_set_label = &kua::proxy_internal::ui_menu_bar_set_label;
        api.ui_menu_bar_get_label = &kua::proxy_internal::ui_menu_bar_get_label;
        api.ui_menu_get_item_count = &kua::proxy_internal::ui_menu_get_item_count;
        api.ui_menu_insert = &kua::proxy_internal::ui_menu_insert;
        api.ui_menu_append_separator = &kua::proxy_internal::ui_menu_append_separator;
        api.ui_menu_insert_separator = &kua::proxy_internal::ui_menu_insert_separator;
        api.ui_menu_enable = &kua::proxy_internal::ui_menu_enable;
        api.ui_menu_check = &kua::proxy_internal::ui_menu_check;
        api.ui_menu_is_enabled = &kua::proxy_internal::ui_menu_is_enabled;
        api.ui_menu_is_checked = &kua::proxy_internal::ui_menu_is_checked;
        api.ui_menu_set_label = &kua::proxy_internal::ui_menu_set_label;
        api.ui_menu_get_label = &kua::proxy_internal::ui_menu_get_label;
        api.ui_menu_get_item_details = &kua::proxy_internal::ui_menu_get_item_details;
        api.ui_menu_bind = &ui_menu_bind;
        api.ui_menu_unbind = &ui_menu_unbind;
        api.ui_menu_append_submenu = &ui_menu_append_submenu;
        api.ui_menu_insert_submenu = &ui_menu_insert_submenu;
        api.ui_menu_popup = &ui_menu_popup;
        return api;
    }();

    static const KUA_DockingApi docking_api = [] {
        KUA_DockingApi api{};
        api.ui_aui_get_manager = &ui_aui_get_manager;
        api.ui_aui_add_pane = &kua::proxy_internal::ui_aui_add_pane;
        api.ui_aui_detach_pane = &kua::proxy_internal::ui_aui_detach_pane;
        api.ui_aui_update = &kua::proxy_internal::ui_aui_update;
        api.ui_aui_get_pane_state = &kua::proxy_internal::ui_aui_get_pane_state;
        api.ui_aui_insert_pane = &kua::proxy_internal::ui_aui_insert_pane;
        api.ui_aui_pane_show = &kua::proxy_internal::ui_aui_pane_show;
        api.ui_aui_save_perspective = &kua::proxy_internal::ui_aui_save_perspective;
        api.ui_aui_load_perspective = &kua::proxy_internal::ui_aui_load_perspective;
        api.ui_aui_get_pane_count = &kua::proxy_internal::ui_aui_get_pane_count;
        api.ui_aui_get_pane_window = &ui_aui_get_pane_window;
        api.ui_aui_pane_get_details = &kua::proxy_internal::ui_aui_pane_get_details;
        api.ui_aui_pane_get_caption = &kua::proxy_internal::ui_aui_pane_get_caption;
        api.ui_aui_pane_set_caption = &kua::proxy_internal::ui_aui_pane_set_caption;
        api.ui_aui_pane_set_sizes = &kua::proxy_internal::ui_aui_pane_set_sizes;
        api.ui_aui_pane_set_floating_geometry = &kua::proxy_internal::ui_aui_pane_set_floating_geometry;
        api.ui_aui_pane_set_flags = &kua::proxy_internal::ui_aui_pane_set_flags;
        api.ui_aui_pane_apply_preset = &kua::proxy_internal::ui_aui_pane_apply_preset;
        api.ui_aui_pane_set_icon = &kua::proxy_internal::ui_aui_pane_set_icon;
        api.ui_aui_pane_clear_icon = &kua::proxy_internal::ui_aui_pane_clear_icon;
        api.ui_aui_save_pane_info = &kua::proxy_internal::ui_aui_save_pane_info;
        api.ui_aui_load_pane_info = &kua::proxy_internal::ui_aui_load_pane_info;
        api.ui_aui_maximize_pane = &kua::proxy_internal::ui_aui_maximize_pane;
        api.ui_aui_restore_pane = &kua::proxy_internal::ui_aui_restore_pane;
        api.ui_aui_restore_maximized_pane = &kua::proxy_internal::ui_aui_restore_maximized_pane;
        api.ui_aui_pane_set_dock_location = &kua::proxy_internal::ui_aui_pane_set_dock_location;
        return api;
    }();

    static const KUA_PropertiesApi properties_api = [] {
        KUA_PropertiesApi api{};
        api.ui_properties_get_panel = &ui_properties_get_panel;
        api.ui_properties_get_grid = &ui_properties_get_grid;
        api.ui_property_grid_append_string = &kua::proxy_internal::ui_property_grid_append_string;
        api.ui_property_grid_append_bool = &kua::proxy_internal::ui_property_grid_append_bool;
        api.ui_property_grid_append_int = &kua::proxy_internal::ui_property_grid_append_int;
        api.ui_property_grid_append_float = &kua::proxy_internal::ui_property_grid_append_float;
        api.ui_property_grid_set_string = &kua::proxy_internal::ui_property_grid_set_string;
        api.ui_property_grid_get_string = &kua::proxy_internal::ui_property_grid_get_string;
        api.ui_property_grid_delete = &kua::proxy_internal::ui_property_grid_delete;
        api.ui_property_grid_set_bool = &kua::proxy_internal::ui_property_grid_set_bool;
        api.ui_property_grid_get_bool = &kua::proxy_internal::ui_property_grid_get_bool;
        api.ui_property_grid_set_int = &kua::proxy_internal::ui_property_grid_set_int;
        api.ui_property_grid_get_int = &kua::proxy_internal::ui_property_grid_get_int;
        api.ui_property_grid_set_float = &kua::proxy_internal::ui_property_grid_set_float;
        api.ui_property_grid_get_float = &kua::proxy_internal::ui_property_grid_get_float;
        api.ui_property_grid_set_label = &kua::proxy_internal::ui_property_grid_set_label;
        api.ui_property_grid_get_label = &kua::proxy_internal::ui_property_grid_get_label;
        api.ui_property_grid_set_help = &kua::proxy_internal::ui_property_grid_set_help;
        api.ui_property_grid_get_help = &kua::proxy_internal::ui_property_grid_get_help;
        api.ui_property_grid_set_attribute_string = &kua::proxy_internal::ui_property_grid_set_attribute_string;
        api.ui_property_grid_get_attribute_string = &kua::proxy_internal::ui_property_grid_get_attribute_string;
        api.ui_property_grid_set_attribute_bool = &kua::proxy_internal::ui_property_grid_set_attribute_bool;
        api.ui_property_grid_get_attribute_bool = &kua::proxy_internal::ui_property_grid_get_attribute_bool;
        api.ui_property_grid_set_attribute_int = &kua::proxy_internal::ui_property_grid_set_attribute_int;
        api.ui_property_grid_get_attribute_int = &kua::proxy_internal::ui_property_grid_get_attribute_int;
        api.ui_property_grid_set_attribute_float = &kua::proxy_internal::ui_property_grid_set_attribute_float;
        api.ui_property_grid_get_attribute_float = &kua::proxy_internal::ui_property_grid_get_attribute_float;
        api.ui_property_grid_clear_attribute = &kua::proxy_internal::ui_property_grid_clear_attribute;
        api.ui_property_grid_append_category = &kua::proxy_internal::ui_property_grid_append_category;
        api.ui_property_grid_append_string_in_category =
            &kua::proxy_internal::ui_property_grid_append_string_in_category;
        api.ui_property_grid_append_bool_in_category = &kua::proxy_internal::ui_property_grid_append_bool_in_category;
        api.ui_property_grid_append_int_in_category = &kua::proxy_internal::ui_property_grid_append_int_in_category;
        api.ui_property_grid_append_float_in_category = &kua::proxy_internal::ui_property_grid_append_float_in_category;
        api.ui_property_grid_insert_string_before = &kua::proxy_internal::ui_property_grid_insert_string_before;
        api.ui_property_grid_insert_bool_before = &kua::proxy_internal::ui_property_grid_insert_bool_before;
        api.ui_property_grid_insert_int_before = &kua::proxy_internal::ui_property_grid_insert_int_before;
        api.ui_property_grid_insert_float_before = &kua::proxy_internal::ui_property_grid_insert_float_before;
        api.ui_property_grid_get_property_index = &kua::proxy_internal::ui_property_grid_get_property_index;
        api.ui_property_grid_bind_event = &ui_property_grid_bind_event;
        api.ui_property_grid_unbind_event = &ui_property_grid_unbind_event;
        api.ui_property_grid_bind_changing_event = &ui_property_grid_bind_changing_event;
        api.ui_property_grid_set_read_only = &kua::proxy_internal::ui_property_grid_set_read_only;
        return api;
    }();

    static const KUA_GraphicsApi graphics_api = [] {
        KUA_GraphicsApi api{};
        api.overlay_create = &overlay_create;
        api.overlay_destroy = &overlay_destroy;
        api.overlay_clear = &kua::proxy_internal::overlay_clear;
        api.overlay_set_style = &kua::proxy_internal::overlay_set_style;
        api.overlay_line = &kua::proxy_internal::overlay_line;
        api.overlay_circle = &kua::proxy_internal::overlay_circle;
        api.overlay_rectangle = &kua::proxy_internal::overlay_rectangle;
        api.ui_view_to_world = &kua::proxy_internal::ui_view_to_world;
        api.ui_view_to_screen = &kua::proxy_internal::ui_view_to_screen;
        api.ui_view_get_scale = &kua::proxy_internal::ui_view_get_scale;
        api.ui_view_get_center = &kua::proxy_internal::ui_view_get_center;
        api.ui_view_get_screen_pixel_size = &kua::proxy_internal::ui_view_get_screen_pixel_size;
        api.ui_view_get_viewport = &kua::proxy_internal::ui_view_get_viewport;
        api.ui_view_refresh = &kua::proxy_internal::ui_view_refresh;
        api.overlay_segment = &kua::proxy_internal::overlay_segment;
        api.overlay_arc = &kua::proxy_internal::overlay_arc;
        api.overlay_polygon = &kua::proxy_internal::overlay_polygon;
        api.overlay_polyline = &kua::proxy_internal::overlay_polyline;
        api.overlay_bitmap_text = &kua::proxy_internal::overlay_bitmap_text;
        api.ui_view_set_layer_visible = &kua::proxy_internal::ui_view_set_layer_visible;
        api.ui_view_set_layer_display_only = &kua::proxy_internal::ui_view_set_layer_display_only;
        api.ui_view_set_scale = &kua::proxy_internal::ui_view_set_scale;
        api.ui_view_set_center = &kua::proxy_internal::ui_view_set_center;
        api.ui_view_fit_bounds = &kua::proxy_internal::ui_view_fit_bounds;
        api.ui_canvas_input_subscribe = &ui_canvas_input_subscribe;
        api.ui_canvas_input_unsubscribe = &ui_canvas_input_unsubscribe;
        api.ui_canvas_query_unique_item_candidate = &kua::proxy_internal::ui_canvas_query_unique_item_candidate;
        return api;
    }();

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.host_build_tag = kHostBuildTag;
    host.editor_kind = kEditorKind;
    host.core = &core_api;
    host.dispatch = &dispatch_api;
    host.editor = &editor_api;
    host.windows = &windows_api;
    host.menus = &menus_api;
    host.docking = &docking_api;
    host.properties = &properties_api;
    host.graphics = &graphics_api;
    host.previews = &previews_api;
    return host;
}

} // namespace

namespace kua::proxy_internal
{
KUA_HostApi make_host_api() { return make_host_api_internal(); }

const KUA_SchematicUiV1* schematic_ui() noexcept
{
    if (kEditorKind != KUA_EDITOR_SCHEMATIC || !schematic_bridge())
        return nullptr;
    static const KUA_SchematicUiV1 ui{
        [](uint64_t frame, char* uuid, uint32_t capacity) -> uint64_t {
            EditorFrameAccess access{};
            if (!uuid || capacity < 37 || !resolve_editor_frame_access(frame, &access))
                return 0;
            auto* book = static_cast<wxWindow*>(schematic_bridge()->properties(access.frame, uuid, capacity));
            return book ? register_ui_window(book, access.frame) : 0;
        },
        [](uint64_t frame, int32_t manager, int32_t* anchor) -> uint64_t {
            EditorFrameAccess access{};
            if (!anchor || (manager != 0 && manager != 1) || !resolve_editor_frame_access(frame, &access))
                return 0;
            auto* bar = static_cast<wxWindow*>(schematic_bridge()->preferences(access.frame, manager, anchor));
            return bar ? register_ui_window(bar, access.frame) : 0;
        }};
    return &ui;
}

const KUA_SchematicToolsV1* schematic_tools() noexcept
{
    if (kEditorKind != KUA_EDITOR_SCHEMATIC || !schematic_bridge())
        return nullptr;
    static const KUA_SchematicToolsV1 tools{
        [](uint64_t frame, const char* document, const char* sheet, const char* lib, const char* name,
           const char* file) -> int32_t {
            EditorFrameAccess access{};
            if (!resolve_editor_frame_access(frame, &access) || !valid_preview_identifier(document) ||
                !valid_preview_path(sheet) || !valid_preview_identifier(lib) || !valid_preview_identifier(name) ||
                !valid_preview_path(file))
                return 0;
            return schematic_bridge()->place(access.frame, document, sheet, lib, name, file);
        },
        [](uint64_t frame, const char* document, const char* sheet, double x, double y) -> int32_t {
            EditorFrameAccess access{};
            if (!resolve_editor_frame_access(frame, &access) || !valid_preview_identifier(document) ||
                !valid_preview_path(sheet))
                return -1;
            return schematic_bridge()->pick(access.frame, document, sheet, x, y);
        },
        [](uint64_t player, const char* lib, const char* name, const char* file, int32_t operation) -> int32_t {
            if (!on_gui_thread() || !valid_preview_identifier(lib) || !valid_preview_identifier(name) ||
                !valid_preview_path(file))
                return 0;
            auto* window = find_ui_window(player);
            if (!window || !g_symbol_editor_frames.count(window))
                return 0;
            return schematic_bridge()->symbol(window, lib, name, file, operation);
        }};
    return &tools;
}

uint32_t current_editor_kind() { return kEditorKind; }

void disable_gui_callbacks_for_shutdown()
{
    g_gui_callbacks_enabled.store(false, std::memory_order_release);

    std::unordered_set<uint64_t> editor_frames;

    for (const auto& [token, observer] : g_selection_observers) {
        (void)token;
        editor_frames.insert(observer.editor_frame_handle);
    }

    g_selection_observers.clear();
    g_canvas_input_subscriptions.clear();
    g_canvas_input_window_bindings.clear();

    // Explicitly release native preview state while the original KIFACE modules
    // are still loaded. The bridge only destroys its wx child and model/view
    // ownership; it does not call back into KUA extension code.
    // wxWindow::Destroy may synchronously invalidate this and other handles.
    while (!g_previews.empty()) {
        const PreviewEntry preview = g_previews.begin()->second;
        g_previews.erase(g_previews.begin());
        if (preview.bridge && preview.bridge->destroy && preview.state && preview.window &&
            !preview.window->IsBeingDeleted())
            preview.bridge->destroy(preview.state);
    }

    for (uint64_t editor_frame_handle : editor_frames)
        kua::proxy_internal::release_native_selection_observer(editor_frame_handle);
}

void destroy_all_overlays_for_shutdown() { destroy_all_overlays(); }

bool smoke_logging_enabled() { return std::getenv("KUA_SMOKE_LOG") != nullptr; }

void log_runtime_message(int level, const char* message) { log_message(level, message); }

void notify_editor_window_created(wxWindow* window, int class_id, PGM_BASE* program, KIWAY* kiway)
{
    if (window && is_primary_editor_frame(class_id)) {
        window->Bind(wxEVT_CLOSE_WINDOW, [window](wxCloseEvent& event) {
            // Stop polling before KiCad can begin document teardown, but retain
            // public tokens while the close decision is still pending.
            // If KiCad vetoes the close, resume the same observers after event
            // dispatch; if it accepts the close, wxEVT_DESTROY revokes the tokens.
            const bool had_selection_observers = pause_selection_observers_for_frame(window);
            clear_canvas_input_subscriptions_for_frame(window);
            destroy_overlays_for_frame(window);

            // A nested wxYieldIfNeeded() can dispatch both CallAfter turns
            // before an accepted Destroy() becomes visible. Delay the decision
            // until the close/veto path has settled without targeting the frame.
            if (had_selection_observers)
                schedule_selection_observer_resume(window);
            event.Skip();
        });
        KUA_EditorContext context{};

        context.editor_kind = kEditorKind;

        // The class ID filter above guarantees this is an EDA_DRAW_FRAME.
        // These accessors are inline/virtual in the exact KiCad headers.
        auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(window);
        auto* canvas = draw_frame->GetCanvas();

        g_editor_frames[window] = {canvas, canvas ? canvas->GetView() : nullptr, program, kiway};
        context.editor_window = register_ui_window(window, window);
        if (context.editor_window == 0)
            return;
        // EDA_BASE_FRAME creates its initial menu bar with CallAfter().
        // Queue extensions after that setup, while guarding the borrowed frame
        // against destruction before the callback runs.
        wxWeakRef<wxWindow> weak_window(window);
        window->CallAfter([weak_window, context]() {
            wxWindow* live_window = weak_window.get();
            if (!live_window || live_window->IsBeingDeleted() ||
                !g_gui_callbacks_enabled.load(std::memory_order_acquire))
                return;

            const auto frame_state = g_editor_frames.find(live_window);
            if (frame_state == g_editor_frames.end())
                return;

            notify_extensions_window_created(context);
        });
        return;
    }

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
    if (window && class_id == FRAME_SCH_SYMBOL_EDITOR) {
        // The Symbol Editor is a KIWAY_PLAYER, not an EDA_DRAW_FRAME. Register only its
        // wxWindow root and intentionally leave canvas/view null; primary document/GAL
        // accessors continue to require g_editor_frames.
        if (g_symbol_editor_root_handles.find(window) != g_symbol_editor_root_handles.end())
            return;

        g_symbol_editor_frames.insert(window);
        const uint64_t root_handle = register_ui_window(window, window);
        if (!root_handle) {
            g_symbol_editor_frames.erase(window);
            return;
        }
        g_symbol_editor_root_handles[window] = root_handle;

        KUA_EditorContext context{};
        context.editor_kind = KUA_EDITOR_SYMBOL_EDITOR;
        context.editor_window = root_handle;

        wxWeakRef<wxWindow> weak_window(window);
        window->CallAfter([weak_window, context]() {
            wxWindow* live_window = weak_window.get();
            if (!live_window || live_window->IsBeingDeleted() ||
                !g_gui_callbacks_enabled.load(std::memory_order_acquire) ||
                g_symbol_editor_frames.find(live_window) == g_symbol_editor_frames.end() ||
                g_symbol_editor_root_handles.find(live_window) == g_symbol_editor_root_handles.end())
                return;

            notify_extensions_window_created(context);
        });
    }
#endif
}

bool gui_thread_callbacks_enabled() { return on_gui_thread(); }

bool resolve_overlay_access(uint64_t handle, void** overlay, void** canvas)
{
    if (!overlay || !canvas || !on_gui_thread())
        return false;

    const auto it = g_overlays.find(handle);
    if (it == g_overlays.end() || !it->second)
        return false;

    OverlayState& state = *it->second;
    if (!state.frame || !state.canvas || !state.view || !state.overlay)
        return false;

    const auto frame_it = g_editor_frames.find(state.frame);
    if (frame_it == g_editor_frames.end() || frame_it->second.canvas != state.canvas ||
        frame_it->second.view != state.view)
        return false;

    *overlay = state.overlay.get();
    *canvas = state.canvas;
    return true;
}

void* resolve_property_grid_handle(uint64_t grid_handle)
{
    if (!on_gui_thread())
        return nullptr;

    UiHandleEntry* entry = find_ui_handle(grid_handle, UiHandleKind::PropertyGrid);
    return entry ? entry->pointer : nullptr;
}

wxMenu* resolve_menu_handle(uint64_t menu_handle)
{
    if (!on_gui_thread())
        return nullptr;

    UiHandleEntry* entry = find_ui_handle(menu_handle, UiHandleKind::Menu);
    return entry ? static_cast<wxMenu*>(entry->pointer) : nullptr;
}

wxMenuBar* resolve_menu_bar_handle(uint64_t menu_bar_handle)
{
    if (!on_gui_thread())
        return nullptr;

    UiHandleEntry* entry = find_ui_handle(menu_bar_handle, UiHandleKind::MenuBar);
    return entry ? static_cast<wxMenuBar*>(entry->pointer) : nullptr;
}

void* resolve_window_access(uint64_t window_handle)
{
    if (!on_gui_thread())
        return nullptr;

    return find_ui_window(window_handle);
}

bool resolve_aui_manager_access(uint64_t manager_handle, void** manager)
{
    if (!manager || !on_gui_thread())
        return false;

    UiHandleEntry* entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    auto* native_manager = entry ? static_cast<wxAuiManager*>(entry->pointer) : nullptr;
    auto* managed_window = entry ? static_cast<wxWindow*>(entry->owner_window) : nullptr;
    auto* editor_frame = entry ? static_cast<wxWindow*>(entry->frame) : nullptr;
    if (!native_manager || !managed_window || !editor_frame || native_manager->GetManagedWindow() != managed_window ||
        !window_belongs_to_editor(managed_window, editor_frame))
        return false;

    *manager = native_manager;
    return true;
}

int32_t resolve_aui_window_access(uint64_t manager_handle, uint64_t window_handle, void** manager, void** window)
{
    if (!manager || !window)
        return -1;

    void* native_manager = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &native_manager))
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    auto* native_window = window_entry ? static_cast<wxWindow*>(window_entry->pointer) : nullptr;
    if (!manager_entry || !window_entry || !native_window || manager_entry->frame != window_entry->frame)
        return -1;

    *manager = native_manager;
    *window = native_window;
    return 1;
}

int32_t resolve_aui_window_pair_access(uint64_t manager_handle, uint64_t window_handle,
                                       uint64_t reference_window_handle, void** manager, void** window,
                                       void** reference_window)
{
    if (!manager || !window || !reference_window)
        return -1;

    void* native_manager = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &native_manager))
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    UiHandleEntry* reference_entry = find_ui_handle(reference_window_handle, UiHandleKind::Window);
    auto* managed_window = manager_entry ? static_cast<wxWindow*>(manager_entry->owner_window) : nullptr;
    auto* native_window = window_entry ? static_cast<wxWindow*>(window_entry->pointer) : nullptr;
    auto* native_reference = reference_entry ? static_cast<wxWindow*>(reference_entry->pointer) : nullptr;

    if (!manager_entry || !window_entry || !reference_entry || !managed_window || !native_window || !native_reference ||
        manager_entry->frame != window_entry->frame || manager_entry->frame != reference_entry->frame ||
        native_window == native_reference || !window_belongs_to_editor(native_window, managed_window) ||
        !window_belongs_to_editor(native_reference, managed_window))
        return -1;

    *manager = native_manager;
    *window = native_window;
    *reference_window = native_reference;
    return 1;
}

int32_t resolve_aui_pane_access(uint64_t manager_handle, uint64_t window_handle, void** manager, void** pane)
{
    if (!manager || !pane)
        return -1;

    void* native_manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &native_manager_pointer))
        return -1;

    UiHandleEntry* manager_entry = find_ui_handle(manager_handle, UiHandleKind::AuiManager);
    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    auto* window = window_entry ? static_cast<wxWindow*>(window_entry->pointer) : nullptr;
    if (!manager_entry || !window_entry || !window || manager_entry->frame != window_entry->frame)
        return -1;

    auto* native_manager = static_cast<wxAuiManager*>(native_manager_pointer);
    wxAuiPaneInfo& native_pane = native_manager->GetPane(window);
    if (!native_pane.IsOk())
        return 0;

    *manager = native_manager;
    *pane = &native_pane;
    return 1;
}

int32_t resolve_sizer_add_access(uint64_t sizer_handle, uint64_t child_handle, SizerAddAccess* access)
{
    if (!access || !on_gui_thread())
        return -1;

    UiHandleEntry* sizer_entry = find_ui_handle(sizer_handle, UiHandleKind::Sizer);
    const auto child_it = g_ui_handles.find(child_handle);
    if (!sizer_entry || !sizer_entry->pointer || child_it == g_ui_handles.end() || !child_it->second.pointer)
        return -1;

    SizerChildKind child_kind{};
    if (child_it->second.kind == UiHandleKind::Window)
        child_kind = SizerChildKind::Window;
    else if (child_it->second.kind == UiHandleKind::Sizer)
        child_kind = SizerChildKind::Sizer;
    else
        return -1;

    const UiHandleEntry& child_entry = child_it->second;
    *access = {static_cast<wxSizer*>(sizer_entry->pointer),
               child_kind == SizerChildKind::Window ? static_cast<wxWindow*>(child_entry.pointer) : nullptr,
               child_kind == SizerChildKind::Sizer ? static_cast<wxSizer*>(child_entry.pointer) : nullptr,
               static_cast<wxWindow*>(sizer_entry->owner_window),
               sizer_entry->frame,
               static_cast<wxWindow*>(child_entry.owner_window),
               static_cast<wxSizer*>(child_entry.parent_sizer),
               child_kind};
    return 1;
}

int32_t resolve_sizer_window_access(uint64_t window_handle, uint64_t sizer_handle, SizerWindowAccess* access)
{
    if (!access || !on_gui_thread())
        return -1;

    UiHandleEntry* window_entry = find_ui_handle(window_handle, UiHandleKind::Window);
    UiHandleEntry* sizer_entry = find_ui_handle(sizer_handle, UiHandleKind::Sizer);
    if (!window_entry || !window_entry->pointer || !sizer_entry || !sizer_entry->pointer)
        return -1;

    *access = {static_cast<wxWindow*>(window_entry->pointer), static_cast<wxSizer*>(sizer_entry->pointer),
               window_entry->frame, static_cast<wxWindow*>(sizer_entry->owner_window),
               static_cast<wxSizer*>(sizer_entry->parent_sizer)};
    return 1;
}

bool window_belongs_to_editor_access(wxWindow* window, wxWindow* editor_frame)
{
    return window && editor_frame && window_belongs_to_editor(window, editor_frame);
}

void record_sizer_parent(uint64_t child_handle, wxSizer* parent_sizer)
{
    if (!on_gui_thread() || !parent_sizer)
        return;

    UiHandleEntry* child_entry = find_ui_handle(child_handle, UiHandleKind::Sizer);
    if (child_entry)
        child_entry->parent_sizer = parent_sizer;
}

void set_sizer_tree_owner(wxSizer* sizer, wxWindow* owner_window, void* frame)
{
    if (!on_gui_thread() || !sizer || !owner_window)
        return;

    set_sizer_owner_recursive(sizer, owner_window, frame);
}

void forget_sizer_tree_handles(wxSizer* sizer)
{
    if (on_gui_thread() && sizer)
        forget_ui_sizer_tree_handles(sizer);
}

bool resolve_editor_frame_access(uint64_t editor_frame_handle, EditorFrameAccess* access)
{
    if (!access || !on_gui_thread())
        return false;

    UiHandleEntry* entry = find_ui_handle(editor_frame_handle, UiHandleKind::Window);
    auto* frame = entry ? static_cast<wxWindow*>(entry->pointer) : nullptr;
    if (!frame || entry->frame != frame || entry->owner_window != frame)
        return false;

    const auto frame_state = g_editor_frames.find(frame);
    if (frame_state == g_editor_frames.end())
        return false;

    // Document and selection APIs need a live editor frame, but not a GAL
    // context. View APIs validate the borrowed canvas/view pair separately.
    *access = {frame, frame_state->second.canvas, frame_state->second.view, frame_state->second.kiway};
    return true;
}

} // namespace kua::proxy_internal

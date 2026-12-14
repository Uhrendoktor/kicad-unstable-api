#include "real_smoke_test_support.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <thread>
#include <vector>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/event.h>
#include <wx/eventfilter.h>
#include <wx/log.h>
#include <wx/timer.h>
#include <wx/uiaction.h>
#include <wx/settings.h>
#include <wx/utils.h>
#include <wx/window.h>
#if defined(__WXGTK__)
#include <gtk/gtk.h>
#endif
#include <dialog_shim.h>
#include <footprint.h>
#include <sch_edit_frame.h>
#include <sch_symbol.h>
#include <view/view.h>
#endif

namespace kua::smoke
{
#if defined(KUA_SMOKE_WITH_WX)
namespace
{
class ModalCloseTimer;

struct ModalState
{
    const KUA_HostApi* host{};
    uint64_t frame{};
    uint32_t editor{};
    const char* expected_class{};
    uint64_t dialog{};
    uint64_t notebook{};
    uint64_t page{};
    wxWeakRef<wxWindow> dialog_window;
    wxWeakRef<wxWindow> editor_frame_window;
    std::set<wxWindow*> initial_windows;
    bool seen{};
    bool top_level{};
    bool destroyed{};
    bool watchdog{};
    int32_t before{-1};
    int32_t add{-1};
    int32_t after{-1};
    int32_t page_selection{-1};
    int32_t restored{-1};
    bool label{};
    ModalCloseTimer* close_timer{};
    bool close_timer_started{};
    bool close_quasi_modal_observed{};
    bool close_end_dialog_shim_called{};
    bool close_timer_poll_logged{};
    uint32_t close_timer_attempts{};
};

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool notebook_matches(ModalState& s, uint64_t notebook)
{
    const int32_t count = s.host->ui_notebook_get_page_count(notebook);
    bool general = false, pin_functions = false, pin_map = false, clearances = false, pad_connections = false;
    char labels[640]{};
    size_t used = 0;
    for (int32_t i = 0; i < std::max<int32_t>(0, count); ++i) {
        char label[256]{};
        const int32_t read =
            s.host->ui_notebook_get_page_text(notebook, static_cast<uint32_t>(i), label, sizeof(label));
        if (read <= 0)
            continue;
        const int written = std::snprintf(labels + used, sizeof(labels) - used, "%s%d:%s", used ? ";" : "", i, label);
        if (written > 0)
            used = std::min(sizeof(labels) - 1, used + static_cast<size_t>(written));
        const std::string value = lower(label);
        general |= value == "general";
        pin_functions |= value == "pin functions";
        pin_map |= value == "pin map";
        clearances |= value.find("clearance") != std::string::npos;
        pad_connections |= value.find("pad connections") != std::string::npos;
    }

    const bool match = count >= 2 && (s.editor == KUA_EDITOR_SCHEMATIC ? general && pin_functions && pin_map
                                                                       : general && clearances && pad_connections);
    char details[896]{};
    std::snprintf(details, sizeof(details),
                  "notebook=%llu|page_count=%d|general=%d|pin_functions=%d|pin_map=%d|"
                  "clearance=%d|pad_connections=%d|match=%d|labels=%s",
                  static_cast<unsigned long long>(notebook), count, general ? 1 : 0, pin_functions ? 1 : 0,
                  pin_map ? 1 : 0, clearances ? 1 : 0, pad_connections ? 1 : 0, match ? 1 : 0, labels);
    record("modal-properties-notebook-probe", s.editor, details);
    return match;
}

uint64_t find_notebook(ModalState& s, uint64_t parent, unsigned depth, std::set<uint64_t>& visited)
{
    if (!parent || depth > 16 || !visited.insert(parent).second)
        return 0;
    char class_name[128]{};
    if (s.host->ui_window_get_class_name(parent, class_name, sizeof(class_name)) > 0 &&
        std::strstr(class_name, "wxNotebook") && notebook_matches(s, parent))
        return parent;
    uint64_t children[128]{};
    const int32_t count = s.host->ui_window_get_children(parent, children, 128);
    if (depth <= 2) {
        char details[160]{};
        std::snprintf(details, sizeof(details), "parent=%llu|depth=%u|child_count=%d|class=%s",
                      static_cast<unsigned long long>(parent), depth, count, class_name[0] ? class_name : "unknown");
        record("modal-properties-child-probe", s.editor, details);
    }
    for (int32_t i = 0; i < std::min<int32_t>(count, 128); ++i)
        if (const uint64_t found = find_notebook(s, children[i], depth + 1, visited))
            return found;
    return 0;
}

wxWeakRef<wxWindow> weak_dialog_for_handle(ModalState& s)
{
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
        wxWindow* window = node->GetData();
        if (window && s.host->ui_window_get_handle(window) == s.dialog)
            return wxWeakRef<wxWindow>(window);
    }
    return {};
}

class ModalCloseTimer final : public wxTimer
{
  public:
    explicit ModalCloseTimer(ModalState& state) : m_state(state) {}

    bool StartForDialog(wxWindow* dialog)
    {
        if (!dialog)
            return false;

        m_dialog = dialog;
        const bool started = Start(10, wxTIMER_CONTINUOUS);
        m_state.close_timer_started = started;
        record("modal-properties-close-timer", m_state.editor,
               started ? "started=1|dialog_available=1" : "started=0|dialog_available=1");
        return started;
    }

    void Notify() override
    {
        ++m_state.close_timer_attempts;
        wxWindow* dialog = m_dialog.get();
        if (!dialog) {
            record("modal-properties-close-poll", m_state.editor, "dialog_available=0");
            Stop();
            return;
        }

        auto* shim = dynamic_cast<DIALOG_SHIM*>(dialog);
        if (!shim) {
            record("modal-properties-close-poll", m_state.editor, "dialog_available=1|dialog_shim=0");
            Stop();
            return;
        }

        if (!shim->IsQuasiModal()) {
            if (!m_state.close_timer_poll_logged) {
                char details[128]{};
                std::snprintf(details, sizeof(details), "dialog_shim=1|quasi_modal=0|attempt=%u",
                              m_state.close_timer_attempts);
                record("modal-properties-close-poll", m_state.editor, details);
                m_state.close_timer_poll_logged = true;
            }
            return;
        }

        m_state.close_quasi_modal_observed = true;
        char details[128]{};
        std::snprintf(details, sizeof(details), "dialog_shim=1|quasi_modal=1|attempt=%u", m_state.close_timer_attempts);
        record("modal-properties-close-ready", m_state.editor, details);

        shim->EndDialogShim(wxID_CANCEL);
        m_state.close_end_dialog_shim_called = true;
        record("modal-properties-close-issued", m_state.editor, "method=EndDialogShim|return_code=wxID_CANCEL");
        Stop();
    }

  private:
    ModalState& m_state;
    wxWeakRef<wxWindow> m_dialog;
};

void close_dialog_later(ModalState& s)
{
    wxWindow* dialog = s.dialog_window.get();
    if (!s.close_timer || !dialog) {
        record("modal-properties-close-timer", s.editor, "started=0|timer_available=0");
        return;
    }

    s.close_timer->StartForDialog(dialog);
}

void on_modal_window(uint64_t window, uint32_t kind, void* data)
{
    auto* s = static_cast<ModalState*>(data);
    if (!s || !window)
        return;
    char class_name[128]{};
    if (s->host->ui_window_get_class_name(window, class_name, sizeof(class_name)) <= 0)
        return;

    char event_details[320]{};
    std::snprintf(event_details, sizeof(event_details), "kind=%u|class=%s|expected_class=%s|window=%llu", kind,
                  class_name, s->expected_class ? s->expected_class : "", static_cast<unsigned long long>(window));
    record("modal-properties-window-event", s->editor, event_details);

    if (kind == KUA_UI_WINDOW_DESTROYING) {
        // wx emits DESTROY from the base wxWindow destructor, after the
        // derived DIALOG_SHIM class metadata has disappeared. The opaque
        // handle captured at SHOWN is the stable identity for this lifecycle.
        if (window == s->dialog)
            s->destroyed = true;
        return;
    }
    if (kind != KUA_UI_WINDOW_SHOWN || s->seen || std::strcmp(class_name, s->expected_class) != 0)
        return;

    // wxClassInfo identifies only wxDialog for DIALOG_SHIM subclasses. Require
    // the editor-specific built-in notebook signature before accepting a
    // candidate; other dialogs can be shown by unrelated smoke operations.
    std::set<uint64_t> visited;
    const uint64_t candidate_notebook = find_notebook(*s, window, 0, visited);
    char candidate_details[192]{};
    std::snprintf(candidate_details, sizeof(candidate_details), "window=%llu|notebook_match=%d",
                  static_cast<unsigned long long>(window), candidate_notebook ? 1 : 0);
    record("modal-properties-dialog-candidate", s->editor, candidate_details);
    if (!candidate_notebook)
        return;

    // SHOWN handles are persistent; DESTROYING handles are callback-scoped.
    s->seen = true;
    s->dialog = window;
    s->notebook = candidate_notebook;
    uint64_t top[128]{};
    const int32_t count = s->host->ui_window_get_top_level_windows(s->frame, top, 128);
    for (int32_t i = 0; i < std::min<int32_t>(count, 128); ++i)
        if (top[i] == window)
            s->top_level = true;

    s->dialog_window = weak_dialog_for_handle(*s);
    if (s->notebook) {
        s->before = s->host->ui_notebook_get_page_count(s->notebook);
        const int32_t old_selection = s->host->ui_notebook_get_selection(s->notebook);
        s->page = s->host->ui_window_create(s->notebook, KUA_UI_WINDOW_PANEL, -1, "KUA Modal Properties Smoke", 0);
        s->add = s->page ? s->host->ui_notebook_add_page(s->notebook, s->page, "KUA Extension", 1) : -1;
        s->after = s->host->ui_notebook_get_page_count(s->notebook);
        s->page_selection = s->host->ui_notebook_get_selection(s->notebook);
        if (s->add > 0 && s->after == s->before + 1) {
            char label[128]{};
            s->label = s->host->ui_notebook_get_page_text(s->notebook, static_cast<uint32_t>(s->before), label,
                                                          sizeof(label)) > 0 &&
                       std::strcmp(label, "KUA Extension") == 0;
        }
        if (old_selection >= 0) {
            const int32_t set = s->host->ui_notebook_set_selection(s->notebook, old_selection);
            s->restored = set > 0 && s->host->ui_notebook_get_selection(s->notebook) == old_selection ? 1 : -1;
        }
    }
    // DIALOG_SHIM's close handler ends the real quasi-modal loop.
    close_dialog_later(*s);
}

class ModalWatchdog final : public wxTimer
{
  public:
    explicit ModalWatchdog(ModalState& state) : m_state(state) {}
    void Notify() override
    {
        m_state.watchdog = true;
        if (wxWindow* dialog = m_state.dialog_window.get()) {
            wxDialog* native_dialog = wxDynamicCast(dialog, wxDialog);
            char details[192]{};
            std::snprintf(details, sizeof(details), "shown=%d|modal=%d|id=%d", dialog->IsShown() ? 1 : 0,
                          native_dialog && native_dialog->IsModal() ? 1 : 0, dialog->GetId());
            const bool close_accepted = dialog->Close(true);
            const size_t used = std::strlen(details);
            std::snprintf(details + used, sizeof(details) - used, "|close_accepted=%d", close_accepted ? 1 : 0);
            record("modal-properties-watchdog-close", m_state.editor, details);
            return;
        }
        wxWindow* editor_frame = m_state.editor_frame_window.get();
        for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
            wxWindow* window = node->GetData();
            if (!window || m_state.initial_windows.count(window) || !wxDynamicCast(window, wxDialog))
                continue;

            const wxClassInfo* class_info = window->GetClassInfo();
            const wxString class_text = class_info ? wxString(class_info->GetClassName()) : wxString("wxDialog");
            const wxScopedCharBuffer class_utf8 = class_text.utf8_str();
            const wxString label_text = window->GetLabel();
            const wxScopedCharBuffer label_utf8 = label_text.utf8_str();
            wxWindow* parent = window->GetParent();
            const wxClassInfo* parent_info = parent ? parent->GetClassInfo() : nullptr;
            const wxString parent_text = parent_info ? wxString(parent_info->GetClassName()) : wxString("none");
            const wxScopedCharBuffer parent_utf8 = parent_text.utf8_str();

            bool belongs_to_editor = false;
            for (wxWindow* ancestor = window; ancestor; ancestor = ancestor->GetParent()) {
                if (ancestor == editor_frame) {
                    belongs_to_editor = true;
                    break;
                }
            }

            const uint64_t handle = m_state.host->ui_window_get_handle(window);
            char handle_class[128] = "not-registered";
            if (handle)
                m_state.host->ui_window_get_class_name(handle, handle_class, sizeof(handle_class));

            int32_t matching_notebook_pages = -1;
            if (handle) {
                std::set<uint64_t> visited;
                const uint64_t notebook = find_notebook(m_state, handle, 0, visited);
                if (notebook)
                    matching_notebook_pages = m_state.host->ui_notebook_get_page_count(notebook);
            }

            char details[768]{};
            std::snprintf(details, sizeof(details),
                          "class=%s|label=%s|id=%d|shown=%d|parent_class=%s|parent_id=%d|"
                          "belongs_to_editor=%d|handle=%llu|handle_class=%s|notebook_pages=%d|expected_class=%s",
                          class_utf8.data() ? class_utf8.data() : "unknown", label_utf8.data() ? label_utf8.data() : "",
                          window->GetId(), window->IsShown() ? 1 : 0, parent_utf8.data() ? parent_utf8.data() : "none",
                          parent ? parent->GetId() : -1, belongs_to_editor ? 1 : 0,
                          static_cast<unsigned long long>(handle), handle_class, matching_notebook_pages,
                          m_state.expected_class ? m_state.expected_class : "");
            record("modal-properties-watchdog-dialog", m_state.editor, details);
            window->Close(true);
            return;
        }
    }

  private:
    ModalState& m_state;
};

struct DoubleClickProbe
{
    int32_t first_click_selection_count{-1};
    bool first_click_contains_target{};
    bool first_click_target_selected{};
    bool first_click_in_progress{};
    bool first_click_mouse_down_sent{};
    bool first_click_mouse_up_sent{};
    bool first_click_mouse_down_seen{};
    bool first_click_mouse_up_seen{};
    bool first_click_event_filter_seen{};
    bool first_click_event_object_is_gl_child{};
    bool first_click_event_position_matched{};
    int32_t first_click_event_filter_id{-1};
    int32_t first_click_event_filter_x{-1};
    int32_t first_click_event_filter_y{-1};
    bool second_click_callback_entered{};
    bool second_click_canvas_available{};
    bool second_click_mouse_click_sent{};
    bool second_click_mouse_down_sent{};
    bool second_click_mouse_up_sent{};
    bool second_click_mouse_down_seen{};
    bool second_click_mouse_up_seen{};
    bool second_click_event_filter_seen{};
    bool second_click_event_object_is_gl_child{};
    bool second_click_event_position_matched{};
    bool second_click_parent_event_seen{};
    bool second_click_parent_event_is_gl_child{};
    bool second_click_parent_event_position_matched{};
    bool second_click_parent_monitor_registered{};
    bool second_click_parent_monitor_removed{};
    int32_t second_click_event_filter_id{-1};
    int32_t second_click_system_dclick_ms{-1};
    int32_t second_click_system_dclick_x{-1};
    int32_t second_click_system_dclick_y{-1};
    int64_t second_click_callback_delta_ms{-1};
    std::chrono::steady_clock::time_point first_click_sent_at{};
    int32_t second_click_event_filter_x{-1};
    int32_t second_click_event_filter_y{-1};
    int screen_x{};
    int screen_y{};
    int target_global_x{-1};
    int target_global_y{-1};
};

#if defined(__WXGTK__)
class GdkButtonEventMonitor
{
  public:
    explicit GdkButtonEventMonitor(uint32_t editor_kind) : m_editor_kind(editor_kind) {}

    bool Attach()
    {
        if (m_attached)
            return false;
        gdk_window_add_filter(nullptr, &GdkButtonEventMonitor::Filter, this);
        m_attached = true;
        record("modal-properties-gdk-filter", m_editor_kind, "registered=1|scope=display");
        return true;
    }

    bool Detach()
    {
        if (!m_attached)
            return false;
        gdk_window_remove_filter(nullptr, &GdkButtonEventMonitor::Filter, this);
        m_attached = false;
        record("modal-properties-gdk-filter", m_editor_kind, "removed=1|scope=display");
        return true;
    }

    ~GdkButtonEventMonitor()
    {
        if (m_attached)
            Detach();
    }

  private:
    static GdkFilterReturn Filter(GdkXEvent*, GdkEvent* event, gpointer user_data)
    {
        auto* self = static_cast<GdkButtonEventMonitor*>(user_data);
        if (!self || !event)
            return GDK_FILTER_CONTINUE;

        if (event->type != GDK_BUTTON_PRESS && event->type != GDK_2BUTTON_PRESS && event->type != GDK_3BUTTON_PRESS &&
            event->type != GDK_BUTTON_RELEASE)
            return GDK_FILTER_CONTINUE;

        const GdkEventButton& button = event->button;
        const char* type = event->type == GDK_BUTTON_PRESS    ? "GDK_BUTTON_PRESS"
                           : event->type == GDK_2BUTTON_PRESS ? "GDK_2BUTTON_PRESS"
                           : event->type == GDK_3BUTTON_PRESS ? "GDK_3BUTTON_PRESS"
                                                              : "GDK_BUTTON_RELEASE";
        gpointer window_user_data = nullptr;
        if (button.window)
            gdk_window_get_user_data(button.window, &window_user_data);

        const char* widget_class = "none";
        if (window_user_data && GTK_IS_WIDGET(window_user_data))
            widget_class = G_OBJECT_TYPE_NAME(window_user_data);

        char details[512]{};
        std::snprintf(details, sizeof(details),
                      "type=%s|time=%u|button=%u|window=%p|window_user_data=%p|widget_class=%s|"
                      "x=%.2f|y=%.2f|root_x=%.2f|root_y=%.2f|send_event=%d|device=%p",
                      type, button.time, button.button, static_cast<void*>(button.window), window_user_data,
                      widget_class, button.x, button.y, button.x_root, button.y_root, button.send_event ? 1 : 0,
                      static_cast<void*>(button.device));
        record("modal-properties-gdk-button-event", self->m_editor_kind, details);
        // Observe native GTK delivery without consuming the event from GAL.
        return GDK_FILTER_CONTINUE;
    }

    uint32_t m_editor_kind{};
    bool m_attached{};
};
#endif

class CanvasDoubleClickEventFilter final : public wxEventFilter
{
  public:
    CanvasDoubleClickEventFilter(uint32_t editor_kind, DoubleClickProbe& probe, wxWindow* canvas)
        : m_editor_kind(editor_kind), m_probe(probe), m_canvas(canvas)
    {}

    int FilterEvent(wxEvent& event) override
    {
        wxWindow* canvas = m_canvas.get();

        const bool first_click_phase = m_probe.first_click_in_progress;
        const bool second_click_phase = m_probe.second_click_callback_entered;
        if ((!first_click_phase && !second_click_phase) || !canvas)
            return Event_Skip;

        const wxEventType type = event.GetEventType();
        if (type != wxEVT_LEFT_DOWN && type != wxEVT_LEFT_UP && type != wxEVT_LEFT_DCLICK)
            return Event_Skip;

        const wxMouseEvent& mouse_event = static_cast<const wxMouseEvent&>(event);
        const wxPoint position = mouse_event.GetPosition();
        wxWindow* event_window = wxDynamicCast(event.GetEventObject(), wxWindow);
        const bool same_canvas = event_window == canvas;
        const bool gl_child = event_window && event_window->GetParent() == canvas;
        const bool belongs_to_canvas = same_canvas || gl_child;
        const wxPoint event_global =
            event_window ? event_window->ClientToScreen(position) : canvas->ClientToScreen(position);
        const wxPoint mapped_canvas_position = canvas->ScreenToClient(event_global);
        const bool position_matches =
            mapped_canvas_position.x == m_probe.screen_x && mapped_canvas_position.y == m_probe.screen_y;

        if (first_click_phase) {
            if (type == wxEVT_LEFT_DOWN && belongs_to_canvas)
                m_probe.first_click_mouse_down_seen = true;
            else if (type == wxEVT_LEFT_UP && belongs_to_canvas)
                m_probe.first_click_mouse_up_seen = true;

            if (belongs_to_canvas) {
                m_probe.first_click_event_filter_seen = m_probe.first_click_event_filter_seen || position_matches;
                m_probe.first_click_event_object_is_gl_child = gl_child;
                m_probe.first_click_event_position_matched = position_matches;
                m_probe.first_click_event_filter_id = event.GetId();
                m_probe.first_click_event_filter_x = position.x;
                m_probe.first_click_event_filter_y = position.y;
            }
        } else {
            if (type == wxEVT_LEFT_DOWN && belongs_to_canvas)
                m_probe.second_click_mouse_down_seen = true;
            else if (type == wxEVT_LEFT_UP && belongs_to_canvas)
                m_probe.second_click_mouse_up_seen = true;
            else if (type == wxEVT_LEFT_DCLICK && belongs_to_canvas) {
                m_probe.second_click_event_filter_seen = position_matches;
                m_probe.second_click_event_object_is_gl_child = gl_child;
                m_probe.second_click_event_position_matched = position_matches;
            }

            m_probe.second_click_event_filter_id = event.GetId();
            m_probe.second_click_event_filter_x = position.x;
            m_probe.second_click_event_filter_y = position.y;
        }

        wxPoint event_window_screen(-1, -1);
        wxSize event_window_size(-1, -1);
        wxPoint diagnostic_event_global(-1, -1);
        wxPoint diagnostic_mapped_canvas_position(-1, -1);
        char event_class[128] = "not-wx-window";
        char event_name[128] = "none";
        char ancestors[384] = "none";
        if (event_window) {
            event_window_screen = event_window->GetScreenPosition();
            event_window_size = event_window->GetSize();
            diagnostic_event_global = event_window->ClientToScreen(position);
            diagnostic_mapped_canvas_position = canvas->ScreenToClient(diagnostic_event_global);

            if (const wxClassInfo* info = event_window->GetClassInfo()) {
                const wxString class_text(info->GetClassName());
                const wxScopedCharBuffer utf8 = class_text.utf8_str();
                std::snprintf(event_class, sizeof(event_class), "%s", utf8.data() ? utf8.data() : "unknown");
            }

            const wxString name_text = event_window->GetName();
            const wxScopedCharBuffer name_utf8 = name_text.utf8_str();
            std::snprintf(event_name, sizeof(event_name), "%s", name_utf8.data() ? name_utf8.data() : "");

            size_t used = 0;
            for (wxWindow* ancestor = event_window; ancestor && used + 1 < sizeof(ancestors);
                 ancestor = ancestor->GetParent()) {
                const wxClassInfo* info = ancestor->GetClassInfo();
                wxString ancestor_class("unknown");
                if (info)
                    ancestor_class = info->GetClassName();
                const wxScopedCharBuffer utf8 = ancestor_class.utf8_str();
                const int written =
                    std::snprintf(ancestors + used, sizeof(ancestors) - used, "%s%s#%d", used ? ">" : "",
                                  utf8.data() ? utf8.data() : "unknown", ancestor->GetId());
                if (written <= 0)
                    break;
                used = std::min(sizeof(ancestors) - 1, used + static_cast<size_t>(written));
            }
        }

        const char* event_type_name = type == wxEVT_LEFT_DOWN ? "left-down"
                                      : type == wxEVT_LEFT_UP ? "left-up"
                                                              : "left-double-click";
        const char* phase_name = first_click_phase ? "first" : "second";
        const wxPoint canvas_screen = canvas->GetScreenPosition();
        const wxSize canvas_size = canvas->GetSize();
        char details[1200]{};
        std::snprintf(details, sizeof(details),
                      "phase=%s|type=%s|event_id=%d|event_class=%s|event_name=%s|canvas_id=%d|object_is_gl_child=%d|"
                      "event_window_x=%d|event_window_y=%d|event_window_w=%d|event_window_h=%d|"
                      "event_global_x=%d|event_global_y=%d|target_global_x=%d|target_global_y=%d|"
                      "canvas_screen_x=%d|canvas_screen_y=%d|canvas_w=%d|canvas_h=%d|"
                      "mapped_canvas_x=%d|mapped_canvas_y=%d|x=%d|y=%d|expected_x=%d|expected_y=%d|"
                      "position_matched=%d|dclick_time_ms=%d|dclick_x=%d|dclick_y=%d|ancestors=%s",
                      phase_name, event_type_name, event.GetId(), event_class, event_name, canvas->GetId(),
                      gl_child ? 1 : 0, event_window_screen.x, event_window_screen.y, event_window_size.x,
                      event_window_size.y, diagnostic_event_global.x, diagnostic_event_global.y,
                      m_probe.target_global_x, m_probe.target_global_y, canvas_screen.x, canvas_screen.y, canvas_size.x,
                      canvas_size.y, diagnostic_mapped_canvas_position.x, diagnostic_mapped_canvas_position.y,
                      position.x, position.y, m_probe.screen_x, m_probe.screen_y, position_matches ? 1 : 0,
                      m_probe.second_click_system_dclick_ms, m_probe.second_click_system_dclick_x,
                      m_probe.second_click_system_dclick_y, ancestors);
        record("modal-properties-event-filter", m_editor_kind, details);

        // Passive observer for both platform-generated clicks. Record the
        // event target and mapped coordinates without consuming native wx/GAL
        // dispatch or changing KiCad's normal tool event flow.
        return Event_Skip;
    }

  private:
    uint32_t m_editor_kind{};
    DoubleClickProbe& m_probe;
    wxWeakRef<wxWindow> m_canvas;
};

// Observes the event posted by OPENGL_GAL::skipMouseEvent() on its
// registered EDA_DRAW_PANEL_GAL listener. Calling Skip() preserves KiCad's
// own OnEvent() and TOOL_DISPATCHER chain.
class GalParentEventMonitor final : public wxEvtHandler
{
  public:
    GalParentEventMonitor(uint32_t editor_kind, DoubleClickProbe& probe, wxWindow* parent)
        : m_editor_kind(editor_kind), m_probe(probe), m_parent(parent)
    {
        Bind(wxEVT_LEFT_DOWN, &GalParentEventMonitor::on_mouse, this);
        Bind(wxEVT_LEFT_UP, &GalParentEventMonitor::on_mouse, this);
        Bind(wxEVT_LEFT_DCLICK, &GalParentEventMonitor::on_mouse, this);
    }

    bool attach()
    {
        if (!m_parent || m_attached)
            return false;

        // EDA_DRAW_PANEL_GAL registers its native dispatcher as an explicit
        // wx event sink. Bind on the GAL parent's event table (rather than
        // pushing a handler onto its wxWindow chain) so this observer sees the
        // same reposted event without replacing or intercepting that sink.
        m_parent->Bind(wxEVT_LEFT_DOWN, &GalParentEventMonitor::on_mouse, this);
        m_parent->Bind(wxEVT_LEFT_UP, &GalParentEventMonitor::on_mouse, this);
        m_parent->Bind(wxEVT_LEFT_DCLICK, &GalParentEventMonitor::on_mouse, this);
        m_attached = true;
        return true;
    }

    bool detach()
    {
        if (!m_parent || !m_attached)
            return false;

        const bool down_removed = m_parent->Unbind(wxEVT_LEFT_DOWN, &GalParentEventMonitor::on_mouse, this);
        const bool up_removed = m_parent->Unbind(wxEVT_LEFT_UP, &GalParentEventMonitor::on_mouse, this);
        const bool double_click_removed = m_parent->Unbind(wxEVT_LEFT_DCLICK, &GalParentEventMonitor::on_mouse, this);
        m_attached = false;
        return down_removed && up_removed && double_click_removed;
    }

  private:
    void on_mouse(wxMouseEvent& event)
    {
        if (!m_probe.second_click_callback_entered || !m_parent) {
            event.Skip();
            return;
        }

        const wxEventType type = event.GetEventType();
        wxWindow* event_window = wxDynamicCast(event.GetEventObject(), wxWindow);
        const bool gl_child = event_window && event_window->GetParent() == m_parent;
        const bool parent_or_gl_child = event_window == m_parent || gl_child;
        const wxPoint position = event.GetPosition();
        const wxPoint global_position =
            event_window ? event_window->ClientToScreen(position) : m_parent->ClientToScreen(position);
        const wxPoint parent_position = m_parent->ScreenToClient(global_position);
        const bool position_matches = parent_position.x == m_probe.screen_x && parent_position.y == m_probe.screen_y;

        if (type == wxEVT_LEFT_DCLICK && parent_or_gl_child) {
            m_probe.second_click_parent_event_seen = true;
            m_probe.second_click_parent_event_is_gl_child = gl_child;
            m_probe.second_click_parent_event_position_matched = position_matches;
        }

        char details[256]{};
        std::snprintf(details, sizeof(details),
                      "type=%s|event_id=%d|event_object_is_gl_child=%d|"
                      "x=%d|y=%d|mapped_parent_x=%d|mapped_parent_y=%d|"
                      "expected_x=%d|expected_y=%d|position_matched=%d",
                      type == wxEVT_LEFT_DOWN ? "left-down"
                      : type == wxEVT_LEFT_UP ? "left-up"
                                              : "left-double-click",
                      event.GetId(), gl_child ? 1 : 0, position.x, position.y, parent_position.x, parent_position.y,
                      m_probe.screen_x, m_probe.screen_y, position_matches ? 1 : 0);
        record("modal-properties-parent-event", m_editor_kind, details);

        // Preserve the native EDA_DRAW_PANEL_GAL event table and its normal
        // TOOL_DISPATCHER routing after observing the posted GL-child event.
        event.Skip();
    }

    uint32_t m_editor_kind{};
    DoubleClickProbe& m_probe;
    wxWindow* m_parent{};
    bool m_attached{};
};

class CanvasDoubleClickTimer final : public wxTimer
{
  public:
    CanvasDoubleClickTimer(uint32_t editor_kind, DoubleClickProbe& probe) : m_editor_kind(editor_kind), m_probe(probe)
    {}

    bool StartForCanvas(wxWindow* canvas, wxWindow* frame)
    {
        if (!canvas || !frame)
            return false;
        m_canvas = canvas;
        m_frame = frame;
        return StartOnce(100);
    }

    wxUIActionSimulator& Simulator() { return m_simulator; }

    void Notify() override
    {
        m_probe.second_click_callback_entered = true;
        record("modal-properties-second-click-callback", m_editor_kind, "entered=1");

        wxWindow* canvas = m_canvas.get();
        wxWindow* frame = m_frame.get();
        if (!canvas || !frame || !wxTheApp) {
            record("modal-properties-second-click-callback", m_editor_kind,
                   "entered=1|canvas_available=0|frame_available=0");
            return;
        }

        m_probe.second_click_canvas_available = true;
        // The first click may activate a different KiCad top-level editor when
        // Eeschema and PCB Editor are open together. Restore this editor's
        // foreground/focus and put the pointer back over its GAL child before
        // sending the second real platform click.
        frame->Raise();
        frame->SetFocus();
        canvas->SetFocus();
        wxTheApp->Yield(true);
        wxPoint global_point = canvas->ClientToScreen(wxPoint(m_probe.screen_x, m_probe.screen_y));
        const bool pointer_moved = m_simulator.MouseMove(global_point);
        if (pointer_moved)
            wxTheApp->Yield(true);
        wxWindow* hit_window = pointer_moved ? wxFindWindowAtPointer(global_point) : nullptr;
        bool hit_belongs_to_canvas = false;
        for (wxWindow* ancestor = hit_window; ancestor; ancestor = ancestor->GetParent())
            hit_belongs_to_canvas = hit_belongs_to_canvas || ancestor == canvas;

        char focus_details[160]{};
        std::snprintf(focus_details, sizeof(focus_details), "frame_raised=1|pointer_moved=%d|pointer_on_canvas=%d",
                      pointer_moved ? 1 : 0, hit_belongs_to_canvas ? 1 : 0);
        record("modal-properties-second-click-focus", m_editor_kind, focus_details);
        if (!hit_belongs_to_canvas)
            return;

        // The first click was sent through the same platform simulator and
        // already selected the fixture item. A second native click at the
        // same screen point lets wx/OS produce the genuine double-click event.
        m_probe.second_click_mouse_down_sent = m_simulator.MouseDown(wxMOUSE_BTN_LEFT);
        // Always release even if the press reports failure, so an input
        // backend error cannot leave the test pointer in a pressed state.
        m_probe.second_click_mouse_up_sent = m_simulator.MouseUp(wxMOUSE_BTN_LEFT);
        const bool sent = m_probe.second_click_mouse_down_sent && m_probe.second_click_mouse_up_sent;
        m_probe.second_click_mouse_click_sent = sent;
        if (m_probe.first_click_sent_at.time_since_epoch().count() != 0) {
            m_probe.second_click_callback_delta_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                                         std::chrono::steady_clock::now() - m_probe.first_click_sent_at)
                                                         .count();
        }
        char result[160]{};
        std::snprintf(result, sizeof(result),
                      "entered=1|canvas_available=1|mouse_down_sent=%d|mouse_up_sent=%d|mouse_click_sent=%d|"
                      "delta_ms=%lld|dclick_time_ms=%d",
                      m_probe.second_click_mouse_down_sent ? 1 : 0, m_probe.second_click_mouse_up_sent ? 1 : 0,
                      sent ? 1 : 0, static_cast<long long>(m_probe.second_click_callback_delta_ms),
                      m_probe.second_click_system_dclick_ms);
        record("modal-properties-second-click-callback", m_editor_kind, result);
    }

  private:
    uint32_t m_editor_kind{};
    DoubleClickProbe& m_probe;
    wxWeakRef<wxWindow> m_canvas;
    wxWeakRef<wxWindow> m_frame;
    wxUIActionSimulator m_simulator;
};

bool send_properties_double_click(uint32_t editor_kind, EDA_DRAW_FRAME* frame, wxWindow* canvas, KIGFX::VIEW* view,
                                  const EDA_ITEM* target, wxUIActionSimulator& simulator, DoubleClickProbe& probe)
{
    if (!canvas || !view || !target)
        return false;

    const VECTOR2I world_point = target->GetBoundingBox().Centre();
    const VECTOR2D previous_view_center = view->GetCenter();

    // In PCB Editor, a docked side panel can overlap part of the GAL window's
    // reported client rectangle. Center the fixture footprint in the real
    // drawing viewport so platform hit-testing does not click the sibling
    // panel that covers the footprint's original screen position.
    if (editor_kind == KUA_EDITOR_PCB) {
        view->SetCenter(VECTOR2D(world_point));
        canvas->Refresh();
        wxTheApp->Yield(true);
    }

    const VECTOR2D screen_point = view->ToScreen(VECTOR2D(world_point));
    const VECTOR2I screen_size = view->GetScreenPixelSize();
    const int x = static_cast<int>(std::lround(screen_point.x));
    const int y = static_cast<int>(std::lround(screen_point.y));

    char details[320]{};
    std::snprintf(details, sizeof(details),
                  "screen_x=%d|screen_y=%d|screen_width=%d|screen_height=%d|"
                  "viewport_centered=%d|previous_center_x=%.3f|previous_center_y=%.3f",
                  x, y, screen_size.x, screen_size.y, editor_kind == KUA_EDITOR_PCB ? 1 : 0, previous_view_center.x,
                  previous_view_center.y);

    if (x < 0 || y < 0 || x >= screen_size.x || y >= screen_size.y) {
        record("modal-properties-input-failed", editor_kind, details);
        return false;
    }

    // Other smoke domains may leave an auxiliary AUI frame active, and
    // startup progress windows can briefly cover the editor. Do not send a
    // platform click until pointer hit-testing identifies a real GAL child.
    // This avoids false success when a startup or auxiliary window covers it.
    const wxPoint client_point(x, y);
    const wxPoint global_point = canvas->ClientToScreen(client_point);
    bool hit_test_mouse_move = false;
    wxPoint hit_pointer_position = global_point;
    wxWindow* hit_window = nullptr;
    bool hit_belongs_to_canvas = false;
    size_t ancestor_count = 0;
    int hit_test_attempts = 0;

    for (; hit_test_attempts < 20; ++hit_test_attempts) {
        frame->Raise();
        frame->SetFocus();
        canvas->SetFocus();
        wxTheApp->Yield(true);

        hit_test_mouse_move = simulator.MouseMove(global_point);

        if (hit_test_mouse_move) {
            wxTheApp->Yield(true);
            wxTheApp->ProcessIdle();
        }

        hit_pointer_position = global_point;
        hit_window = hit_test_mouse_move ? wxFindWindowAtPointer(hit_pointer_position) : nullptr;
        hit_belongs_to_canvas = false;
        ancestor_count = 0;

        for (wxWindow* ancestor = hit_window; ancestor; ancestor = ancestor->GetParent()) {
            ++ancestor_count;
            hit_belongs_to_canvas = hit_belongs_to_canvas || ancestor == canvas;
        }

        if (hit_belongs_to_canvas)
            break;

        wxTheApp->Yield(true);
        wxTheApp->ProcessIdle();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    wxWindow* focus_window = wxWindow::FindFocus();
    char hit_class[128] = "none";
    char hit_name[128] = "";
    char focus_class[128] = "none";

    if (hit_window) {
        if (const wxClassInfo* info = hit_window->GetClassInfo()) {
            const wxString class_name = info->GetClassName();
            const wxScopedCharBuffer utf8 = class_name.utf8_str();
            std::snprintf(hit_class, sizeof(hit_class), "%s", utf8.data() ? utf8.data() : "unknown");
        }

        const wxString window_name = hit_window->GetName();
        const wxScopedCharBuffer name = window_name.utf8_str();
        std::snprintf(hit_name, sizeof(hit_name), "%s", name.data() ? name.data() : "");
    }

    if (focus_window) {
        if (const wxClassInfo* info = focus_window->GetClassInfo()) {
            const wxString class_name = info->GetClassName();
            const wxScopedCharBuffer utf8 = class_name.utf8_str();
            std::snprintf(focus_class, sizeof(focus_class), "%s", utf8.data() ? utf8.data() : "unknown");
        }
    }

    const wxPoint canvas_screen = canvas->GetScreenPosition();
    const wxSize canvas_size = canvas->GetSize();
    char hit_details[1024]{};
    std::snprintf(hit_details, sizeof(hit_details),
                  "canvas_x=%d|canvas_y=%d|canvas_w=%d|canvas_h=%d|"
                  "screen_x=%d|screen_y=%d|global_x=%d|global_y=%d|"
                  "hit_move=%d|hit_pointer_x=%d|hit_pointer_y=%d|"
                  "hit_test_attempts=%d|hit_id=%d|hit_canvas_descendant=%d|ancestors=%zu|"
                  "hit_class=%s|hit_name=%s|focus_id=%d|focus_class=%s",
                  canvas_screen.x, canvas_screen.y, canvas_size.x, canvas_size.y, x, y, global_point.x, global_point.y,
                  hit_test_mouse_move ? 1 : 0, hit_pointer_position.x, hit_pointer_position.y, hit_test_attempts + 1,
                  hit_window ? hit_window->GetId() : -1, hit_belongs_to_canvas ? 1 : 0, ancestor_count, hit_class,
                  hit_name, focus_window ? focus_window->GetId() : -1, focus_class);
    record("modal-properties-native-hit-test", editor_kind, hit_details);

    if (!hit_belongs_to_canvas) {
        record("modal-properties-input-failed", editor_kind, "pointer-did-not-reach-gal-canvas-child");
        return false;
    }

    probe.target_global_x = global_point.x;
    probe.target_global_y = global_point.y;
    probe.second_click_system_dclick_ms = wxSystemSettings::GetMetric(wxSYS_DCLICK_MSEC);
    probe.second_click_system_dclick_x = wxSystemSettings::GetMetric(wxSYS_DCLICK_X);
    probe.second_click_system_dclick_y = wxSystemSettings::GetMetric(wxSYS_DCLICK_Y);
    probe.screen_x = x;
    probe.screen_y = y;
    probe.first_click_in_progress = true;
    const bool first_mouse_move = simulator.MouseMove(global_point);
    probe.first_click_mouse_down_sent = first_mouse_move && simulator.MouseDown(wxMOUSE_BTN_LEFT);
    // Always release even if MouseDown() reports failure. wxUIActionSimulator's
    // MouseClick() helper returns true unconditionally and hides backend errors.
    probe.first_click_mouse_up_sent = first_mouse_move && simulator.MouseUp(wxMOUSE_BTN_LEFT);
    const bool first_mouse_click = probe.first_click_mouse_down_sent && probe.first_click_mouse_up_sent;
    if (!first_mouse_click) {
        probe.first_click_in_progress = false;
        record("modal-properties-input-failed", editor_kind, "platform-mouse-simulator-first-click-failed");
        return false;
    }

    // Pump the platform-generated first click completely before scheduling
    // the second click; its hit-test must select exactly the fixture item.
    for (int i = 0; i < 3; ++i) {
        wxTheApp->Yield(true);
        wxTheApp->ProcessIdle();
    }
    probe.first_click_in_progress = false;

    const SELECTION& first_click_selection = frame->GetCurrentSelection();
    probe.first_click_selection_count = static_cast<int32_t>(first_click_selection.GetSize());
    probe.first_click_target_selected = target->IsSelected();

    for (EDA_ITEM* selected : first_click_selection)
        probe.first_click_contains_target = probe.first_click_contains_target || selected == target;

    char click_details[256]{};
    std::snprintf(click_details, sizeof(click_details), "selection_count=%d|contains_target=%d|target_selected=%d",
                  probe.first_click_selection_count, probe.first_click_contains_target ? 1 : 0,
                  probe.first_click_target_selected ? 1 : 0);
    record("modal-properties-first-click", editor_kind, click_details);
    char first_click_event_details[384]{};
    std::snprintf(
        first_click_event_details, sizeof(first_click_event_details),
        "mouse_move=%d|mouse_down_sent=%d|mouse_up_sent=%d|mouse_click_sent=%d|"
        "mouse_down_seen=%d|mouse_up_seen=%d|event_filter_seen=%d|"
        "event_object_is_gl_child=%d|position_matched=%d|event_id=%d|event_x=%d|event_y=%d|"
        "screen_x=%d|screen_y=%d|target_global_x=%d|target_global_y=%d",
        first_mouse_move ? 1 : 0, probe.first_click_mouse_down_sent ? 1 : 0, probe.first_click_mouse_up_sent ? 1 : 0,
        first_mouse_click ? 1 : 0, probe.first_click_mouse_down_seen ? 1 : 0, probe.first_click_mouse_up_seen ? 1 : 0,
        probe.first_click_event_filter_seen ? 1 : 0, probe.first_click_event_object_is_gl_child ? 1 : 0,
        probe.first_click_event_position_matched ? 1 : 0, probe.first_click_event_filter_id,
        probe.first_click_event_filter_x, probe.first_click_event_filter_y, x, y, global_point.x, global_point.y);
    record("modal-properties-first-click-events", editor_kind, first_click_event_details);
    probe.first_click_sent_at = std::chrono::steady_clock::now();

    // The caller arms a watchdog and schedules the second platform click.
    // The OS/wx click recognizer, not a synthetic wxMouseEvent, must identify
    // the second click as wxEVT_LEFT_DCLICK on the GAL canvas.
    probe.screen_x = x;
    probe.screen_y = y;

    std::strncat(details,
                 "|sequence=platform-mouse-move,platform-left-click,yield,process-idle,watchdog-armed-wx-timer,"
                 "platform-left-click",
                 sizeof(details) - std::strlen(details) - 1);
    record("modal-properties-double-click", editor_kind, details);
    return true;
}
} // namespace
#endif

ModalPropertiesSmokeResult run_modal_properties_smoke(SmokeRuntime& runtime_state, const KUA_EditorContext* context,
                                                      uint64_t frame_window)
{
    ModalPropertiesSmokeResult result{};
#if defined(KUA_SMOKE_WITH_WX)
    if (!runtime_state.host || !context || !context->frame || !context->canvas || !frame_window || !wxTheApp)
        return result;

    EDA_DRAW_FRAME* frame = static_cast<EDA_DRAW_FRAME*>(context->frame);
    EDA_ITEM* target = nullptr;
    SCH_EDIT_FRAME* schematic_frame =
        context->editor_kind == KUA_EDITOR_SCHEMATIC ? static_cast<SCH_EDIT_FRAME*>(context->frame) : nullptr;
    PCB_BASE_FRAME* pcb_frame =
        context->editor_kind == KUA_EDITOR_PCB ? static_cast<PCB_BASE_FRAME*>(context->frame) : nullptr;

    // The orchestrator calls this after its non-blocking timer has observed
    // a document-owned item. Keep this function single-pass so it cannot block
    // KiCad's command-line OpenProjectFiles() startup path.
    if (schematic_frame) {
        if (SCH_SCREEN* screen = static_cast<SCH_SCREEN*>(schematic_frame->GetScreen())) {
            for (SCH_ITEM* item : screen->Items().OfType(SCH_SYMBOL_T)) {
                target = item;
                break;
            }
        }
    } else if (pcb_frame) {
        BOARD* board = pcb_frame->GetBoard();
        if (board && !board->Footprints().empty())
            target = board->Footprints().front();
    }

    result.item_found = target != nullptr;
    if (!target) {
        record("modal-properties-failed", context->editor_kind, "fixture-item-not-found-after-document-wait");
        return result;
    }

    SELECTION& selection = frame->GetCurrentSelection();
    if (!selection.Empty()) {
        record("modal-properties-failed", context->editor_kind, "editor-selection-not-empty-at-start");
        return result;
    }

    ModalState state{};
    state.host = runtime_state.host;
    state.frame = frame_window;
    state.editor = context->editor_kind;
    state.editor_frame_window = static_cast<wxWindow*>(context->frame);
    // ui_window_get_class_name() reports wxClassInfo. Both KiCad
    // Properties dialogs derive through DIALOG_SHIM without registering
    // separate wx dynamic-class metadata, so the runtime class name is wxDialog.
    state.expected_class = "wxDialog";
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext())
        state.initial_windows.insert(node->GetData());

    ModalCloseTimer close_timer(state);
    state.close_timer = &close_timer;
    const uint64_t observer = state.host->ui_window_observe(frame_window, &on_modal_window, &state);
    result.observer_registered = observer != 0;
    if (observer) {
        ModalWatchdog watchdog(state);
        DoubleClickProbe click_probe{};
        CanvasDoubleClickTimer click_dispatcher(context->editor_kind, click_probe);
        wxWindow* canvas = static_cast<wxWindow*>(context->canvas);
        CanvasDoubleClickEventFilter event_filter(context->editor_kind, click_probe, canvas);
#if defined(__WXGTK__)
        GdkButtonEventMonitor gdk_monitor(context->editor_kind);
        const bool gdk_monitor_registered = gdk_monitor.Attach();
        if (!gdk_monitor_registered)
            record("modal-properties-gdk-filter", context->editor_kind, "registered=0");
#endif
        GalParentEventMonitor parent_monitor(context->editor_kind, click_probe, canvas);
        result.second_click_parent_monitor_registered = parent_monitor.attach();
        wxEvtHandler::AddFilter(&event_filter);
        result.input_dispatched = send_properties_double_click(
            context->editor_kind, frame, static_cast<wxWindow*>(context->canvas),
            static_cast<KIGFX::VIEW*>(context->view), target, click_dispatcher.Simulator(), click_probe);
        result.first_click_selection_count = click_probe.first_click_selection_count;
        result.first_click_contains_target = click_probe.first_click_contains_target;
        result.first_click_target_selected = click_probe.first_click_target_selected;

        if (result.input_dispatched) {
            const wxString tool_trace_mask = wxT("KICAD_TOOL_STACK");
            const bool added_tool_trace_mask = !wxLog::IsAllowedTraceMask(tool_trace_mask);
            if (added_tool_trace_mask)
                wxLog::AddTraceMask(tool_trace_mask);

            record("modal-properties-tool-trace", context->editor_kind,
                   added_tool_trace_mask ? "tool_stack_trace_enabled=1" : "tool_stack_trace_already_enabled=1");
            watchdog.StartOnce(10000);
            result.second_click_timer_started = click_dispatcher.StartForCanvas(static_cast<wxWindow*>(context->canvas),
                                                                                static_cast<wxWindow*>(context->frame));
            record("modal-properties-second-click", context->editor_kind,
                   result.second_click_timer_started ? "second_click_timer_started=1" : "second_click_timer_started=0");
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
            while (!state.destroyed && std::chrono::steady_clock::now() < deadline) {
                wxTheApp->Yield(true);
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            watchdog.Stop();
            click_dispatcher.Stop();
            close_timer.Stop();
            if (added_tool_trace_mask)
                wxLog::RemoveTraceMask(tool_trace_mask);
            record("modal-properties-tool-trace", context->editor_kind,
                   added_tool_trace_mask ? "tool_stack_trace_removed=1" : "tool_stack_trace_preserved=1");
        }
        result.second_click_parent_monitor_removed = parent_monitor.detach();
#if defined(__WXGTK__)
        if (gdk_monitor_registered)
            gdk_monitor.Detach();
#endif
        wxEvtHandler::RemoveFilter(&event_filter);
        result.second_click_callback_entered = click_probe.second_click_callback_entered;
        result.second_click_canvas_available = click_probe.second_click_canvas_available;
        result.second_click_mouse_click_sent = click_probe.second_click_mouse_click_sent;
        result.second_click_mouse_down_seen = click_probe.second_click_mouse_down_seen;
        result.second_click_mouse_up_seen = click_probe.second_click_mouse_up_seen;
        result.second_click_event_filter_seen = click_probe.second_click_event_filter_seen;
        result.second_click_event_object_is_gl_child = click_probe.second_click_event_object_is_gl_child;
        result.second_click_event_position_matched = click_probe.second_click_event_position_matched;
        result.second_click_parent_event_seen = click_probe.second_click_parent_event_seen;
        result.second_click_parent_event_is_gl_child = click_probe.second_click_parent_event_is_gl_child;
        result.second_click_parent_event_position_matched = click_probe.second_click_parent_event_position_matched;
        result.second_click_event_filter_id = click_probe.second_click_event_filter_id;
        result.second_click_system_dclick_ms = click_probe.second_click_system_dclick_ms;
        result.second_click_system_dclick_x = click_probe.second_click_system_dclick_x;
        result.second_click_system_dclick_y = click_probe.second_click_system_dclick_y;
        result.second_click_callback_delta_ms = click_probe.second_click_callback_delta_ms;
        result.second_click_event_filter_x = click_probe.second_click_event_filter_x;
        result.second_click_event_filter_y = click_probe.second_click_event_filter_y;
        for (int i = 0; i < 4; ++i) {
            wxYieldIfNeeded();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        result.dialog_seen = state.seen;
        result.dialog_class_matched = state.seen;
        result.top_level_dialog_found = state.top_level;
        result.notebook_found = state.notebook != 0;
        result.notebook_identity_matched = result.notebook_found;
        result.page_count_before = state.before;
        result.page_added = state.add;
        result.page_count_after = state.after;
        result.page_selection = state.page_selection;
        result.page_label_matched = state.label;
        result.restored_selection = state.restored;
        result.dialog_destroyed = state.destroyed;
        result.watchdog_fired = state.watchdog;
        result.close_timer_started = state.close_timer_started;
        result.close_quasi_modal_observed = state.close_quasi_modal_observed;
        result.close_end_dialog_shim_called = state.close_end_dialog_shim_called;

        char class_name[128]{};
        result.dialog_stale =
            state.dialog ? state.host->ui_window_get_class_name(state.dialog, class_name, sizeof(class_name)) : 0;
        result.notebook_stale =
            state.notebook ? state.host->ui_window_get_class_name(state.notebook, class_name, sizeof(class_name)) : 0;
        result.page_stale =
            state.page ? state.host->ui_window_get_class_name(state.page, class_name, sizeof(class_name)) : 0;
        result.observer_removed = state.host->ui_window_unobserve(observer);
    }

    frame->GetCanvas()->Refresh();
    const SELECTION& final_selection = frame->GetCurrentSelection();
    result.fixture_selection_preserved = final_selection.GetSize() == 1 && target->IsSelected();
    for (EDA_ITEM* selected : final_selection)
        result.fixture_selection_preserved = result.fixture_selection_preserved && selected == target;

    // Keep the full click, modal, notebook and cleanup evidence in the validator record.
    char details[2048]{};
    std::snprintf(
        details, sizeof(details),
        "item=%d|observer=%d|input=%d|first_selection_count=%d|first_contains_target=%d|"
        "first_target_selected=%d|second_click_timer_started=%d|second_click_callback_entered=%d|"
        "second_click_canvas_available=%d|second_click_mouse_click_sent=%d|"
        "second_click_mouse_down_seen=%d|second_click_mouse_up_seen=%d|"
        "second_click_event_filter_seen=%d|second_click_event_object_is_gl_child=%d|"
        "second_click_event_position_matched=%d|second_click_parent_monitor_registered=%d|"
        "second_click_parent_event_seen=%d|second_click_parent_event_is_gl_child=%d|"
        "second_click_parent_event_position_matched=%d|second_click_parent_monitor_removed=%d|"
        "second_click_event_filter_id=%d|"
        "second_click_event_filter_x=%d|second_click_event_filter_y=%d|"
        "second_click_system_dclick_ms=%d|second_click_system_dclick_x=%d|"
        "second_click_system_dclick_y=%d|second_click_callback_delta_ms=%lld|dialog=%d|"
        "class=%d|top_level=%d|notebook=%d|identity=%d|"
        "close_timer_started=%d|close_quasi_modal=%d|end_dialog_shim=%d|"
        "page_count_before=%d|page_added=%d|page_count_after=%d|page_selected=%d|page_label=%d|"
        "fixture_selection_preserved=%d|dialog_closed=%d|dialog_stale=%d|notebook_stale=%d|"
        "page_stale=%d|observer_removed=%d|watchdog=%d",
        result.item_found, result.observer_registered, result.input_dispatched, result.first_click_selection_count,
        result.first_click_contains_target ? 1 : 0, result.first_click_target_selected ? 1 : 0,
        result.second_click_timer_started ? 1 : 0, result.second_click_callback_entered ? 1 : 0,
        result.second_click_canvas_available ? 1 : 0, result.second_click_mouse_click_sent ? 1 : 0,
        result.second_click_mouse_down_seen ? 1 : 0, result.second_click_mouse_up_seen ? 1 : 0,
        result.second_click_event_filter_seen ? 1 : 0, result.second_click_event_object_is_gl_child ? 1 : 0,
        result.second_click_event_position_matched ? 1 : 0, result.second_click_parent_monitor_registered ? 1 : 0,
        result.second_click_parent_event_seen ? 1 : 0, result.second_click_parent_event_is_gl_child ? 1 : 0,
        result.second_click_parent_event_position_matched ? 1 : 0, result.second_click_parent_monitor_removed ? 1 : 0,
        result.second_click_event_filter_id, result.second_click_event_filter_x, result.second_click_event_filter_y,
        result.second_click_system_dclick_ms, result.second_click_system_dclick_x, result.second_click_system_dclick_y,
        static_cast<long long>(result.second_click_callback_delta_ms), result.dialog_seen, result.dialog_class_matched,
        result.top_level_dialog_found, result.notebook_found, result.notebook_identity_matched,
        result.close_timer_started ? 1 : 0, result.close_quasi_modal_observed ? 1 : 0,
        result.close_end_dialog_shim_called ? 1 : 0, result.page_count_before, result.page_added,
        result.page_count_after, result.page_selection == result.page_count_before, result.page_label_matched,
        result.fixture_selection_preserved, result.dialog_destroyed, result.dialog_stale, result.notebook_stale,
        result.page_stale, result.observer_removed, result.watchdog_fired);

    const bool success =
        result.item_found && result.observer_registered && result.input_dispatched &&
        result.first_click_selection_count == 1 && result.first_click_contains_target &&
        result.first_click_target_selected && result.second_click_timer_started &&
        result.second_click_callback_entered && result.second_click_canvas_available &&
        result.second_click_mouse_click_sent && result.second_click_event_filter_seen &&
        result.second_click_event_object_is_gl_child && result.second_click_event_position_matched &&
        result.second_click_parent_monitor_registered && result.second_click_parent_event_seen &&
        result.second_click_parent_event_is_gl_child && result.second_click_parent_event_position_matched &&
        result.second_click_parent_monitor_removed && result.dialog_seen && result.top_level_dialog_found &&
        result.notebook_found && result.notebook_identity_matched && result.page_added > 0 &&
        result.page_count_after == result.page_count_before + 1 && result.page_selection == result.page_count_before &&
        result.page_label_matched && result.restored_selection > 0 && result.dialog_destroyed &&
        !result.watchdog_fired && result.dialog_stale == -1 && result.notebook_stale == -1 && result.page_stale == -1 &&
        result.observer_removed > 0 && result.fixture_selection_preserved;
    record(success ? "modal-properties-ready" : "modal-properties-failed", context->editor_kind, details);
#else
    (void)runtime_state;
    (void)context;
    (void)frame_window;
#endif
    return result;
}
} // namespace kua::smoke

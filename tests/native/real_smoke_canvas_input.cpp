#include "real_smoke_test_support.h"

#include <cmath>
#include <limits>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/app.h>
#include <wx/timer.h>
#include <wx/uiaction.h>
#include <wx/utils.h>
#include <wx/window.h>
#endif

namespace kua::smoke
{
#if defined(KUA_SMOKE_WITH_WX)
namespace
{

struct CanvasInputProbe
{
    SmokeRuntime& runtime;
    CanvasInputSmokeResult& result;
    uint64_t frame_handle{};
    uint64_t canvas_handle{};
    uint64_t menu_handle{};
    wxTimer* popup_dismiss_timer{};
    int callback_count{};
    int right_down_callback_count{};
    bool pointer_enter_seen{};
    bool pointer_leave_seen{};
    bool pointer_enter_coordinates_ok{};
    bool pointer_leave_coordinates_ok{};
};

struct CanvasNativeHandlerProbe
{
    int enter_count{};
    int leave_count{};
    int motion_count{};
    int right_down_count{};
    int right_up_count{};
    int key_down_count{};
};

bool pointer_event_coordinates_match(CanvasInputProbe& probe, const KUA_UiCanvasInputEvent* event)
{
    if (!event || event->screen_x < 0 || event->screen_y < 0)
        return false;

    double expected_world_x = 0.0;
    double expected_world_y = 0.0;
    const int32_t transform_result = probe.runtime.host->graphics->ui_view_to_world(
        probe.frame_handle, 1, event->canvas_x, event->canvas_y, &expected_world_x, &expected_world_y);

    return transform_result == 1 && std::abs(expected_world_x - event->world_x) < 1e-6 &&
           std::abs(expected_world_y - event->world_y) < 1e-6;
}

class CanvasPopupDismissTimer final : public wxTimer
{
  public:
    bool Arm() { return StartOnce(150); }

    void Notify() override
    {
        ++m_attempts;
        if (m_simulator.Char(WXK_ESCAPE))
            m_fired = true;

        // GTK's native popup loop processes X11 input directly rather than
        // dispatching it as a wxKeyEvent. Retry Escape briefly until the
        // native GTK menu closes; the caller stops this timer on return.
        if (m_attempts < 5)
            StartOnce(100);
    }

    bool Fired() const { return m_fired; }
    void StopDismissal() { Stop(); }

  private:
    wxUIActionSimulator m_simulator;
    int m_attempts{};
    bool m_fired{};
};

bool window_is_descendant_of(wxWindow* window, wxWindow* ancestor)
{
    for (wxWindow* current = window; current; current = current->GetParent()) {
        if (current == ancestor)
            return true;
    }

    return false;
}

int32_t on_canvas_input(uint64_t editor_frame, const KUA_UiCanvasInputEvent* event, void* user_data)
{
    auto* probe = static_cast<CanvasInputProbe*>(user_data);
    if (!probe || !event || editor_frame != probe->frame_handle || false)
        return 0;

    ++probe->callback_count;

    if (event->event_kind == KUA_UI_CANVAS_POINTER_ENTER) {
        probe->pointer_enter_seen = true;
        probe->pointer_enter_coordinates_ok = pointer_event_coordinates_match(*probe, event);
        return 0; // Hover-boundary notifications must preserve normal KiCad handling.
    }

    if (event->event_kind == KUA_UI_CANVAS_POINTER_LEAVE) {
        probe->pointer_leave_seen = true;
        probe->pointer_leave_coordinates_ok = pointer_event_coordinates_match(*probe, event);
        return 0; // Hover-boundary notifications must preserve normal KiCad handling.
    }

    if (event->event_kind == KUA_UI_CANVAS_POINTER_MOVE) {
        probe->result.pointer_move_seen = true;
        probe->result.pointer_coordinates_ok = pointer_event_coordinates_match(*probe, event);
        return 0; // Default behavior: preserve KiCad's native canvas handling.
    }

    if (event->event_kind == KUA_UI_CANVAS_RIGHT_DOWN) {
        ++probe->right_down_callback_count;
        if (probe->right_down_callback_count > 1) {
            probe->result.right_down_passthrough_seen = true;
            return 0; // A second right-click must reach KiCad's native event chain.
        }

        probe->result.right_down_seen = true;
        auto* timer = static_cast<CanvasPopupDismissTimer*>(probe->popup_dismiss_timer);
        if (!timer || !timer->Arm())
            return 0;

        probe->result.popup_timer_started = true;
        // A plugin can open the same native popup menu from the pointer
        // callback at the exact canvas-local event position.
        probe->result.popup_result = probe->runtime.host->menus->ui_menu_popup(probe->canvas_handle, probe->menu_handle,
                                                                               event->canvas_x, event->canvas_y);
        probe->result.popup_timer_fired = timer->Fired();
        probe->result.right_down_consumed = true;
        return 1; // Explicitly consume the right-click after showing the menu.
    }

    if (event->event_kind == KUA_UI_CANVAS_RIGHT_UP) {
        probe->result.right_up_passthrough_seen = true;
        return 0; // The matching release must continue through native handlers.
    }

    if (event->event_kind == KUA_UI_CANVAS_KEY_DOWN && event->key_code == WXK_F13) {
        probe->result.key_down_seen = true;
        probe->result.key_down_consumed = true;
        return 1; // This test-only key is consumed before KiCad can bind a tool to it.
    }

    return 0;
}

bool run_overlay_nonfinite_smoke(SmokeRuntime& state, const KUA_EditorContext* context)
{
    if (!state.host || !state.host->graphics || !context || !context->editor_window ||
        !state.host->graphics->overlay_create || !state.host->graphics->overlay_destroy ||
        !state.host->graphics->overlay_clear || !state.host->graphics->overlay_set_style ||
        !state.host->graphics->overlay_line || !state.host->graphics->overlay_circle ||
        !state.host->graphics->overlay_rectangle)
        return false;

    const KUA_GraphicsApi* graphics = state.host->graphics;
    const uint64_t overlay = graphics->overlay_create(context->editor_window);
    if (!overlay)
        return false;

    bool ok = graphics->overlay_set_style(overlay, 0.11, 0.22, 0.33, 0.44, 0.55, 0.66, 0.77, 0.88, 1234.0, 1, 1) == 1;
    const double invalid_values[] = {
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
    };

    for (double invalid : invalid_values) {
        for (int parameter = 0; parameter < 9; ++parameter) {
            double values[] = {0.11, 0.22, 0.33, 0.44, 0.55, 0.66, 0.77, 0.88, 1234.0};
            values[parameter] = invalid;
            ok = graphics->overlay_set_style(overlay, values[0], values[1], values[2], values[3], values[4], values[5],
                                             values[6], values[7], values[8], 1, 1) == -1 &&
                 ok;
        }

        for (int parameter = 0; parameter < 4; ++parameter) {
            double values[] = {-100.0, -200.0, 300.0, 400.0};
            values[parameter] = invalid;
            ok = graphics->overlay_line(overlay, values[0], values[1], values[2], values[3]) == -1 && ok;
        }

        for (int parameter = 0; parameter < 3; ++parameter) {
            double values[] = {10.0, 20.0, 30.0};
            values[parameter] = invalid;
            ok = graphics->overlay_circle(overlay, values[0], values[1], values[2]) == -1 && ok;
        }

        for (int parameter = 0; parameter < 4; ++parameter) {
            double values[] = {-100.0, -200.0, 300.0, 400.0};
            values[parameter] = invalid;
            ok = graphics->overlay_rectangle(overlay, values[0], values[1], values[2], values[3]) == -1 && ok;
        }
    }

    // The structural contract test verifies these rejections precede native overlay lookup,
    // so failed calls cannot enqueue geometry or alter the overlay's style.
    const int32_t cleared = graphics->overlay_clear(overlay);
    const int32_t destroyed = graphics->overlay_destroy(overlay);
    return ok && cleared == 1 && destroyed == 1;
}

} // namespace
#endif

CanvasInputSmokeResult run_canvas_input_smoke(SmokeRuntime& state, const KUA_EditorContext* context,
                                              uint64_t frame_window)
{
    CanvasInputSmokeResult result{};
#if defined(KUA_SMOKE_WITH_WX)
    if (!context || context->editor_kind != state.editor_kind || !context->editor_window ||
        !context_window(state.host, context) || !context_canvas(state.host, context) ||
        !context_view(state.host, context) || !state.host || !frame_window ||
        !state.host->graphics->ui_canvas_input_subscribe || !state.host->graphics->ui_canvas_input_unsubscribe ||
        !state.host->graphics->ui_view_to_world || !state.host->menus->ui_menu_create ||
        !state.host->menus->ui_menu_append || !state.host->menus->ui_menu_popup ||
        !state.host->menus->ui_menu_destroy || !wxTheApp)
        return result;

    auto* frame = context_window(state.host, context);
    auto* canvas = static_cast<wxWindow*>(context_canvas(state.host, context));
    const wxSize client_size = canvas->GetClientSize();
    if (frame->IsBeingDeleted() || canvas->IsBeingDeleted() || client_size.x < 80 || client_size.y < 80)
        return result;

    frame->Raise();
    frame->SetFocus();
    canvas->SetFocus();
    wxTheApp->Yield(true);

    // KiCad's docked tool panels can overlap part of the canvas's outer
    // rectangle. Only inject input at screen points whose actual native hit
    // target is the GAL canvas or one of its native child windows.
    wxUIActionSimulator simulator;
    wxPoint usable_points[2]{};
    int usable_count = 0;
    for (int row = 1; row <= 5 && usable_count < 2; ++row) {
        for (int column = 1; column <= 5 && usable_count < 2; ++column) {
            const wxPoint local(client_size.x * column / 6, client_size.y * row / 6);
            const wxPoint global = canvas->ClientToScreen(local);
            if (!simulator.MouseMove(global))
                continue;

            wxTheApp->Yield(true);
            wxTheApp->ProcessIdle();
            wxPoint pointer_position = global;
            wxWindow* hit_window = wxFindWindowAtPointer(pointer_position);
            if (!hit_window || !window_is_descendant_of(hit_window, canvas))
                continue;

            bool distinct = true;
            for (int index = 0; index < usable_count; ++index) {
                if (std::abs(usable_points[index].x - local.x) < 30 && std::abs(usable_points[index].y - local.y) < 30)
                    distinct = false;
            }

            if (distinct)
                usable_points[usable_count++] = local;
        }
    }

    result.hit_test_ok = usable_count == 2;
    if (!result.hit_test_ok) {
        record("canvas-input-hit-test-failed", context->editor_kind, "two-visible-canvas-points-not-found");
        return result;
    }

    const uint64_t canvas_handle = state.host->windows->ui_window_get_handle(context_canvas(state.host, context));
    const uint64_t menu = state.host->menus->ui_menu_create(frame_window);
    constexpr int32_t menu_id = 65321;
    const int32_t menu_item = menu ? state.host->menus->ui_menu_append(menu, menu_id, "KUA canvas input smoke",
                                                                       "Dismiss with Escape", KUA_UI_MENU_NORMAL)
                                   : -1;
    CanvasPopupDismissTimer popup_dismiss_timer;
    CanvasInputProbe probe{state, result, frame_window, canvas_handle, menu, &popup_dismiss_timer};
    CanvasNativeHandlerProbe native_handlers{};
    bool native_handler_removed = false;
    bool enter_dispatch_result = false;
    bool leave_dispatch_result = false;
    auto on_enter = [&native_handlers](wxMouseEvent& event) {
        ++native_handlers.enter_count;
        event.Skip();
    };
    auto on_leave = [&native_handlers](wxMouseEvent& event) {
        ++native_handlers.leave_count;
        event.Skip();
    };
    auto on_motion = [&native_handlers](wxMouseEvent& event) {
        ++native_handlers.motion_count;
        event.Skip();
    };
    auto on_right_down = [&native_handlers](wxMouseEvent&) {
        ++native_handlers.right_down_count;
        // Stop at the downstream wx sentinel; do not open KiCad's actual context menu.
    };
    auto on_right_up = [&native_handlers](wxMouseEvent&) {
        ++native_handlers.right_up_count;
        // Stop at the downstream wx sentinel; do not open KiCad's actual context menu.
    };
    auto on_key_down = [&native_handlers](wxKeyEvent& event) {
        ++native_handlers.key_down_count;
        event.Skip();
    };

    // wxWidgets dynamic handlers are LIFO. Bind this sentinel first so the
    // KUA handlers installed by subscribe run before it: consumed input stops
    // at KUA, while pass-through input reaches the sentinel.
    canvas->Bind(wxEVT_ENTER_WINDOW, on_enter);
    canvas->Bind(wxEVT_LEAVE_WINDOW, on_leave);
    canvas->Bind(wxEVT_MOTION, on_motion);
    canvas->Bind(wxEVT_RIGHT_DOWN, on_right_down);
    canvas->Bind(wxEVT_RIGHT_UP, on_right_up);
    canvas->Bind(wxEVT_KEY_DOWN, on_key_down);

    const uint64_t subscription =
        canvas_handle && menu_item > 0
            ? state.host->graphics->ui_canvas_input_subscribe(frame_window, &on_canvas_input, &probe)
            : 0;
    result.subscription_registered = subscription != 0;

    if (subscription) {
        frame->Raise();
        frame->SetFocus();
        canvas->SetFocus();
        wxTheApp->Yield(true);

        const wxPoint first_local = usable_points[0];
        const wxPoint first_global = canvas->ClientToScreen(first_local);
        result.mouse_move_generated = simulator.MouseMove(first_global);
        wxTheApp->Yield(true);
        wxTheApp->ProcessIdle();

        // wxUIActionSimulator reports success under Xvfb but does not always
        // cause wxGTK to dispatch mouse/key event objects to GL child windows.
        // Process real wx event objects through the target canvas handler so
        // the production per-window canvas binding sees the same event path
        // as native input and can explicitly pass or consume it.
        const int native_motion_before_dispatch = native_handlers.motion_count;
        wxMouseEvent motion(wxEVT_MOTION);
        motion.SetEventObject(canvas);
        motion.SetPosition(first_local);
        const bool motion_dispatched = canvas->ProcessWindowEvent(motion);
        const bool motion_passed_to_native = native_handlers.motion_count == native_motion_before_dispatch + 1;

        // Dispatch return values are recorded separately from delivery: the downstream
        // wx handler sentinel is the assertion that an unconsumed event propagated.
        const int native_enter_before_dispatch = native_handlers.enter_count;
        probe.pointer_enter_seen = false;
        probe.pointer_enter_coordinates_ok = false;
        wxMouseEvent pointer_enter(wxEVT_ENTER_WINDOW);
        pointer_enter.SetEventObject(canvas);
        pointer_enter.SetPosition(first_local);
        // Both handlers intentionally call Skip(): callback delivery and the
        // downstream sentinel prove pass-through. Keep the ProcessWindowEvent
        // return value for diagnostics only; it reports consumption, not
        // whether skipped handlers ran, so the sentinel count is authoritative.
        enter_dispatch_result = canvas->ProcessWindowEvent(pointer_enter);
        const bool enter_passed_to_native = native_handlers.enter_count == native_enter_before_dispatch + 1;

        const int native_leave_before_dispatch = native_handlers.leave_count;
        probe.pointer_leave_seen = false;
        probe.pointer_leave_coordinates_ok = false;
        wxMouseEvent pointer_leave(wxEVT_LEAVE_WINDOW);
        pointer_leave.SetEventObject(canvas);
        pointer_leave.SetPosition(first_local);
        leave_dispatch_result = canvas->ProcessWindowEvent(pointer_leave);
        const bool leave_passed_to_native = native_handlers.leave_count == native_leave_before_dispatch + 1;

        wxMouseEvent right_down(wxEVT_RIGHT_DOWN);
        right_down.SetEventObject(canvas);
        right_down.SetPosition(first_local);
        right_down.SetRightDown(true);
        const bool right_down_dispatched = canvas->ProcessWindowEvent(right_down);
        result.right_click_generated = right_down_dispatched;
        const bool right_down_stopped_before_native = native_handlers.right_down_count == 0;
        // The callback displays a real native wxMenu and uses the timer above
        // to send Escape into GTK's nested menu loop before returning.
        popup_dismiss_timer.StopDismissal();

        // A separate right-click pair returns 0 from the KUA callback. Both
        // down and up must reach the downstream native wx/KiCad event chain.
        const int right_down_before_passthrough = native_handlers.right_down_count;
        wxMouseEvent right_down_passthrough(wxEVT_RIGHT_DOWN);
        right_down_passthrough.SetEventObject(canvas);
        right_down_passthrough.SetPosition(usable_points[1]);
        right_down_passthrough.SetRightDown(true);
        canvas->ProcessWindowEvent(right_down_passthrough);
        const bool right_down_passthrough_reached_native =
            native_handlers.right_down_count == right_down_before_passthrough + 1;

        const int right_up_before_passthrough = native_handlers.right_up_count;
        wxMouseEvent right_up_passthrough(wxEVT_RIGHT_UP);
        right_up_passthrough.SetEventObject(canvas);
        right_up_passthrough.SetPosition(usable_points[1]);
        canvas->ProcessWindowEvent(right_up_passthrough);
        const bool right_up_passthrough_reached_native =
            native_handlers.right_up_count == right_up_before_passthrough + 1;
        result.right_click_passthrough_reached_native =
            result.right_down_passthrough_seen && result.right_up_passthrough_seen &&
            right_down_passthrough_reached_native && right_up_passthrough_reached_native;
        result.key_generated = false;

        canvas->SetFocus();
        wxTheApp->Yield(true);
        wxKeyEvent key_down(wxEVT_KEY_DOWN);
        key_down.SetEventObject(canvas);
        key_down.m_keyCode = WXK_F13;
        const bool key_dispatched = canvas->ProcessWindowEvent(key_down);
        result.key_generated = key_dispatched;
        const bool key_stopped_before_native = native_handlers.key_down_count == 0;

        const int callback_count_before_unsubscribe = probe.callback_count;
        result.unsubscribe_ok = state.host->graphics->ui_canvas_input_unsubscribe(subscription) == 1;
        result.stale_unsubscribe_result = state.host->graphics->ui_canvas_input_unsubscribe(subscription);

        const wxPoint second_local = usable_points[1];
        const int native_motion_before_unsubscribe = native_handlers.motion_count;
        wxMouseEvent motion_after_unsubscribe(wxEVT_MOTION);
        motion_after_unsubscribe.SetEventObject(canvas);
        motion_after_unsubscribe.SetPosition(second_local);
        canvas->ProcessWindowEvent(motion_after_unsubscribe);
        result.motion_after_unsubscribe_reached_native =
            native_handlers.motion_count == native_motion_before_unsubscribe + 1;
        result.callbacks_stopped = probe.callback_count == callback_count_before_unsubscribe;

        result.input_ops_ok = result.subscription_registered && motion_dispatched && motion_passed_to_native &&
                              result.pointer_move_seen && result.pointer_coordinates_ok && probe.pointer_enter_seen &&
                              probe.pointer_enter_coordinates_ok && enter_passed_to_native &&
                              probe.pointer_leave_seen && probe.pointer_leave_coordinates_ok &&
                              leave_passed_to_native && right_down_dispatched && result.right_down_seen &&
                              result.popup_timer_started && result.popup_timer_fired && result.popup_result == 1 &&
                              result.right_down_consumed && right_down_stopped_before_native &&
                              result.right_click_passthrough_reached_native && key_dispatched && result.key_down_seen &&
                              result.key_down_consumed && key_stopped_before_native && result.unsubscribe_ok &&
                              result.stale_unsubscribe_result == -1 && result.motion_after_unsubscribe_reached_native &&
                              result.callbacks_stopped;
    }

    const bool enter_handler_removed = canvas->Unbind(wxEVT_ENTER_WINDOW, on_enter);
    const bool leave_handler_removed = canvas->Unbind(wxEVT_LEAVE_WINDOW, on_leave);
    const bool motion_handler_removed = canvas->Unbind(wxEVT_MOTION, on_motion);
    const bool right_handler_removed = canvas->Unbind(wxEVT_RIGHT_DOWN, on_right_down);
    const bool right_up_handler_removed = canvas->Unbind(wxEVT_RIGHT_UP, on_right_up);
    const bool key_handler_removed = canvas->Unbind(wxEVT_KEY_DOWN, on_key_down);
    native_handler_removed = enter_handler_removed && leave_handler_removed && motion_handler_removed &&
                             right_handler_removed && right_up_handler_removed && key_handler_removed;
    result.input_ops_ok = result.input_ops_ok && native_handler_removed;

    const int32_t menu_destroyed = menu ? state.host->menus->ui_menu_destroy(menu) : -1;
    const int32_t stale_menu_count = menu ? state.host->menus->ui_menu_get_item_count(menu) : -2;
    result.input_ops_ok = result.input_ops_ok && menu_destroyed == 1 && stale_menu_count == -1;

    const bool overlay_numeric_ok = run_overlay_nonfinite_smoke(state, context);
    result.input_ops_ok = result.input_ops_ok && overlay_numeric_ok;

    char details[832]{};
    std::snprintf(details, sizeof(details),
                  "subscribed=%d|hit_test=%d|move=%d|coordinates=%d|pointer_enter=%d|pointer_leave=%d|"
                  "enter_coordinates=%d|leave_coordinates=%d|enter_passed=%d|leave_passed=%d|"
                  "enter_event_result=%d|leave_event_result=%d|right_down=%d|popup_timer=%d|"
                  "popup_timer_fired=%d|popup_result=%d|right_consumed=%d|"
                  "right_pass_down=%d|right_pass_up=%d|right_pass_native=%d|key_down=%d|"
                  "key_consumed=%d|unsubscribed=%d|stale_unsubscribe=%d|motion_after_unsubscribe_native=%d|"
                  "callbacks_stopped=%d|"
                  "mouse_move_generated=%d|right_click_generated=%d|key_generated=%d|"
                  "native_motion=%d|native_right_down=%d|native_right_up=%d|native_key_down=%d|handler_removed=%d|"
                  "menu_destroyed=%d|stale_menu=%d|callbacks=%d|overlay_numeric=%d|input_ok=%d",
                  result.subscription_registered ? 1 : 0, result.hit_test_ok ? 1 : 0, result.pointer_move_seen ? 1 : 0,
                  result.pointer_coordinates_ok ? 1 : 0, probe.pointer_enter_seen ? 1 : 0,
                  probe.pointer_leave_seen ? 1 : 0, probe.pointer_enter_coordinates_ok ? 1 : 0,
                  probe.pointer_leave_coordinates_ok ? 1 : 0, native_handlers.enter_count > 0 ? 1 : 0,
                  native_handlers.leave_count > 0 ? 1 : 0, enter_dispatch_result ? 1 : 0, leave_dispatch_result ? 1 : 0,
                  result.right_down_seen ? 1 : 0, result.popup_timer_started ? 1 : 0, result.popup_timer_fired ? 1 : 0,
                  result.popup_result, result.right_down_consumed ? 1 : 0, result.right_down_passthrough_seen ? 1 : 0,
                  result.right_up_passthrough_seen ? 1 : 0, result.right_click_passthrough_reached_native ? 1 : 0,
                  result.key_down_seen ? 1 : 0, result.key_down_consumed ? 1 : 0, result.unsubscribe_ok ? 1 : 0,
                  result.stale_unsubscribe_result, result.motion_after_unsubscribe_reached_native ? 1 : 0,
                  result.callbacks_stopped ? 1 : 0, result.mouse_move_generated ? 1 : 0,
                  result.right_click_generated ? 1 : 0, result.key_generated ? 1 : 0, native_handlers.motion_count,
                  native_handlers.right_down_count, native_handlers.right_up_count, native_handlers.key_down_count,
                  native_handler_removed ? 1 : 0, menu_destroyed, stale_menu_count, probe.callback_count,
                  overlay_numeric_ok ? 1 : 0, result.input_ops_ok ? 1 : 0);
    record(result.input_ops_ok ? "canvas-input-smoke-ok" : "canvas-input-smoke-failed",
           context ? context->editor_kind : KUA_EDITOR_UNKNOWN, details);
#else
    (void)state;
    (void)context;
    (void)frame_window;
#endif
    return result;
}

} // namespace kua::smoke

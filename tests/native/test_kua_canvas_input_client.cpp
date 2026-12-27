#include <kicad_unstable_api/canvas_input_client.hpp>

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <utility>

namespace
{
constexpr std::uint64_t kFrame = UINT64_C(0x1020304050607080);
constexpr std::uint64_t kSubscription = UINT64_C(0x8877665544332211);

KUA_UiCanvasInputCallback g_callback{};
void* g_user_data{};
std::uint64_t g_last_frame{};
std::uint64_t g_last_token{};
std::int32_t g_unsubscribe_result{1};
int g_subscribe_calls{};
int g_unsubscribe_calls{};

std::uint64_t fake_subscribe(std::uint64_t frame, KUA_UiCanvasInputCallback callback, void* user_data)
{
    ++g_subscribe_calls;
    g_last_frame = frame;
    g_callback = callback;
    g_user_data = user_data;
    return callback && user_data ? kSubscription : 0;
}

std::int32_t fake_unsubscribe(std::uint64_t token)
{
    ++g_unsubscribe_calls;
    g_last_token = token;
    if (g_unsubscribe_result == 1 || g_unsubscribe_result == -1) {
        g_callback = nullptr;
        g_user_data = nullptr;
    }
    return g_unsubscribe_result;
}

KUA_GraphicsApi make_graphics()
{
    KUA_GraphicsApi graphics{};
    graphics.ui_canvas_input_subscribe = fake_subscribe;
    graphics.ui_canvas_input_unsubscribe = fake_unsubscribe;
    return graphics;
}

KUA_UiCanvasInputEvent right_click_event()
{
    KUA_UiCanvasInputEvent event{};
    event.event_kind = KUA_UI_CANVAS_RIGHT_DOWN;
    event.modifiers = KUA_UI_CANVAS_MOD_SHIFT | KUA_UI_CANVAS_MOD_CONTROL;
    event.buttons = KUA_UI_CANVAS_BUTTON_RIGHT;
    event.screen_x = 410;
    event.screen_y = 275;
    event.canvas_x = 120;
    event.canvas_y = 90;
    event.world_x = 123456.5;
    event.world_y = -98765.25;
    return event;
}

bool same(double lhs, double rhs)
{
    return std::abs(lhs - rhs) < 1e-9;
}

} // namespace

int main()
{
    using kua::canvas_input_event_kind;
    using kua::canvas_input_subscription;
    using kua::canvas_input_unsubscribe_result;
    using kua::editor_frame_handle;
    using kua::observe_canvas_input;

    auto null_host = observe_canvas_input(nullptr, editor_frame_handle(kFrame),
                                          [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    if (null_host)
        return 1;

    KUA_GraphicsApi missing_unsubscribe{};
    missing_unsubscribe.ui_canvas_input_subscribe = fake_subscribe;
    KUA_HostApi missing_unsubscribe_host{};
    missing_unsubscribe_host.abi_version = KUA_EXTENSION_ABI_V1;
    missing_unsubscribe_host.graphics = &missing_unsubscribe;
    if (observe_canvas_input(&missing_unsubscribe_host, editor_frame_handle(kFrame),
                             [](editor_frame_handle, const kua::canvas_input_event&) { return false; }) ||
        g_subscribe_calls != 0)
        return 2;

    KUA_GraphicsApi graphics = make_graphics();
    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.graphics = &graphics;

    KUA_HostApi wrong_version = host;
    wrong_version.abi_version = 0;
    if (observe_canvas_input(&wrong_version, editor_frame_handle(kFrame),
                             [](editor_frame_handle, const kua::canvas_input_event&) { return false; }) ||
        g_subscribe_calls != 0)
        return 3;

    if (observe_canvas_input(&host, editor_frame_handle{}, 
                             [](editor_frame_handle, const kua::canvas_input_event&) { return false; }) ||
        observe_canvas_input(&host, editor_frame_handle(kFrame), {}) || g_subscribe_calls != 0)
        return 4;

    int callbacks{};
    kua::canvas_input_event saved{};
    auto subscription = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [&](editor_frame_handle frame, const kua::canvas_input_event& event) {
            ++callbacks;
            if (frame.value() != kFrame)
                return false;
            saved = event;
            return event.event_kind == canvas_input_event_kind::right_down;
        });
    if (!subscription || subscription.token().value() != kSubscription || subscription.frame().value() != kFrame ||
        g_subscribe_calls != 1 || g_last_frame != kFrame || !g_callback || !g_user_data)
        return 5;

    KUA_UiCanvasInputEvent event = right_click_event();
    if (g_callback(kFrame + 1, &event, g_user_data) != 0 || callbacks != 0)
        return 6;
    if (g_callback(kFrame, nullptr, g_user_data) != 0 || callbacks != 0)
        return 7;
    if (g_callback(kFrame, &event, g_user_data) != 1 || callbacks != 1)
        return 8;
    if (saved.event_kind != canvas_input_event_kind::right_down || saved.screen_x != 410 ||
        saved.screen_y != 275 || saved.canvas_x != 120 || saved.canvas_y != 90 ||
        !same(saved.world_x, 123456.5) || !same(saved.world_y, -98765.25) ||
        !kua::has_modifier(saved, kua::canvas_input_modifier::shift) ||
        !kua::has_modifier(saved, kua::canvas_input_modifier::control) ||
        !kua::has_button(saved, kua::canvas_input_button::right))
        return 9;

    // The C event buffer may be reused immediately after dispatch; the C++
    // callback saw a value copy, not a retained pointer to that buffer.
    event.screen_x = -1;
    event.world_x = 0.0;
    if (saved.screen_x != 410 || !same(saved.world_x, 123456.5))
        return 10;

    event.event_kind = KUA_UI_CANVAS_POINTER_MOVE;
    if (g_callback(kFrame, &event, g_user_data) != 0 || callbacks != 2)
        return 11;

    // A thrown extension callback is contained at the C ABI boundary and is
    // equivalent to a non-consuming handler.
    auto throwing = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) -> bool {
            throw std::runtime_error("test callback failure");
        });
    if (!throwing || !g_callback)
        return 12;
    if (g_callback(kFrame, &event, g_user_data) != 0)
        return 13;
    if (throwing.reset() != canvas_input_unsubscribe_result::unsubscribed)
        return 14;

    // The owner enforces the GUI thread before asking the host to unsubscribe.
    auto thread_checked = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    if (!thread_checked)
        return 15;
    canvas_input_unsubscribe_result off_thread = canvas_input_unsubscribe_result::unsubscribed;
    std::thread wrong_thread([&] { off_thread = thread_checked.reset(); });
    wrong_thread.join();
    if (off_thread != canvas_input_unsubscribe_result::error || g_unsubscribe_calls != 2 ||
        !thread_checked || !g_callback)
        return 16;
    g_unsubscribe_result = 0;
    if (thread_checked.reset() != canvas_input_unsubscribe_result::error || !thread_checked || !g_callback)
        return 17;
    g_unsubscribe_result = 1;
    if (thread_checked.reset() != canvas_input_unsubscribe_result::unsubscribed || thread_checked ||
        g_last_token != kSubscription)
        return 18;

    // Move construction transfers the callback context without changing the
    // user-data address registered with the host.
    auto original = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    if (!original)
        return 19;
    void* original_user_data = g_user_data;
    canvas_input_subscription moved(std::move(original));
    if (original || !moved || g_user_data != original_user_data)
        return 20;
    if (moved.reset() != canvas_input_unsubscribe_result::unsubscribed || moved)
        return 21;

    // Move assignment first disposes the destination's token, then adopts the
    // source token and its stable callback context.
    auto destination = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    auto source = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    if (!destination || !source)
        return 22;
    void* source_user_data = g_user_data;
    destination = std::move(source);
    if (!destination || source || g_user_data != source_user_data ||
        destination.reset() != canvas_input_unsubscribe_result::unsubscribed)
        return 23;

    // Reset remains safe when the host already revoked a token with its
    // documented unknown/stale-token result.
    auto revoked = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    if (!revoked)
        return 24;
    g_unsubscribe_result = -1;
    if (revoked.reset() != canvas_input_unsubscribe_result::already_inactive || revoked)
        return 25;

    // A callback can unsubscribe itself. The trampoline retains a shared
    // callable copy until dispatch returns, even though reset destroys the
    // registration's callback context.
    canvas_input_subscription self_unsubscribe;
    self_unsubscribe = observe_canvas_input(
        &host, editor_frame_handle(kFrame),
        [&](editor_frame_handle, const kua::canvas_input_event&) {
            return self_unsubscribe.reset() == canvas_input_unsubscribe_result::unsubscribed;
        });
    if (!self_unsubscribe || !g_callback)
        return 26;
    g_unsubscribe_result = 1;
    event = right_click_event();
    if (g_callback(kFrame, &event, g_user_data) != 1 || self_unsubscribe)
        return 27;

    // Destruction performs the same GUI-thread unsubscription automatically.
    {
        auto automatic = observe_canvas_input(
            &host, editor_frame_handle(kFrame),
            [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
        if (!automatic || !g_callback)
            return 28;
    }
    if (g_callback || g_user_data)
        return 29;

    return 0;
}

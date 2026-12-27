#include <kicad_unstable_api/canvas_input_client.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <thread>
#include <utility>

namespace
{
constexpr std::uint64_t kFrame = UINT64_C(0x1020304050607080);
constexpr std::size_t kMaxSubscriptions = 32;

struct SubscriptionSlot
{
    std::uint64_t token{};
    std::uint64_t frame{};
    KUA_UiCanvasInputCallback callback{};
    void* user_data{};
    bool active{};
};

std::array<SubscriptionSlot, kMaxSubscriptions> g_slots{};
std::uint64_t g_next_token = UINT64_C(0x8877665544332200);
std::uint64_t g_last_frame{};
std::uint64_t g_last_token{};
std::int32_t g_forced_unsubscribe_result{1};
int g_subscribe_calls{};
int g_unsubscribe_calls{};

SubscriptionSlot* find_slot(std::uint64_t token)
{
    for (auto& slot : g_slots) {
        if (slot.token == token)
            return &slot;
    }
    return nullptr;
}

std::uint64_t fake_subscribe(std::uint64_t frame, KUA_UiCanvasInputCallback callback, void* user_data)
{
    ++g_subscribe_calls;
    g_last_frame = frame;
    if (frame == 0 || !callback || !user_data)
        return 0;

    for (auto& slot : g_slots) {
        if (!slot.active) {
            slot = {++g_next_token, frame, callback, user_data, true};
            return slot.token;
        }
    }

    return 0;
}

std::int32_t fake_unsubscribe(std::uint64_t token)
{
    ++g_unsubscribe_calls;
    g_last_token = token;
    SubscriptionSlot* slot = find_slot(token);
    if (!slot || !slot->active)
        return -1;
    if (g_forced_unsubscribe_result != 1)
        return g_forced_unsubscribe_result;

    slot->active = false;
    return 1;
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

std::int32_t dispatch(std::uint64_t token, const KUA_UiCanvasInputEvent* event, std::uint64_t frame = kFrame)
{
    SubscriptionSlot* slot = find_slot(token);
    if (!slot || !slot->active || !slot->callback)
        return -999;

    // Copy the callback address and user-data token before invoking it. A
    // callback may unsubscribe itself and make the slot inactive in dispatch.
    const auto callback = slot->callback;
    void* const user_data = slot->user_data;
    return callback(frame, event, user_data);
}

bool active(std::uint64_t token)
{
    const SubscriptionSlot* slot = find_slot(token);
    return slot && slot->active;
}

bool same(double lhs, double rhs) { return std::abs(lhs - rhs) < 1e-9; }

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
    auto subscription = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                             [&](editor_frame_handle frame, const kua::canvas_input_event& event) {
                                                 ++callbacks;
                                                 if (frame.value() != kFrame)
                                                     return false;
                                                 saved = event;
                                                 return event.event_kind == canvas_input_event_kind::right_down;
                                             });
    const auto subscription_token = subscription.token().value();
    if (!subscription || !subscription_token || subscription.frame().value() != kFrame || g_subscribe_calls != 1 ||
        g_last_frame != kFrame || !active(subscription_token))
        return 5;

    KUA_UiCanvasInputEvent event = right_click_event();
    if (dispatch(subscription_token, &event, kFrame + 1) != 0 || callbacks != 0)
        return 6;
    if (dispatch(subscription_token, nullptr) != 0 || callbacks != 0)
        return 7;
    if (dispatch(subscription_token, &event) != 1 || callbacks != 1)
        return 8;
    if (saved.event_kind != canvas_input_event_kind::right_down || saved.screen_x != 410 || saved.screen_y != 275 ||
        saved.canvas_x != 120 || saved.canvas_y != 90 || !same(saved.world_x, 123456.5) ||
        !same(saved.world_y, -98765.25) || !kua::has_modifier(saved, kua::canvas_input_modifier::shift) ||
        !kua::has_modifier(saved, kua::canvas_input_modifier::control) ||
        !kua::has_button(saved, kua::canvas_input_button::right))
        return 9;

    // The C event buffer may be reused immediately after dispatch; the C++
    // callback saw a value copy, not a retained pointer to that buffer.
    event.screen_x = -1;
    event.world_x = 0.0;
    if (saved.screen_x != 410 || !same(saved.world_x, 123456.5))
        return 10;

    event.event_kind = static_cast<std::uint32_t>(999);
    if (dispatch(subscription_token, &event) != 0 || saved.event_kind != static_cast<canvas_input_event_kind>(999))
        return 11;
    if (subscription.reset() != canvas_input_unsubscribe_result::unsubscribed || active(subscription_token) ||
        subscription || g_last_token != subscription_token)
        return 12;

    // Callback exceptions must not escape through the C ABI boundary.
    auto throwing = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                         [](editor_frame_handle, const kua::canvas_input_event&) -> bool {
                                             throw std::runtime_error("test callback failure");
                                         });
    const auto throwing_token = throwing.token().value();
    event = right_click_event();
    if (!throwing || dispatch(throwing_token, &event) != 0 ||
        throwing.reset() != canvas_input_unsubscribe_result::unsubscribed)
        return 13;

    // The owner enforces the creation thread before asking the host to unsubscribe.
    auto thread_checked = observe_canvas_input(
        &host, editor_frame_handle(kFrame), [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    const auto thread_token = thread_checked.token().value();
    if (!thread_checked)
        return 14;
    const int unsubscribe_calls_before_thread_check = g_unsubscribe_calls;
    canvas_input_unsubscribe_result off_thread = canvas_input_unsubscribe_result::unsubscribed;
    std::thread wrong_thread([&] { off_thread = thread_checked.reset(); });
    wrong_thread.join();
    if (off_thread != canvas_input_unsubscribe_result::error ||
        g_unsubscribe_calls != unsubscribe_calls_before_thread_check || !thread_checked || !active(thread_token))
        return 15;
    g_forced_unsubscribe_result = 0;
    if (thread_checked.reset() != canvas_input_unsubscribe_result::error || !thread_checked || !active(thread_token))
        return 16;
    g_forced_unsubscribe_result = 1;
    if (thread_checked.reset() != canvas_input_unsubscribe_result::unsubscribed || thread_checked ||
        active(thread_token))
        return 17;

    // Move construction transfers the callback context without changing the
    // address registered with the host.
    auto original = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                         [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    const auto original_token = original.token().value();
    SubscriptionSlot* original_slot = find_slot(original_token);
    void* const original_user_data = original_slot ? original_slot->user_data : nullptr;
    canvas_input_subscription moved(std::move(original));
    if (original || !moved || !original_user_data || find_slot(original_token)->user_data != original_user_data ||
        dispatch(original_token, &event) != 0 || moved.reset() != canvas_input_unsubscribe_result::unsubscribed)
        return 18;

    // Move assignment must preserve both owners when the destination's
    // unsubscribe is rejected. A later successful retry can then transfer
    // the source token and its stable callback context.
    auto destination = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                            [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    auto source = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                       [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    const auto destination_token = destination.token().value();
    const auto source_token = source.token().value();
    SubscriptionSlot* source_slot = find_slot(source_token);
    void* const source_user_data = source_slot ? source_slot->user_data : nullptr;
    if (!destination || !source || !source_user_data)
        return 19;
    g_forced_unsubscribe_result = 0;
    destination = std::move(source);
    if (!destination || !source || !active(destination_token) || !active(source_token))
        return 20;
    g_forced_unsubscribe_result = 1;
    destination = std::move(source);
    if (!destination || source || active(destination_token) || !active(source_token) ||
        find_slot(source_token)->user_data != source_user_data || dispatch(source_token, &event) != 0 ||
        destination.reset() != canvas_input_unsubscribe_result::unsubscribed)
        return 21;

    // A host rejection is not assumed to be proof of revocation. Keep the
    // owner/context until an explicit successful retry confirms removal.
    auto rejected = observe_canvas_input(&host, editor_frame_handle(kFrame),
                                         [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
    const auto rejected_token = rejected.token().value();
    g_forced_unsubscribe_result = -1;
    if (rejected.reset() != canvas_input_unsubscribe_result::error || !rejected || !active(rejected_token))
        return 22;
    g_forced_unsubscribe_result = 1;
    if (rejected.reset() != canvas_input_unsubscribe_result::unsubscribed || rejected || active(rejected_token))
        return 23;

    // A callback can unsubscribe itself. The trampoline retains a shared
    // callable copy until dispatch returns, even though reset destroys the
    // registration's callback context.
    canvas_input_subscription self_unsubscribe;
    self_unsubscribe = observe_canvas_input(
        &host, editor_frame_handle(kFrame), [&](editor_frame_handle, const kua::canvas_input_event&) {
            return self_unsubscribe.reset() == canvas_input_unsubscribe_result::unsubscribed;
        });
    const auto self_token = self_unsubscribe.token().value();
    if (!self_unsubscribe || dispatch(self_token, &event) != 1 || self_unsubscribe || active(self_token))
        return 24;

    // Destruction performs the same GUI-thread unsubscription automatically.
    std::uint64_t automatic_token{};
    {
        auto automatic =
            observe_canvas_input(&host, editor_frame_handle(kFrame),
                                 [](editor_frame_handle, const kua::canvas_input_event&) { return false; });
        automatic_token = automatic.token().value();
        if (!automatic || !active(automatic_token))
            return 25;
    }
    if (active(automatic_token))
        return 26;

    return 0;
}

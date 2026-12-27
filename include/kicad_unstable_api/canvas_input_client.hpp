#ifndef KICAD_UNSTABLE_API_CANVAS_INPUT_CLIENT_HPP
#define KICAD_UNSTABLE_API_CANVAS_INPUT_CLIENT_HPP

/**
 * @file canvas_input_client.hpp
 * @brief RAII C++ subscription to native GAL canvas pointer and keyboard events.
 *
 * @details This header wraps the existing KUA_GraphicsApi canvas-input
 * subscribe/unsubscribe pair. It copies the short-lived C event snapshot into
 * a C++ value and contains exceptions thrown by extension callbacks. It adds
 * no C ABI entries and exposes no wxWidgets, GAL or KiCad object pointers.
 *
 * @page kua_canvas_input_client C++ native canvas input subscription
 * @brief Subscribe to pointer and keyboard events on one editor's GAL canvas.
 *
 * @section kua_canvas_input_lifetime Lifetime and threading
 *
 * `observe_canvas_input()` returns a move-only subscription owner. Destroy it
 * or call `reset()` on the same GUI thread that created it. Reset removes the
 * native event handlers before releasing the callback context. A successful
 * `reset()` returns `unsubscribed`; `already_inactive` means the host had
 * already revoked the token (for example during editor destruction).
 *
 * The callback runs synchronously on the KiCad GUI thread before normal canvas
 * handling. Keep it short and do not block. Returning true consumes the event;
 * returning false lets KiCad handle it normally. Exceptions are contained and
 * treated as false. Resetting the subscription from inside its own callback
 * is supported.
 *
 * If reset is attempted from another thread, it returns `error` without
 * touching the host. A destructor on that wrong thread deliberately retains
 * the callback context rather than leave a dangling user-data pointer. The
 * callback may therefore remain active until the host revokes it; any objects
 * referenced by the handler must outlive that interval. Prefer value captures
 * and always reset on the creating GUI thread. Do not move a live subscription
 * between GUI threads.
 *
 * The host snapshots and revalidates matching subscription tokens before
 * dispatching callbacks, so the current subscription can safely reset itself
 * or another subscription from a callback. The trampoline retains the callable
 * while it runs, even if its owner resets during invocation.
 *
 * @section kua_canvas_input_values Event values
 *
 * `canvas_input_event` owns a copy of the native event fields. Screen
 * coordinates are desktop pixels, canvas coordinates are relative to the GAL
 * canvas client area, and world coordinates are KiCad internal units (IU).
 * Modifier and button values are bit masks. The event-kind enum preserves the
 * numeric values from the C ABI, including future unknown values.
 *
 * @section kua_canvas_input_example Example
 *
 * @code{.cpp}
 * auto subscription = kua::observe_canvas_input(
 *     host, editor_frame,
 *     [](kua::editor_frame_handle, const kua::canvas_input_event& event) {
 *         if (event.event_kind == kua::canvas_input_event_kind::right_down) {
 *             // Record or show extension-owned UI using copied coordinates.
 *         }
 *         return false; // Preserve KiCad's normal canvas behavior.
 *     });
 * @endcode
 *
 * @see KUA_GraphicsApi::ui_canvas_input_subscribe
 * @see KUA_GraphicsApi::ui_canvas_input_unsubscribe
 * @see examples/cpp/canvas-input/canvas_input.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <thread>
#include <utility>

namespace kua
{

/** @brief Native GAL canvas input event kinds copied from the versioned C ABI. */
enum class canvas_input_event_kind : std::uint32_t
{
    pointer_enter = KUA_UI_CANVAS_POINTER_ENTER,
    pointer_leave = KUA_UI_CANVAS_POINTER_LEAVE,
    pointer_move = KUA_UI_CANVAS_POINTER_MOVE,
    left_down = KUA_UI_CANVAS_LEFT_DOWN,
    left_up = KUA_UI_CANVAS_LEFT_UP,
    left_double_click = KUA_UI_CANVAS_LEFT_DOUBLE_CLICK,
    middle_down = KUA_UI_CANVAS_MIDDLE_DOWN,
    middle_up = KUA_UI_CANVAS_MIDDLE_UP,
    middle_double_click = KUA_UI_CANVAS_MIDDLE_DOUBLE_CLICK,
    right_down = KUA_UI_CANVAS_RIGHT_DOWN,
    right_up = KUA_UI_CANVAS_RIGHT_UP,
    right_double_click = KUA_UI_CANVAS_RIGHT_DOUBLE_CLICK,
    wheel = KUA_UI_CANVAS_WHEEL,
    key_down = KUA_UI_CANVAS_KEY_DOWN,
    key_up = KUA_UI_CANVAS_KEY_UP,
    key_char = KUA_UI_CANVAS_KEY_CHAR,
    key_char_hook = KUA_UI_CANVAS_KEY_CHAR_HOOK
};

/** @brief Modifier bits carried by a native canvas input event. */
enum class canvas_input_modifier : std::uint32_t
{
    shift = KUA_UI_CANVAS_MOD_SHIFT,
    control = KUA_UI_CANVAS_MOD_CONTROL,
    alt = KUA_UI_CANVAS_MOD_ALT,
    meta = KUA_UI_CANVAS_MOD_META
};

/** @brief Mouse-button bits carried by a native canvas input event. */
enum class canvas_input_button : std::uint32_t
{
    left = KUA_UI_CANVAS_BUTTON_LEFT,
    middle = KUA_UI_CANVAS_BUTTON_MIDDLE,
    right = KUA_UI_CANVAS_BUTTON_RIGHT
};

/**
 * @brief Owned value snapshot of one native GAL canvas input event.
 *
 * @details The corresponding C ABI event pointer is borrowed only for the
 * duration of the host callback. This value copies every field and can be
 * retained by an extension. Unknown event-kind values are preserved.
 *
 * @see canvas_input_event_kind
 */
struct canvas_input_event final
{
    canvas_input_event_kind event_kind{};
    std::uint32_t modifiers{};
    std::uint32_t buttons{};
    std::int32_t screen_x{};
    std::int32_t screen_y{};
    std::int32_t canvas_x{};
    std::int32_t canvas_y{};
    double world_x{};
    double world_y{};
    std::int32_t wheel_rotation{};
    std::int32_t wheel_delta{};
    std::int32_t key_code{};
};

/** @brief Test whether an event contains a modifier bit. */
[[nodiscard]] constexpr bool has_modifier(const canvas_input_event& event,
                                          canvas_input_modifier modifier) noexcept
{
    return (event.modifiers & static_cast<std::uint32_t>(modifier)) != 0;
}

/** @brief Test whether a mouse-button state bit is set. */
[[nodiscard]] constexpr bool has_button(const canvas_input_event& event,
                                         canvas_input_button button) noexcept
{
    return (event.buttons & static_cast<std::uint32_t>(button)) != 0;
}

/**
 * @brief Result of removing a native canvas input subscription.
 *
 * @details The C ABI returns 1 when a token is removed and -1 for an unknown or
 * stale token, or a call from the wrong thread. The C++ owner checks its
 * creating thread first, so -1 means the host has already made the token
 * inactive. Zero and unexpected results are errors and leave the owner intact
 * so reset can be retried.
 */
enum class canvas_input_unsubscribe_result : std::int32_t
{
    error = -1,
    already_inactive = 0,
    unsubscribed = 1
};

/**
 * @brief C++ callback invoked for a copied native canvas input event.
 *
 * @details Return true to consume the native event, or false to preserve
 * KiCad's normal input handling. The callback runs on the owning editor's GUI
 * thread and must not block. Exceptions are caught and treated as false.
 */
using canvas_input_handler =
    std::function<bool(editor_frame_handle, const canvas_input_event&)>;

namespace detail
{
struct canvas_input_callback_state final
{
    canvas_input_callback_state(editor_frame_handle frame_handle,
                                std::shared_ptr<const canvas_input_handler> callback)
        : frame(frame_handle), handler(std::move(callback))
    {}

    editor_frame_handle frame;
    std::shared_ptr<const canvas_input_handler> handler;
};

[[nodiscard]] inline canvas_input_event copy_canvas_input_event(const KUA_UiCanvasInputEvent& event) noexcept
{
    return {
        static_cast<canvas_input_event_kind>(event.event_kind),
        event.modifiers,
        event.buttons,
        event.screen_x,
        event.screen_y,
        event.canvas_x,
        event.canvas_y,
        event.world_x,
        event.world_y,
        event.wheel_rotation,
        event.wheel_delta,
        event.key_code,
    };
}

inline std::int32_t canvas_input_trampoline(std::uint64_t editor_frame,
                                             const KUA_UiCanvasInputEvent* event,
                                             void* user_data) noexcept
{
    auto* state = static_cast<canvas_input_callback_state*>(user_data);
    if (!state || !event || editor_frame != state->frame.value())
        return 0;

    // Retain the callable before invoking it. A callback may reset its own
    // subscription, which destroys callback_state while this dispatch runs.
    const std::shared_ptr<const canvas_input_handler> handler = state->handler;
    if (!handler || !*handler)
        return 0;

    const canvas_input_event copied = copy_canvas_input_event(*event);
    try {
        return (*handler)(editor_frame_handle(editor_frame), copied) ? 1 : 0;
    } catch (...) {
        // C ABI callbacks must not allow a C++ exception to cross the boundary.
        return 0;
    }
}
} // namespace detail

class canvas_input_subscription;

/**
 * @brief Move-only owner of one native GAL canvas input subscription.
 *
 * @details The subscription's callback context remains alive until the host
 * has removed or revoked the token. Use reset() on the creating GUI thread
 * before editor reset/unload. If destruction happens on another thread, the
 * callback context is intentionally retained rather than risking a dangling
 * pointer in a still-registered native callback.
 *
 * @see observe_canvas_input
 * @see KUA_GraphicsApi
 */
class canvas_input_subscription final
{
  public:
    /** @brief Construct an empty subscription owner. */
    canvas_input_subscription() noexcept = default;

    /** @brief Unsubscribe and release the callback context when this is the owner thread. */
    ~canvas_input_subscription() noexcept { dispose_noexcept(); }

    canvas_input_subscription(const canvas_input_subscription&) = delete;
    canvas_input_subscription& operator=(const canvas_input_subscription&) = delete;

    /** @brief Transfer subscription and callback-context ownership without changing the native token. */
    canvas_input_subscription(canvas_input_subscription&& other) noexcept
        : m_graphics(other.m_graphics),
          m_token(other.m_token),
          m_frame(other.m_frame),
          m_state(std::move(other.m_state)),
          m_owner_thread(other.m_owner_thread)
    {
        other.clear_metadata();
    }

    /**
     * @brief Unsubscribe any current token, then take ownership of another subscription.
     *
     * @details If the current token cannot be removed, its callback context is
     * retained to keep any native callback user_data valid.
     */
    canvas_input_subscription& operator=(canvas_input_subscription&& other) noexcept
    {
        if (this != &other) {
            dispose_noexcept();
            m_graphics = other.m_graphics;
            m_token = other.m_token;
            m_frame = other.m_frame;
            m_state = std::move(other.m_state);
            m_owner_thread = other.m_owner_thread;
            other.clear_metadata();
        }

        return *this;
    }

    /** @brief Test whether this owner holds a nonzero native subscription token. */
    [[nodiscard]] explicit operator bool() const noexcept
    {
        return m_state != nullptr && static_cast<bool>(m_token);
    }

    /** @brief Return the opaque token; zero when this owner is empty. */
    [[nodiscard]] canvas_input_subscription_token token() const noexcept { return m_token; }

    /** @brief Return the editor frame to which this subscription was attached. */
    [[nodiscard]] editor_frame_handle frame() const noexcept { return m_frame; }

    /**
     * @brief Remove the native callback and release its user-data context.
     *
     * @return unsubscribed when the host removes the token, already_inactive
     * when the host has already revoked it, or error when called off the
     * creating thread or when the host returns an unexpected result. On error
     * the callback context remains owned so reset can be retried.
     */
    [[nodiscard]] canvas_input_unsubscribe_result reset() noexcept
    {
        if (!m_state || !m_token) {
            clear();
            return canvas_input_unsubscribe_result::already_inactive;
        }

        if (m_owner_thread != std::this_thread::get_id() || !m_graphics ||
            !m_graphics->ui_canvas_input_unsubscribe)
            return canvas_input_unsubscribe_result::error;

        const std::int32_t result = m_graphics->ui_canvas_input_unsubscribe(m_token.value());
        if (result == 1) {
            clear();
            return canvas_input_unsubscribe_result::unsubscribed;
        }

        if (result == -1) {
            // The creating thread was checked above; the token is now unknown
            // to the host and cannot deliver another callback.
            clear();
            return canvas_input_unsubscribe_result::already_inactive;
        }

        return canvas_input_unsubscribe_result::error;
    }

  private:
    canvas_input_subscription(const KUA_GraphicsApi* graphics,
                              canvas_input_subscription_token token,
                              editor_frame_handle frame,
                              std::unique_ptr<detail::canvas_input_callback_state> state,
                              std::thread::id owner_thread) noexcept
        : m_graphics(graphics),
          m_token(token),
          m_frame(frame),
          m_state(std::move(state)),
          m_owner_thread(owner_thread)
    {}

    void clear_metadata() noexcept
    {
        m_graphics = nullptr;
        m_token = {};
        m_frame = {};
        m_owner_thread = {};
    }

    void clear() noexcept
    {
        m_state.reset();
        clear_metadata();
    }

    void dispose_noexcept() noexcept
    {
        if (!m_state)
            return;

        if (reset() == canvas_input_unsubscribe_result::error) {
            // A native callback may still hold this address as user_data.
            // Leaking this small context is safer than freeing it prematurely.
            (void)m_state.release();
            clear_metadata();
        }
    }

    const KUA_GraphicsApi* m_graphics{};
    canvas_input_subscription_token m_token{};
    editor_frame_handle m_frame{};
    std::unique_ptr<detail::canvas_input_callback_state> m_state;
    std::thread::id m_owner_thread{};

    friend canvas_input_subscription observe_canvas_input(const KUA_HostApi*,
                                                           editor_frame_handle,
                                                           canvas_input_handler) noexcept;
};

/**
 * @brief Subscribe a C++ callback to native pointer/keyboard events on one editor's GAL canvas.
 *
 * @param host Process-lifetime v1 host descriptor supplied to extension initialization.
 * @param frame Live primary Eeschema/PCB editor frame owning the GAL canvas.
 * @param handler Callback invoked synchronously on the editor GUI thread. Return true to consume an event and false
 * to preserve normal KiCad handling. Exceptions are contained and treated as false.
 * @return Move-only owner of the subscription, or an empty owner when the host/table/callback/frame is unavailable
 * or native registration fails.
 * @see canvas_input_subscription
 * @see KUA_GraphicsApi::ui_canvas_input_subscribe
 * @see examples/cpp/canvas-input/canvas_input.cpp
 */
[[nodiscard]] inline canvas_input_subscription observe_canvas_input(const KUA_HostApi* host,
                                                                      editor_frame_handle frame,
                                                                      canvas_input_handler handler) noexcept
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->graphics || !frame || !handler ||
        !host->graphics->ui_canvas_input_subscribe || !host->graphics->ui_canvas_input_unsubscribe)
        return {};

    const KUA_GraphicsApi* graphics = host->graphics;
    try {
        auto callback = std::make_shared<const canvas_input_handler>(std::move(handler));
        auto state = std::make_unique<detail::canvas_input_callback_state>(frame, std::move(callback));
        const std::uint64_t token =
            graphics->ui_canvas_input_subscribe(frame.value(), detail::canvas_input_trampoline, state.get());
        if (token == 0)
            return {};

        return canvas_input_subscription(graphics,
                                         canvas_input_subscription_token(token),
                                         frame,
                                         std::move(state),
                                         std::this_thread::get_id());
    } catch (...) {
        return {};
    }
}

} // namespace kua

#endif // KICAD_UNSTABLE_API_CANVAS_INPUT_CLIENT_HPP

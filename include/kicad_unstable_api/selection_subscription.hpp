#ifndef KICAD_UNSTABLE_API_SELECTION_SUBSCRIPTION_HPP
#define KICAD_UNSTABLE_API_SELECTION_SUBSCRIPTION_HPP

/**
 * @file selection_subscription.hpp
 * @brief wxWidgets-independent RAII ownership for native selection observers.
 *
 * The selection observer capability belongs to the editor API and has no
 * dependency on the wxWidgets runtime. Keep this header separate from
 * kua.hpp so headless embedded-Python runtimes can own native subscriptions.
 */

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <utility>

namespace kua
{

/**
 * @brief Move-only RAII owner for one native selection-change observer.
 *
 * @details The wrapper stores the opaque observer token and the host's immutable
 * editor capability table; it never owns or extends the lifetime of callback
 * user_data. The callback runs on the KiCad GUI thread. Keep user_data alive
 * until the observer is removed and any callback already in progress has
 * returned. At primary-frame close-begin the host pauses sampling but retains
 * the token while KiCad decides whether to close. If the close is vetoed, the
 * same token remains valid and sampling resumes automatically from a fresh
 * snapshot after event dispatch. If the close is accepted, frame destruction
 * revokes the token. Destruction also revokes a live token. Create, reset,
 * move-assign and destroy this wrapper on the GUI thread while the host is
 * active. A failed reset keeps the token locally so transient removal errors
 * can be retried; move assignment does not overwrite that unresolved token.
 *
 * @code
 * std::vector<kua::selection_subscription> subscriptions;
 * auto changes = kua::observe_selection(host, editor_frame, &on_selection_changed, nullptr);
 * subscriptions.push_back(std::move(changes));
 * // On shutdown, clear the vector on the GUI thread to unsubscribe.
 * subscriptions.clear();
 * @endcode
 *
 * @example examples/cpp/selection_subscription_extension.cpp
 * @see KUA_EditorApi
 * @see examples/cpp/selection_subscription_extension.cpp
 */
class selection_subscription final
{
  public:
    /**
     * @brief Create an empty selection subscription.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription() noexcept = default;

    /**
     * @brief Adopt an opaque token previously returned by ui_selection_observe().
     * @details Adoption succeeds only when the host exposes ui_selection_unobserve().
     * Otherwise this wrapper is empty and the caller retains responsibility for
     * the supplied token.
     * @param host Process-lifetime host descriptor supplied to initialize().
     * @param observer_token Nonzero token returned by the host; zero creates an empty wrapper.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    explicit selection_subscription(const KUA_HostApi* host, std::uint64_t observer_token) noexcept
        : m_editor(host && host->editor && host->editor->ui_selection_unobserve ? host->editor : nullptr),
          m_observer_token(m_editor ? observer_token : 0)
    {}

    /**
     * @brief Transfer an observer token from another subscription wrapper.
     * @param other Source wrapper; it becomes empty after the move.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription(selection_subscription&& other) noexcept
        : m_editor(other.m_editor), m_observer_token(other.m_observer_token)
    {
        other.m_editor = nullptr;
        other.m_observer_token = 0;
    }

    /**
     * @brief Unsubscribe the live token when this wrapper is destroyed.
     * @details Destruction is GUI-thread-only. The host revokes the token when
     * the editor frame is actually destroyed; a vetoed close preserves the
     * token and resumes native sampling automatically.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    ~selection_subscription() noexcept { (void)reset(); }

    /**
     * @brief Copy construction is disabled for observer subscriptions.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription(const selection_subscription&) = delete;

    /**
     * @brief Copy assignment is disabled for observer subscriptions.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription& operator=(const selection_subscription&) = delete;

    /**
     * @brief Move-assign a subscription, first removing the destination's current observer.
     * @param other Source wrapper; it becomes empty when the transfer succeeds.
     * @return This wrapper. If its current observer cannot be removed, it is unchanged.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription& operator=(selection_subscription&& other) noexcept
    {
        if (this == &other || !reset())
            return *this;

        m_editor = other.m_editor;
        m_observer_token = other.m_observer_token;
        other.m_editor = nullptr;
        other.m_observer_token = 0;
        return *this;
    }

    /**
     * @brief Remove this observer from the host.
     * @details Must be called on the KiCad GUI thread. A successful removal
     * prevents future notifications but does not wait for a callback already in
     * progress. Keep observe_selection()'s user_data alive until this returns
     * true and all in-flight callbacks have returned; do not destroy callback
     * state from inside its own callback. A false result leaves the token here
     * so the caller can retry on the GUI thread.
     * @return True when the token was removed or the wrapper was already empty;
     * false when the host API is unavailable or rejects removal (including a
     * token already revoked by editor close).
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    [[nodiscard]] bool reset() noexcept
    {
        if (m_observer_token == 0) {
            m_editor = nullptr;
            return true;
        }

        if (!m_editor || !m_editor->ui_selection_unobserve || m_editor->ui_selection_unobserve(m_observer_token) != 1) {
            return false;
        }

        m_editor = nullptr;
        m_observer_token = 0;
        return true;
    }

    /**
     * @brief Return the opaque observer token held by this wrapper.
     * @return The nonzero token, or zero when the wrapper is empty. The token is not a native pointer.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    [[nodiscard]] std::uint64_t handle() const noexcept { return m_observer_token; }

    /**
     * @brief Relinquish this wrapper without unsubscribing the observer.
     * @return The transferred opaque token, or zero when the wrapper is empty.
     * The caller becomes responsible for calling ui_selection_unobserve() and
     * keeping callback user_data alive until unsubscription and any in-flight
     * callback have completed.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    [[nodiscard]] std::uint64_t release() noexcept
    {
        const std::uint64_t token = m_observer_token;
        m_editor = nullptr;
        m_observer_token = 0;
        return token;
    }

    /**
     * @brief Test whether the wrapper currently holds a nonzero observer token.
     * @return True when a token and editor capability table are present. This
     * does not prove that the host has not already revoked the token.
     * @see examples/cpp/selection_subscription_extension.cpp
     */
    [[nodiscard]] explicit operator bool() const noexcept { return m_observer_token != 0 && m_editor != nullptr; }

  private:
    const KUA_EditorApi* m_editor{};
    std::uint64_t m_observer_token{};
};

/**
 * @brief Register a coalesced selection-change callback and own its observer token.
 * @details The callback runs on the KiCad GUI thread. KUA does not copy or own
 * user_data. Keep it alive until the observer is removed and any callback
 * already in progress has returned. At primary-frame close-begin the host
 * pauses sampling while retaining the token. If close is vetoed, the same
 * token remains valid and sampling resumes from a fresh snapshot after event
 * dispatch. Accepted frame destruction revokes the token.
 * @param host Process-lifetime host descriptor supplied to initialize().
 * @param editor_frame Live primary editor-frame handle for the document to observe.
 * @param callback Callback invoked for KUA_UI_SELECTION_CHANGED snapshots.
 * @param user_data Extension-owned context pointer forwarded unchanged to each callback.
 * KUA neither copies nor owns it.
 * @return A move-only RAII wrapper, empty when the editor capability or operation
 * is unavailable, the callback is null, or the host rejects registration.
 * @see examples/cpp/selection_subscription_extension.cpp
 */
[[nodiscard]] inline selection_subscription observe_selection(const KUA_HostApi* host, std::uint64_t editor_frame,
                                                              KUA_UiSelectionEventCallback callback,
                                                              void* user_data) noexcept
{
    if (!host || !host->editor || !host->editor->ui_selection_observe || !host->editor->ui_selection_unobserve ||
        !callback)
        return {};

    return selection_subscription(host, host->editor->ui_selection_observe(editor_frame, callback, user_data));
}

} // namespace kua

#endif // KICAD_UNSTABLE_API_SELECTION_SUBSCRIPTION_HPP

#ifndef KICAD_UNSTABLE_API_KUA_HPP
#define KICAD_UNSTABLE_API_KUA_HPP

/**
 * @file kua.hpp
 * @brief Small C++ convenience layer for KUA handles and native wxWidgets access.
 *
 * @details This header does not expose KiCad C++ classes and does not wrap
 * wxWidgets methods. C++ extensions call KUA capabilities for KiCad
 * functionality and use wxWidgets directly for plugin-owned UI.
 *
 * Example:
 * @code
 * void on_editor_window_created(const KUA_EditorContext* context)
 * {
 *     auto parent = kua::editor_window(g_host, context);
 *     if (wxWindow* native_parent = parent.get())
 *         new wxDialog(native_parent, wxID_ANY, "Plugin dialog");
 * }
 * @endcode
 *
 * @see examples/cpp/wx_panel_extension.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <wx/window.h>

#include <cstdint>

namespace kua
{

/**
 * @brief Non-owning reference to an editor-owned wxWindow identified by a KUA handle.
 *
 * @details This wrapper stores the KUA window token, not a native pointer.
 * Each call to get() resolves the current native object through the host.
 * It never owns, deletes or extends the lifetime of the wxWindow. The object
 * may become unavailable after its native owner starts destruction.
 *
 * Use this wrapper only on the KiCad GUI thread. The returned pointer is
 * borrowed and must not be deleted. C++ extensions must use the wxWidgets
 * binary runtime loaded by KiCad.
 *
 * @see editor_window
 * @see KUA_WindowsApi
 * @see examples/cpp/wx_panel_extension.cpp
 * @ingroup kua_cpp_sdk
 */
class borrowed_wx_window final
{
  public:
    /**
     * @brief Create a borrowed wxWindow reference from a KUA window handle.
     *
     * @param host Process-lifetime host descriptor supplied to the extension
     * initializer. It must remain valid while this wrapper is used.
     * @param window_handle Live KUA window handle representing a native
     * wxWindow owned by the current editor. Zero creates an empty wrapper.
     * @see examples/cpp/wx_panel_extension.cpp
     */
    borrowed_wx_window(const KUA_HostApi* host, std::uint64_t window_handle) noexcept
        : m_windows(host ? host->windows : nullptr), m_window_handle(window_handle)
    {}

    /**
     * @brief Resolve the borrowed native wxWindow for this handle.
     *
     * @details This operation is GUI-thread-only. The host checks the handle
     * and native window lifetime on every call; it does not cache or extend
     * the returned pointer's lifetime.
     *
     * @return Borrowed wxWindow pointer when the handle is live and the call
     * is made on the GUI thread; otherwise nullptr. The caller must not delete
     * or retain the pointer beyond the native window's lifetime.
     * @see examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] wxWindow* get() const noexcept
    {
        if (!m_windows || !m_windows->ui_window_get_native_window || m_window_handle == 0)
            return nullptr;

        return static_cast<wxWindow*>(m_windows->ui_window_get_native_window(m_window_handle));
    }

    /**
     * @brief Return the KUA handle represented by this wrapper.
     *
     * @return The opaque editor-scoped KUA window token, or zero when empty.
     * This value does not expose a native pointer.
     * @see examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] std::uint64_t handle() const noexcept { return m_window_handle; }

    /**
     * @brief Test whether the wrapper contains a nonzero KUA window token.
     *
     * @return True when a handle was supplied. This does not guarantee that
     * the native window is still alive; call get() to resolve and validate it.
     * @see examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] explicit operator bool() const noexcept { return m_window_handle != 0 && m_windows != nullptr; }

  private:
    const KUA_WindowsApi* m_windows{};
    std::uint64_t m_window_handle{};
};

/**
 * @brief Create a borrowed wxWindow wrapper for the editor in a lifecycle callback.
 *
 * @details Copies the KUA editor-window handle from the callback context.
 * The context pointer itself is callback-scoped and is not retained. The
 * returned wrapper can be stored, but get() returns nullptr after the native
 * editor window has been destroyed.
 *
 * @param host Process-lifetime host descriptor supplied to initialize().
 * @param context Current editor lifecycle context. Pass nullptr to obtain an
 * empty wrapper.
 *
 * @return Non-owning wrapper for the context's editor window, or an empty
 * wrapper when host/context is null or the context has no window handle.
 *
 * @see examples/cpp/wx_panel_extension.cpp
 * @ingroup kua_cpp_sdk
 */
[[nodiscard]] inline borrowed_wx_window editor_window(const KUA_HostApi* host,
                                                      const KUA_EditorContext* context) noexcept
{
    if (!context)
        return borrowed_wx_window(host, 0);

    return borrowed_wx_window(host, context->editor_window);
}

/**
 * @brief Move-only RAII owner for one native selection-change observer.
 *
 * @details The wrapper stores the opaque observer token and the host's immutable
 * editor capability table; it never owns or extends the lifetime of callback
 * user_data. The callback runs on the KiCad GUI thread. Keep user_data alive
 * until the observer is removed and any callback already in progress has
 * returned. Frame close begins by revoking the token, even if close is later
 * vetoed. For a vetoed close, the still-open frame must re-subscribe by
 * destroying and recreating its wrapper: the stale token makes reset() report
 * false and move assignment intentionally will not overwrite it. Store it in
 * std::optional and destroy/recreate it after the veto:
 *
 * @code
 * std::optional<kua::selection_subscription> subscription;
 * subscription.emplace(kua::observe_selection(host, editor_frame, callback, user_data));
 * // After a close was vetoed and the host has revoked the old token:
 * subscription.reset();
 * subscription.emplace(kua::observe_selection(host, editor_frame, callback, user_data));
 * @endcode
 *
 * Only discard the stale wrapper after the host close hook has run; do not use
 * this recovery path to hide a transient unobserve failure on a live frame.
 * Destruction also revokes a live token. Create, reset, move-assign and destroy
 * this wrapper on the GUI thread while the host is active.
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
 * @see examples/cpp/selection_subscription_extension.cpp
 */
class selection_subscription final
{
  public:
    /**
     * @brief Create an empty selection subscription.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription() noexcept = default;

    /**
     * @brief Adopt an opaque token previously returned by ui_selection_observe().
     * @details Adoption succeeds only when the host exposes ui_selection_unobserve().
     * Otherwise this wrapper is empty and the caller retains responsibility for
     * the supplied token.
     * @param host Process-lifetime host descriptor supplied to initialize().
     * @param observer_token Nonzero token returned by the host; zero creates an empty wrapper.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    explicit selection_subscription(const KUA_HostApi* host, std::uint64_t observer_token) noexcept
        : m_editor(host && host->editor && host->editor->ui_selection_unobserve ? host->editor : nullptr),
          m_observer_token(m_editor ? observer_token : 0)
    {}

    /**
     * @brief Transfer an observer token from another subscription wrapper.
     * @param other Source wrapper; it becomes empty after the move.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription(selection_subscription&& other) noexcept
        : m_editor(other.m_editor), m_observer_token(other.m_observer_token)
    {
        other.m_editor = nullptr;
        other.m_observer_token = 0;
    }

    /**
     * @brief Unsubscribe the live token when this wrapper is destroyed.
     * @details Destruction is GUI-thread-only. The host may already have revoked
     * the token when its editor began closing; in that case the native observer
     * is already inactive and the failed stale-token removal is harmless.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    ~selection_subscription() noexcept { (void)reset(); }

    /**
     * @brief Copy construction is disabled for observer subscriptions.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription(const selection_subscription&) = delete;

    /**
     * @brief Copy assignment is disabled for observer subscriptions.
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    selection_subscription& operator=(const selection_subscription&) = delete;

    /**
     * @brief Move-assign a subscription, first removing the destination's current observer.
     * @param other Source wrapper; it becomes empty when the transfer succeeds.
     * @return This wrapper. If its current observer cannot be removed, it is unchanged.
     * @example examples/cpp/selection_subscription_extension.cpp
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
     * @example examples/cpp/selection_subscription_extension.cpp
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
     * @example examples/cpp/selection_subscription_extension.cpp
     */
    [[nodiscard]] std::uint64_t handle() const noexcept { return m_observer_token; }

    /**
     * @brief Relinquish this wrapper without unsubscribing the observer.
     * @return The transferred opaque token, or zero when the wrapper is empty.
     * The caller becomes responsible for calling ui_selection_unobserve() and
     * keeping callback user_data alive until unsubscription and any in-flight
     * callback have completed.
     * @example examples/cpp/selection_subscription_extension.cpp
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
     * @example examples/cpp/selection_subscription_extension.cpp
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
 * already in progress has returned. Frame close begins by revoking the token,
 * even if close is later vetoed. After a veto, the still-open frame must
 * re-subscribe by recreating an optional owner with `reset()` then
 * `emplace(observe_selection(...))`; move assignment into the
 * stale wrapper is intentionally rejected. Only discard it after close has
 * triggered host revocation, not to hide a transient unobserve failure.
 * @param host Process-lifetime host descriptor supplied to initialize().
 * @param editor_frame Live primary editor-frame handle for the document to observe.
 * @param callback Callback invoked for KUA_UI_SELECTION_CHANGED snapshots.
 * @param user_data Extension-owned context pointer forwarded unchanged to each callback.
 * KUA neither copies nor owns it.
 * @return A move-only RAII wrapper, empty when the editor capability or operation
 * is unavailable, the callback is null, or the host rejects registration.
 * @example examples/cpp/selection_subscription_extension.cpp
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

#endif // KICAD_UNSTABLE_API_KUA_HPP

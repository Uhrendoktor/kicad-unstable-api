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
#include <kicad_unstable_api/selection_subscription.hpp>
#include <kicad_unstable_api/typed_handles.hpp>
#include <wx/settings.h>
#include <wx/window.h>

#include <cstdint>
#include <optional>

namespace kua
{

/**
 * @brief Query the current native control appearance on the GUI thread.
 * @return True when wxWidgets is using dark controls. This is independent of
 * the schematic and board canvas palettes. Query again after appearance changes.
 * @see examples/cpp/wx_panel_extension.cpp
 * @ingroup kua_cpp_sdk
 */
[[nodiscard]] inline bool is_dark() { return wxSystemSettings::GetAppearance().IsDark(); }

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
 * @brief Resolve a live wxWindow pointer to an editor-scoped KUA window handle.
 *
 * @details This is the reverse bridge to borrowed_wx_window::get(). The host checks that the pointer is a live
 * native window registered beneath an editor root and retains no ownership. The pointer-taking native callback is
 * intentionally kept in this wxWidgets-specific header rather than the wx-free window_client facade.
 *
 * @param host Process-lifetime v1 host descriptor supplied to extension initialization.
 * @param native_window Borrowed wxWindow pointer from the wxWidgets runtime loaded by KiCad; it must not be null.
 * @return A nonzero window_handle when the pointer belongs to a registered live editor window; nullopt for an invalid
 * host/table/callback, null or foreign/stale native window, or a call from the wrong thread.
 * @see KUA_WindowsApi::ui_window_get_handle
 * @see borrowed_wx_window
 * @ingroup kua_cpp_sdk
 * @see examples/cpp/wx_panel_extension.cpp
 */
[[nodiscard]] inline std::optional<window_handle> window_handle_from_native(const KUA_HostApi* host,
                                                                            wxWindow* native_window) noexcept
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->windows || !host->windows->ui_window_get_handle ||
        !native_window)
        return std::nullopt;

    const auto token = host->windows->ui_window_get_handle(native_window);
    if (token == 0)
        return std::nullopt;

    return window_handle(token);
}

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

// Selection observation is an editor API and does not require wxWidgets.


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

#endif // KICAD_UNSTABLE_API_KUA_HPP

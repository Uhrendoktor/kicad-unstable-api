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
 * @example examples/cpp/wx_panel_extension.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <wx/window.h>

#include <cstdint>

namespace kua
{

/**
 * @class kua::borrowed_wx_window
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
 * @see examples/cpp/wx_panel_extension.cpp
 * @example examples/cpp/wx_panel_extension.cpp
 */
class borrowed_wx_window final
{
  public:
    /**
     * @fn kua::borrowed_wx_window::borrowed_wx_window(const KUA_HostApi*, std::uint64_t)
     * @brief Create a borrowed wxWindow reference from a KUA window handle.
     *
     * @param host Process-lifetime host descriptor supplied to the extension
     * initializer. It must remain valid while this wrapper is used.
     * @param window_handle Live KUA window handle representing a native
     * wxWindow owned by the current editor. Zero creates an empty wrapper.
     * @see examples/cpp/wx_panel_extension.cpp
     * @example examples/cpp/wx_panel_extension.cpp
     */
    borrowed_wx_window(const KUA_HostApi* host, std::uint64_t window_handle) noexcept
        : m_windows(host ? host->windows : nullptr), m_window_handle(window_handle)
    {}

    /**
     * @fn wxWindow* kua::borrowed_wx_window::get() const noexcept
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
     * @example examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] wxWindow* get() const noexcept
    {
        if (!m_windows || !m_windows->ui_window_get_native_window || m_window_handle == 0)
            return nullptr;

        return static_cast<wxWindow*>(m_windows->ui_window_get_native_window(m_window_handle));
    }

    /**
     * @fn std::uint64_t kua::borrowed_wx_window::handle() const noexcept
     * @brief Return the KUA handle represented by this wrapper.
     *
     * @return The opaque editor-scoped KUA window token, or zero when empty.
     * This value does not expose a native pointer.
     * @see examples/cpp/wx_panel_extension.cpp
     * @example examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] std::uint64_t handle() const noexcept { return m_window_handle; }

    /**
     * @fn kua::borrowed_wx_window::operator bool() const noexcept
     * @brief Test whether the wrapper contains a nonzero KUA window token.
     *
     * @return True when a handle was supplied. This does not guarantee that
     * the native window is still alive; call get() to resolve and validate it.
     * @see examples/cpp/wx_panel_extension.cpp
     * @example examples/cpp/wx_panel_extension.cpp
     */
    [[nodiscard]] explicit operator bool() const noexcept { return m_window_handle != 0 && m_windows != nullptr; }

  private:
    const KUA_WindowsApi* m_windows{};
    std::uint64_t m_window_handle{};
};

/**
 * @fn kua::borrowed_wx_window kua::editor_window(const KUA_HostApi*, const KUA_EditorContext*) noexcept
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
 * @example examples/cpp/wx_panel_extension.cpp
 */
[[nodiscard]] inline borrowed_wx_window editor_window(const KUA_HostApi* host,
                                                      const KUA_EditorContext* context) noexcept
{
    if (!context)
        return borrowed_wx_window(host, 0);

    return borrowed_wx_window(host, context->editor_window);
}

} // namespace kua

#endif // KICAD_UNSTABLE_API_KUA_HPP

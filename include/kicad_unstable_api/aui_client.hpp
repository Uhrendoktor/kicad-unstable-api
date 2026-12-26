#ifndef KICAD_UNSTABLE_API_AUI_CLIENT_HPP
#define KICAD_UNSTABLE_API_AUI_CLIENT_HPP

/**
 * @file aui_client.hpp
 * @brief Small header-only C++ client for KUA's native AUI docking capability.
 *
 * @details This facade wraps the existing KUA_DockingApi table. It owns no
 * window, manager or pane and does not expose wxAuiManager pointers. Thread,
 * editor-context and stale-handle validation remain host responsibilities.
 *
 * @see KUA_DockingApi
 * @example tests/native/test_kua_aui_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>

namespace kua
{

/**
 * @brief Interpretation of native AUI operations that may return 1, 0 or -1.
 * @ingroup kua_cpp_sdk
 * @see KUA_DockingApi
 */
enum class aui_operation_result : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

namespace detail
{
[[nodiscard]] inline aui_operation_result map_aui_operation_result(std::int32_t result) noexcept
{
    switch (result) {
    case 1:
        return aui_operation_result::applied;
    case 0:
        return aui_operation_result::not_applied;
    default:
        return aui_operation_result::error;
    }
}

[[nodiscard]] inline aui_operation_result map_aui_success_or_error(std::int32_t result) noexcept
{
    return result == 1 ? aui_operation_result::applied : aui_operation_result::error;
}
} // namespace detail

/**
 * @brief Non-owning convenience client for KUA's native AUI docking table.
 * @ingroup kua_cpp_sdk
 * @see KUA_DockingApi
 * @see aui_manager_handle
 * @see window_handle
 *
 * @details The client borrows the immutable KUA_DockingApi table from a v1
 * KUA_HostApi. The host descriptor and table must outlive the client. An
 * aui_manager_handle is a token for the native manager; it does not own the
 * manager or the windows/panes managed by it.
 *
 * All methods are subject to KUA's GUI-thread and editor-context rules. The
 * client does not queue operations, validate native liveness or destroy
 * windows when a pane is detached.
 */
class aui_client final
{
  public:
    /**
     * @brief Borrow the Docking capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or unavailable Docking table creates an unavailable client.
     */
    explicit aui_client(const KUA_HostApi* host) noexcept
        : m_docking(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->docking : nullptr)
    {}

    /** @brief Test whether the host supplied the Docking capability table. */
    [[nodiscard]] bool available() const noexcept { return m_docking != nullptr; }

    /**
     * @brief Resolve the borrowed AUI manager associated with a managed window.
     *
     * @param window Live editor-scoped KUA window handle managed by a native AUI manager.
     * @return The manager token on success, or std::nullopt when unavailable,
     * the input handle is zero or the host cannot resolve a manager.
     */
    [[nodiscard]] std::optional<aui_manager_handle> manager_for(window_handle window) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_get_manager || !window)
            return std::nullopt;

        const std::uint64_t token = m_docking->ui_aui_get_manager(window.value());
        if (token == 0)
            return std::nullopt;

        return aui_manager_handle(token);
    }

    /**
     * @brief Return the current number of panes in a live AUI manager.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @return A non-negative pane count, including zero, or std::nullopt
     * when the function/handle is unavailable or the host returns an error.
     */
    [[nodiscard]] std::optional<std::uint32_t> pane_count(aui_manager_handle manager) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_get_pane_count || !manager)
            return std::nullopt;

        const std::int32_t count = m_docking->ui_aui_get_pane_count(manager.value());
        if (count < 0)
            return std::nullopt;

        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Resolve a borrowed KUA window handle for a pane by its current index.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param index Current zero-based pane index.
     * @return The pane window handle, or std::nullopt when unavailable, the
     * handle/index is invalid or no pane exists at the requested index.
     *
     * @details The index is not stable across docking changes. Query pane_count()
     * and pane_window() again after mutations or manager updates.
     */
    [[nodiscard]] std::optional<window_handle> pane_window(aui_manager_handle manager,
                                                           std::uint32_t index) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_get_pane_window || !manager)
            return std::nullopt;

        const std::uint64_t token = m_docking->ui_aui_get_pane_window(manager.value(), index);
        if (token == 0)
            return std::nullopt;

        return window_handle(token);
    }

    /**
     * @brief Add an existing KUA window as a pane using a fully initialized value struct.
     *
     * @param manager Live AUI manager token.
     * @param window Live window token belonging to the same editor/manager.
     * @param options Fully initialized KUA_AuiPaneOptions value; its name and
     * caption strings are consumed during the call and are not retained.
     * @return applied on native success, not_applied when wxAuiManager rejects
     * the add request, or error for invalid arguments/handles or host rejection.
     *
     * @details The native window remains a host-tracked window; adding it as a
     * pane does not transfer ownership of the wxWindow to this C++ client.
     */
    [[nodiscard]] aui_operation_result add_pane(aui_manager_handle manager, window_handle window,
                                                const KUA_AuiPaneOptions& options) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_add_pane || !manager || !window || !options.name)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_add_pane(manager.value(), window.value(), &options));
    }

    /**
     * @brief Detach a pane from its manager without destroying its native window.
     *
     * @param manager Live AUI manager token.
     * @param window Live window token for a pane managed by manager.
     * @return applied on successful detach, not_applied when the native manager
     * reports that it did not detach the pane, or error for invalid arguments
     * or host rejection.
     *
     * @details The window remains a native KUA-tracked window after detachment.
     */
    [[nodiscard]] aui_operation_result detach_pane(aui_manager_handle manager, window_handle window) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_detach_pane || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_detach_pane(manager.value(), window.value()));
    }

    /**
     * @brief Show or hide a pane and update its stored pane-info state.
     *
     * @param manager Live AUI manager token.
     * @param window Live window token for a pane managed by manager.
     * @param shown True to show the pane; false to hide it.
     * @return applied on success; error when the manager/window/function is
     * unavailable or the host rejects the operation.
     *
     * @details This changes pane-info state only. Call update() to apply the
     * pending layout changes.
     */
    [[nodiscard]] aui_operation_result show_pane(aui_manager_handle manager, window_handle window,
                                                 bool shown) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_show || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_success_or_error(
            m_docking->ui_aui_pane_show(manager.value(), window.value(), shown ? 1 : 0));
    }

    /**
     * @brief Apply pending native AUI layout changes.
     *
     * @param manager Live AUI manager token.
     * @return applied on success or error when the function, handle or native
     * operation is unavailable/rejected.
     */
    [[nodiscard]] aui_operation_result update(aui_manager_handle manager) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_update || !manager)
            return aui_operation_result::error;

        return detail::map_aui_success_or_error(m_docking->ui_aui_update(manager.value()));
    }

  private:
    const KUA_DockingApi* m_docking{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_AUI_CLIENT_HPP

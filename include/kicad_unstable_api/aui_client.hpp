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

/**
 * @page kua_cpp_aui_serialized_state C++ AUI serialized state client
 * @brief Save and restore native AUI perspectives and individual pane state.
 *
 * The AUI client borrows the existing ABI-v1 Docking table. Save methods return
 * the required UTF-8 byte count excluding the terminating NUL. A null buffer
 * with zero capacity is a length query; a supplied nonempty buffer receives a
 * NUL-terminated prefix truncated to fit. The caller owns all buffers.
 *
 * Pane-info save additionally returns zero when the manager has no pane for
 * the supplied window. Load methods consume the supplied UTF-8 string during
 * the call and preserve the host's 1/0/-1 result distinctions. Pane-info
 * validation, the 16 KiB input bound and native editor/thread checks remain
 * host responsibilities.
 *
 * @see KUA_DockingApi::ui_aui_save_perspective
 * @see KUA_DockingApi::ui_aui_load_perspective
 * @see KUA_DockingApi::ui_aui_save_pane_info
 * @see KUA_DockingApi::ui_aui_load_pane_info
 * @see kua::aui_client
 */

namespace kua
{

/**
 * @brief Interpretation of native AUI operations that may return 1, 0 or -1.
 */
enum class aui_operation_result : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

/**
 * @brief Placement granularity used when inserting an AUI pane relative to another pane.
 */
enum class aui_insert_level : std::uint32_t
{
    pane = KUA_AUI_INSERT_PANE,
    row = KUA_AUI_INSERT_ROW,
    dock = KUA_AUI_INSERT_DOCK
};

/**
 * @brief Named native AUI pane layout presets.
 */
enum class aui_pane_preset : std::uint32_t
{
    default_pane = KUA_AUI_PANE_PRESET_DEFAULT,
    toolbar = KUA_AUI_PANE_PRESET_TOOLBAR,
    center = KUA_AUI_PANE_PRESET_CENTER
};

/**
 * @brief Dock direction accepted by the AUI pane location operation.
 */
enum class aui_direction : std::uint32_t
{
    left = KUA_AUI_LEFT,
    right = KUA_AUI_RIGHT,
    top = KUA_AUI_TOP,
    bottom = KUA_AUI_BOTTOM,
    center = KUA_AUI_CENTER,
    floating = KUA_AUI_FLOATING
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
     * @brief Copy the basic docking state of a managed pane into a caller-owned snapshot.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param state Caller-owned writable KUA_AuiPaneState output; updated only when the operation is applied.
     * @return applied when the snapshot is copied, not_applied when the valid manager has no pane for window, or error
     * when the capability/function/handle is unavailable or the host rejects the operation.
     * @details KUA_AuiPaneState is the fixed v1 value snapshot. The wrapper receives into a temporary and leaves
     * state unchanged for not_applied/error results. Native GUI-thread and editor-context validation remain host-owned.
     * @see KUA_DockingApi::ui_aui_get_pane_state
     */
    [[nodiscard]] aui_operation_result pane_state(aui_manager_handle manager, window_handle window,
                                                  KUA_AuiPaneState& state) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_get_pane_state || !manager || !window)
            return aui_operation_result::error;

        KUA_AuiPaneState snapshot{};
        const aui_operation_result result = detail::map_aui_operation_result(
            m_docking->ui_aui_get_pane_state(manager.value(), window.value(), &snapshot));
        if (result == aui_operation_result::applied)
            state = snapshot;

        return result;
    }

    /**
     * @brief Copy extended sizing, floating geometry and presentation flags for a managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param details Caller-owned writable KUA_AuiPaneDetails output; updated only when the operation is applied.
     * @return applied when the snapshot is copied, not_applied when the valid manager has no pane for window, or error
     * when the capability/function/handle is unavailable or the host rejects the operation.
     * @details KUA_AuiPaneDetails is the fixed v1 value snapshot. The wrapper receives into a temporary and leaves
     * details unchanged for not_applied/error results. Native GUI-thread and editor-context validation remain
     * host-owned.
     * @see KUA_DockingApi::ui_aui_pane_get_details
     */
    [[nodiscard]] aui_operation_result pane_details(aui_manager_handle manager, window_handle window,
                                                    KUA_AuiPaneDetails& details) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_get_details || !manager || !window)
            return aui_operation_result::error;

        KUA_AuiPaneDetails snapshot{};
        const aui_operation_result result = detail::map_aui_operation_result(
            m_docking->ui_aui_pane_get_details(manager.value(), window.value(), &snapshot));
        if (result == aui_operation_result::applied)
            details = snapshot;

        return result;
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
     * @brief Insert a window relative to an existing pane at pane, row or dock level.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live KUA window handle to insert into the manager.
     * @param relative_to Live window handle for the existing pane whose docking location is the insertion reference.
     * @param level Insert at the reference pane, row or dock level.
     * @return applied on success, not_applied when wxAuiManager declines the insertion, or error when the capability,
     * function, handles or insertion level are invalid or the host rejects the operation.
     * @details The new pane is placed relative to a snapshot of the reference pane's docking information. Call update()
     * to apply the resulting layout; the method does not destroy or take ownership of either native window.
     * @see KUA_DockingApi::ui_aui_insert_pane
     */
    [[nodiscard]] aui_operation_result insert_pane(aui_manager_handle manager, window_handle window,
                                                   window_handle relative_to, aui_insert_level level) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_insert_pane || !manager || !window || !relative_to)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_insert_pane(
            manager.value(), window.value(), relative_to.value(), static_cast<std::uint32_t>(level)));
    }

    /**
     * @brief Apply a named AUI pane preset.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param preset Default, toolbar or center pane preset.
     * @return applied when the preset is applied, not_applied when the manager has no pane for window, or error for an
     * invalid preset, unavailable function/handle or host rejection.
     * @details This changes pane-info state only. Call update() to apply the resulting layout.
     * @see KUA_DockingApi::ui_aui_pane_apply_preset
     */
    [[nodiscard]] aui_operation_result apply_pane_preset(aui_manager_handle manager, window_handle window,
                                                         aui_pane_preset preset) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_apply_preset || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_pane_apply_preset(manager.value(), window.value(), static_cast<std::uint32_t>(preset)));
    }

    /**
     * @brief Maximize a managed pane and update its AUI manager.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @return applied when the pane is maximized, not_applied when the manager has no pane for window, or error when
     * the capability/function/handle is unavailable or the host rejects the call.
     * @details The native operation applies the manager update before returning.
     * @see KUA_DockingApi::ui_aui_maximize_pane
     */
    [[nodiscard]] aui_operation_result maximize_pane(aui_manager_handle manager, window_handle window) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_maximize_pane || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_maximize_pane(manager.value(), window.value()));
    }

    /**
     * @brief Restore one pane from its maximized state and update its AUI manager.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @return applied when the pane is restored, not_applied when the manager has no pane for window, or error when
     * the capability/function/handle is unavailable or the host rejects the call.
     * @details The native operation applies the manager update before returning.
     * @see KUA_DockingApi::ui_aui_restore_pane
     */
    [[nodiscard]] aui_operation_result restore_pane(aui_manager_handle manager, window_handle window) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_restore_pane || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_restore_pane(manager.value(), window.value()));
    }

    /**
     * @brief Restore whichever pane is currently maximized and update its AUI manager.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @return applied when the operation completes, or error when the capability/function/manager is unavailable or
     * the host rejects the call. The native operation uses 1/-1 and does not use 0.
     * @details The native operation applies the manager update before returning.
     * @see KUA_DockingApi::ui_aui_restore_maximized_pane
     */
    [[nodiscard]] aui_operation_result restore_maximized_pane(aui_manager_handle manager) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_restore_maximized_pane || !manager)
            return aui_operation_result::error;

        return detail::map_aui_success_or_error(m_docking->ui_aui_restore_maximized_pane(manager.value()));
    }

    /**
     * @brief Set a pane's dock direction, layer, row and position without exposing native pane references.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param direction Docked side, center or floating direction.
     * @param layer Non-negative AUI layer.
     * @param row Non-negative row within the layer.
     * @param position Non-negative position within the row.
     * @return applied when the location is set, not_applied when the manager has no pane for window, or error for an
     * invalid direction/coordinate, unavailable function/handle or host rejection.
     * @details KUA_AUI_CENTER requires zero layer, row and position. The manager may normalize position during
     * update(). Call update() after this operation to apply the layout; multiple changes may be batched.
     * @see KUA_DockingApi::ui_aui_pane_set_dock_location
     */
    [[nodiscard]] aui_operation_result set_pane_dock_location(aui_manager_handle manager, window_handle window,
                                                              aui_direction direction, std::int32_t layer,
                                                              std::int32_t row, std::int32_t position) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_dock_location || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_pane_set_dock_location(
            manager.value(), window.value(), static_cast<std::uint32_t>(direction), layer, row, position));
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

    /**
     * @brief Query or copy the UTF-8 caption of a managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes, including the terminating NUL when a buffer is supplied.
     * @return Required UTF-8 byte length excluding NUL, or -1 when the capability/function/handle/arguments are
     * invalid or the host rejects the operation. A null buffer with zero capacity is a valid length query; a supplied
     * non-empty buffer is NUL-terminated and may contain a truncated prefix.
     * @details The client does not allocate or retain output storage. Native editor and GUI-thread validation remain
     * host responsibilities.
     * @see KUA_DockingApi::ui_aui_pane_get_caption
     */
    [[nodiscard]] std::int32_t pane_caption(aui_manager_handle manager, window_handle window, char* buffer,
                                            std::uint32_t capacity) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_get_caption || !manager || !window || (!buffer && capacity != 0))
            return -1;

        return m_docking->ui_aui_pane_get_caption(manager.value(), window.value(), buffer, capacity);
    }

    /**
     * @brief Change a managed pane's caption.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param caption NUL-terminated UTF-8 text consumed during this call; must not be null and may not exceed 4096
     * bytes.
     * @return applied on success, not_applied when the manager has no pane for window, or error when the capability,
     * function, handle or caption is invalid or the host rejects the call.
     * @details The host does not retain the input buffer and enforces GUI-thread use.
     * @see KUA_DockingApi::ui_aui_pane_set_caption
     */
    [[nodiscard]] aui_operation_result set_pane_caption(aui_manager_handle manager, window_handle window,
                                                        const char* caption) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_caption || !manager || !window || !caption)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_pane_set_caption(manager.value(), window.value(), caption));
    }

    /**
     * @brief Return or copy the manager's serialized UTF-8 perspective.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes including the terminating NUL; zero performs a length query.
     * @return Required UTF-8 byte length excluding NUL, or -1 when the capability/function/manager/buffer arguments
     * are invalid or the host rejects the operation. A null buffer is valid only when capacity is zero. When a
     * non-empty buffer is supplied, the host writes a NUL-terminated prefix truncated to fit.
     * @details The client does not allocate or retain output storage. The returned length excludes the NUL byte.
     * @see KUA_DockingApi::ui_aui_save_perspective
     */
    [[nodiscard]] std::int32_t save_perspective(aui_manager_handle manager, char* buffer,
                                                std::uint32_t capacity) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_save_perspective || !manager || (!buffer && capacity != 0))
            return -1;

        return m_docking->ui_aui_save_perspective(manager.value(), buffer, capacity);
    }

    /**
     * @brief Load a serialized AUI manager perspective.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param perspective NUL-terminated UTF-8 perspective text consumed during this call; must not be null.
     * @param update True to ask wxAuiManager::LoadPerspective to update immediately; false to defer the layout update.
     * @return applied on success, not_applied when the native manager declines the perspective, or error when the
     * capability/function/manager/input is invalid or the host rejects the call.
     * @details The host does not retain the input buffer.
     * @see KUA_DockingApi::ui_aui_load_perspective
     */
    [[nodiscard]] aui_operation_result load_perspective(aui_manager_handle manager, const char* perspective,
                                                        bool update) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_load_perspective || !manager || !perspective)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_load_perspective(manager.value(), perspective, update ? 1 : 0));
    }

    /**
     * @brief Return or copy the serialized UTF-8 state for one managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param buffer Caller-owned output buffer, or null for a length query when capacity is zero.
     * @param capacity Buffer size in bytes including the terminating NUL; zero performs a length query.
     * @return Required UTF-8 byte length excluding NUL, zero when the manager has no pane for window, or -1 when the
     * capability/function/handles/buffer arguments are invalid or the host rejects the operation. When a non-empty
     * buffer is supplied, the host writes a NUL-terminated prefix truncated to fit.
     * @details The client does not allocate or retain output storage. The returned length excludes the NUL byte.
     * @see KUA_DockingApi::ui_aui_save_pane_info
     */
    [[nodiscard]] std::int32_t save_pane_info(aui_manager_handle manager, window_handle window, char* buffer,
                                              std::uint32_t capacity) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_save_pane_info || !manager || !window || (!buffer && capacity != 0))
            return -1;

        return m_docking->ui_aui_save_pane_info(manager.value(), window.value(), buffer, capacity);
    }

    /**
     * @brief Load serialized state for one managed pane while preserving its live window.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param serialized_info NUL-terminated UTF-8 pane-info text consumed during this call; must not be null. The host
     * accepts only structurally complete state within its 16 KiB serialized-input limit.
     * @return applied after validating and applying the pane snapshot, not_applied when the manager has no pane for
     * window, or error for invalid serialized data, invalid handles, a mismatched native pane/window, a pane-name
     * collision, unavailable capability/function or host rejection.
     * @details The native operation validates a candidate pane before committing it and applies the manager update
     * before returning. The host does not retain the input buffer.
     * @see KUA_DockingApi::ui_aui_load_pane_info
     */
    [[nodiscard]] aui_operation_result load_pane_info(aui_manager_handle manager, window_handle window,
                                                      const char* serialized_info) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_load_pane_info || !manager || !window || !serialized_info)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_load_pane_info(manager.value(), window.value(), serialized_info));
    }

    /**
     * @brief Set a pane's best, minimum and maximum size pairs.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param best_width Best width in screen pixels; pair with best_height. Use (-1,-1) for the native default.
     * @param best_height Best height in screen pixels; pair with best_width.
     * @param min_width Minimum width in screen pixels; pair with min_height. Use (-1,-1) for the native default.
     * @param min_height Minimum height in screen pixels; pair with min_width.
     * @param max_width Maximum width in screen pixels; pair with max_height. Use (-1,-1) for the native default.
     * @param max_height Maximum height in screen pixels; pair with max_width.
     * @return applied on success, not_applied when the manager has no pane for window, or error for invalid size pairs,
     * minimum greater than maximum, invalid handles or host rejection.
     * @details Each size pair must be (-1,-1) or contain non-negative values; minimum must not exceed maximum.
     * @see KUA_DockingApi::ui_aui_pane_set_sizes
     */
    [[nodiscard]] aui_operation_result set_pane_sizes(aui_manager_handle manager, window_handle window,
                                                      std::int32_t best_width, std::int32_t best_height,
                                                      std::int32_t min_width, std::int32_t min_height,
                                                      std::int32_t max_width, std::int32_t max_height) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_sizes || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_pane_set_sizes(
            manager.value(), window.value(), best_width, best_height, min_width, min_height, max_width, max_height));
    }

    /**
     * @brief Set floating screen position and size for a managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param x Floating frame X coordinate in screen pixels.
     * @param y Floating frame Y coordinate in screen pixels.
     * @param width Floating frame width in screen pixels; pair with height. Use (-1,-1) for native default size.
     * @param height Floating frame height in screen pixels; pair with width.
     * @return applied on success, not_applied when the manager has no pane for window, or error when the size pair,
     * handle, function or host operation is invalid.
     * @details Width and height must either both be -1 or both be non-negative. Position values are forwarded
     * unchanged.
     * @see KUA_DockingApi::ui_aui_pane_set_floating_geometry
     */
    [[nodiscard]] aui_operation_result set_floating_geometry(aui_manager_handle manager, window_handle window,
                                                             std::int32_t x, std::int32_t y, std::int32_t width,
                                                             std::int32_t height) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_floating_geometry || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_pane_set_floating_geometry(manager.value(), window.value(), x, y, width, height));
    }

    /**
     * @brief Apply selected AUI pane flags from a mask/value pair.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param flag_mask Bit mask selecting which KUA_AUI_* flags to change.
     * @param flag_values New values for selected flags; every set value bit must also appear in flag_mask.
     * @return applied on success, not_applied when the manager has no pane for window, or error for unknown mask bits,
     * values outside the mask, invalid handles or host rejection.
     * @details Unselected native flags are left unchanged. This exposes the fixed ABI mask/value contract and adds no
     * C++ flag registry or native state.
     * @see KUA_DockingApi::ui_aui_pane_set_flags
     */
    [[nodiscard]] aui_operation_result set_pane_flags(aui_manager_handle manager, window_handle window,
                                                      std::uint32_t flag_mask, std::uint32_t flag_values) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_flags || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_pane_set_flags(manager.value(), window.value(), flag_mask, flag_values));
    }


    /**
     * @brief Copy a bounded RGBA8 icon into one managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @param rgba_pixels Caller-owned RGBA8 pixel data; the host copies the bytes during this call and does not retain
     * the pointer.
     * @param width Icon width in pixels, from 1 through 256.
     * @param height Icon height in pixels, from 1 through 256.
     * @param byte_count Number of readable RGBA8 bytes; must equal width * height * 4.
     * @return applied after copying the icon, not_applied when the valid manager has no pane for window, or error for
     * invalid handles/pixels/dimensions/byte count, unavailable function or host rejection.
     * @details The wrapper validates dimensions and the exact byte count before forwarding. The pixel memory remains
     * caller-owned and is consumed synchronously by the native operation.
     * @see KUA_DockingApi::ui_aui_pane_set_icon
     */
    [[nodiscard]] aui_operation_result set_pane_icon(aui_manager_handle manager, window_handle window,
                                                     const std::uint8_t* rgba_pixels, std::uint32_t width,
                                                     std::uint32_t height, std::uint32_t byte_count) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_set_icon || !manager || !window || !rgba_pixels || width == 0 ||
            height == 0 || width > 256 || height > 256)
            return aui_operation_result::error;

        const std::uint64_t expected_bytes = static_cast<std::uint64_t>(width) *
                                             static_cast<std::uint64_t>(height) * 4u;
        if (expected_bytes != byte_count)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(
            m_docking->ui_aui_pane_set_icon(manager.value(), window.value(), rgba_pixels, width, height, byte_count));
    }

    /**
     * @brief Remove an icon from one managed pane.
     *
     * @param manager Live editor-scoped AUI manager token.
     * @param window Live editor-scoped window handle for a pane managed by manager.
     * @return applied when the icon is cleared, not_applied when the manager has no pane for window, or error when the
     * function/handles are unavailable or the host rejects the operation.
     * @see KUA_DockingApi::ui_aui_pane_clear_icon
     */
    [[nodiscard]] aui_operation_result clear_pane_icon(aui_manager_handle manager, window_handle window) const noexcept
    {
        if (!m_docking || !m_docking->ui_aui_pane_clear_icon || !manager || !window)
            return aui_operation_result::error;

        return detail::map_aui_operation_result(m_docking->ui_aui_pane_clear_icon(manager.value(), window.value()));
    }

  private:
    const KUA_DockingApi* m_docking{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_AUI_CLIENT_HPP

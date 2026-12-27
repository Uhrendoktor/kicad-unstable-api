#ifndef KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP
#define KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP

/**
 * @file window_client.hpp
 * @brief Header-only C++ client for KUA native windows, sizers and notebooks.
 *
 * @details This facade wraps existing C ABI members. It does not own the host
 * table, native windows, sizers or notebooks, dispatch work to the GUI thread,
 * or bypass the host's thread, editor-ownership and stale-handle validation.
 * Hierarchy reads return owned handle vectors and reject a count that changes
 * between their count-query and copy calls. Notebook mutations preserve each
 * native callback's documented 1/0/-1 distinction; strict sizer/selection
 * operations accept only 1. Bounded class/page-label copies remain caller-owned
 * and may be truncated. Window lifecycle subscriptions use explicit tokens,
 * not automatic RAII or implicit callback-context ownership.
 *
 * @see KUA_WindowsApi
 * @example tests/native/test_kua_window_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace kua
{

/**
 * @brief C++ interpretation of the native wxWindow operation return values.
 *
 * @details The mapping is 1 to applied, 0 to not_applied, and -1 (or any
 * unexpected value) to error. The precise reason for a 0 result remains
 * operation-specific; consult the C ABI contract for the invoked member.
 */
enum class window_operation_result : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

namespace detail
{
[[nodiscard]] inline window_operation_result map_window_operation_result(std::int32_t result) noexcept
{
    switch (result) {
    case 1:
        return window_operation_result::applied;
    case 0:
        return window_operation_result::not_applied;
    default:
        return window_operation_result::error;
    }
}

template <typename Read>
[[nodiscard]] inline std::optional<std::vector<window_handle>> read_window_handle_snapshot(Read read)
{
    const std::int32_t count = read(nullptr, 0);
    if (count < 0)
        return std::nullopt;
    if (count == 0)
        return std::vector<window_handle>{};

    const auto capacity = static_cast<std::uint32_t>(count);
    std::vector<std::uint64_t> raw(capacity);
    const std::int32_t copied_count = read(raw.data(), capacity);
    if (copied_count != count)
        return std::nullopt;

    std::vector<window_handle> handles;
    handles.reserve(raw.size());
    for (const auto token : raw) {
        if (token == 0)
            return std::nullopt;
        handles.emplace_back(token);
    }
    return handles;
}

} // namespace detail

/**
 * @brief Non-owning convenience client for the KUA Windows capability table.
 *
 * @details The client stores a borrowed pointer to the host-owned capability
 * table. The host descriptor and capability table must remain valid while
 * this client is used. A missing or non-v1 capability makes operations fail
 * safely. Native window handles remain non-owning tokens; destroying a window
 * invalidates its handles through the host's normal lifecycle registry.
 *
 * Every method is subject to the KUA GUI-thread and editor-context rules.
 * The client does not queue calls. Call methods only from the context
 * permitted by the corresponding C ABI operation. Hierarchy queries return
 * owned token snapshots and reject a count that changes between the query
 * and copy calls. Sizer and notebook methods retain the native ABI's
 * operation-specific result mapping.
 */
class window_client final
{
  public:
    /**
     * @brief Borrow the Windows capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor or a different ABI version creates an unavailable client.
     */
    explicit window_client(const KUA_HostApi* host) noexcept
        : m_windows(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->windows : nullptr)
    {}

    /** @brief Test whether the host supplied the Windows capability table. */
    [[nodiscard]] bool available() const noexcept { return m_windows != nullptr; }

    /**
     * @brief Create a supported native child window and wrap its returned token.
     *
     * @param parent Live parent window in the owning editor.
     * @param kind One of the KUA_UI_WINDOW_* kinds supported by ui_window_create.
     * @param id Native wxWindow identifier; -1 selects wxID_ANY.
     * @param text Optional UTF-8 construction text; the host does not retain the pointer.
     * @param style Native wxWindow style flags used by kinds that support them.
     *
     * @return An editor-scoped window handle when creation succeeds, or
     * std::nullopt when the capability/function is unavailable, the parent
     * token is zero, or the native operation returns the invalid zero token.
     *
     * @details This method does not prove that the returned handle remains
     * live after a later native destruction. The host validates every use.
     */
    [[nodiscard]] std::optional<window_handle> create(window_handle parent, std::uint32_t kind, std::int32_t id,
                                                      const char* text, std::int32_t style) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_create || !parent)
            return std::nullopt;

        const std::uint64_t token = m_windows->ui_window_create(parent.value(), kind, id, text, style);
        if (token == 0)
            return std::nullopt;

        return window_handle(token);
    }

    /**
     * @brief Show or hide a live native window.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param visible True to show the window; false to hide it.
     * @return applied when wxWindow::Show returns true, not_applied when it
     * returns false (for example, visibility did not change), or error when
     * the capability/function/handle is invalid or the host rejects the call.
     */
    [[nodiscard]] window_operation_result show(window_handle window, bool visible) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_show || !window)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_window_show(window.value(), visible ? 1 : 0));
    }

    /**
     * @brief Request native destruction of a KUA-tracked window.
     *
     * @param window Live editor-scoped KUA window handle.
     * @return applied when wxWindow::Destroy returns true, not_applied when
     * it returns false, or error when validation/call dispatch fails.
     * Handles in the destroyed native window tree are invalidated by the host.
     */
    [[nodiscard]] window_operation_result destroy(window_handle window) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_destroy || !window)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_window_destroy(window.value()));
    }

    /**
     * @brief Set a native window title or child label.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param text NUL-terminated UTF-8 text consumed during this call.
     * @return applied on success; error when the capability/function/handle
     * or text pointer is invalid, or the host rejects the operation.
     */
    [[nodiscard]] window_operation_result set_text(window_handle window, const char* text) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_text || !window || !text)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_window_set_text(window.value(), text));
    }

    /**
     * @brief Set the value of a native wxTextCtrl.
     *
     * @param text_ctrl Live window handle for the native text control.
     * @param value NUL-terminated UTF-8 text consumed during this call.
     * @return applied when the host returns 1; error when the capability/function/handle/value is invalid or rejected.
     * This native operation uses 1/-1 and does not use 0.
     * @details The host validates that the handle refers to a wxTextCtrl and enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_text_ctrl_set_value
     */
    [[nodiscard]] window_operation_result set_text_control_value(window_handle text_ctrl,
                                                                 const char* value) const noexcept
    {
        if (!m_windows || !m_windows->ui_text_ctrl_set_value || !text_ctrl || !value)
            return window_operation_result::error;

        return m_windows->ui_text_ctrl_set_value(text_ctrl.value(), value) == 1 ? window_operation_result::applied
                                                                                : window_operation_result::error;
    }

    /**
     * @brief Copy the current wxTextCtrl value to a bounded UTF-8 buffer.
     *
     * @param text_ctrl Live window handle for the native text control.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes, including the terminating NUL; it must be nonzero.
     * @return applied when the host writes the NUL-terminated value (possibly truncated); error when the table,
     * function, handle or buffer is unavailable or the host rejects the operation. This native operation uses 1/-1.
     * @details This member does not provide a length-query form. The host validates the native control type and
     * enforces GUI-thread use. The caller retains ownership of the buffer.
     * @see KUA_WindowsApi::ui_text_ctrl_get_value
     */
    [[nodiscard]] window_operation_result get_text_control_value(window_handle text_ctrl, char* buffer,
                                                                 std::uint32_t capacity) const noexcept
    {
        if (!m_windows || !m_windows->ui_text_ctrl_get_value || !text_ctrl || !buffer || capacity == 0)
            return window_operation_result::error;

        return m_windows->ui_text_ctrl_get_value(text_ctrl.value(), buffer, capacity) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Set a native wxCheckBox checked state.
     *
     * @param check_box Live window handle for the native checkbox.
     * @param checked True to check the box; false to clear it.
     * @return applied when the host returns 1; error when the table, function or handle is unavailable or the host
     * rejects the operation. This native operation uses 1/-1 and does not use 0.
     * @details The host validates the native control type and enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_check_box_set_value
     */
    [[nodiscard]] window_operation_result set_check_box_value(window_handle check_box, bool checked) const noexcept
    {
        if (!m_windows || !m_windows->ui_check_box_set_value || !check_box)
            return window_operation_result::error;

        return m_windows->ui_check_box_set_value(check_box.value(), checked ? 1 : 0) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Read the checked state of a native wxCheckBox.
     *
     * @param check_box Live window handle for the native checkbox.
     * @return True or false when the host returns 1 or 0 respectively; std::nullopt when the table/function/handle is
     * unavailable, the host reports -1, or it returns an unexpected status.
     * @details The host validates the native control type and enforces GUI-thread use. The optional value preserves
     * the C ABI distinction between unchecked and invalid/error.
     * @see KUA_WindowsApi::ui_check_box_get_value
     */
    [[nodiscard]] std::optional<bool> check_box_value(window_handle check_box) const noexcept
    {
        if (!m_windows || !m_windows->ui_check_box_get_value || !check_box)
            return std::nullopt;

        switch (m_windows->ui_check_box_get_value(check_box.value())) {
        case 1:
            return true;
        case 0:
            return false;
        default:
            return std::nullopt;
        }
    }

    /**
     * @brief Append a UTF-8 item to a native wxChoice.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @param item NUL-terminated UTF-8 item text consumed during this call; it must not be null.
     * @return applied on success; error when the capability/function/handle/item is invalid or the host rejects the
     * call. The native operation uses 1/-1 and does not use 0.
     * @details The host validates the native control type and enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_append
     */
    [[nodiscard]] window_operation_result append_choice_item(window_handle choice, const char* item) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_append || !choice || !item)
            return window_operation_result::error;

        return m_windows->ui_choice_append(choice.value(), item) == 1 ? window_operation_result::applied
                                                                      : window_operation_result::error;
    }

    /**
     * @brief Remove all items from a native wxChoice.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @return applied on success; error when the capability/function/handle is invalid or the host rejects the call.
     * The native operation uses 1/-1 and does not use 0.
     * @details The host validates the native control type and enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_clear
     */
    [[nodiscard]] window_operation_result clear_choice(window_handle choice) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_clear || !choice)
            return window_operation_result::error;

        return m_windows->ui_choice_clear(choice.value()) == 1 ? window_operation_result::applied
                                                               : window_operation_result::error;
    }

    /**
     * @brief Query the number of items in a native wxChoice.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @return The item count, including zero for an empty choice; std::nullopt when the capability/function/handle is
     * unavailable, the native type is wrong, the count cannot be represented, or the host rejects the call.
     * @details Zero is a valid count and is distinct from std::nullopt. The host enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_get_count
     */
    [[nodiscard]] std::optional<std::uint32_t> choice_count(window_handle choice) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_get_count || !choice)
            return std::nullopt;

        const std::int32_t count = m_windows->ui_choice_get_count(choice.value());
        if (count < 0)
            return std::nullopt;

        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Select a native wxChoice item by zero-based index.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @param selection Zero-based item index; -1 clears the selection.
     * @return applied on success; error for an invalid index, capability/function/handle, native type or host
     * rejection. The native operation uses 1/-1 and does not use 0.
     * @details The host validates the index against the current item count and enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_set_selection
     */
    [[nodiscard]] window_operation_result set_choice_selection(window_handle choice,
                                                               std::int32_t selection) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_set_selection || !choice)
            return window_operation_result::error;

        return m_windows->ui_choice_set_selection(choice.value(), selection) == 1 ? window_operation_result::applied
                                                                                  : window_operation_result::error;
    }

    /**
     * @brief Read the selected zero-based item index from a native wxChoice.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @return The selected zero-based item index, or -1. The native ABI uses -1 both when no item is selected and
     * when the handle is invalid, the native type is wrong or the host rejects the call; this wrapper preserves that
     * ambiguity rather than inventing a distinct error value.
     * @details The host enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_get_selection
     */
    [[nodiscard]] std::int32_t choice_selection(window_handle choice) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_get_selection || !choice)
            return -1;

        return m_windows->ui_choice_get_selection(choice.value());
    }

    /**
     * @brief Copy the selected wxChoice item text to a bounded UTF-8 buffer.
     *
     * @param choice Live editor-scoped KUA window handle for a wxChoice.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied after writing the NUL-terminated string, possibly truncated; error when the
     * table/function/handle/ buffer is unavailable or the host rejects the call. The native operation uses 1/-1.
     * @details An empty selection copies an empty string. This operation does not provide a length-query form; the
     * caller retains ownership of the buffer. The host enforces GUI-thread use.
     * @see KUA_WindowsApi::ui_choice_get_string_selection
     */
    [[nodiscard]] window_operation_result get_choice_string_selection(window_handle choice, char* buffer,
                                                                      std::uint32_t capacity) const noexcept
    {
        if (!m_windows || !m_windows->ui_choice_get_string_selection || !choice || !buffer || capacity == 0)
            return window_operation_result::error;

        return m_windows->ui_choice_get_string_selection(choice.value(), buffer, capacity) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Append a column to a native report-mode wxListCtrl.
     * @param list Live editor-scoped list-control handle.
     * @param heading UTF-8 column heading consumed synchronously.
     * @param width Positive pixels, -1 for autosize, or -2 to size to the heading.
     * @return The new zero-based column index, including zero; nullopt on an unavailable/failed native operation.
     * @see KUA_WindowsApi::ui_list_ctrl_append_column
     */
    [[nodiscard]] std::optional<std::int32_t> append_list_column(window_handle list, const char* heading,
                                                                 std::int32_t width) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_append_column || !list || !heading)
            return std::nullopt;
        const std::int32_t index = m_windows->ui_list_ctrl_append_column(list.value(), heading, width);
        return index >= 0 ? std::optional<std::int32_t>{index} : std::nullopt;
    }

    /**
     * @brief Insert a row into a native report-mode wxListCtrl.
     * @param list Live editor-scoped list-control handle with at least one column.
     * @param index Insertion position from zero through the current item count.
     * @param text First-column UTF-8 text consumed synchronously.
     * @return The inserted zero-based row index; nullopt on failure.
     * @see KUA_WindowsApi::ui_list_ctrl_insert_item
     */
    [[nodiscard]] std::optional<std::int32_t> insert_list_item(window_handle list, std::uint32_t index,
                                                               const char* text) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_insert_item || !list || !text)
            return std::nullopt;
        const std::int32_t row = m_windows->ui_list_ctrl_insert_item(list.value(), index, text);
        return row >= 0 ? std::optional<std::int32_t>{row} : std::nullopt;
    }

    /**
     * @brief Set one cell's UTF-8 text in a native report-mode wxListCtrl.
     * @param list Live editor-scoped list-control handle.
     * @param row Existing zero-based row index.
     * @param column Existing zero-based column index.
     * @param text UTF-8 text consumed synchronously.
     * @return The native SetItem result mapped to applied/not_applied/error.
     * @see KUA_WindowsApi::ui_list_ctrl_set_item_text
     */
    [[nodiscard]] window_operation_result set_list_item_text(window_handle list, std::uint32_t row,
                                                             std::uint32_t column, const char* text) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_set_item_text || !list || !text)
            return window_operation_result::error;
        return detail::map_window_operation_result(
            m_windows->ui_list_ctrl_set_item_text(list.value(), row, column, text));
    }

    /**
     * @brief Copy one cell's text to a bounded caller-owned UTF-8 buffer.
     * @param list Live editor-scoped list-control handle.
     * @param row Existing zero-based row index.
     * @param column Existing zero-based column index.
     * @param buffer Non-null output storage.
     * @param capacity Buffer size in bytes including the terminator; must be nonzero.
     * @return applied on copy (possibly truncated), error on invalid inputs or host rejection.
     * @see KUA_WindowsApi::ui_list_ctrl_get_item_text
     */
    [[nodiscard]] window_operation_result get_list_item_text(window_handle list, std::uint32_t row,
                                                             std::uint32_t column, char* buffer,
                                                             std::uint32_t capacity) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_get_item_text || !list || !buffer || capacity == 0)
            return window_operation_result::error;
        return m_windows->ui_list_ctrl_get_item_text(list.value(), row, column, buffer, capacity) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Delete one row.
     * @param list Live editor-scoped list-control handle.
     * @param row Existing zero-based row index.
     * @return The native 1/0/-1 result mapped to applied/not_applied/error.
     */
    [[nodiscard]] window_operation_result delete_list_item(window_handle list, std::uint32_t row) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_delete_item || !list)
            return window_operation_result::error;
        return detail::map_window_operation_result(m_windows->ui_list_ctrl_delete_item(list.value(), row));
    }

    /**
     * @brief Delete all rows while retaining list columns.
     * @param list Live editor-scoped list-control handle.
     * @return The native 1/0/-1 result mapped to applied/not_applied/error.
     */
    [[nodiscard]] window_operation_result clear_list_items(window_handle list) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_delete_all_items || !list)
            return window_operation_result::error;
        return detail::map_window_operation_result(m_windows->ui_list_ctrl_delete_all_items(list.value()));
    }

    /**
     * @brief Return a valid row count, including zero, or nullopt for an invalid list/operation.
     * @param list Live editor-scoped list-control handle.
     * @return An optional non-negative row count.
     */
    [[nodiscard]] std::optional<std::uint32_t> list_item_count(window_handle list) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_get_item_count || !list)
            return std::nullopt;
        const std::int32_t count = m_windows->ui_list_ctrl_get_item_count(list.value());
        return count >= 0 ? std::optional<std::uint32_t>{static_cast<std::uint32_t>(count)} : std::nullopt;
    }

    /**
     * @brief Set or clear the selected state of one existing row.
     * @param list Live editor-scoped list-control handle.
     * @param row Existing zero-based row index.
     * @param selected True to select; false to clear selection.
     * @return The native 1/0/-1 result mapped to applied/not_applied/error.
     */
    [[nodiscard]] window_operation_result set_list_item_selected(window_handle list, std::uint32_t row,
                                                                 bool selected) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_set_item_selected || !list)
            return window_operation_result::error;
        return detail::map_window_operation_result(
            m_windows->ui_list_ctrl_set_item_selected(list.value(), row, selected ? 1 : 0));
    }

    /**
     * @brief Return the first selected row index, or -1 when none/invalid.
     * @param list Live editor-scoped list-control handle.
     * @return The first selected row or -1.
     * @details For multi-selection style controls the native first selected row is returned.
     */
    [[nodiscard]] std::int32_t selected_list_item(window_handle list) const noexcept
    {
        if (!m_windows || !m_windows->ui_list_ctrl_get_selected_item || !list)
            return -1;
        return m_windows->ui_list_ctrl_get_selected_item(list.value());
    }

    /**
     * @brief Enable or disable a native window.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param enabled True to enable the window; false to disable it.
     * @return applied when the host returns 1; error when the capability/function/handle is invalid or the host rejects
     * the call. The native operation uses 1/-1 and does not use 0.
     * @details This forwards to wxWindow::Enable through the host's existing ABI operation; the client does not queue
     * calls or change the GUI-thread requirement.
     * @see KUA_WindowsApi::ui_window_enable
     */
    [[nodiscard]] window_operation_result enable(window_handle window, bool enabled) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_enable || !window)
            return window_operation_result::error;

        return m_windows->ui_window_enable(window.value(), enabled ? 1 : 0) == 1 ? window_operation_result::applied
                                                                                 : window_operation_result::error;
    }

    /**
     * @brief Raise a native window above its siblings.
     *
     * @param window Live editor-scoped KUA window handle.
     * @return applied when the host returns 1; error when the capability/function/handle is invalid or the host rejects
     * the call. The native operation uses 1/-1 and does not use 0.
     * @details This forwards to the host's existing raise operation and remains subject to GUI-thread validation.
     * @see KUA_WindowsApi::ui_window_raise
     */
    [[nodiscard]] window_operation_result raise(window_handle window) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_raise || !window)
            return window_operation_result::error;

        return m_windows->ui_window_raise(window.value()) == 1 ? window_operation_result::applied
                                                               : window_operation_result::error;
    }

    /**
     * @brief Request keyboard focus for a native window.
     *
     * @param window Live editor-scoped KUA window handle.
     * @return applied when the host returns 1; error when the capability/function/handle is invalid or the host rejects
     * the call. The native operation uses 1/-1 and does not use 0.
     * @details This forwards the existing KUA focus operation. It does not activate a different editor or bypass the
     * host's editor-context checks. The host still enforces its GUI-thread requirement.
     * @see KUA_WindowsApi::ui_window_set_focus
     */
    [[nodiscard]] window_operation_result set_focus(window_handle window) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_focus || !window)
            return window_operation_result::error;

        return m_windows->ui_window_set_focus(window.value()) == 1 ? window_operation_result::applied
                                                                   : window_operation_result::error;
    }

    /**
     * @brief Set a native window's size in screen pixels.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param width Non-negative width in screen pixels; the host rejects negative dimensions.
     * @param height Non-negative height in screen pixels; the host rejects negative dimensions.
     * @return applied when the host returns 1; error for an unavailable operation, invalid handle/dimensions or any
     * rejected/ unexpected status. This native operation uses 1/-1 and does not use 0.
     * @details Dimensions are forwarded unchanged; native sizing and GUI-thread policy remain host-owned.
     * @see KUA_WindowsApi::ui_window_set_size
     */
    [[nodiscard]] window_operation_result set_size(window_handle window, std::int32_t width,
                                                   std::int32_t height) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_size || !window)
            return window_operation_result::error;

        return m_windows->ui_window_set_size(window.value(), width, height) == 1 ? window_operation_result::applied
                                                                                 : window_operation_result::error;
    }

    /**
     * @brief Read a native window size in screen pixels.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param width Required caller-owned output pointer for the window width; it must not overlap `height`.
     * @param height Required caller-owned output pointer for the window height; it must not overlap `width`.
     * @return applied when the host returns 1; error when the table, function, handle or output pointers are invalid
     * or the host rejects the operation. Output storage is unchanged on error.
     * @details The host rejects aliased or partially overlapping output byte ranges before resolving the native
     * window. The caller retains ownership of both output values, and the host enforces the GUI-thread requirement.
     * @see KUA_WindowsApi::ui_window_get_size
     */
    [[nodiscard]] window_operation_result get_size(window_handle window, std::int32_t* width,
                                                   std::int32_t* height) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_get_size || !window || !width || !height)
            return window_operation_result::error;

        return m_windows->ui_window_get_size(window.value(), width, height) == 1 ? window_operation_result::applied
                                                                                 : window_operation_result::error;
    }

    /**
     * @brief Move a native window within its parent's coordinate system.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param x X position in the parent's coordinate system, in screen pixels.
     * @param y Y position in the parent's coordinate system, in screen pixels.
     * @return applied when the host returns 1; error when the operation is unavailable or the host rejects the call.
     * This native operation uses 1/-1 and does not use 0.
     * @details Position values are forwarded unchanged; native coordinate interpretation and GUI-thread policy remain
     * host-owned.
     * @see KUA_WindowsApi::ui_window_set_position
     */
    [[nodiscard]] window_operation_result set_position(window_handle window, std::int32_t x,
                                                       std::int32_t y) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_position || !window)
            return window_operation_result::error;

        return m_windows->ui_window_set_position(window.value(), x, y) == 1 ? window_operation_result::applied
                                                                            : window_operation_result::error;
    }

    /**
     * @brief Read a native window position in its parent's coordinate system.
     *
     * @param window Live editor-scoped KUA window handle.
     * @param x Required caller-owned output pointer for the X position; it must not overlap `y`.
     * @param y Required caller-owned output pointer for the Y position; it must not overlap `x`.
     * @return applied when the host returns 1; error when the table, function, handle or output pointers are invalid
     * or the host rejects the operation. Output storage is unchanged on error.
     * @details The host rejects aliased or partially overlapping output byte ranges before resolving the native
     * window. The caller retains ownership of both output values, and the host enforces the GUI-thread requirement.
     * @see KUA_WindowsApi::ui_window_get_position
     */
    [[nodiscard]] window_operation_result get_position(window_handle window, std::int32_t* x,
                                                       std::int32_t* y) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_get_position || !window || !x || !y)
            return window_operation_result::error;

        return m_windows->ui_window_get_position(window.value(), x, y) == 1 ? window_operation_result::applied
                                                                            : window_operation_result::error;
    }

    /**
     * @brief Copy the current direct children of a native window.
     * @param parent Live editor-scoped parent window handle.
     * @return An owned vector of child window handles (empty when there are no children), or nullopt when the
     * capability/function/handle is invalid or the count changes while the child list is copied.
     * @details The host is queried for the total count, then asked to fill an exactly-sized caller-owned array.
     * The client rejects a changed count or a zero token instead of returning a partial/stale list.
     * @see KUA_WindowsApi::ui_window_get_children
     */
    [[nodiscard]] std::optional<std::vector<window_handle>> children(window_handle parent) const
    {
        if (!m_windows || !m_windows->ui_window_get_children || !parent)
            return std::nullopt;

        return detail::read_window_handle_snapshot([&](std::uint64_t* handles, std::uint32_t capacity) {
            return m_windows->ui_window_get_children(parent.value(), handles, capacity);
        });
    }

    /**
     * @brief Copy all currently associated top-level windows for one editor.
     * @param editor_frame Live primary editor-frame handle.
     * @return An owned vector of top-level window handles, including an empty vector when none exist, or nullopt when
     * the capability/function/frame is invalid or the count changes while the handles are copied.
     * @details The method uses a count query followed by a bounded copy and rejects a changing count or zero token.
     * @see KUA_WindowsApi::ui_window_get_top_level_windows
     */
    [[nodiscard]] std::optional<std::vector<window_handle>> top_level_windows(editor_frame_handle editor_frame) const
    {
        if (!m_windows || !m_windows->ui_window_get_top_level_windows || !editor_frame)
            return std::nullopt;

        return detail::read_window_handle_snapshot([&](std::uint64_t* handles, std::uint32_t capacity) {
            return m_windows->ui_window_get_top_level_windows(editor_frame.value(), handles, capacity);
        });
    }

    /**
     * @brief Copy a native wxWidgets runtime class name into caller-owned storage.
     * @param window Live editor-scoped window handle.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied when the host writes the NUL-terminated name (possibly truncated); error when the capability,
     * callback, handle or buffer is invalid or the host rejects the operation.
     * @details This C ABI member has no length-query form. The caller retains ownership of the buffer.
     * @see KUA_WindowsApi::ui_window_get_class_name
     */
    [[nodiscard]] window_operation_result class_name(window_handle window, char* buffer,
                                                     std::uint32_t capacity) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_get_class_name || !window || !buffer || capacity == 0)
            return window_operation_result::error;

        return m_windows->ui_window_get_class_name(window.value(), buffer, capacity) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Create a detached native box or flexible-grid sizer.
     * @param kind KUA_UI_SIZER_BOX or KUA_UI_SIZER_FLEX_GRID.
     * @param orientation wxHORIZONTAL or wxVERTICAL for a box sizer; ignored for a flex-grid sizer.
     * @param rows Fixed flex-grid row count, or zero to derive it from a positive column count.
     * @param cols Fixed flex-grid column count, or zero to derive it from a positive row count.
     * @param vgap Non-negative flex-grid vertical gap in pixels; ignored for a box sizer.
     * @param hgap Non-negative flex-grid horizontal gap in pixels; ignored for a box sizer.
     * @return A nonzero sizer handle when native creation/registration succeeds; nullopt for invalid parameters,
     * missing capability/callback or native creation failure.
     * @details The client does not own the sizer and does not duplicate host-side kind, dimension or GUI-thread checks.
     * @see KUA_WindowsApi::ui_sizer_create
     */
    [[nodiscard]] std::optional<sizer_handle> create_sizer(std::uint32_t kind, std::int32_t orientation,
                                                           std::int32_t rows, std::int32_t cols, std::int32_t vgap,
                                                           std::int32_t hgap) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_create)
            return std::nullopt;

        const auto token = m_windows->ui_sizer_create(kind, orientation, rows, cols, vgap, hgap);
        if (token == 0)
            return std::nullopt;
        return sizer_handle(token);
    }

    /**
     * @brief Add a window to a sizer with native proportion, flags and border.
     * @param sizer Live sizer handle.
     * @param child Live child window handle in the same editor context.
     * @param proportion Non-negative native wxSizer growth proportion.
     * @param flags Native wxSizer flags compatible with KiCad's wxWidgets build.
     * @param border Non-negative border width in pixels.
     * @return applied only when the host returns 1; error for invalid handles/arguments, unsupported ownership,
     * invalid sizer topology or native failure. The operation has a strict 1/-1 contract.
     * @see KUA_WindowsApi::ui_sizer_add
     */
    [[nodiscard]] window_operation_result add_to_sizer(sizer_handle sizer, window_handle child, std::int32_t proportion,
                                                       std::int32_t flags, std::int32_t border) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_add || !sizer || !child)
            return window_operation_result::error;

        return m_windows->ui_sizer_add(sizer.value(), child.value(), proportion, flags, border) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Add a nested sizer to a parent sizer with native proportion, flags and border.
     * @param sizer Live parent sizer handle.
     * @param child Live child sizer handle in the same editor context.
     * @param proportion Non-negative native wxSizer growth proportion.
     * @param flags Native wxSizer flags compatible with KiCad's wxWidgets build.
     * @param border Non-negative border width in pixels.
     * @return applied only when the host returns 1; error for invalid handles/arguments, an already-owned/cyclic
     * topology or native failure. The operation has a strict 1/-1 contract.
     * @see KUA_WindowsApi::ui_sizer_add
     */
    [[nodiscard]] window_operation_result add_to_sizer(sizer_handle sizer, sizer_handle child, std::int32_t proportion,
                                                       std::int32_t flags, std::int32_t border) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_add || !sizer || !child)
            return window_operation_result::error;

        return m_windows->ui_sizer_add(sizer.value(), child.value(), proportion, flags, border) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Install a sizer as a window's root layout sizer.
     * @param window Live window handle that will own the root sizer.
     * @param sizer Detached sizer handle in the same editor context.
     * @return applied only when the host returns 1; error for invalid handles, incompatible ownership/topology or
     * native failure. The operation has a strict 1/-1 contract.
     * @details Replacing the root sizer destroys the previous native tree and invalidates handles for that tree.
     * @see KUA_WindowsApi::ui_window_set_sizer
     */
    [[nodiscard]] window_operation_result set_sizer(window_handle window, sizer_handle sizer) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_sizer || !window || !sizer)
            return window_operation_result::error;

        return m_windows->ui_window_set_sizer(window.value(), sizer.value()) == 1 ? window_operation_result::applied
                                                                                  : window_operation_result::error;
    }

    /**
     * @brief Run the native wxWindow layout operation.
     * @param window Live window handle.
     * @return applied when wxWindow::Layout() returns true, not_applied when it returns false for a valid window,
     * or error when the capability/function/handle/type/thread is invalid.
     * @see KUA_WindowsApi::ui_window_layout
     */
    [[nodiscard]] window_operation_result layout(window_handle window) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_layout || !window)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_window_layout(window.value()));
    }

    /**
     * @brief Append a page window to a native wxNotebook.
     * @param notebook Live notebook handle.
     * @param page Live direct-child page window handle in the same editor.
     * @param label Non-null UTF-8 page label, consumed synchronously by the host.
     * @param select True to select the appended page; false to leave current selection unchanged.
     * @return The native AddPage result: applied for 1, not_applied for 0, error for -1/unexpected.
     * @see KUA_WindowsApi::ui_notebook_add_page
     */
    [[nodiscard]] window_operation_result notebook_add_page(window_handle notebook, window_handle page,
                                                            const char* label, bool select) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_add_page || !notebook || !page || !label)
            return window_operation_result::error;

        return detail::map_window_operation_result(
            m_windows->ui_notebook_add_page(notebook.value(), page.value(), label, select ? 1 : 0));
    }

    /**
     * @brief Insert a page window at a specific wxNotebook index.
     * @param notebook Live notebook handle.
     * @param index Zero-based insertion index in the inclusive range 0..page_count.
     * @param page Live direct-child page window handle in the same editor.
     * @param label Non-null UTF-8 page label, consumed synchronously by the host.
     * @param select True to select the inserted page; false to leave current selection unchanged.
     * @return The native InsertPage result: applied for 1, not_applied for 0, error for -1/unexpected.
     * @see KUA_WindowsApi::ui_notebook_insert_page
     */
    [[nodiscard]] window_operation_result notebook_insert_page(window_handle notebook, std::uint32_t index,
                                                               window_handle page, const char* label,
                                                               bool select) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_insert_page || !notebook || !page || !label)
            return window_operation_result::error;

        return detail::map_window_operation_result(
            m_windows->ui_notebook_insert_page(notebook.value(), index, page.value(), label, select ? 1 : 0));
    }

    /**
     * @brief Detach a page from a notebook without destroying its native window.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index in the current notebook.
     * @return The native RemovePage result: applied for 1, not_applied for 0, error for -1/unexpected.
     * @details The page remains alive and retains its KUA window handle after a successful detach.
     * @see KUA_WindowsApi::ui_notebook_remove_page
     */
    [[nodiscard]] window_operation_result notebook_remove_page(window_handle notebook,
                                                               std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_remove_page || !notebook)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_notebook_remove_page(notebook.value(), index));
    }

    /**
     * @brief Delete a page from a notebook and destroy its native window.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index in the current notebook.
     * @return The native DeletePage result: applied for 1, not_applied for 0, error for -1/unexpected.
     * @details Successful deletion invalidates KUA handles for the destroyed page window tree.
     * @see KUA_WindowsApi::ui_notebook_delete_page
     */
    [[nodiscard]] window_operation_result notebook_delete_page(window_handle notebook,
                                                               std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_delete_page || !notebook)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_notebook_delete_page(notebook.value(), index));
    }

    /**
     * @brief Get the number of pages in a wxNotebook.
     * @param notebook Live notebook handle.
     * @return The page count, including zero for an empty notebook; nullopt when the handle is invalid or not a
     * wxNotebook.
     * @see KUA_WindowsApi::ui_notebook_get_page_count
     */
    [[nodiscard]] std::optional<std::uint32_t> notebook_page_count(window_handle notebook) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_page_count || !notebook)
            return std::nullopt;

        const std::int32_t count = m_windows->ui_notebook_get_page_count(notebook.value());
        if (count < 0)
            return std::nullopt;
        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Set the selected page of a wxNotebook.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index; the host validates it against the current count.
     * @return applied only when the host returns 1; error for a missing callback, invalid handle/index, native type or
     * thread error. This native operation uses 1/-1 and does not use 0.
     * @see KUA_WindowsApi::ui_notebook_set_selection
     */
    [[nodiscard]] window_operation_result notebook_set_selection(window_handle notebook,
                                                                 std::int32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_set_selection || !notebook)
            return window_operation_result::error;

        return m_windows->ui_notebook_set_selection(notebook.value(), index) == 1 ? window_operation_result::applied
                                                                                  : window_operation_result::error;
    }

    /**
     * @brief Copy a notebook page label into caller-owned UTF-8 storage.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied after the host writes the NUL-terminated label (possibly truncated); error when the capability,
     * callback, handle, index, buffer or thread is invalid.
     * @details This callback has no length-query form; the caller retains ownership of the output buffer.
     * @see KUA_WindowsApi::ui_notebook_get_page_text
     */
    [[nodiscard]] window_operation_result notebook_page_text(window_handle notebook, std::uint32_t index, char* buffer,
                                                             std::uint32_t capacity) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_page_text || !notebook || !buffer || capacity == 0)
            return window_operation_result::error;

        return m_windows->ui_notebook_get_page_text(notebook.value(), index, buffer, capacity) == 1
                   ? window_operation_result::applied
                   : window_operation_result::error;
    }

    /**
     * @brief Resolve a borrowed notebook page window by its current zero-based index.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index.
     * @return The editor-scoped page window handle or nullopt when not found, invalid or unavailable.
     * @details The returned token is non-owning and can become stale after page deletion.
     * @see KUA_WindowsApi::ui_notebook_get_page
     */
    [[nodiscard]] std::optional<window_handle> notebook_page(window_handle notebook, std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_page || !notebook)
            return std::nullopt;

        const auto token = m_windows->ui_notebook_get_page(notebook.value(), index);
        if (token == 0)
            return std::nullopt;
        return window_handle(token);
    }

    /**
     * @brief Read the selected zero-based page index from a wxNotebook.
     * @param notebook Live notebook handle.
     * @return The selected index, or -1. The native ABI uses -1 both when no page is selected and when the notebook
     * handle/type is invalid; the wrapper preserves that ambiguity.
     * @see KUA_WindowsApi::ui_notebook_get_selection
     */
    [[nodiscard]] std::int32_t notebook_selection(window_handle notebook) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_selection || !notebook)
            return -1;

        return m_windows->ui_notebook_get_selection(notebook.value());
    }

    /**
     * @brief Change a notebook page label.
     * @param notebook Live notebook handle.
     * @param index Zero-based page index.
     * @param text Non-null UTF-8 page label, consumed synchronously by the host.
     * @return The native SetPageText result: applied for 1, not_applied for 0, error for -1/unexpected.
     * @see KUA_WindowsApi::ui_notebook_set_page_text
     */
    [[nodiscard]] window_operation_result notebook_set_page_text(window_handle notebook, std::uint32_t index,
                                                                 const char* text) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_set_page_text || !notebook || !text)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_notebook_set_page_text(notebook.value(), index, text));
    }

    /**
     * @brief Subscribe to shown, hidden and destroying notifications for one editor's native windows.
     * @param editor_frame Live primary editor-frame handle.
     * @param callback Non-null callback invoked synchronously on the GUI thread.
     * @param user_data Extension-owned context passed unchanged to each notification.
     * @return An opaque observer token, or nullopt when the callback/table/frame is unavailable or rejected.
     * @details This is an explicit token, not an RAII subscription. Keep user_data alive until unobserve succeeds and
     * any callback already in progress has returned, or until the owning frame is destroyed. The DESTROYING event's
     * window handle is callback-scoped and must not be retained.
     * @see KUA_WindowsApi::ui_window_observe
     */
    [[nodiscard]] std::optional<window_observer_token> observe_windows(editor_frame_handle editor_frame,
                                                                       KUA_UiWindowEventCallback callback,
                                                                       void* user_data) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_observe || !editor_frame || !callback)
            return std::nullopt;

        const auto token = m_windows->ui_window_observe(editor_frame.value(), callback, user_data);
        if (token == 0)
            return std::nullopt;
        return window_observer_token(token);
    }

    /**
     * @brief Remove an explicit window observer token.
     * @param observer Token returned by observe_windows().
     * @return applied only when the host returns 1; error for an invalid token, unavailable callback or host rejection.
     * @details Successful removal suppresses future notifications but does not wait for a callback already in progress.
     * @see KUA_WindowsApi::ui_window_unobserve
     */
    [[nodiscard]] window_operation_result unobserve_window(window_observer_token observer) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_unobserve || !observer)
            return window_operation_result::error;

        return m_windows->ui_window_unobserve(observer.value()) == 1 ? window_operation_result::applied
                                                                     : window_operation_result::error;
    }

  private:
    const KUA_WindowsApi* m_windows{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP

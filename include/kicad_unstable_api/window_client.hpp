#ifndef KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP
#define KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP

/**
 * @file window_client.hpp
 * @brief Small header-only C++ client for common KUA native-window operations.
 *
 * @details This facade wraps existing C ABI members. It does not own the host
 * table or native windows, dispatch work to the GUI thread, or bypass the
 * host's thread, editor-ownership and stale-handle validation.
 *
 * @see KUA_WindowsApi
 * @example tests/native/test_kua_window_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>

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
 * permitted by the corresponding C ABI operation.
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


  private:
    const KUA_WindowsApi* m_windows{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP

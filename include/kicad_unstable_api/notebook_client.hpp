#ifndef KICAD_UNSTABLE_API_NOTEBOOK_CLIENT_HPP
#define KICAD_UNSTABLE_API_NOTEBOOK_CLIENT_HPP

/**
 * @file notebook_client.hpp
 * @brief Header-only C++ client for KUA-owned wxNotebook controls.
 *
 * The client exposes editor-scoped window tokens only. Page attachment,
 * detachment, destruction, labels and selection remain native wxWidgets
 * operations, validated by the KUA C ABI on the GUI thread.
 *
 * @see docs/api/notebook-client.md
 * @example tests/native/test_kua_window_client.cpp
 */

#include <kicad_unstable_api/window_client.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace kua
{

/**
 * @brief Non-owning convenience client for the notebook portion of KUA's Windows ABI.
 *
 * `remove_page()` detaches the page while preserving its native window and
 * KUA handle. `delete_page()` destroys the page window and invalidates its
 * KUA handle through the host's normal window-destroy path.
 */
class notebook_client final
{
  public:
    explicit notebook_client(const KUA_HostApi* host) noexcept
        : m_windows(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->windows : nullptr)
    {
    }

    /** @brief True when the ABI-v1 notebook capability members are available. */
    [[nodiscard]] bool available() const noexcept
    {
        return m_windows && m_windows->ui_notebook_add_page && m_windows->ui_notebook_insert_page &&
               m_windows->ui_notebook_remove_page && m_windows->ui_notebook_delete_page &&
               m_windows->ui_notebook_get_page_count && m_windows->ui_notebook_set_selection &&
               m_windows->ui_notebook_get_selection && m_windows->ui_notebook_get_page &&
               m_windows->ui_notebook_get_page_text && m_windows->ui_notebook_set_page_text;
    }

    /**
     * @brief Append a direct-child window as a native notebook page.
     * @return applied on success, not_applied when wxNotebook::AddPage returns false, or error on invalid inputs.
     */
    [[nodiscard]] window_operation_result add_page(window_handle notebook, window_handle page, const char* label,
                                                    bool select) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_add_page || !notebook || !page || !label)
            return window_operation_result::error;
        return detail::map_window_operation_result(
            m_windows->ui_notebook_add_page(notebook.value(), page.value(), label, select ? 1 : 0));
    }

    /**
     * @brief Insert a direct-child window at a zero-based page index.
     * @return applied on success, not_applied when wxNotebook::InsertPage returns false, or error.
     */
    [[nodiscard]] window_operation_result insert_page(window_handle notebook, std::uint32_t index,
                                                       window_handle page, const char* label,
                                                       bool select) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_insert_page || !notebook || !page || !label)
            return window_operation_result::error;
        return detail::map_window_operation_result(
            m_windows->ui_notebook_insert_page(notebook.value(), index, page.value(), label, select ? 1 : 0));
    }

    /**
     * @brief Detach a page without destroying its native window or invalidating its KUA handle.
     * @return applied, not_applied for a native false result, or error.
     */
    [[nodiscard]] window_operation_result remove_page(window_handle notebook, std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_remove_page || !notebook)
            return window_operation_result::error;
        return detail::map_window_operation_result(m_windows->ui_notebook_remove_page(notebook.value(), index));
    }

    /**
     * @brief Delete a page and destroy its native window; the host invalidates its KUA handle.
     * @return applied, not_applied for a native false result, or error.
     */
    [[nodiscard]] window_operation_result delete_page(window_handle notebook, std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_delete_page || !notebook)
            return window_operation_result::error;
        return detail::map_window_operation_result(m_windows->ui_notebook_delete_page(notebook.value(), index));
    }

    /**
     * @brief Return a valid page count, including zero for an empty notebook.
     * @return The nonnegative page count, or std::nullopt for an invalid notebook/call.
     */
    [[nodiscard]] std::optional<std::uint32_t> page_count(window_handle notebook) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_page_count || !notebook)
            return std::nullopt;
        const auto count = m_windows->ui_notebook_get_page_count(notebook.value());
        if (count < 0)
            return std::nullopt;
        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Select a notebook page by its zero-based index.
     * @return applied on success or error for an invalid index/handle/thread; the C ABI does not return zero.
     */
    [[nodiscard]] window_operation_result set_selection(window_handle notebook, std::int32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_set_selection || !notebook)
            return window_operation_result::error;
        const auto result = m_windows->ui_notebook_set_selection(notebook.value(), index);
        return result == 1 ? window_operation_result::applied : window_operation_result::error;
    }

    /**
     * @brief Get the selected zero-based page index.
     * @return The selected index, or the native `-1` sentinel for no selection/invalid notebook.
     */
    [[nodiscard]] std::int32_t selection(window_handle notebook) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_selection || !notebook)
            return -1;
        return m_windows->ui_notebook_get_selection(notebook.value());
    }

    /**
     * @brief Get a borrowed opaque page-window handle for a current page index.
     * @return A copied editor-scoped handle, or std::nullopt when no page is available.
     */
    [[nodiscard]] std::optional<window_handle> page(window_handle notebook, std::uint32_t index) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_get_page || !notebook)
            return std::nullopt;
        const auto token = m_windows->ui_notebook_get_page(notebook.value(), index);
        if (token == 0)
            return std::nullopt;
        return window_handle(token);
    }

    /**
     * @brief Copy a page label into Python/C++-owned UTF-8 storage.
     * @details The C ABI truncates to the fixed 512-byte output buffer, including the NUL.
     */
    [[nodiscard]] std::optional<std::string> page_text(window_handle notebook, std::uint32_t index) const
    {
        if (!m_windows || !m_windows->ui_notebook_get_page_text || !notebook)
            return std::nullopt;
        std::array<char, 512> buffer{};
        if (m_windows->ui_notebook_get_page_text(notebook.value(), index, buffer.data(),
                                                 static_cast<std::uint32_t>(buffer.size())) != 1)
            return std::nullopt;
        return std::string(buffer.data());
    }

    /**
     * @brief Set a notebook page's UTF-8 label.
     * @return applied, not_applied for a native false result, or error.
     */
    [[nodiscard]] window_operation_result set_page_text(window_handle notebook, std::uint32_t index,
                                                         const char* text) const noexcept
    {
        if (!m_windows || !m_windows->ui_notebook_set_page_text || !notebook || !text)
            return window_operation_result::error;
        return detail::map_window_operation_result(
            m_windows->ui_notebook_set_page_text(notebook.value(), index, text));
    }

  private:
    const KUA_WindowsApi* m_windows{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_NOTEBOOK_CLIENT_HPP

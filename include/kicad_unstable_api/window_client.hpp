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
 * @see docs/api/window-client.md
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
     * @brief Run native wxWindow layout for a live editor-scoped window.
     *
     * @param window Live KUA window handle.
     * @return applied when Layout() returns true, not_applied when it returns
     * false for a valid window, or error for an invalid handle/function/thread.
     */
    [[nodiscard]] window_operation_result layout(window_handle window) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_layout || !window)
            return window_operation_result::error;

        return detail::map_window_operation_result(m_windows->ui_window_layout(window.value()));
    }

    /**
     * @brief Return a copied snapshot of the direct child windows of a live parent.
     *
     * @param parent Live editor-scoped parent window handle.
     * @return A vector containing copied opaque child handles. An empty vector
     * is a valid snapshot of a parent with zero direct children; std::nullopt
     * indicates an invalid parent, unavailable capability, GUI-thread violation,
     * malformed zero child token, or a child list that changed during both
     * bounded snapshot attempts.
     *
     * @details GUI-thread-only. The host writes at most the supplied capacity.
     * If the child count grows between the count and copy calls, the client
     * retries once with the newly reported count and fails rather than silently
     * returning a truncated snapshot if it grows again.
     */
    [[nodiscard]] std::optional<std::vector<window_handle>> children(window_handle parent) const
    {
        if (!m_windows || !m_windows->ui_window_get_children || !parent)
            return std::nullopt;

        auto required = m_windows->ui_window_get_children(parent.value(), nullptr, 0);
        if (required < 0)
            return std::nullopt;
        if (required == 0)
            return std::vector<window_handle>{};

        for (int attempt = 0; attempt < 2; ++attempt) {
            std::vector<std::uint64_t> tokens(static_cast<std::size_t>(required));
            const auto total = m_windows->ui_window_get_children(parent.value(), tokens.data(),
                                                                 static_cast<std::uint32_t>(tokens.size()));
            if (total < 0)
                return std::nullopt;
            if (static_cast<std::size_t>(total) > tokens.size()) {
                required = total;
                continue;
            }

            tokens.resize(static_cast<std::size_t>(total));
            std::vector<window_handle> snapshot;
            snapshot.reserve(tokens.size());
            for (const auto token : tokens) {
                if (token == 0)
                    return std::nullopt;
                snapshot.emplace_back(window_handle(token));
            }
            return snapshot;
        }

        return std::nullopt;
    }

  private:
    const KUA_WindowsApi* m_windows{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_WINDOW_CLIENT_HPP

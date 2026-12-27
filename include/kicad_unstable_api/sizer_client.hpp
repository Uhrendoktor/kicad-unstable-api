#ifndef KICAD_UNSTABLE_API_SIZER_CLIENT_HPP
#define KICAD_UNSTABLE_API_SIZER_CLIENT_HPP

/**
 * @file sizer_client.hpp
 * @brief Header-only C++ client for KUA-owned wxSizer trees.
 *
 * The client exposes copied typed sizer handles and forwards all ownership,
 * cycle, window-descendant and GUI-thread validation to the KUA C ABI.
 * Sizers are non-owning tokens to extensions; attaching/replacing a root
 * sizer transfers native ownership to the target wxWindow.
 *
 * @see docs/api/sizer-client.md
 * @example tests/native/test_kua_window_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>

namespace kua
{

/** @brief wxWidgets orientation values accepted by KUA box sizer creation. */
enum class sizer_orientation : std::int32_t
{
    horizontal = 0x0004,
    vertical = 0x0008
};

/** @brief Result of operations that either apply or reject a sizer mutation. */
enum class sizer_operation_result : std::int32_t
{
    error = -1,
    applied = 1
};

/**
 * @brief Small typed client for creating and composing native KUA sizer trees.
 *
 * @details The client borrows the host-owned KUA_WindowsApi table. It does not
 * own the native sizer, dispatch to the GUI thread, or bypass the host's
 * ownership/cycle checks. A successful root attachment transfers native
 * ownership to the target window; replacing a root invalidates the previous
 * sizer tree and its handles.
 */
class sizer_client final
{
  public:
    explicit sizer_client(const KUA_HostApi* host) noexcept
        : m_windows(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->windows : nullptr)
    {
    }

    /** @brief True when the ABI-v1 Windows capability table is present. */
    [[nodiscard]] bool available() const noexcept { return m_windows != nullptr; }

    /**
     * @brief Create a native horizontal or vertical box sizer.
     * @param orientation wxHORIZONTAL (0x0004) or wxVERTICAL (0x0008).
     * @return A copied typed handle when creation succeeds; empty otherwise.
     */
    [[nodiscard]] std::optional<sizer_handle> create_box(sizer_orientation orientation) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_create ||
            (orientation != sizer_orientation::horizontal && orientation != sizer_orientation::vertical))
            return std::nullopt;

        const auto token = m_windows->ui_sizer_create(KUA_UI_SIZER_BOX, static_cast<std::int32_t>(orientation),
                                                       0, 0, 0, 0);
        if (token == 0)
            return std::nullopt;
        return sizer_handle(token);
    }

    /**
     * @brief Create a flexible grid sizer.
     * @param rows Non-negative row count; zero derives rows from columns.
     * @param cols Non-negative column count; zero derives columns from rows.
     * @param vgap Non-negative vertical gap in pixels.
     * @param hgap Non-negative horizontal gap in pixels.
     * @return A copied typed handle when creation succeeds; empty otherwise.
     */
    [[nodiscard]] std::optional<sizer_handle> create_flex_grid(std::int32_t rows, std::int32_t cols,
                                                                std::int32_t vgap, std::int32_t hgap) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_create)
            return std::nullopt;
        const auto token = m_windows->ui_sizer_create(KUA_UI_SIZER_FLEX_GRID, 0, rows, cols, vgap, hgap);
        if (token == 0)
            return std::nullopt;
        return sizer_handle(token);
    }

    /**
     * @brief Add a live window child to a parent sizer.
     * @param sizer Parent sizer token.
     * @param child Live KUA window token.
     * @param proportion Non-negative wxSizer growth proportion.
     * @param flags Native wxSizer flags from the KiCad wxWidgets build.
     * @param border Non-negative border width in pixels.
     * @return applied on success; error on invalid handles, duplicate ownership or rejected inputs.
     */
    [[nodiscard]] sizer_operation_result add_window(sizer_handle sizer, window_handle child,
                                                     std::int32_t proportion, std::int32_t flags,
                                                     std::int32_t border) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_add || !sizer || !child)
            return sizer_operation_result::error;
        return m_windows->ui_sizer_add(sizer.value(), child.value(), proportion, flags, border) == 1
                   ? sizer_operation_result::applied
                   : sizer_operation_result::error;
    }

    /**
     * @brief Add a nested child sizer to a parent sizer.
     * @return applied on success; error on cycles, duplicate parentage or invalid ownership.
     */
    [[nodiscard]] sizer_operation_result add_sizer(sizer_handle sizer, sizer_handle child,
                                                    std::int32_t proportion, std::int32_t flags,
                                                    std::int32_t border) const noexcept
    {
        if (!m_windows || !m_windows->ui_sizer_add || !sizer || !child)
            return sizer_operation_result::error;
        return m_windows->ui_sizer_add(sizer.value(), child.value(), proportion, flags, border) == 1
                   ? sizer_operation_result::applied
                   : sizer_operation_result::error;
    }

    /**
     * @brief Install a sizer as the root layout for a live window.
     * @details Replacing an existing root destroys the old native tree and
     * invalidates its sizer handles; the host checks descendants and cycles.
     */
    [[nodiscard]] sizer_operation_result set_root_sizer(window_handle window, sizer_handle sizer) const noexcept
    {
        if (!m_windows || !m_windows->ui_window_set_sizer || !window || !sizer)
            return sizer_operation_result::error;
        return m_windows->ui_window_set_sizer(window.value(), sizer.value()) == 1
                   ? sizer_operation_result::applied
                   : sizer_operation_result::error;
    }

  private:
    const KUA_WindowsApi* m_windows{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_SIZER_CLIENT_HPP

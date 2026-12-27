#ifndef KICAD_UNSTABLE_API_MENU_CLIENT_HPP
#define KICAD_UNSTABLE_API_MENU_CLIENT_HPP

/**
 * @file menu_client.hpp
 * @brief Small header-only C++ client for native menu bars, popup menus and command bindings.
 *
 * @details This facade wraps the existing KUA_MenusApi C function table. It
 * does not own the host table, native frame or native menus, dispatch to the
 * GUI thread, or bypass the host's stale-handle and editor checks.
 *
 * @see KUA_MenusApi
 * @example tests/native/test_kua_menu_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <cstring>
#include <optional>
#include <string_view>

/**
 * @page kua_cpp_menu_client C++ Menu capability client
 * @brief Typed wrappers for native menu bars, menus, menu items and command bindings.
 *
 * The menu client borrows the existing ABI-v1 `KUA_MenusApi` table. It adds
 * no ownership or lifecycle independent of the host. Menu handles remain
 * editor-scoped and every native call retains the host's stale-handle,
 * editor-context and GUI-thread validation.
 *
 * `get_menu_bar()` returns a borrowed editor menu-bar handle;
 * `menu_bar_menu_at()` returns a borrowed handle to a menu that remains
 * attached to that bar. Neither handle is owned by this client and an
 * attached menu must not be passed to `destroy_detached()`.
 * `delete_item()` removes an item by command ID. When it removes a
 * KUA-owned submenu, the host detaches that submenu and preserves its
 * existing handle; an untracked native submenu is destroyed by the host.
 *
 * Item-count queries return an optional count, where an empty menu is a
 * successful count of zero. Item enabled/checked queries distinguish a
 * false state from an invalid/missing item through `std::optional<bool>`.
 * Operations documented as 1/0/-1 preserve those meanings in
 * `menu_operation_result`; strict 1/-1 operations map every non-1 result
 * to `error`.
 *
 * Menu-bar append/insert and submenu append/insert transfer ownership only
 * after the native operation succeeds. Removal returns an attached menu to
 * detached caller ownership; replacement also returns the displaced menu's
 * handle. Item-detail queries copy metadata into caller-owned label/help
 * buffers and return non-owning string views into those buffers.
 *
 * append_menu(), insert_menu(), append_submenu() and insert_submenu() transfer
 * a detached menu to its native parent only on an applied result. remove_menu_at()
 * detaches the existing menu and preserves the handle previously obtained from
 * menu_bar_menu_at(). replace_menu() transfers the replacement and writes the
 * displaced menu's detached handle to the caller's output only on success.
 *
 * item_details() requires two caller-owned, non-overlapping buffers that fit the
 * complete UTF-8 label and help strings. Its snapshot contains string views into
 * those buffers, not owned copies; the buffers must outlive the snapshot. The
 * separator kind is reported by snapshots but cannot be used to create items.
 *
 * Label input strings are consumed during the call. Label output uses a
 * caller-owned, non-empty buffer, writes a NUL-terminated UTF-8 string and
 * truncates to fit; these functions do not provide a length-query form.
 *
 * @see KUA_MenusApi
 * @see kua::menu_client
 * @see kua::menu_operation_result
 */

namespace kua
{

/**
 * @brief Native menu item kinds accepted by KUA menu append.
 */
enum class menu_item_kind : std::uint32_t
{
    normal = KUA_UI_MENU_NORMAL,
    check = KUA_UI_MENU_CHECK,
    radio = KUA_UI_MENU_RADIO
};

/**
 * @brief Interpretation of menu operation results returned by the C ABI.
 *
 * @details Maps native result 1 to applied, 0 to not_applied, and -1 or an
 * unexpected value to error. Some members document only 1/-1; for those
 * members a zero return is treated as an unexpected error.
 */
enum class menu_operation_result : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

/**
 * @brief Menu-item kind values returned by an item-detail snapshot.
 *
 * @details `separator` is output-only. Create separators with
 * append_separator() or insert_separator(), not with append_item() or
 * insert_item().
 */
enum class menu_item_details_kind : std::uint32_t
{
    normal = KUA_UI_MENU_NORMAL,
    check = KUA_UI_MENU_CHECK,
    radio = KUA_UI_MENU_RADIO,
    separator = KUA_UI_MENU_SEPARATOR
};

/**
 * @brief Non-owning snapshot of one native menu item.
 *
 * @details label and help refer to the caller-owned buffers supplied to
 * menu_client::item_details(). Keep both buffers alive and unchanged while
 * using these views.
 */
struct menu_item_snapshot
{
    std::int32_t command_id{};
    menu_item_details_kind kind{menu_item_details_kind::normal};
    bool enabled{};
    bool checked{};
    bool has_submenu{};
    std::string_view label{};
    std::string_view help{};
};

namespace detail
{
[[nodiscard]] inline menu_operation_result map_menu_operation_result(std::int32_t result) noexcept
{
    switch (result) {
    case 1:
        return menu_operation_result::applied;
    case 0:
        return menu_operation_result::not_applied;
    default:
        return menu_operation_result::error;
    }
}
} // namespace detail

/**
 * @brief Non-owning convenience client for KUA's native menu capability.
 *
 * @details The client borrows the immutable KUA_MenusApi table from a v1
 * KUA_HostApi. The host descriptor and capability table must remain valid
 * while this client is used. It never owns a menu or extends native object
 * lifetime. A created menu remains KUA-owned and detached until attached to
 * a native parent or destroyed through destroy_detached().
 *
 * All methods are subject to KUA's GUI-thread and editor-context rules.
 * popup() runs the native wxWindow::PopupMenu nested event loop synchronously;
 * do not reuse, attach or destroy the menu until popup() returns.
 */
class menu_client final
{
  public:
    /**
     * @brief Borrow the Menus capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or unavailable Menus table creates an unavailable client.
     */
    explicit menu_client(const KUA_HostApi* host) noexcept
        : m_menus(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->menus : nullptr)
    {}

    /** @brief Test whether the host supplied the Menus capability table. */
    [[nodiscard]] bool available() const noexcept { return m_menus != nullptr; }

    /**
     * @brief Get the borrowed native menu bar for an editor frame.
     *
     * @param frame Live editor-root window handle whose native wxFrame owns the
     * menu bar.
     * @return A borrowed menu-bar handle on success, or std::nullopt when the
     * callback is unavailable, the frame is invalid or the host returns zero.
     * @details The returned handle is host-tracked and editor-scoped; this
     * client does not own the wxMenuBar or extend its lifetime.
     * @see KUA_MenusApi::ui_menu_bar_get
     */
    [[nodiscard]] std::optional<menu_bar_handle> get_menu_bar(editor_frame_handle frame) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_get || !frame)
            return std::nullopt;

        const std::uint64_t token = m_menus->ui_menu_bar_get(frame.value());
        if (token == 0)
            return std::nullopt;

        return menu_bar_handle(token);
    }

    /**
     * @brief Query the number of menus currently attached to a menu bar.
     *
     * @param menu_bar Borrowed, live editor-scoped menu-bar handle.
     * @return The menu count, including zero for an empty bar, or std::nullopt
     * when the callback/table/handle is unavailable or the host returns -1.
     * @see KUA_MenusApi::ui_menu_bar_get_menu_count
     */
    [[nodiscard]] std::optional<std::uint32_t> menu_bar_count(menu_bar_handle menu_bar) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_get_menu_count || !menu_bar)
            return std::nullopt;

        const std::int32_t count = m_menus->ui_menu_bar_get_menu_count(menu_bar.value());
        if (count < 0)
            return std::nullopt;

        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Get the borrowed menu attached at a menu-bar index.
     *
     * @param menu_bar Borrowed, live editor-scoped menu-bar handle.
     * @param index Zero-based menu-bar index.
     * @return A borrowed, attached menu handle, or std::nullopt when the
     * callback/table/handle/index is unavailable or the host returns zero.
     * @details The returned menu remains owned by the native menu bar. Do not
     * pass it to destroy_detached() while it remains attached.
     * @see KUA_MenusApi::ui_menu_bar_get_menu
     */
    [[nodiscard]] std::optional<menu_handle> menu_bar_menu_at(menu_bar_handle menu_bar,
                                                              std::uint32_t index) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_get_menu || !menu_bar)
            return std::nullopt;

        const std::uint64_t token = m_menus->ui_menu_bar_get_menu(menu_bar.value(), index);
        if (token == 0)
            return std::nullopt;

        return menu_handle(token);
    }

    /**
     * @brief Change the title of a menu attached to a menu bar.
     *
     * @param menu_bar Borrowed, live editor-scoped menu-bar handle.
     * @param index Zero-based menu-bar index.
     * @param title NUL-terminated UTF-8 title consumed during this call.
     * @return applied only when the host returns 1; error for an invalid
     * callback, handle, index, null title or host rejection. The native
     * operation uses strict 1/-1 status.
     * @see KUA_MenusApi::ui_menu_bar_set_label
     */
    [[nodiscard]] menu_operation_result set_menu_bar_title(menu_bar_handle menu_bar, std::uint32_t index,
                                                           const char* title) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_set_label || !menu_bar || !title)
            return menu_operation_result::error;

        return m_menus->ui_menu_bar_set_label(menu_bar.value(), index, title) == 1 ? menu_operation_result::applied
                                                                                   : menu_operation_result::error;
    }

    /**
     * @brief Copy a menu-bar title into a bounded caller-owned UTF-8 buffer.
     *
     * @param menu_bar Borrowed, live editor-scoped menu-bar handle.
     * @param index Zero-based menu-bar index.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it
     * must be nonzero.
     * @return applied when the host writes the NUL-terminated title (possibly
     * truncated); error when the callback, handle, index, buffer or capacity
     * is invalid or the host rejects the call. The native operation uses
     * strict 1/-1 status.
     * @details The caller retains ownership of the buffer. This native
     * operation has no length-query form.
     * @see KUA_MenusApi::ui_menu_bar_get_label
     */
    [[nodiscard]] menu_operation_result copy_menu_bar_title(menu_bar_handle menu_bar, std::uint32_t index, char* buffer,
                                                            std::uint32_t capacity) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_get_label || !menu_bar || !buffer || capacity == 0)
            return menu_operation_result::error;

        return m_menus->ui_menu_bar_get_label(menu_bar.value(), index, buffer, capacity) == 1
                   ? menu_operation_result::applied
                   : menu_operation_result::error;
    }

    /**
     * @brief Append a detached menu to a native menu bar.
     *
     * @param menu_bar Live editor-scoped menu-bar handle.
     * @param menu Live KUA-owned detached menu handle.
     * @param title NUL-terminated UTF-8 title consumed during the call.
     * @return applied on success, not_applied when wxMenuBar::Append()
     * declines the menu, or error for invalid arguments or host rejection.
     * @details Ownership transfers from the caller to the menu bar only when
     * the result is applied. The menu handle remains valid for the attached
     * menu, but destroy_detached() must not be used on it.
     * @see KUA_MenusApi::ui_menu_bar_append
     */
    [[nodiscard]] menu_operation_result append_menu(menu_bar_handle menu_bar, menu_handle menu,
                                                    const char* title) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_append || !menu_bar || !menu || !title)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_bar_append(menu_bar.value(), menu.value(), title));
    }

    /**
     * @brief Insert a detached menu at a zero-based menu-bar index.
     *
     * @param menu_bar Live editor-scoped menu-bar handle.
     * @param index Insertion index in the current menu bar; index equal to
     * the menu count appends the menu.
     * @param menu Live KUA-owned detached menu handle.
     * @param title NUL-terminated UTF-8 title consumed during the call.
     * @return applied on success, not_applied when wxMenuBar::Insert()
     * declines the menu, or error for invalid arguments or host rejection.
     * @details Ownership transfers to the bar only when the result is
     * applied. The menu remains represented by the same handle.
     * @see KUA_MenusApi::ui_menu_bar_insert
     */
    [[nodiscard]] menu_operation_result insert_menu(menu_bar_handle menu_bar, std::uint32_t index, menu_handle menu,
                                                    const char* title) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_insert || !menu_bar || !menu || !title)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(
            m_menus->ui_menu_bar_insert(menu_bar.value(), index, menu.value(), title));
    }

    /**
     * @brief Detach the menu at a zero-based menu-bar index.
     *
     * @param menu_bar Live editor-scoped menu-bar handle.
     * @param index Index of the menu to detach.
     * @return applied when a menu is detached, not_applied when the native
     * menu bar has no menu at that index, or error for invalid handles or
     * host rejection.
     * @details Ownership of the attached menu returns to the caller.
     * The menu handle previously obtained from menu_bar_menu_at() remains
     * valid for the now-detached menu. This operation does not create or
     * return a second handle.
     * @see KUA_MenusApi::ui_menu_bar_remove
     */
    [[nodiscard]] menu_operation_result remove_menu_at(menu_bar_handle menu_bar, std::uint32_t index) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_remove || !menu_bar)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_bar_remove(menu_bar.value(), index));
    }

    /**
     * @brief Replace one attached menu and receive the displaced menu handle.
     *
     * @param menu_bar Live editor-scoped menu-bar handle.
     * @param index Index of the currently attached menu to replace.
     * @param menu KUA-owned detached replacement menu.
     * @param title NUL-terminated UTF-8 replacement title consumed during the call.
     * @param displaced_menu Required output receiving the detached handle of
     * the menu displaced by a successful replacement.
     * @return applied on success, not_applied when the native replacement
     * does not return the displaced menu, or error for invalid arguments or
     * host rejection.
     * @details Ownership of the replacement transfers to the menu bar only
     * on success.
     * The displaced menu is returned as a detached KUA-owned menu and can
     * be reused, attached elsewhere, or passed to destroy_detached().
     * displaced_menu is left unchanged on failure.
     * @see KUA_MenusApi::ui_menu_bar_replace
     */
    [[nodiscard]] menu_operation_result replace_menu(menu_bar_handle menu_bar, std::uint32_t index, menu_handle menu,
                                                     const char* title, menu_handle* displaced_menu) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bar_replace || !menu_bar || !menu || !title || !displaced_menu)
            return menu_operation_result::error;

        std::uint64_t displaced_token{};
        const auto result = detail::map_menu_operation_result(
            m_menus->ui_menu_bar_replace(menu_bar.value(), index, menu.value(), title, &displaced_token));
        if (result != menu_operation_result::applied)
            return result;
        if (displaced_token == 0)
            return menu_operation_result::error;

        *displaced_menu = menu_handle(displaced_token);
        return menu_operation_result::applied;
    }

    /**
     * @brief Create a KUA-owned detached native wxMenu.
     *
     * @param frame Live editor-root window handle for the owner editor.
     * @return A menu handle on success, or std::nullopt when the function is
     * unavailable, the frame token is zero, or the host returns token zero.
     */
    [[nodiscard]] std::optional<menu_handle> create(editor_frame_handle frame) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_create || !frame)
            return std::nullopt;

        const std::uint64_t token = m_menus->ui_menu_create(frame.value());
        if (token == 0)
            return std::nullopt;

        return menu_handle(token);
    }

    /**
     * @brief Append a normal, check or radio item to a detached or live menu.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Command identifier assigned to the new item.
     * @param label NUL-terminated UTF-8 menu label; must not be null.
     * @param help Optional NUL-terminated UTF-8 help text; may be null.
     * @param kind Supported menu item kind.
     * @return applied on success; error when arguments, function or handle
     * are invalid, or the host rejects the operation.
     */
    [[nodiscard]] menu_operation_result append_item(menu_handle menu, std::int32_t command_id, const char* label,
                                                    const char* help, menu_item_kind kind) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_append || !menu || !label)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(
            m_menus->ui_menu_append(menu.value(), command_id, label, help, static_cast<std::uint32_t>(kind)));
    }

    /**
     * @brief Return the number of items in a native menu.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @return The item count, including separators; std::nullopt when the
     * capability/function/handle is unavailable, the native count is invalid,
     * or the host rejects the call.
     * @details Zero is a valid count for an empty menu. The count is a
     * synchronous snapshot and may change after this call.
     * @see KUA_MenusApi::ui_menu_get_item_count
     */
    [[nodiscard]] std::optional<std::uint32_t> item_count(menu_handle menu) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_get_item_count || !menu)
            return std::nullopt;

        const std::int32_t count = m_menus->ui_menu_get_item_count(menu.value());
        if (count < 0)
            return std::nullopt;

        return static_cast<std::uint32_t>(count);
    }

    /**
     * @brief Append a separator to a native menu.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @return applied when the native append succeeds, not_applied when
     * wxMenu::AppendSeparator() returns false, or error when the menu/function
     * is unavailable or the host rejects the call.
     * @see KUA_MenusApi::ui_menu_append_separator
     */
    [[nodiscard]] menu_operation_result append_separator(menu_handle menu) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_append_separator || !menu)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_append_separator(menu.value()));
    }

    /**
     * @brief Delete an item by command ID, including an item nested in a submenu.
     *
     * @param menu Live editor-scoped menu handle.
     * @param command_id Command ID of an existing item in this menu hierarchy.
     * @return applied only when the host returns 1; error for an invalid
     * callback/handle, a missing item, or host rejection. The native
     * operation uses strict 1/-1 status.
     * @details When the deleted item owns a KUA-created submenu, the host
     * detaches that submenu and keeps its existing handle valid for later
     * reuse or destroy_detached(). A submenu not tracked as KUA-owned is
     * destroyed by the host with its parent item.
     * @see KUA_MenusApi::ui_menu_delete
     */
    [[nodiscard]] menu_operation_result delete_item(menu_handle menu, std::int32_t command_id) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_delete || !menu)
            return menu_operation_result::error;

        return m_menus->ui_menu_delete(menu.value(), command_id) == 1 ? menu_operation_result::applied
                                                                      : menu_operation_result::error;
    }

    /**
     * @brief Insert a normal, check or radio item at a zero-based menu index.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param index Insertion index in the current menu; index equal to the item
     * count appends the item.
     * @param command_id Command identifier assigned to the inserted item.
     * @param label NUL-terminated UTF-8 label; must not be null.
     * @param help Optional NUL-terminated UTF-8 help text; may be null.
     * @param kind Supported normal, check or radio menu-item kind.
     * @return applied on success, not_applied when the native Insert operation
     * declines the item, or error when arguments, function or handle are
     * invalid or the host rejects the call.
     * @details Input strings are consumed during the call and are not retained.
     * @see KUA_MenusApi::ui_menu_insert
     */
    [[nodiscard]] menu_operation_result insert_item(menu_handle menu, std::uint32_t index, std::int32_t command_id,
                                                    const char* label, const char* help,
                                                    menu_item_kind kind) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_insert || !menu || !label)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(
            m_menus->ui_menu_insert(menu.value(), index, command_id, label, help, static_cast<std::uint32_t>(kind)));
    }

    /**
     * @brief Append a detached menu as a submenu item.
     *
     * @param parent_menu Live KUA menu that receives the submenu.
     * @param submenu Live KUA-owned detached submenu in the same editor.
     * @param command_id Unique command ID for the new submenu item in the
     * parent's child-item hierarchy.
     * @param label NUL-terminated UTF-8 item label; must not be null.
     * @param help Optional NUL-terminated UTF-8 help text; may be null.
     * @return applied on success, not_applied when wxMenu::Append(submenu)
     * declines the item, or error for invalid handles/arguments or host
     * rejection.
     * @details Ownership transfers to parent_menu only when the result is
     * applied. The attached submenu cannot be passed to destroy_detached().
     * @see KUA_MenusApi::ui_menu_append_submenu
     */
    [[nodiscard]] menu_operation_result append_submenu(menu_handle parent_menu, menu_handle submenu,
                                                       std::int32_t command_id, const char* label,
                                                       const char* help = nullptr) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_append_submenu || !parent_menu || !submenu ||
            parent_menu.value() == submenu.value() || !label)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(
            m_menus->ui_menu_append_submenu(parent_menu.value(), submenu.value(), command_id, label, help));
    }

    /**
     * @brief Insert a detached submenu at a zero-based parent-menu index.
     *
     * @param parent_menu Live KUA menu that receives the submenu.
     * @param index Insertion index in the parent's current item list; index
     * equal to the item count appends the submenu.
     * @param submenu Live KUA-owned detached submenu in the same editor.
     * @param command_id Unique command ID for the new submenu item in the
     * parent's child-item hierarchy.
     * @param label NUL-terminated UTF-8 item label; must not be null.
     * @param help Optional NUL-terminated UTF-8 help text; may be null.
     * @return applied on success, not_applied when wxMenu::Insert(submenu)
     * declines the item, or error for invalid handles/arguments or host
     * rejection.
     * @details Ownership transfers to parent_menu only when the result is
     * applied. The attached submenu cannot be passed to destroy_detached().
     * @see KUA_MenusApi::ui_menu_insert_submenu
     */
    [[nodiscard]] menu_operation_result insert_submenu(menu_handle parent_menu, std::uint32_t index,
                                                       menu_handle submenu, std::int32_t command_id, const char* label,
                                                       const char* help = nullptr) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_insert_submenu || !parent_menu || !submenu ||
            parent_menu.value() == submenu.value() || !label)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(
            m_menus->ui_menu_insert_submenu(parent_menu.value(), index, submenu.value(), command_id, label, help));
    }

    /**
     * @brief Insert a separator at a zero-based menu index.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param index Insertion index in the current menu; index equal to the item
     * count appends the separator.
     * @return applied on success, not_applied when wxMenu::InsertSeparator()
     * returns false, or error for an invalid index, handle, function or host
     * rejection.
     * @see KUA_MenusApi::ui_menu_insert_separator
     */
    [[nodiscard]] menu_operation_result insert_separator(menu_handle menu, std::uint32_t index) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_insert_separator || !menu)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_insert_separator(menu.value(), index));
    }

    /**
     * @brief Enable or disable an existing menu item by command identifier.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing item in this menu.
     * @param enabled True to enable the item; false to disable it.
     * @return applied only when the host returns 1; error when the operation
     * or handle is unavailable, the item is missing, or the host rejects it.
     * The native operation uses 1/-1 and does not use 0.
     * @see KUA_MenusApi::ui_menu_enable
     */
    [[nodiscard]] menu_operation_result enable_item(menu_handle menu, std::int32_t command_id,
                                                    bool enabled) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_enable || !menu)
            return menu_operation_result::error;

        return m_menus->ui_menu_enable(menu.value(), command_id, enabled ? 1 : 0) == 1 ? menu_operation_result::applied
                                                                                       : menu_operation_result::error;
    }

    /**
     * @brief Set the checked state of an existing checkable menu item.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing checkable item in this menu.
     * @param checked True to check the item; false to clear it.
     * @return applied when the requested checked state is reached, not_applied
     * when the native result is zero, or error when the item/handle/function is
     * invalid or the host rejects the call.
     * @see KUA_MenusApi::ui_menu_check
     */
    [[nodiscard]] menu_operation_result check_item(menu_handle menu, std::int32_t command_id,
                                                   bool checked) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_check || !menu)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_check(menu.value(), command_id, checked ? 1 : 0));
    }

    /**
     * @brief Query whether an existing menu item is enabled.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing item in this menu.
     * @return True when enabled, false when disabled, or std::nullopt when
     * the table/function/handle is unavailable, the item is absent, or the
     * host reports an error or unexpected status.
     * @see KUA_MenusApi::ui_menu_is_enabled
     */
    [[nodiscard]] std::optional<bool> item_enabled(menu_handle menu, std::int32_t command_id) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_is_enabled || !menu)
            return std::nullopt;

        switch (m_menus->ui_menu_is_enabled(menu.value(), command_id)) {
        case 1:
            return true;
        case 0:
            return false;
        default:
            return std::nullopt;
        }
    }

    /**
     * @brief Query whether an existing checkable menu item is checked.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing checkable item in this menu.
     * @return True when checked, false when unchecked, or std::nullopt when
     * the table/function/handle is unavailable, the item is absent or not
     * checkable, or the host reports an error or unexpected status.
     * @see KUA_MenusApi::ui_menu_is_checked
     */
    [[nodiscard]] std::optional<bool> item_checked(menu_handle menu, std::int32_t command_id) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_is_checked || !menu)
            return std::nullopt;

        switch (m_menus->ui_menu_is_checked(menu.value(), command_id)) {
        case 1:
            return true;
        case 0:
            return false;
        default:
            return std::nullopt;
        }
    }

    /**
     * @brief Change an existing menu item's label by command identifier.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing item in this menu.
     * @param label NUL-terminated UTF-8 label; must not be null and is
     * consumed during the call.
     * @return applied only when the host returns 1; error when the operation
     * or handle is unavailable, the item is missing, or the host rejects it.
     * The native operation uses 1/-1 and does not use 0.
     * @see KUA_MenusApi::ui_menu_set_label
     */
    [[nodiscard]] menu_operation_result set_item_label(menu_handle menu, std::int32_t command_id,
                                                       const char* label) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_set_label || !menu || !label)
            return menu_operation_result::error;

        return m_menus->ui_menu_set_label(menu.value(), command_id, label) == 1 ? menu_operation_result::applied
                                                                                : menu_operation_result::error;
    }

    /**
     * @brief Copy an existing menu item's label into a bounded UTF-8 buffer.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param command_id Identifier of an existing item in this menu.
     * @param buffer Caller-owned output buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it
     * must be nonzero.
     * @return applied when the host writes the NUL-terminated label (possibly
     * truncated); error when the table/function/handle/buffer is unavailable
     * or the host rejects the call. The native operation uses 1/-1 and has no
     * length-query form.
     * @details The host validates the item and GUI-thread context. The caller
     * retains ownership of the buffer.
     * @see KUA_MenusApi::ui_menu_get_label
     */
    [[nodiscard]] menu_operation_result get_item_label(menu_handle menu, std::int32_t command_id, char* buffer,
                                                       std::uint32_t capacity) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_get_label || !menu || !buffer || capacity == 0)
            return menu_operation_result::error;

        return m_menus->ui_menu_get_label(menu.value(), command_id, buffer, capacity) == 1
                   ? menu_operation_result::applied
                   : menu_operation_result::error;
    }

    /**
     * @brief Copy one menu item's metadata and expose its label/help as views.
     *
     * @param menu Live editor-scoped KUA menu handle.
     * @param index Zero-based item position in the menu's current item list.
     * @param label_buffer Caller-owned UTF-8 buffer for the full mnemonic-free
     * item label; it must be non-null and have nonzero capacity.
     * @param label_capacity Label buffer size in bytes, including the NUL.
     * The capacity must fit the complete label; this operation does not
     * truncate.
     * @param help_buffer Caller-owned UTF-8 buffer for the complete help text;
     * it must be non-null and have nonzero capacity.
     * @param help_capacity Help buffer size in bytes, including the NUL. The
     * capacity must fit the complete help text; this operation does not
     * truncate.
     * @return A populated snapshot on success, or std::nullopt when the
     * callback, handle, index, buffers or host result are invalid.
     * @details The snapshot's label and help are std::string_view objects
     * referring to the supplied buffers. Keep those buffers alive and
     * unchanged while using the snapshot. The host writes all outputs only
     * after validating both buffers and every output range; insufficient
     * capacity fails without modifying any output.
     * @see KUA_MenusApi::ui_menu_get_item_details
     */
    [[nodiscard]] std::optional<menu_item_snapshot> item_details(menu_handle menu, std::uint32_t index,
                                                                 char* label_buffer, std::uint32_t label_capacity,
                                                                 char* help_buffer,
                                                                 std::uint32_t help_capacity) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_get_item_details || !menu || !label_buffer || label_capacity == 0 ||
            !help_buffer || help_capacity == 0)
            return std::nullopt;

        std::int32_t command_id{};
        std::uint32_t kind{};
        std::int32_t enabled{};
        std::int32_t checked{};
        std::int32_t has_submenu{};
        if (m_menus->ui_menu_get_item_details(menu.value(), index, &command_id, &kind, &enabled, &checked, &has_submenu,
                                              label_buffer, label_capacity, help_buffer, help_capacity) != 1)
            return std::nullopt;

        if ((enabled != 0 && enabled != 1) || (checked != 0 && checked != 1) || (has_submenu != 0 && has_submenu != 1))
            return std::nullopt;

        switch (kind) {
        case KUA_UI_MENU_NORMAL:
        case KUA_UI_MENU_CHECK:
        case KUA_UI_MENU_RADIO:
        case KUA_UI_MENU_SEPARATOR:
            break;
        default:
            return std::nullopt;
        }

        const auto* label_end = static_cast<const char*>(std::memchr(label_buffer, '\0', label_capacity));
        const auto* help_end = static_cast<const char*>(std::memchr(help_buffer, '\0', help_capacity));
        if (!label_end || !help_end)
            return std::nullopt;

        return menu_item_snapshot{command_id,
                                  static_cast<menu_item_details_kind>(kind),
                                  enabled == 1,
                                  checked == 1,
                                  has_submenu == 1,
                                  std::string_view(label_buffer, static_cast<std::size_t>(label_end - label_buffer)),
                                  std::string_view(help_buffer, static_cast<std::size_t>(help_end - help_buffer))};
    }

    /**
     * @brief Bind a command identifier to an extension callback.
     *
     * @param frame Live editor-root window handle that receives the native menu event.
     * @param command_id Command ID used to match wxEVT_MENU. A second KUA binding
     * for the same frame and command ID is rejected by the host.
     * @param callback Non-null C-compatible callback invoked synchronously on
     * the GUI thread when the command event is dispatched.
     * @param user_data Extension-owned context passed unchanged to each callback.
     * Keep it alive until unbind() succeeds or the owning editor frame is destroyed.
     *
     * @return A binding token on success, or std::nullopt when arguments,
     * function or host registration are invalid.
     *
     * @details The callback may run more than once. The host revokes frame-owned
     * bindings when the editor frame is destroyed; this client does not own
     * user_data or automatically unbind in its destructor.
     */
    [[nodiscard]] std::optional<menu_binding_token> bind(editor_frame_handle frame, std::int32_t command_id,
                                                         KUA_GuiCallback callback, void* user_data) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_bind || !frame || !callback)
            return std::nullopt;

        const std::uint64_t token = m_menus->ui_menu_bind(frame.value(), command_id, callback, user_data);
        if (token == 0)
            return std::nullopt;

        return menu_binding_token(token);
    }

    /**
     * @brief Explicitly remove one command callback binding.
     *
     * @param binding Live menu binding token returned by bind().
     * @return applied when the host unbinds the callback; error for an invalid
     * or stale token, missing function, or host rejection.
     *
     * @details Release the callback's user_data only after this call succeeds,
     * or after the owning editor frame has been destroyed and host cleanup has
     * revoked the binding.
     */
    [[nodiscard]] menu_operation_result unbind(menu_binding_token binding) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_unbind || !binding)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_unbind(binding.value()));
    }

    /**
     * @brief Display a KUA-owned detached menu as a native popup.
     *
     * @param window Live window handle belonging to the same editor as menu.
     * @param menu Live KUA-owned detached root menu; borrowed, attached and
     * submenu handles are rejected by the host.
     * @param x Client X coordinate relative to window, or -1 with y=-1 for
     * the native default position.
     * @param y Client Y coordinate relative to window, or -1 with x=-1 for
     * the native default position.
     * @return applied when wxWindow::PopupMenu displays the menu, not_applied
     * when the native call declines to display it, or error for invalid
     * arguments, handles, editor mismatch, reentrant popup or wrong thread.
     *
     * @details This call runs synchronously, including the nested GUI event loop.
     * Do not destroy, attach or reuse the menu until this method returns.
     */
    [[nodiscard]] menu_operation_result popup(window_handle window, menu_handle menu, std::int32_t x,
                                              std::int32_t y) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_popup || !window || !menu || ((x == -1) != (y == -1)))
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_popup(window.value(), menu.value(), x, y));
    }

    /**
     * @brief Destroy a KUA-owned detached root menu.
     *
     * @param menu Live KUA-owned menu handle. Attached menus, submenus and
     * borrowed menu-bar menus cannot be destroyed with this operation.
     * @return applied on successful destruction; error for unavailable
     * function, invalid/stale handle, attached menu or host rejection.
     *
     * @details The host invalidates the destroyed menu and descendant tokens.
     * Do not call this while popup() is still executing.
     */
    [[nodiscard]] menu_operation_result destroy_detached(menu_handle menu) const noexcept
    {
        if (!m_menus || !m_menus->ui_menu_destroy || !menu)
            return menu_operation_result::error;

        return detail::map_menu_operation_result(m_menus->ui_menu_destroy(menu.value()));
    }

  private:
    const KUA_MenusApi* m_menus{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_MENU_CLIENT_HPP

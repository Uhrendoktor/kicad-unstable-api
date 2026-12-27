#ifndef KICAD_UNSTABLE_API_PROPERTIES_CLIENT_HPP
#define KICAD_UNSTABLE_API_PROPERTIES_CLIENT_HPP

/**
 * @file properties_client.hpp
 * @brief Header-only C++ client for KUA's native Properties/PropertyGrid capability.
 *
 * @details This facade wraps the existing KUA_PropertiesApi table. It owns no
 * native panel or grid and does not expose wxPropertyGrid pointers. Thread,
 * editor-context and stale-handle validation remain host responsibilities.
 *
 * @see KUA_PropertiesApi
 * @example tests/native/test_kua_properties_client.cpp
 */

#include <kicad_unstable_api/extension_api.h>
#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <optional>

namespace kua
{

/**
 * @brief Status interpretation for typed PropertyGrid operations.
 *
 * @details Native 1 maps to applied, 0 to not_applied, and -1 or an
 * unexpected value to error. A zero result is operation-specific: it can
 * mean a missing property or a native property-type mismatch.
 */
enum class property_operation_result : std::int32_t
{
    error = -1,
    not_applied = 0,
    applied = 1
};

/**
 * @brief A typed read result that never exposes an output value on failure.
 *
 * @tparam T The copied C++ value type.
 *
 * @details value is populated only when status is applied. A type mismatch,
 * absent value or invalid call leaves it empty, so callers cannot mistake an
 * untouched output parameter for a successfully read value.
 */
template <typename T> struct property_read_result
{
    property_operation_result status{property_operation_result::error};
    std::optional<T> value{};
};

namespace detail
{
[[nodiscard]] inline property_operation_result map_typed_property_result(std::int32_t result) noexcept
{
    switch (result) {
    case 1:
        return property_operation_result::applied;
    case 0:
        return property_operation_result::not_applied;
    default:
        return property_operation_result::error;
    }
}

[[nodiscard]] inline property_operation_result map_success_or_error(std::int32_t result) noexcept
{
    return result == 1 ? property_operation_result::applied : property_operation_result::error;
}
} // namespace detail

/**
 * @brief Non-owning convenience client for KUA's Properties capability table.
 *
 * @details The client borrows the immutable KUA_PropertiesApi table from a
 * v1 KUA_HostApi. The host descriptor and table must outlive the client.
 * The Properties panel is a semantic alias of window_handle; the contained
 * PropertyGrid has its own typed property_grid_handle domain.
 *
 * All methods are subject to KUA's GUI-thread and editor-context rules. The
 * client does not queue operations, validate native liveness or destroy the
 * panel/grid. Input strings are consumed synchronously and are not retained.
 *
 * Category append methods create a parent row or add a property beneath an
 * existing named category. The insert-before methods place a new row beside an
 * existing sibling and preserve that sibling's category/parent. The client
 * does not maintain a shadow tree; the host validates current parent and
 * sibling identity on each call.
 *
 * Event subscriptions are explicit tokens, not RAII owners. Keep callback
 * user_data alive until unbind_event() succeeds or the host revokes the token
 * when its grid/frame is destroyed. Notification property_name strings are
 * callback-scoped UTF-8 and must be copied if retained. The changing callback
 * runs synchronously before a user edit is committed and must return exactly
 * 1 to accept; every other result vetoes the edit.
 *
 * Result mapping is operation-specific. Append, string set/get and unbind
 * accept only native result 1; zero or any other result maps to error. Typed
 * Boolean/integer/floating-point set/get map 1/0/-1 to applied/not_applied/
 * error, where zero denotes a native property-type mismatch. remove() uses
 * zero for a valid but absent property name. property_index() returns an
 * optional zero-based index, so index zero is valid.
 * Attribute writes and clear operations use strict 1/-1 mapping. Attribute reads preserve
 * tri-state 1/0/-1 semantics; typed read results contain a value only on success, and
 * string attribute reads use caller-owned bounded buffers with native truncation.
 *
 * No destructor performs native calls or releases a resource/subscription.
 */
class properties_client final
{
  public:
    /**
     * @brief Borrow the Properties capability table from a v1 host descriptor.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * A null descriptor, non-v1 ABI or unavailable Properties table creates an unavailable client.
     */
    explicit properties_client(const KUA_HostApi* host) noexcept
        : m_properties(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->properties : nullptr)
    {}

    /**
     * @brief Test whether the host supplied the Properties capability table.
     *
     * @return True when a v1 Properties table is available; false when the
     * host descriptor is null, has another ABI version, or omits this capability.
     */
    [[nodiscard]] bool available() const noexcept { return m_properties != nullptr; }

    /**
     * @brief Resolve the borrowed Properties panel for a primary editor frame.
     *
     * @param frame Live editor-root window handle.
     * @return The panel as a window_handle (the same host registry domain), or
     * std::nullopt when the capability/function/frame/panel is unavailable.
     */
    [[nodiscard]] std::optional<window_handle> panel_for(editor_frame_handle frame) const noexcept
    {
        if (!m_properties || !m_properties->ui_properties_get_panel || !frame)
            return std::nullopt;

        const std::uint64_t token = m_properties->ui_properties_get_panel(frame.value());
        if (token == 0)
            return std::nullopt;

        return window_handle(token);
    }

    /**
     * @brief Resolve the borrowed wxPropertyGrid handle in a Properties panel.
     *
     * @param panel Live Properties panel handle from panel_for().
     * @return A property_grid_handle, or std::nullopt when unavailable or not found.
     */
    [[nodiscard]] std::optional<property_grid_handle> grid_for(window_handle panel) const noexcept
    {
        if (!m_properties || !m_properties->ui_properties_get_grid || !panel)
            return std::nullopt;

        const std::uint64_t token = m_properties->ui_properties_get_grid(panel.value());
        if (token == 0)
            return std::nullopt;

        return property_grid_handle(token);
    }

    /**
     * @brief Append a new string-valued property row.
     *
     * @param grid Live PropertyGrid token.
     * @param label Non-null display label.
     * @param name Non-null property name.
     * @param value Non-null UTF-8 initial value, consumed synchronously.
     * @return applied on native result 1; error for an unavailable function,
     * invalid argument/handle, host rejection, or any result other than 1.
     */
    [[nodiscard]] property_operation_result append_string(property_grid_handle grid, const char* label,
                                                          const char* name, const char* value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_string || !grid || !label || !name || !value)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_string(grid.value(), label, name, value));
    }

    /**
     * @brief Append a Boolean-valued property row.
     *
     * @param grid Live PropertyGrid token.
     * @param label Non-null display label.
     * @param name Non-null property name.
     * @param value Initial Boolean value, passed to the C ABI as 1 or 0.
     * @return applied on native result 1; error for an unavailable function,
     * invalid argument/handle, host rejection, or any result other than 1.
     */
    [[nodiscard]] property_operation_result append_bool(property_grid_handle grid, const char* label, const char* name,
                                                        bool value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_bool || !grid || !label || !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_bool(grid.value(), label, name, value ? 1 : 0));
    }

    /**
     * @brief Append a signed 64-bit integer property row.
     *
     * @param grid Live PropertyGrid token.
     * @param label Non-null display label.
     * @param name Non-null property name.
     * @param value Initial signed 64-bit value. The host rejects values outside
     * the native-long range supported by the current platform.
     * @return applied on native result 1; error for an unavailable function,
     * invalid argument/handle, out-of-range value, host rejection, or any result
     * other than 1.
     */
    [[nodiscard]] property_operation_result append_int(property_grid_handle grid, const char* label, const char* name,
                                                       std::int64_t value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_int || !grid || !label || !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_int(grid.value(), label, name, value));
    }

    /**
     * @brief Append a floating-point property row.
     *
     * @param grid Live PropertyGrid token.
     * @param label Non-null display label.
     * @param name Non-null property name.
     * @param value Initial finite floating-point value; the host rejects
     * non-finite values.
     * @return applied on native result 1; error for an unavailable function,
     * invalid argument/handle, non-finite value, host rejection, or any result
     * other than 1.
     */
    [[nodiscard]] property_operation_result append_float(property_grid_handle grid, const char* label, const char* name,
                                                         double value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_float || !grid || !label || !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_float(grid.value(), label, name, value));
    }

    /**
     * @brief Append a category row to the PropertyGrid.
     * @param grid Live PropertyGrid token.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name Non-null category name.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * duplicate name, a row that does not resolve as a category, host rejection, or any result other than 1.
     * @details This operation has a strict 1/-1 native result contract; zero is not success.
     * @see KUA_PropertiesApi::ui_property_grid_append_category
     */
    [[nodiscard]] property_operation_result append_category(property_grid_handle grid, const char* label,
                                                            const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_category || !grid || !label || !name)
            return property_operation_result::error;

        return detail::map_success_or_error(m_properties->ui_property_grid_append_category(grid.value(), label, name));
    }

    /**
     * @brief Append a string property under an existing category.
     * @param grid Live PropertyGrid token.
     * @param category Existing category name.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Non-null UTF-8 initial value, consumed synchronously.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * missing/non-category parent, duplicate name, host rejection, or any result other than 1.
     * @details The new property remains a child of the named category. The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_append_string_in_category
     */
    [[nodiscard]] property_operation_result append_string_in_category(property_grid_handle grid, const char* category,
                                                                      const char* label, const char* name,
                                                                      const char* value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_string_in_category || !grid || !category ||
            !label || !name || !value)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_string_in_category(grid.value(), category, label, name, value));
    }

    /**
     * @brief Append a Boolean property under an existing category.
     * @param grid Live PropertyGrid token.
     * @param category Existing category name.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial Boolean value, passed to the C ABI as 1 or 0.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * missing/non-category parent, duplicate name, host rejection, or any result other than 1.
     * @details The strict native result is 1/-1; a zero property value is distinct from a zero result.
     * @see KUA_PropertiesApi::ui_property_grid_append_bool_in_category
     */
    [[nodiscard]] property_operation_result append_bool_in_category(property_grid_handle grid, const char* category,
                                                                    const char* label, const char* name,
                                                                    bool value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_bool_in_category || !grid || !category || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_bool_in_category(grid.value(), category, label, name, value ? 1 : 0));
    }

    /**
     * @brief Append a signed integer property under an existing category.
     * @param grid Live PropertyGrid token.
     * @param category Existing category name.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial signed 64-bit value; the host checks the native-long range.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * out-of-range value, missing/non-category parent, duplicate name, host rejection, or any result other than 1.
     * @details The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_append_int_in_category
     */
    [[nodiscard]] property_operation_result append_int_in_category(property_grid_handle grid, const char* category,
                                                                   const char* label, const char* name,
                                                                   std::int64_t value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_int_in_category || !grid || !category || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_int_in_category(grid.value(), category, label, name, value));
    }

    /**
     * @brief Append a floating-point property under an existing category.
     * @param grid Live PropertyGrid token.
     * @param category Existing category name.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial finite floating-point value; the host rejects non-finite values.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * non-finite value, missing/non-category parent, duplicate name, host rejection, or any result other than 1.
     * @details The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_append_float_in_category
     */
    [[nodiscard]] property_operation_result append_float_in_category(property_grid_handle grid, const char* category,
                                                                     const char* label, const char* name,
                                                                     double value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_append_float_in_category || !grid || !category || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_append_float_in_category(grid.value(), category, label, name, value));
    }

    /**
     * @brief Insert a string property before an existing sibling, preserving its parent category.
     * @param grid Live PropertyGrid token.
     * @param before_name Existing sibling name that anchors the insertion.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Non-null UTF-8 initial value, consumed synchronously.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * missing anchor, anchor without a parent, duplicate name, host rejection, or any result other than 1.
     * @details The host places the new row immediately before the named sibling under that sibling's parent.
     * The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_insert_string_before
     */
    [[nodiscard]] property_operation_result insert_string_before(property_grid_handle grid, const char* before_name,
                                                                 const char* label, const char* name,
                                                                 const char* value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_insert_string_before || !grid || !before_name || !label ||
            !name || !value)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_insert_string_before(grid.value(), before_name, label, name, value));
    }

    /**
     * @brief Insert a Boolean property before an existing sibling, preserving its parent category.
     * @param grid Live PropertyGrid token.
     * @param before_name Existing sibling name that anchors the insertion.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial Boolean value, passed to the C ABI as 1 or 0.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * missing anchor, anchor without a parent, duplicate name, host rejection, or any result other than 1.
     * @details A false property value is passed as zero; the operation still requires a native result of 1.
     * @see KUA_PropertiesApi::ui_property_grid_insert_bool_before
     */
    [[nodiscard]] property_operation_result insert_bool_before(property_grid_handle grid, const char* before_name,
                                                               const char* label, const char* name,
                                                               bool value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_insert_bool_before || !grid || !before_name || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_insert_bool_before(grid.value(), before_name, label, name, value ? 1 : 0));
    }

    /**
     * @brief Insert a signed integer property before an existing sibling, preserving its parent category.
     * @param grid Live PropertyGrid token.
     * @param before_name Existing sibling name that anchors the insertion.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial signed 64-bit value; the host checks the native-long range.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * out-of-range value, missing anchor, anchor without a parent, duplicate name, host rejection, or any result other
     * than 1.
     * @details The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_insert_int_before
     */
    [[nodiscard]] property_operation_result insert_int_before(property_grid_handle grid, const char* before_name,
                                                              const char* label, const char* name,
                                                              std::int64_t value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_insert_int_before || !grid || !before_name || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_insert_int_before(grid.value(), before_name, label, name, value));
    }

    /**
     * @brief Insert a floating-point property before an existing sibling, preserving its parent category.
     * @param grid Live PropertyGrid token.
     * @param before_name Existing sibling name that anchors the insertion.
     * @param label Non-null UTF-8 display label, consumed synchronously.
     * @param name New property name.
     * @param value Initial finite floating-point value; the host rejects non-finite values.
     * @return applied only when the host returns 1; error for an unavailable callback, invalid arguments/handle,
     * non-finite value, missing anchor, anchor without a parent, duplicate name, host rejection, or any result other
     * than 1.
     * @details The strict native result is 1/-1.
     * @see KUA_PropertiesApi::ui_property_grid_insert_float_before
     */
    [[nodiscard]] property_operation_result insert_float_before(property_grid_handle grid, const char* before_name,
                                                                const char* label, const char* name,
                                                                double value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_insert_float_before || !grid || !before_name || !label ||
            !name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_insert_float_before(grid.value(), before_name, label, name, value));
    }

    /**
     * @brief Set the value of an existing string property.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param value Non-null UTF-8 value, consumed synchronously.
     * @return applied on native result 1; error for an unavailable function,
     * invalid argument/handle, absent/incompatible property, host rejection, or
     * any result other than 1.
     */
    [[nodiscard]] property_operation_result set_string(property_grid_handle grid, const char* name,
                                                       const char* value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_string || !grid || !name || !value)
            return property_operation_result::error;

        return detail::map_success_or_error(m_properties->ui_property_grid_set_string(grid.value(), name, value));
    }

    /**
     * @brief Set whether a native PropertyGrid row can be edited by the user.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null, nonempty UTF-8 property name.
     * @param read_only True to prevent user edits; false to restore editing.
     * @return strict 1/-1: applied when the native result is 1; error otherwise,
     * including unavailable callback, invalid argument/handle or missing property.
     * @details Only the named row is changed; child properties are not modified recursively.
     * @see KUA_PropertiesApi::ui_property_grid_set_read_only
     */
    [[nodiscard]] property_operation_result set_read_only(property_grid_handle grid, const char* name,
                                                          bool read_only) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_read_only || !grid || !name || !*name)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_set_read_only(grid.value(), name, read_only ? 1 : 0));
    }

    /**
     * @brief Copy a property's displayed value into a caller-owned UTF-8 buffer.
     *
     * @param grid Live PropertyGrid token.
     * @param name Property name.
     * @param buffer Writable destination buffer; must not be null.
     * @param capacity Buffer size including space for the terminating NUL; must be nonzero.
     * @return applied on success (the host truncates to fit), or error on invalid
     * arguments/handles. This operation does not use a zero/type-mismatch result.
     */
    [[nodiscard]] property_operation_result get_string(property_grid_handle grid, const char* name, char* buffer,
                                                       std::uint32_t capacity) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_string || !grid || !name || !buffer || capacity == 0)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_get_string(grid.value(), name, buffer, capacity));
    }

    /**
     * @brief Set a property's display label.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null UTF-8 property name.
     * @param label Non-null UTF-8 display label, consumed synchronously and not retained.
     * @return applied only when the host returns 1; error for an unavailable function, invalid arguments/handle,
     * missing property or host rejection. The native operation uses 1/-1 and does not use 0.
     * @see KUA_PropertiesApi::ui_property_grid_set_label
     */
    [[nodiscard]] property_operation_result set_label(property_grid_handle grid, const char* name,
                                                      const char* label) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_label || !grid || !name || !label)
            return property_operation_result::error;

        return detail::map_success_or_error(m_properties->ui_property_grid_set_label(grid.value(), name, label));
    }

    /**
     * @brief Copy a property's display label into a caller-owned UTF-8 buffer.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null UTF-8 property name.
     * @param buffer Caller-owned writable destination buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied when the host writes the NUL-terminated label (truncated to fit when necessary); error when the
     * function, handle, property name or buffer is invalid or the host rejects the operation. This native operation
     * uses 1/-1 and does not use 0 or a length-query form.
     * @details The client does not allocate or retain output storage; the caller owns the buffer.
     * @see KUA_PropertiesApi::ui_property_grid_get_label
     */
    [[nodiscard]] property_operation_result get_label(property_grid_handle grid, const char* name, char* buffer,
                                                      std::uint32_t capacity) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_label || !grid || !name || !buffer || capacity == 0)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_get_label(grid.value(), name, buffer, capacity));
    }

    /**
     * @brief Set a property's help string.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null UTF-8 property name.
     * @param help Non-null UTF-8 help text, consumed synchronously and not retained.
     * @return applied only when the host returns 1; error for an unavailable function, invalid arguments/handle,
     * missing property or host rejection. The native operation uses 1/-1 and does not use 0.
     * @see KUA_PropertiesApi::ui_property_grid_set_help
     */
    [[nodiscard]] property_operation_result set_help(property_grid_handle grid, const char* name,
                                                     const char* help) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_help || !grid || !name || !help)
            return property_operation_result::error;

        return detail::map_success_or_error(m_properties->ui_property_grid_set_help(grid.value(), name, help));
    }

    /**
     * @brief Copy a property's help string into a caller-owned UTF-8 buffer.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null UTF-8 property name.
     * @param buffer Caller-owned writable destination buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied when the host writes the NUL-terminated help string (truncated to fit when necessary); error when
     * the function, handle, property name or buffer is invalid or the host rejects the operation. This native
     * operation uses 1/-1 and does not use 0 or a length-query form.
     * @details The client does not allocate or retain output storage; the caller owns the buffer.
     * @see KUA_PropertiesApi::ui_property_grid_get_help
     */
    [[nodiscard]] property_operation_result get_help(property_grid_handle grid, const char* name, char* buffer,
                                                     std::uint32_t capacity) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_help || !grid || !name || !buffer || capacity == 0)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_get_help(grid.value(), name, buffer, capacity));
    }

    /**
     * @brief Set a string-valued wxVariant attribute on a property.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @param value Non-null UTF-8 attribute value, consumed synchronously.
     * @return applied only on native result 1; error on -1, zero, unexpected results or invalid arguments.
     * The native operation uses a strict 1/-1 contract.
     * @see KUA_PropertiesApi::ui_property_grid_set_attribute_string
     */
    [[nodiscard]] property_operation_result set_attribute_string(property_grid_handle grid, const char* name,
                                                                 const char* attribute,
                                                                 const char* value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_attribute_string || !grid || !name || !attribute ||
            !value)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_set_attribute_string(grid.value(), name, attribute, value));
    }

    /**
     * @brief Copy a string-valued wxVariant attribute into caller-owned storage.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @param buffer Caller-owned writable UTF-8 buffer; it must not be null.
     * @param capacity Buffer size in bytes including the terminating NUL; it must be nonzero.
     * @return applied when copied, not_applied when absent or stored as another wxVariant type,
     * and error for invalid arguments/handles. The host NUL-terminates and truncates to fit;
     * no length query is supported. On not_applied or error the output buffer is unchanged.
     * @see KUA_PropertiesApi::ui_property_grid_get_attribute_string
     */
    [[nodiscard]] property_operation_result get_attribute_string(property_grid_handle grid, const char* name,
                                                                 const char* attribute, char* buffer,
                                                                 std::uint32_t capacity) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_attribute_string || !grid || !name || !attribute ||
            !buffer || capacity == 0)
            return property_operation_result::error;

        return detail::map_typed_property_result(
            m_properties->ui_property_grid_get_attribute_string(grid.value(), name, attribute, buffer, capacity));
    }

    /**
     * @brief Set a Boolean wxVariant attribute.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @param value Boolean value, passed to the C ABI as 1 or 0.
     * @return applied only on native result 1; error on -1, zero, unexpected results or invalid arguments.
     * The native operation uses a strict 1/-1 contract.
     * @see KUA_PropertiesApi::ui_property_grid_set_attribute_bool
     */
    [[nodiscard]] property_operation_result set_attribute_bool(property_grid_handle grid, const char* name,
                                                               const char* attribute, bool value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_attribute_bool || !grid || !name || !attribute)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_set_attribute_bool(grid.value(), name, attribute, value ? 1 : 0));
    }

    /**
     * @brief Read a Boolean wxVariant attribute without exposing output on failure.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @return A property_read_result<bool>. value is populated only on result 1;
     * not_applied denotes an absent attribute or a value stored as another type.
     * @see KUA_PropertiesApi::ui_property_grid_get_attribute_bool
     */
    [[nodiscard]] property_read_result<bool> get_attribute_bool(property_grid_handle grid, const char* name,
                                                                const char* attribute) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_attribute_bool || !grid || !name || !attribute)
            return {};

        std::int32_t value{};
        const std::int32_t result =
            m_properties->ui_property_grid_get_attribute_bool(grid.value(), name, attribute, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status, status == property_operation_result::applied ? std::optional<bool>(value != 0) : std::nullopt};
    }

    /**
     * @brief Set a signed 64-bit integer wxVariant attribute.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @param value Integer value; the host validates the platform's native-long range.
     * @return applied only on native result 1; error on -1, zero, unexpected results or invalid arguments.
     * The native operation uses a strict 1/-1 contract.
     * @see KUA_PropertiesApi::ui_property_grid_set_attribute_int
     */
    [[nodiscard]] property_operation_result set_attribute_int(property_grid_handle grid, const char* name,
                                                              const char* attribute, std::int64_t value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_attribute_int || !grid || !name || !attribute)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_set_attribute_int(grid.value(), name, attribute, value));
    }

    /**
     * @brief Read a signed 64-bit integer wxVariant attribute without exposing output on failure.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @return A property_read_result<std::int64_t>. value is populated only on result 1;
     * not_applied denotes an absent attribute or another wxVariant type.
     * @see KUA_PropertiesApi::ui_property_grid_get_attribute_int
     */
    [[nodiscard]] property_read_result<std::int64_t> get_attribute_int(property_grid_handle grid, const char* name,
                                                                       const char* attribute) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_attribute_int || !grid || !name || !attribute)
            return {};

        std::int64_t value{};
        const std::int32_t result =
            m_properties->ui_property_grid_get_attribute_int(grid.value(), name, attribute, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status,
                status == property_operation_result::applied ? std::optional<std::int64_t>(value) : std::nullopt};
    }

    /**
     * @brief Set a finite floating-point wxVariant attribute.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @param value Finite floating-point value; the host rejects non-finite input.
     * @return applied only on native result 1; error on -1, zero, unexpected results or invalid arguments.
     * The native operation uses a strict 1/-1 contract.
     * @see KUA_PropertiesApi::ui_property_grid_set_attribute_float
     */
    [[nodiscard]] property_operation_result set_attribute_float(property_grid_handle grid, const char* name,
                                                                const char* attribute, double value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_attribute_float || !grid || !name || !attribute)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_set_attribute_float(grid.value(), name, attribute, value));
    }

    /**
     * @brief Read a floating-point wxVariant attribute without exposing output on failure.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @return A property_read_result<double>. value is populated only on result 1;
     * not_applied denotes an absent attribute or another wxVariant type.
     * @see KUA_PropertiesApi::ui_property_grid_get_attribute_float
     */
    [[nodiscard]] property_read_result<double> get_attribute_float(property_grid_handle grid, const char* name,
                                                                   const char* attribute) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_attribute_float || !grid || !name || !attribute)
            return {};

        double value{};
        const std::int32_t result =
            m_properties->ui_property_grid_get_attribute_float(grid.value(), name, attribute, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status, status == property_operation_result::applied ? std::optional<double>(value) : std::nullopt};
    }

    /**
     * @brief Remove a wxVariant attribute from a property.
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param attribute Non-null attribute name.
     * @return applied only on native result 1; error on -1, zero, unexpected results or invalid arguments.
     * The native operation uses a strict 1/-1 contract.
     * @see KUA_PropertiesApi::ui_property_grid_clear_attribute
     */
    [[nodiscard]] property_operation_result clear_attribute(property_grid_handle grid, const char* name,
                                                            const char* attribute) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_clear_attribute || !grid || !name || !attribute)
            return property_operation_result::error;

        return detail::map_success_or_error(
            m_properties->ui_property_grid_clear_attribute(grid.value(), name, attribute));
    }

    /**
     * @brief Set an existing Boolean property.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param value Boolean value, passed to the C ABI as 1 or 0.
     * @return applied on native result 1; not_applied on zero (native type
     * mismatch); error on -1, unexpected results, invalid input or host rejection.
     */
    [[nodiscard]] property_operation_result set_bool(property_grid_handle grid, const char* name,
                                                     bool value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_bool || !grid || !name)
            return property_operation_result::error;

        return detail::map_typed_property_result(
            m_properties->ui_property_grid_set_bool(grid.value(), name, value ? 1 : 0));
    }

    /**
     * @brief Read a Boolean property without exposing output on failure.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @return A property_read_result<bool>. value is populated only when
     * status is applied; not_applied denotes native type mismatch and error
     * denotes an invalid call or host failure.
     */
    [[nodiscard]] property_read_result<bool> get_bool(property_grid_handle grid, const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_bool || !grid || !name)
            return {};

        std::int32_t value{};
        const std::int32_t result = m_properties->ui_property_grid_get_bool(grid.value(), name, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status, status == property_operation_result::applied ? std::optional<bool>(value != 0) : std::nullopt};
    }

    /**
     * @brief Set an existing signed 64-bit integer property.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param value Signed 64-bit integer value; the host validates native-long range.
     * @return applied on native result 1; not_applied on zero (native type
     * mismatch); error on -1, unexpected results, invalid input or host rejection.
     */
    [[nodiscard]] property_operation_result set_int(property_grid_handle grid, const char* name,
                                                    std::int64_t value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_int || !grid || !name)
            return property_operation_result::error;

        return detail::map_typed_property_result(m_properties->ui_property_grid_set_int(grid.value(), name, value));
    }

    /**
     * @brief Read a signed 64-bit integer property without exposing output on failure.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @return A property_read_result<std::int64_t>. value is populated only
     * when status is applied; not_applied denotes native type mismatch.
     */
    [[nodiscard]] property_read_result<std::int64_t> get_int(property_grid_handle grid, const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_int || !grid || !name)
            return {};

        std::int64_t value{};
        const std::int32_t result = m_properties->ui_property_grid_get_int(grid.value(), name, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status,
                status == property_operation_result::applied ? std::optional<std::int64_t>(value) : std::nullopt};
    }

    /**
     * @brief Set an existing floating-point property.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @param value Finite floating-point value; the host rejects non-finite input.
     * @return applied on native result 1; not_applied on zero (native type
     * mismatch); error on -1, unexpected results, invalid input or host rejection.
     */
    [[nodiscard]] property_operation_result set_float(property_grid_handle grid, const char* name,
                                                      double value) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_set_float || !grid || !name)
            return property_operation_result::error;

        return detail::map_typed_property_result(m_properties->ui_property_grid_set_float(grid.value(), name, value));
    }

    /**
     * @brief Read a floating-point property without exposing output on failure.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @return A property_read_result<double>. value is populated only when
     * status is applied; not_applied denotes native type mismatch.
     */
    [[nodiscard]] property_read_result<double> get_float(property_grid_handle grid, const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_float || !grid || !name)
            return {};

        double value{};
        const std::int32_t result = m_properties->ui_property_grid_get_float(grid.value(), name, &value);
        const auto status = detail::map_typed_property_result(result);
        return {status, status == property_operation_result::applied ? std::optional<double>(value) : std::nullopt};
    }

    /**
     * @brief Delete a property row by name.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @return applied when deleted, not_applied when the valid name is absent,
     * or error for invalid arguments/handles, host rejection or an unexpected result.
     */
    [[nodiscard]] property_operation_result remove(property_grid_handle grid, const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_delete || !grid || !name)
            return property_operation_result::error;

        return detail::map_typed_property_result(m_properties->ui_property_grid_delete(grid.value(), name));
    }

    /**
     * @brief Return a property's zero-based sibling index.
     *
     * @param grid Live PropertyGrid token.
     * @param name Non-null property name.
     * @return The zero-based sibling index, including zero, or std::nullopt
     * when the function/handle/arguments are invalid or the property is absent.
     */
    [[nodiscard]] std::optional<std::uint32_t> property_index(property_grid_handle grid,
                                                              const char* name) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_get_property_index || !grid || !name)
            return std::nullopt;

        const std::int32_t index = m_properties->ui_property_grid_get_property_index(grid.value(), name);
        if (index < 0)
            return std::nullopt;

        return static_cast<std::uint32_t>(index);
    }

    /**
     * @brief Subscribe to a supported non-vetoable PropertyGrid notification.
     *
     * @param grid Live PropertyGrid token.
     * @param event_kind KUA_UI_PROPERTY_GRID_* event kind.
     * @param cb Non-null callback invoked synchronously on the GUI thread.
     * @param user_data Extension-owned context retained by the host until unbound
     * or the owning grid/frame is destroyed; keep it alive across all callbacks.
     * @return A token on success, or empty when unavailable, invalid or rejected.
     *
     * @details property_name is callback-scoped UTF-8 and must be copied if retained.
     */
    [[nodiscard]] std::optional<property_grid_event_binding_token> bind_event(property_grid_handle grid,
                                                                              std::uint32_t event_kind,
                                                                              KUA_UiPropertyGridEventCallback cb,
                                                                              void* user_data) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_bind_event || !grid || !cb)
            return std::nullopt;

        const std::uint64_t token = m_properties->ui_property_grid_bind_event(grid.value(), event_kind, cb, user_data);
        if (token == 0)
            return std::nullopt;

        return property_grid_event_binding_token(token);
    }

    /**
     * @brief Subscribe to a vetoable pre-change callback.
     *
     * @param grid Live PropertyGrid token.
     * @param callback Non-null callback invoked synchronously on the GUI thread.
     * Return exactly 1 to accept the edit; every other value vetoes it.
     * @param user_data Extension-owned context kept alive until unbound or the
     * owning grid/frame is destroyed.
     * @return A token on success, or empty when unavailable, invalid or rejected.
     */
    [[nodiscard]] std::optional<property_grid_event_binding_token>
    bind_changing_event(property_grid_handle grid, KUA_UiPropertyGridChangingCallback callback,
                        void* user_data) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_bind_changing_event || !grid || !callback)
            return std::nullopt;

        const std::uint64_t token =
            m_properties->ui_property_grid_bind_changing_event(grid.value(), callback, user_data);
        if (token == 0)
            return std::nullopt;

        return property_grid_event_binding_token(token);
    }

    /**
     * @brief Explicitly remove a notification or changing-event subscription.
     *
     * @param binding Live token returned by bind_event() or bind_changing_event().
     * @return applied on successful unbind; error for unavailable function,
     * invalid/stale token or host rejection.
     */
    [[nodiscard]] property_operation_result unbind_event(property_grid_event_binding_token binding) const noexcept
    {
        if (!m_properties || !m_properties->ui_property_grid_unbind_event || !binding)
            return property_operation_result::error;

        return detail::map_success_or_error(m_properties->ui_property_grid_unbind_event(binding.value()));
    }

  private:
    const KUA_PropertiesApi* m_properties{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_PROPERTIES_CLIENT_HPP

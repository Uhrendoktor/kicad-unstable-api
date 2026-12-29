#ifndef KICAD_UNSTABLE_API_TYPED_HANDLES_HPP
#define KICAD_UNSTABLE_API_TYPED_HANDLES_HPP

/**
 * @file typed_handles.hpp
 * @brief Distinct C++ value types for opaque KUA integer handles and callback tokens.
 *
 * @details These wrappers contain only the 64-bit token value defined by the
 * C ABI. They do not own, validate or extend the lifetime of the native object.
 * The KUA host remains responsible for stale/foreign-handle rejection and
 * invalidation. The default-constructed value (zero) is invalid. No implicit
 * conversions between handle domains or to/from the raw integer are provided.
 *
 * @see kua_typed_handles
 * @example tests/native/test_kua_typed_handles.cpp
 */

/**
 * @page kua_typed_handles Typed handle contract
 * @brief Value-only C++ wrappers for the opaque 64-bit tokens in the KUA C ABI.
 *
 * Each alias has a distinct compile-time domain. A wrapper stores only a token;
 * it does not own, validate or extend the lifetime of the native object. The
 * host validates token liveness, editor identity and GUI-thread requirements
 * on every capability call. Zero is the invalid value.
 */

#include <cstdint>

namespace kua
{

/**
 * @brief Strong value wrapper for one domain of opaque KUA tokens.
 *
 * @tparam Tag A unique, incomplete domain tag. Different tags produce
 * incompatible handle types even though every value has the same 64-bit
 * representation.
 *
 * @details This type is intentionally a trivial value wrapper. It performs no
 * native calls and has no destructor side effects. A nonzero value means only
 * that a token was stored; the host must still validate liveness, editor
 * ownership and thread/context requirements for each operation.
 *
 * @see kua_typed_handles
 */
template <typename Tag> class opaque_handle final
{
  public:
    /**
     * @brief Unsigned integer representation used by the C ABI for every handle token.
     * @see kua_typed_handles
     */
    using value_type = std::uint64_t;

    /**
     * @brief Reserved zero value representing an invalid or empty handle.
     * @see kua_typed_handles
     */
    static constexpr value_type invalid_value = 0;

    /**
     * @brief Construct an empty wrapper containing the invalid zero token.
     * @see kua_typed_handles
     */
    constexpr opaque_handle() noexcept = default;

    /**
     * @brief Explicitly wrap a raw token returned by the C ABI.
     *
     * @param value A KUA token value. Zero creates an invalid wrapper.
     * @see kua_typed_handles
     */
    explicit constexpr opaque_handle(value_type value) noexcept : m_value(value) {}

    /**
     * @brief Return the stored token for an explicit call into a C capability table.
     *
     * @return The exact 64-bit token value, including zero for an invalid wrapper.
     * This is a local value read and does not ask the host to validate liveness,
     * editor ownership or thread context.
     * @see kua_typed_handles
     */
    [[nodiscard]] constexpr value_type value() const noexcept { return m_value; }

    /**
     * @brief Test whether the wrapper stores a nonzero token.
     *
     * @details This does not query host state and does not prove that the
     * associated native object is still alive.
     *
     * @return True when the stored token is nonzero; false for the invalid
     * zero value. A true result is not a liveness check.
     * @see kua_typed_handles
     */
    [[nodiscard]] explicit constexpr operator bool() const noexcept { return m_value != invalid_value; }

    /**
     * @brief Compare two wrappers from the same handle domain for token equality.
     *
     * @param lhs Left-hand wrapper.
     * @param rhs Right-hand wrapper.
     * @return True when both wrappers store the same 64-bit token value.
     * Equality does not query the host or establish that a nonzero token is live.
     * @see kua_typed_handles
     */
    friend constexpr bool operator==(opaque_handle lhs, opaque_handle rhs) noexcept
    {
        return lhs.m_value == rhs.m_value;
    }

    /**
     * @brief Compare two wrappers from the same handle domain for token inequality.
     *
     * @param lhs Left-hand wrapper.
     * @param rhs Right-hand wrapper.
     * @return True when the wrappers store different 64-bit token values.
     * Inequality does not query the host or establish that either token is live.
     * @see kua_typed_handles
     */
    friend constexpr bool operator!=(opaque_handle lhs, opaque_handle rhs) noexcept { return !(lhs == rhs); }

  private:
    value_type m_value{invalid_value};
};

namespace detail
{
struct window_handle_tag;
struct sizer_handle_tag;
struct menu_bar_handle_tag;
struct menu_handle_tag;
struct menu_binding_token_tag;
struct aui_manager_handle_tag;
struct property_grid_handle_tag;
struct overlay_handle_tag;
struct window_observer_token_tag;
struct selection_observer_token_tag;
struct canvas_input_subscription_token_tag;
struct property_grid_event_binding_token_tag;
struct preview_handle_tag;
} // namespace detail

/** @brief Handle identifying a host-tracked wxWindow, including editor-owned parents.
 * @see kua_typed_handles
 */
using window_handle = opaque_handle<detail::window_handle_tag>;

/** @brief Semantic alias for the primary editor root window token in KUA_EditorContext.
 * @see kua_typed_handles
 */
using editor_frame_handle = window_handle;

/** @brief Handle identifying a detached or window-owned wxSizer.
 * @see kua_typed_handles
 */
using sizer_handle = opaque_handle<detail::sizer_handle_tag>;

/** @brief Handle identifying a native wxMenuBar.
 * @see kua_typed_handles
 */
using menu_bar_handle = opaque_handle<detail::menu_bar_handle_tag>;

/** @brief Handle identifying a KUA-owned or host-tracked wxMenu.
 * @see kua_typed_handles
 */
using menu_handle = opaque_handle<detail::menu_handle_tag>;

/** @brief Token used to remove one native menu command callback binding.
 * @see kua_typed_handles
 */
using menu_binding_token = opaque_handle<detail::menu_binding_token_tag>;

/** @brief Handle identifying one native wxAuiManager.
 * @see kua_typed_handles
 */
using aui_manager_handle = opaque_handle<detail::aui_manager_handle_tag>;

/** @brief Semantic alias for the Properties panel, which is registered in the native window-handle domain.
 * @see kua_typed_handles
 */
using properties_panel_handle = window_handle;

/** @brief Handle identifying the native wxPropertyGrid within a Properties panel.
 * @see kua_typed_handles
 */
using property_grid_handle = opaque_handle<detail::property_grid_handle_tag>;

/** @brief Handle identifying a KUA-owned GAL overlay.
 * @see kua_typed_handles
 */
using overlay_handle = opaque_handle<detail::overlay_handle_tag>;

/** @brief Token used to remove one native window lifecycle observer.
 * @see kua_typed_handles
 */
using window_observer_token = opaque_handle<detail::window_observer_token_tag>;

/** @brief Token used to remove one native selection observer.
 * @see kua_typed_handles
 */
using selection_observer_token = opaque_handle<detail::selection_observer_token_tag>;

/** @brief Token used to remove one native canvas input subscription.
 * @see kua_typed_handles
 */
using canvas_input_subscription_token = opaque_handle<detail::canvas_input_subscription_token_tag>;

/** @brief Token used to remove one PropertyGrid notification binding.
 * @see kua_typed_handles
 */
using property_grid_event_binding_token = opaque_handle<detail::property_grid_event_binding_token_tag>;

/** @brief Handle identifying one host-owned native preview renderer instance.
 * @see kua_typed_handles
 */
using preview_handle = opaque_handle<detail::preview_handle_tag>;

} // namespace kua

#endif // KICAD_UNSTABLE_API_TYPED_HANDLES_HPP
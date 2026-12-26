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
 * @see docs/api/typed-handles.md
 * @example tests/native/test_kua_typed_handles.cpp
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
 */
template <typename Tag>
class opaque_handle final
{
  public:
    using value_type = std::uint64_t;

    static constexpr value_type invalid_value = 0;

    /** @brief Construct the invalid zero token. */
    constexpr opaque_handle() noexcept = default;

    /**
     * @brief Explicitly wrap a raw token returned by the C ABI.
     *
     * @param value A KUA token value. Zero creates an invalid wrapper.
     */
    explicit constexpr opaque_handle(value_type value) noexcept : m_value(value) {}

    /** @brief Return the raw token for a call into the C capability table. */
    [[nodiscard]] constexpr value_type value() const noexcept { return m_value; }

    /**
     * @brief Test whether the wrapper stores a nonzero token.
     *
     * @details This does not query host state and does not prove that the
     * associated native object is still alive.
     */
    [[nodiscard]] explicit constexpr operator bool() const noexcept { return m_value != invalid_value; }

    friend constexpr bool operator==(opaque_handle lhs, opaque_handle rhs) noexcept
    {
        return lhs.m_value == rhs.m_value;
    }

    friend constexpr bool operator!=(opaque_handle lhs, opaque_handle rhs) noexcept
    {
        return !(lhs == rhs);
    }

  private:
    value_type m_value{invalid_value};
};

namespace detail
{
struct editor_frame_handle_tag;
struct window_handle_tag;
struct sizer_handle_tag;
struct menu_bar_handle_tag;
struct menu_handle_tag;
struct menu_binding_token_tag;
struct aui_manager_handle_tag;
struct properties_panel_handle_tag;
struct property_grid_handle_tag;
struct overlay_handle_tag;
struct window_observer_token_tag;
struct selection_observer_token_tag;
struct canvas_input_subscription_token_tag;
struct property_grid_event_binding_token_tag;
} // namespace detail

/** @brief Handle identifying one live primary editor frame; invalidated with that frame. */
using editor_frame_handle = opaque_handle<detail::editor_frame_handle_tag>;

/** @brief Handle identifying a host-tracked wxWindow, including editor-owned parents. */
using window_handle = opaque_handle<detail::window_handle_tag>;

/** @brief Handle identifying a detached or window-owned wxSizer. */
using sizer_handle = opaque_handle<detail::sizer_handle_tag>;

/** @brief Handle identifying a native wxMenuBar. */
using menu_bar_handle = opaque_handle<detail::menu_bar_handle_tag>;

/** @brief Handle identifying a KUA-owned or host-tracked wxMenu. */
using menu_handle = opaque_handle<detail::menu_handle_tag>;

/** @brief Token used to remove one native menu command callback binding. */
using menu_binding_token = opaque_handle<detail::menu_binding_token_tag>;

/** @brief Handle identifying one native wxAuiManager. */
using aui_manager_handle = opaque_handle<detail::aui_manager_handle_tag>;

/** @brief Handle identifying the native Properties side panel. */
using properties_panel_handle = opaque_handle<detail::properties_panel_handle_tag>;

/** @brief Handle identifying the native wxPropertyGrid within a Properties panel. */
using property_grid_handle = opaque_handle<detail::property_grid_handle_tag>;

/** @brief Handle identifying a KUA-owned GAL overlay. */
using overlay_handle = opaque_handle<detail::overlay_handle_tag>;

/** @brief Token used to remove one native window lifecycle observer. */
using window_observer_token = opaque_handle<detail::window_observer_token_tag>;

/** @brief Token used to remove one native selection observer. */
using selection_observer_token = opaque_handle<detail::selection_observer_token_tag>;

/** @brief Token used to remove one native canvas input subscription. */
using canvas_input_subscription_token = opaque_handle<detail::canvas_input_subscription_token_tag>;

/** @brief Token used to remove one PropertyGrid notification binding. */
using property_grid_event_binding_token = opaque_handle<detail::property_grid_event_binding_token_tag>;

} // namespace kua

#endif // KICAD_UNSTABLE_API_TYPED_HANDLES_HPP
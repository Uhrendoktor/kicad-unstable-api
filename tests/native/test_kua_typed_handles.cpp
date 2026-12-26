#include <kicad_unstable_api/typed_handles.hpp>

#include <cstdint>
#include <type_traits>

using kua::aui_manager_handle;
using kua::canvas_input_subscription_token;
using kua::editor_frame_handle;
using kua::menu_bar_handle;
using kua::menu_binding_token;
using kua::menu_handle;
using kua::overlay_handle;
using kua::properties_panel_handle;
using kua::property_grid_event_binding_token;
using kua::property_grid_handle;
using kua::selection_observer_token;
using kua::sizer_handle;
using kua::window_handle;
using kua::window_observer_token;

static_assert(sizeof(window_handle) == sizeof(std::uint64_t));
static_assert(alignof(window_handle) == alignof(std::uint64_t));
static_assert(std::is_trivially_copyable_v<window_handle>);
static_assert(std::is_standard_layout_v<window_handle>);
static_assert(std::is_trivially_destructible_v<window_handle>);
static_assert(std::is_constructible_v<window_handle, std::uint64_t>);
static_assert(!std::is_convertible_v<std::uint64_t, window_handle>);
static_assert(!std::is_convertible_v<window_handle, std::uint64_t>);
static_assert(!std::is_convertible_v<window_handle, menu_handle>);
static_assert(!std::is_convertible_v<menu_handle, window_handle>);
static_assert(std::is_same_v<window_handle, editor_frame_handle>);
static_assert(std::is_same_v<window_handle, properties_panel_handle>);
static_assert(!std::is_same_v<selection_observer_token, canvas_input_subscription_token>);
static_assert(sizeof(editor_frame_handle) == sizeof(std::uint64_t));
static_assert(sizeof(sizer_handle) == sizeof(std::uint64_t));
static_assert(sizeof(menu_bar_handle) == sizeof(std::uint64_t));
static_assert(sizeof(menu_binding_token) == sizeof(std::uint64_t));
static_assert(sizeof(aui_manager_handle) == sizeof(std::uint64_t));
static_assert(sizeof(properties_panel_handle) == sizeof(std::uint64_t));
static_assert(sizeof(property_grid_handle) == sizeof(std::uint64_t));
static_assert(sizeof(overlay_handle) == sizeof(std::uint64_t));
static_assert(sizeof(window_observer_token) == sizeof(std::uint64_t));
static_assert(sizeof(property_grid_event_binding_token) == sizeof(std::uint64_t));

int main()
{
    const window_handle invalid;
    if (invalid || invalid.value() != window_handle::invalid_value)
        return 1;

    constexpr std::uint64_t token = UINT64_C(0x1020304050607080);
    const window_handle window(token);
    const window_handle same_window(token);
    const menu_handle menu(token);
    const sizer_handle sizer(token);
    const overlay_handle overlay(token);

    if (!window || window.value() != token || window != same_window)
        return 2;
    if (!menu || menu.value() != token || !sizer || !overlay)
        return 3;

    const editor_frame_handle frame(token);
    const menu_bar_handle menu_bar(token);
    const aui_manager_handle manager(token);
    const properties_panel_handle panel(token);
    const property_grid_handle grid(token);
    const menu_binding_token menu_binding(token);
    const window_observer_token window_observer(token);
    const selection_observer_token selection_observer(token);
    const canvas_input_subscription_token canvas_subscription(token);
    const property_grid_event_binding_token grid_binding(token);

    if (!frame || !menu_bar || !manager || !panel || !grid || !menu_binding || !window_observer ||
        !selection_observer || !canvas_subscription || !grid_binding)
        return 4;

    // Equal raw token values may occur in different domains; the wrapper types remain incompatible.
    if (window.value() != menu.value())
        return 5;

    return 0;
}
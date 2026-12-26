#include <kicad_unstable_api/aui_client.hpp>

#include <cstdint>
#include <cstring>

namespace
{
std::uint64_t g_manager_token{};
std::uint64_t g_pane_token{};
std::uint64_t g_last_window{};
std::uint64_t g_last_manager{};
std::uint32_t g_last_index{};
bool g_last_shown{};
const KUA_AuiPaneOptions* g_last_options{};
std::int32_t g_pane_count{2};
std::int32_t g_add_result{1};
std::int32_t g_detach_result{1};
std::int32_t g_show_result{1};
std::int32_t g_update_result{1};
std::uint32_t g_manager_calls{};
std::uint32_t g_count_calls{};
std::uint32_t g_pane_window_calls{};
std::uint32_t g_add_calls{};
std::uint32_t g_detach_calls{};
std::uint32_t g_show_calls{};
std::uint32_t g_update_calls{};

std::uint64_t fake_manager(std::uint64_t window)
{
    ++g_manager_calls;
    g_last_window = window;
    return g_manager_token;
}

std::int32_t fake_count(std::uint64_t manager)
{
    ++g_count_calls;
    g_last_manager = manager;
    return g_pane_count;
}

std::uint64_t fake_pane_window(std::uint64_t manager, std::uint32_t index)
{
    ++g_pane_window_calls;
    g_last_manager = manager;
    g_last_index = index;
    return g_pane_token;
}

std::int32_t fake_add(std::uint64_t manager, std::uint64_t window, const KUA_AuiPaneOptions* options)
{
    ++g_add_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_last_options = options;
    return g_add_result;
}

std::int32_t fake_detach(std::uint64_t manager, std::uint64_t window)
{
    ++g_detach_calls;
    g_last_manager = manager;
    g_last_window = window;
    return g_detach_result;
}

std::int32_t fake_show(std::uint64_t manager, std::uint64_t window, std::int32_t shown)
{
    ++g_show_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_last_shown = shown != 0;
    return g_show_result;
}

std::int32_t fake_update(std::uint64_t manager)
{
    ++g_update_calls;
    g_last_manager = manager;
    return g_update_result;
}

std::int32_t g_set_icon_result{1};
std::int32_t g_clear_icon_result{1};
std::uint32_t g_set_icon_calls{};
std::uint32_t g_clear_icon_calls{};
const std::uint8_t* g_icon_pixels{};
std::uint32_t g_icon_width{};
std::uint32_t g_icon_height{};
std::uint32_t g_icon_byte_count{};

std::int32_t fake_set_icon(std::uint64_t manager, std::uint64_t window, const std::uint8_t* rgba_pixels,
                           std::uint32_t width, std::uint32_t height, std::uint32_t byte_count)
{
    ++g_set_icon_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_icon_pixels = rgba_pixels;
    g_icon_width = width;
    g_icon_height = height;
    g_icon_byte_count = byte_count;
    return g_set_icon_result;
}

std::int32_t fake_clear_icon(std::uint64_t manager, std::uint64_t window)
{
    ++g_clear_icon_calls;
    g_last_manager = manager;
    g_last_window = window;
    return g_clear_icon_result;
}


std::int32_t g_save_perspective_result{17};
std::int32_t g_load_perspective_result{1};
std::int32_t g_save_pane_info_result{10};
std::int32_t g_load_pane_info_result{1};
std::uint32_t g_save_perspective_calls{};
std::uint32_t g_load_perspective_calls{};
std::uint32_t g_save_pane_info_calls{};
std::uint32_t g_load_pane_info_calls{};
char* g_perspective_output{};
std::uint32_t g_perspective_capacity{};
const char* g_perspective_input{};
std::int32_t g_perspective_update{};
char* g_pane_info_output{};
std::uint32_t g_pane_info_capacity{};
const char* g_pane_info_input{};

std::int32_t fake_save_perspective(std::uint64_t manager, char* buffer, std::uint32_t capacity)
{
    ++g_save_perspective_calls;
    g_last_manager = manager;
    g_perspective_output = buffer;
    g_perspective_capacity = capacity;
    if (g_save_perspective_result < 0)
        return g_save_perspective_result;

    constexpr char value[] = "perspective-state";
    if (buffer && capacity > 0) {
        const std::uint32_t length = static_cast<std::uint32_t>(sizeof(value) - 1);
        const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
        std::memcpy(buffer, value, copied);
        buffer[copied] = '\0';
    }
    return g_save_perspective_result;
}

std::int32_t fake_load_perspective(std::uint64_t manager, const char* perspective, std::int32_t update)
{
    ++g_load_perspective_calls;
    g_last_manager = manager;
    g_perspective_input = perspective;
    g_perspective_update = update;
    return g_load_perspective_result;
}

std::int32_t fake_save_pane_info(std::uint64_t manager, std::uint64_t window, char* buffer, std::uint32_t capacity)
{
    ++g_save_pane_info_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_pane_info_output = buffer;
    g_pane_info_capacity = capacity;
    if (g_save_pane_info_result <= 0)
        return g_save_pane_info_result;

    constexpr char value[] = "pane-state";
    if (buffer && capacity > 0) {
        const std::uint32_t length = static_cast<std::uint32_t>(sizeof(value) - 1);
        const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
        std::memcpy(buffer, value, copied);
        buffer[copied] = '\0';
    }
    return g_save_pane_info_result;
}

std::int32_t fake_load_pane_info(std::uint64_t manager, std::uint64_t window, const char* serialized)
{
    ++g_load_pane_info_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_pane_info_input = serialized;
    return g_load_pane_info_result;
}

std::int32_t g_insert_pane_result{1};
std::int32_t g_apply_preset_result{1};
std::int32_t g_maximize_pane_result{1};
std::int32_t g_restore_pane_result{1};
std::int32_t g_restore_maximized_result{1};
std::int32_t g_dock_location_result{1};
std::uint32_t g_insert_pane_calls{};
std::uint32_t g_apply_preset_calls{};
std::uint32_t g_maximize_pane_calls{};
std::uint32_t g_restore_pane_calls{};
std::uint32_t g_restore_maximized_calls{};
std::uint32_t g_dock_location_calls{};
std::uint64_t g_last_insert_location{};
std::uint32_t g_last_insert_level{};
std::uint32_t g_last_preset{};
std::uint32_t g_last_direction{};
std::int32_t g_last_layer{};
std::int32_t g_last_row{};
std::int32_t g_last_position{};

std::int32_t fake_insert_pane(std::uint64_t manager, std::uint64_t window, std::uint64_t relative_to,
                              std::uint32_t level)
{
    ++g_insert_pane_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_last_insert_location = relative_to;
    g_last_insert_level = level;
    return g_insert_pane_result;
}

std::int32_t fake_apply_preset(std::uint64_t manager, std::uint64_t window, std::uint32_t preset)
{
    ++g_apply_preset_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_last_preset = preset;
    return g_apply_preset_result;
}

std::int32_t fake_maximize_pane(std::uint64_t manager, std::uint64_t window)
{
    ++g_maximize_pane_calls;
    g_last_manager = manager;
    g_last_window = window;
    return g_maximize_pane_result;
}

std::int32_t fake_restore_pane(std::uint64_t manager, std::uint64_t window)
{
    ++g_restore_pane_calls;
    g_last_manager = manager;
    g_last_window = window;
    return g_restore_pane_result;
}

std::int32_t fake_restore_maximized(std::uint64_t manager)
{
    ++g_restore_maximized_calls;
    g_last_manager = manager;
    return g_restore_maximized_result;
}

std::int32_t fake_set_dock_location(std::uint64_t manager, std::uint64_t window, std::uint32_t direction,
                                    std::int32_t layer, std::int32_t row, std::int32_t position)
{
    ++g_dock_location_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_last_direction = direction;
    g_last_layer = layer;
    g_last_row = row;
    g_last_position = position;
    return g_dock_location_result;
}

std::int32_t g_pane_state_result{1};
std::int32_t g_pane_details_result{1};
std::uint32_t g_pane_state_calls{};
std::uint32_t g_pane_details_calls{};
KUA_AuiPaneState g_pane_state_value{};
KUA_AuiPaneDetails g_pane_details_value{};

std::int32_t fake_pane_state(std::uint64_t manager, std::uint64_t window, KUA_AuiPaneState* state)
{
    ++g_pane_state_calls;
    g_last_manager = manager;
    g_last_window = window;
    if (g_pane_state_result == 1 && state)
        *state = g_pane_state_value;
    return g_pane_state_result;
}

std::int32_t fake_pane_details(std::uint64_t manager, std::uint64_t window, KUA_AuiPaneDetails* details)
{
    ++g_pane_details_calls;
    g_last_manager = manager;
    g_last_window = window;
    if (g_pane_details_result == 1 && details)
        *details = g_pane_details_value;
    return g_pane_details_result;
}

std::int32_t g_caption_get_result{10};
std::int32_t g_caption_set_result{1};
std::int32_t g_sizes_result{1};
std::int32_t g_floating_result{1};
std::int32_t g_flags_result{1};
std::uint32_t g_caption_get_calls{};
std::uint32_t g_caption_set_calls{};
std::uint32_t g_sizes_calls{};
std::uint32_t g_floating_calls{};
std::uint32_t g_flags_calls{};
char* g_caption_buffer{};
std::uint32_t g_caption_capacity{};
const char* g_caption_input{};
std::int32_t g_best_width{}, g_best_height{}, g_min_width{}, g_min_height{}, g_max_width{}, g_max_height{};
std::int32_t g_floating_x{}, g_floating_y{}, g_floating_width{}, g_floating_height{};
std::uint32_t g_flag_mask{}, g_flag_values{};

std::int32_t fake_get_caption(std::uint64_t manager, std::uint64_t window, char* buffer, std::uint32_t capacity)
{
    ++g_caption_get_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_caption_buffer = buffer;
    g_caption_capacity = capacity;
    if (g_caption_get_result < 0)
        return g_caption_get_result;
    if (buffer && capacity > 0) {
        constexpr char caption[] = "Pane title";
        const std::uint32_t length = static_cast<std::uint32_t>(sizeof(caption) - 1);
        const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
        std::memcpy(buffer, caption, copied);
        buffer[copied] = '\0';
    }
    return g_caption_get_result;
}

std::int32_t fake_set_caption(std::uint64_t manager, std::uint64_t window, const char* caption)
{
    ++g_caption_set_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_caption_input = caption;
    return g_caption_set_result;
}

std::int32_t fake_set_sizes(std::uint64_t manager, std::uint64_t window, std::int32_t best_width,
                            std::int32_t best_height, std::int32_t min_width, std::int32_t min_height,
                            std::int32_t max_width, std::int32_t max_height)
{
    ++g_sizes_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_best_width = best_width;
    g_best_height = best_height;
    g_min_width = min_width;
    g_min_height = min_height;
    g_max_width = max_width;
    g_max_height = max_height;
    return g_sizes_result;
}

std::int32_t fake_set_floating(std::uint64_t manager, std::uint64_t window, std::int32_t x, std::int32_t y,
                               std::int32_t width, std::int32_t height)
{
    ++g_floating_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_floating_x = x;
    g_floating_y = y;
    g_floating_width = width;
    g_floating_height = height;
    return g_floating_result;
}

std::int32_t fake_set_flags(std::uint64_t manager, std::uint64_t window, std::uint32_t mask, std::uint32_t values)
{
    ++g_flags_calls;
    g_last_manager = manager;
    g_last_window = window;
    g_flag_mask = mask;
    g_flag_values = values;
    return g_flags_result;
}
} // namespace

int main()
{
    using kua::aui_client;
    using kua::aui_manager_handle;
    using kua::aui_operation_result;
    using kua::window_handle;

    aui_client null_client(nullptr);
    if (null_client.available() || null_client.manager_for(window_handle(1)).has_value() ||
        null_client.pane_count(aui_manager_handle(1)).has_value())
        return 1;
    if (null_client.update(aui_manager_handle(1)) != aui_operation_result::error)
        return 2;

    KUA_HostApi host{};
    KUA_DockingApi docking{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.docking = &docking;
    aui_client client(&host);
    if (!client.available())
        return 3;

    if (client.manager_for(window_handle(5)).has_value() ||
        client.add_pane(aui_manager_handle(1), window_handle(2), KUA_AuiPaneOptions{}) != aui_operation_result::error)
        return 4;

    docking.ui_aui_get_manager = fake_manager;
    docking.ui_aui_get_pane_count = fake_count;
    docking.ui_aui_get_pane_window = fake_pane_window;
    docking.ui_aui_add_pane = fake_add;
    docking.ui_aui_detach_pane = fake_detach;
    docking.ui_aui_pane_show = fake_show;
    docking.ui_aui_update = fake_update;

    if (client.manager_for(window_handle{}).has_value() || g_manager_calls != 0)
        return 5;
    g_manager_token = 0;
    if (client.manager_for(window_handle(5)).has_value() || g_manager_calls != 1 || g_last_window != 5)
        return 6;

    constexpr std::uint64_t manager_value = UINT64_C(0x1020304050607080);
    g_manager_token = manager_value;
    const auto manager = client.manager_for(window_handle(5));
    if (!manager || manager->value() != manager_value || g_manager_calls != 2)
        return 7;

    if (client.pane_count(aui_manager_handle{}) || g_count_calls != 0)
        return 8;
    g_pane_count = 0;
    const auto empty_count = client.pane_count(*manager);
    if (!empty_count || *empty_count != 0 || g_count_calls != 1 || g_last_manager != manager_value)
        return 9;
    g_pane_count = 3;
    const auto count = client.pane_count(*manager);
    if (!count || *count != 3 || g_count_calls != 2)
        return 10;
    g_pane_count = -1;
    if (client.pane_count(*manager).has_value() || g_count_calls != 3)
        return 11;

    if (client.pane_window(aui_manager_handle{}, 0).has_value() || g_pane_window_calls != 0)
        return 12;
    g_pane_token = 0;
    if (client.pane_window(*manager, 4).has_value() || g_last_index != 4)
        return 13;
    constexpr std::uint64_t window_value = UINT64_C(0x8877665544332211);
    g_pane_token = window_value;
    const auto pane = client.pane_window(*manager, 1);
    if (!pane || pane->value() != window_value || g_last_manager != manager_value || g_last_index != 1)
        return 14;

    // Snapshot getters keep caller outputs unchanged unless the native call succeeds.
    KUA_AuiPaneState state{};
    state.is_ok = 77;
    state.layer = 99;
    KUA_AuiPaneDetails details{};
    details.best_width = 88;
    details.has_icon = 7;

    if (client.pane_state(*manager, *pane, state) != aui_operation_result::error ||
        client.pane_details(*manager, *pane, details) != aui_operation_result::error || state.is_ok != 77 ||
        state.layer != 99 || details.best_width != 88 || details.has_icon != 7 || g_pane_state_calls != 0 ||
        g_pane_details_calls != 0)
        return 49;

    docking.ui_aui_get_pane_state = fake_pane_state;
    docking.ui_aui_pane_get_details = fake_pane_details;

    if (client.pane_state(aui_manager_handle{}, *pane, state) != aui_operation_result::error ||
        client.pane_state(*manager, window_handle{}, state) != aui_operation_result::error ||
        client.pane_details(aui_manager_handle{}, *pane, details) != aui_operation_result::error ||
        client.pane_details(*manager, window_handle{}, details) != aui_operation_result::error ||
        g_pane_state_calls != 0 || g_pane_details_calls != 0)
        return 50;

    g_pane_state_value.is_ok = 1;
    g_pane_state_value.is_shown = 1;
    g_pane_state_value.is_docked = 1;
    g_pane_state_value.is_floating = 0;
    g_pane_state_value.is_movable = 1;
    g_pane_state_value.direction = KUA_AUI_RIGHT;
    g_pane_state_value.layer = 2;
    g_pane_state_value.row = 3;
    g_pane_state_value.position = 4;
    g_pane_state_result = 1;
    if (client.pane_state(*manager, *pane, state) != aui_operation_result::applied || g_last_manager != manager_value ||
        g_last_window != window_value || state.is_ok != 1 || state.is_shown != 1 || state.is_docked != 1 ||
        state.direction != KUA_AUI_RIGHT || state.layer != 2 || state.row != 3 || state.position != 4 ||
        g_pane_state_calls != 1)
        return 51;

    g_pane_state_result = 0;
    if (client.pane_state(*manager, *pane, state) != aui_operation_result::not_applied || state.is_ok != 1 ||
        state.layer != 2 || g_pane_state_calls != 2)
        return 52;
    g_pane_state_result = -1;
    if (client.pane_state(*manager, *pane, state) != aui_operation_result::error || state.is_ok != 1 ||
        state.layer != 2)
        return 53;
    g_pane_state_result = 2;
    if (client.pane_state(*manager, *pane, state) != aui_operation_result::error || state.is_ok != 1 ||
        state.layer != 2 || g_pane_state_calls != 4)
        return 54;

    g_pane_details_value.best_width = 640;
    g_pane_details_value.best_height = 480;
    g_pane_details_value.min_width = 320;
    g_pane_details_value.min_height = 200;
    g_pane_details_value.max_width = 900;
    g_pane_details_value.max_height = 700;
    g_pane_details_value.floating_x = -20;
    g_pane_details_value.floating_y = 35;
    g_pane_details_value.floating_width = 800;
    g_pane_details_value.floating_height = 600;
    g_pane_details_value.is_maximized = 1;
    g_pane_details_value.caption_visible = 1;
    g_pane_details_value.has_gripper = 1;
    g_pane_details_value.close_button = 1;
    g_pane_details_value.pin_button = 1;
    g_pane_details_value.has_icon = 1;
    g_pane_details_result = 1;
    if (client.pane_details(*manager, *pane, details) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || details.best_width != 640 ||
        details.best_height != 480 || details.min_width != 320 || details.min_height != 200 ||
        details.max_width != 900 || details.max_height != 700 || details.floating_x != -20 ||
        details.floating_y != 35 || details.floating_width != 800 || details.floating_height != 600 ||
        details.is_maximized != 1 || details.caption_visible != 1 || details.has_gripper != 1 ||
        details.close_button != 1 || details.pin_button != 1 || details.has_icon != 1 || g_pane_details_calls != 1)
        return 55;

    g_pane_details_result = 0;
    if (client.pane_details(*manager, *pane, details) != aui_operation_result::not_applied ||
        details.best_width != 640 || details.has_icon != 1 || g_pane_details_calls != 2)
        return 56;
    g_pane_details_result = -1;
    if (client.pane_details(*manager, *pane, details) != aui_operation_result::error || details.best_width != 640 ||
        details.has_icon != 1)
        return 57;
    g_pane_details_result = 2;
    if (client.pane_details(*manager, *pane, details) != aui_operation_result::error || details.best_width != 640 ||
        details.has_icon != 1 || g_pane_details_calls != 4)
        return 58;

    // Missing lifecycle/placement callbacks and invalid handles are rejected locally.
    if (client.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::pane) != aui_operation_result::error ||
        client.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::toolbar) != aui_operation_result::error ||
        client.maximize_pane(*manager, *pane) != aui_operation_result::error ||
        client.restore_pane(*manager, *pane) != aui_operation_result::error ||
        client.restore_maximized_pane(*manager) != aui_operation_result::error ||
        client.set_pane_dock_location(*manager, *pane, kua::aui_direction::left, 0, 0, 0) !=
            aui_operation_result::error)
        return 59;

    docking.ui_aui_insert_pane = fake_insert_pane;
    docking.ui_aui_pane_apply_preset = fake_apply_preset;
    docking.ui_aui_maximize_pane = fake_maximize_pane;
    docking.ui_aui_restore_pane = fake_restore_pane;
    docking.ui_aui_restore_maximized_pane = fake_restore_maximized;
    docking.ui_aui_pane_set_dock_location = fake_set_dock_location;

    if (client.insert_pane(aui_manager_handle{}, *pane, *pane, kua::aui_insert_level::pane) !=
            aui_operation_result::error ||
        client.insert_pane(*manager, window_handle{}, *pane, kua::aui_insert_level::pane) !=
            aui_operation_result::error ||
        client.insert_pane(*manager, *pane, window_handle{}, kua::aui_insert_level::pane) !=
            aui_operation_result::error ||
        client.apply_pane_preset(aui_manager_handle{}, *pane, kua::aui_pane_preset::toolbar) !=
            aui_operation_result::error ||
        client.maximize_pane(aui_manager_handle{}, *pane) != aui_operation_result::error ||
        client.restore_pane(*manager, window_handle{}) != aui_operation_result::error ||
        client.restore_maximized_pane(aui_manager_handle{}) != aui_operation_result::error ||
        client.set_pane_dock_location(*manager, window_handle{}, kua::aui_direction::left, 0, 0, 0) !=
            aui_operation_result::error ||
        g_insert_pane_calls != 0 || g_apply_preset_calls != 0 || g_maximize_pane_calls != 0 ||
        g_restore_pane_calls != 0 || g_restore_maximized_calls != 0 || g_dock_location_calls != 0)
        return 60;

    if (client.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::row) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_last_insert_location != window_value ||
        g_last_insert_level != KUA_AUI_INSERT_ROW)
        return 61;
    g_insert_pane_result = 0;
    if (client.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::dock) != aui_operation_result::not_applied ||
        g_last_insert_level != KUA_AUI_INSERT_DOCK)
        return 62;
    g_insert_pane_result = -1;
    if (client.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::pane) != aui_operation_result::error)
        return 63;
    g_insert_pane_result = 2;
    if (client.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::pane) != aui_operation_result::error ||
        g_insert_pane_calls != 4)
        return 64;

    if (client.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::default_pane) !=
            aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value ||
        g_last_preset != KUA_AUI_PANE_PRESET_DEFAULT)
        return 65;
    g_apply_preset_result = 0;
    if (client.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::center) != aui_operation_result::not_applied ||
        g_last_preset != KUA_AUI_PANE_PRESET_CENTER)
        return 66;
    g_apply_preset_result = -1;
    if (client.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::toolbar) != aui_operation_result::error)
        return 67;
    g_apply_preset_result = 2;
    if (client.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::toolbar) != aui_operation_result::error ||
        g_apply_preset_calls != 4)
        return 68;

    if (client.maximize_pane(*manager, *pane) != aui_operation_result::applied || g_last_manager != manager_value ||
        g_last_window != window_value)
        return 69;
    g_maximize_pane_result = 0;
    if (client.maximize_pane(*manager, *pane) != aui_operation_result::not_applied)
        return 70;
    g_maximize_pane_result = -1;
    if (client.maximize_pane(*manager, *pane) != aui_operation_result::error)
        return 71;
    g_maximize_pane_result = 2;
    if (client.maximize_pane(*manager, *pane) != aui_operation_result::error || g_maximize_pane_calls != 4)
        return 72;

    if (client.restore_pane(*manager, *pane) != aui_operation_result::applied || g_last_manager != manager_value ||
        g_last_window != window_value)
        return 73;
    g_restore_pane_result = 0;
    if (client.restore_pane(*manager, *pane) != aui_operation_result::not_applied)
        return 74;
    g_restore_pane_result = -1;
    if (client.restore_pane(*manager, *pane) != aui_operation_result::error)
        return 75;
    g_restore_pane_result = 2;
    if (client.restore_pane(*manager, *pane) != aui_operation_result::error || g_restore_pane_calls != 4)
        return 76;

    if (client.restore_maximized_pane(*manager) != aui_operation_result::applied || g_last_manager != manager_value)
        return 77;
    g_restore_maximized_result = 0;
    if (client.restore_maximized_pane(*manager) != aui_operation_result::error)
        return 78;
    g_restore_maximized_result = -1;
    if (client.restore_maximized_pane(*manager) != aui_operation_result::error || g_restore_maximized_calls != 3)
        return 79;

    if (client.set_pane_dock_location(*manager, *pane, kua::aui_direction::right, 2, 3, 4) !=
            aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_last_direction != KUA_AUI_RIGHT ||
        g_last_layer != 2 || g_last_row != 3 || g_last_position != 4)
        return 80;
    g_dock_location_result = 0;
    if (client.set_pane_dock_location(*manager, *pane, kua::aui_direction::center, 0, 0, 0) !=
            aui_operation_result::not_applied ||
        g_last_direction != KUA_AUI_CENTER)
        return 81;
    g_dock_location_result = -1;
    if (client.set_pane_dock_location(*manager, *pane, kua::aui_direction::floating, 1, 0, 0) !=
        aui_operation_result::error)
        return 82;
    g_dock_location_result = 2;
    if (client.set_pane_dock_location(*manager, *pane, kua::aui_direction::left, 0, 0, 0) !=
            aui_operation_result::error ||
        g_dock_location_calls != 4)
        return 83;

    // Missing serialization functions and invalid handles/buffers are rejected locally.
    if (client.save_perspective(*manager, nullptr, 0) != -1 ||
        client.load_perspective(*manager, "perspective", false) != aui_operation_result::error ||
        client.save_pane_info(*manager, *pane, nullptr, 0) != -1 ||
        client.load_pane_info(*manager, *pane, "pane-state") != aui_operation_result::error)
        return 84;

    docking.ui_aui_save_perspective = fake_save_perspective;
    docking.ui_aui_load_perspective = fake_load_perspective;
    docking.ui_aui_save_pane_info = fake_save_pane_info;
    docking.ui_aui_load_pane_info = fake_load_pane_info;

    if (client.save_perspective(aui_manager_handle{}, nullptr, 0) != -1 ||
        client.save_perspective(*manager, nullptr, 1) != -1 ||
        client.save_pane_info(aui_manager_handle{}, *pane, nullptr, 0) != -1 ||
        client.save_pane_info(*manager, window_handle{}, nullptr, 0) != -1 ||
        client.save_pane_info(*manager, *pane, nullptr, 1) != -1 ||
        client.load_perspective(aui_manager_handle{}, "perspective", true) != aui_operation_result::error ||
        client.load_perspective(*manager, nullptr, true) != aui_operation_result::error ||
        client.load_pane_info(aui_manager_handle{}, *pane, "pane-state") != aui_operation_result::error ||
        client.load_pane_info(*manager, window_handle{}, "pane-state") != aui_operation_result::error ||
        client.load_pane_info(*manager, *pane, nullptr) != aui_operation_result::error ||
        g_save_perspective_calls != 0 || g_load_perspective_calls != 0 || g_save_pane_info_calls != 0 ||
        g_load_pane_info_calls != 0)
        return 85;

    // Manager perspective save preserves byte length, null/zero length queries and NUL-terminated truncation.
    if (client.save_perspective(*manager, nullptr, 0) != 17 || g_last_manager != manager_value ||
        g_perspective_output != nullptr || g_perspective_capacity != 0)
        return 86;
    char perspective_buffer[32]{};
    if (client.save_perspective(*manager, perspective_buffer, sizeof(perspective_buffer)) != 17 ||
        std::strcmp(perspective_buffer, "perspective-state") != 0 || g_perspective_output != perspective_buffer ||
        g_perspective_capacity != sizeof(perspective_buffer))
        return 87;
    char short_perspective[6]{};
    if (client.save_perspective(*manager, short_perspective, sizeof(short_perspective)) != 17 ||
        std::strcmp(short_perspective, "persp") != 0 || g_perspective_capacity != sizeof(short_perspective))
        return 88;
    g_save_perspective_result = -1;
    if (client.save_perspective(*manager, perspective_buffer, sizeof(perspective_buffer)) != -1 ||
        g_save_perspective_calls != 4)
        return 89;

    const char* serialized_perspective = "saved-perspective";
    g_load_perspective_result = 1;
    if (client.load_perspective(*manager, serialized_perspective, true) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_perspective_input != serialized_perspective || g_perspective_update != 1)
        return 90;
    g_load_perspective_result = 0;
    if (client.load_perspective(*manager, serialized_perspective, false) != aui_operation_result::not_applied ||
        g_perspective_update != 0)
        return 91;
    g_load_perspective_result = -1;
    if (client.load_perspective(*manager, serialized_perspective, true) != aui_operation_result::error)
        return 92;
    g_load_perspective_result = 2;
    if (client.load_perspective(*manager, serialized_perspective, true) != aui_operation_result::error ||
        g_load_perspective_calls != 4)
        return 93;

    // Pane-info save returns zero when the manager has no pane, otherwise the required UTF-8 byte count.
    if (client.save_pane_info(*manager, *pane, nullptr, 0) != 10 || g_last_manager != manager_value ||
        g_last_window != window_value || g_pane_info_output != nullptr || g_pane_info_capacity != 0)
        return 94;
    char pane_info_buffer[32]{};
    if (client.save_pane_info(*manager, *pane, pane_info_buffer, sizeof(pane_info_buffer)) != 10 ||
        std::strcmp(pane_info_buffer, "pane-state") != 0 || g_pane_info_output != pane_info_buffer ||
        g_pane_info_capacity != sizeof(pane_info_buffer))
        return 95;
    char short_pane_info[5]{};
    if (client.save_pane_info(*manager, *pane, short_pane_info, sizeof(short_pane_info)) != 10 ||
        std::strcmp(short_pane_info, "pane") != 0 || g_pane_info_capacity != sizeof(short_pane_info))
        return 96;
    std::strcpy(pane_info_buffer, "keep");
    g_save_pane_info_result = 0;
    if (client.save_pane_info(*manager, *pane, pane_info_buffer, sizeof(pane_info_buffer)) != 0 ||
        g_pane_info_output != pane_info_buffer || std::strcmp(pane_info_buffer, "keep") != 0)
        return 97;
    g_save_pane_info_result = -1;
    if (client.save_pane_info(*manager, *pane, pane_info_buffer, sizeof(pane_info_buffer)) != -1 ||
        g_save_pane_info_calls != 5)
        return 98;

    const char* serialized_pane = "name=KUA_Test;caption=Test;state=0";
    g_load_pane_info_result = 1;
    if (client.load_pane_info(*manager, *pane, serialized_pane) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_pane_info_input != serialized_pane)
        return 99;
    g_load_pane_info_result = 0;
    if (client.load_pane_info(*manager, *pane, serialized_pane) != aui_operation_result::not_applied)
        return 100;
    g_load_pane_info_result = -1;
    if (client.load_pane_info(*manager, *pane, serialized_pane) != aui_operation_result::error)
        return 101;
    g_load_pane_info_result = 2;
    if (client.load_pane_info(*manager, *pane, serialized_pane) != aui_operation_result::error ||
        g_load_pane_info_calls != 4)
        return 102;


    // Missing icon callbacks and invalid caller-owned RGBA8 buffers are rejected locally.
    const std::uint8_t icon_pixels[8] = {255, 0, 0, 255, 0, 255, 0, 128};
    if (client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) != aui_operation_result::error ||
        client.clear_pane_icon(*manager, *pane) != aui_operation_result::error)
        return 103;

    docking.ui_aui_pane_set_icon = fake_set_icon;
    docking.ui_aui_pane_clear_icon = fake_clear_icon;

    if (client.set_pane_icon(aui_manager_handle{}, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
            aui_operation_result::error ||
        client.set_pane_icon(*manager, window_handle{}, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
            aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, nullptr, 2, 1, sizeof(icon_pixels)) != aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, icon_pixels, 0, 1, 0) != aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, icon_pixels, 1, 0, 0) != aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, icon_pixels, 257, 1, 1028) != aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, icon_pixels, 1, 257, 1028) != aui_operation_result::error ||
        client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, 7) != aui_operation_result::error ||
        g_set_icon_calls != 0)
        return 104;

    g_set_icon_result = 1;
    if (client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
            aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_icon_pixels != icon_pixels ||
        g_icon_width != 2 || g_icon_height != 1 || g_icon_byte_count != sizeof(icon_pixels))
        return 105;
    g_set_icon_result = 0;
    if (client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
        aui_operation_result::not_applied)
        return 106;
    g_set_icon_result = -1;
    if (client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) != aui_operation_result::error)
        return 107;
    g_set_icon_result = 2;
    if (client.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
            aui_operation_result::error ||
        g_set_icon_calls != 4)
        return 108;

    if (client.clear_pane_icon(aui_manager_handle{}, *pane) != aui_operation_result::error ||
        client.clear_pane_icon(*manager, window_handle{}) != aui_operation_result::error || g_clear_icon_calls != 0)
        return 109;
    g_clear_icon_result = 1;
    if (client.clear_pane_icon(*manager, *pane) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value)
        return 110;
    g_clear_icon_result = 0;
    if (client.clear_pane_icon(*manager, *pane) != aui_operation_result::not_applied)
        return 111;
    g_clear_icon_result = -1;
    if (client.clear_pane_icon(*manager, *pane) != aui_operation_result::error)
        return 112;
    g_clear_icon_result = 2;
    if (client.clear_pane_icon(*manager, *pane) != aui_operation_result::error || g_clear_icon_calls != 4)
        return 113;

    KUA_AuiPaneOptions options{};
    options.name = "KUA_Test";
    options.caption = "KUA Test";
    options.direction = KUA_AUI_LEFT;
    options.layer = 0;
    options.row = 0;
    options.position = 0;
    options.best_width = 300;
    options.best_height = 200;
    options.min_width = -1;
    options.min_height = -1;
    options.flags = 0;
    if (client.add_pane(aui_manager_handle{}, *pane, options) != aui_operation_result::error || g_add_calls != 0)
        return 15;
    g_add_result = 1;
    if (client.add_pane(*manager, *pane, options) != aui_operation_result::applied || g_last_manager != manager_value ||
        g_last_window != window_value || !g_last_options || g_last_options->name != options.name)
        return 16;
    g_add_result = 0;
    if (client.add_pane(*manager, *pane, options) != aui_operation_result::not_applied)
        return 17;
    g_add_result = -1;
    if (client.add_pane(*manager, *pane, options) != aui_operation_result::error || g_add_calls != 3)
        return 18;

    g_detach_result = 1;
    if (client.detach_pane(*manager, *pane) != aui_operation_result::applied || g_last_window != window_value)
        return 19;
    g_detach_result = 0;
    if (client.detach_pane(*manager, *pane) != aui_operation_result::not_applied)
        return 20;
    g_detach_result = -1;
    if (client.detach_pane(*manager, *pane) != aui_operation_result::error || g_detach_calls != 3)
        return 21;

    g_show_result = 1;
    if (client.show_pane(*manager, *pane, true) != aui_operation_result::applied || !g_last_shown)
        return 22;
    if (client.show_pane(*manager, *pane, false) != aui_operation_result::applied || g_last_shown)
        return 23;
    g_show_result = 0;
    if (client.show_pane(*manager, *pane, true) != aui_operation_result::error)
        return 24;
    g_show_result = -1;
    if (client.show_pane(*manager, *pane, true) != aui_operation_result::error ||
        client.show_pane(aui_manager_handle{}, *pane, true) != aui_operation_result::error || g_show_calls != 4)
        return 25;

    g_update_result = 1;
    if (client.update(*manager) != aui_operation_result::applied || g_last_manager != manager_value)
        return 26;
    g_update_result = 0;
    if (client.update(*manager) != aui_operation_result::error)
        return 27;
    g_update_result = -1;
    if (client.update(*manager) != aui_operation_result::error ||
        client.update(aui_manager_handle{}) != aui_operation_result::error || g_update_calls != 3)
        return 28;

    // New pane text/configuration wrappers preserve native 1/0/-1 and caption length-query semantics.
    if (client.pane_caption(*manager, *pane, nullptr, 1) != -1 ||
        client.set_pane_caption(aui_manager_handle{}, *pane, "Caption") != aui_operation_result::error ||
        client.set_pane_sizes(*manager, window_handle{}, 10, 10, -1, -1, -1, -1) != aui_operation_result::error ||
        client.set_floating_geometry(*manager, window_handle{}, 1, 2, -1, -1) != aui_operation_result::error ||
        client.set_pane_flags(*manager, window_handle{}, 1, 1) != aui_operation_result::error)
        return 29;

    docking.ui_aui_pane_get_caption = fake_get_caption;
    docking.ui_aui_pane_set_caption = fake_set_caption;
    docking.ui_aui_pane_set_sizes = fake_set_sizes;
    docking.ui_aui_pane_set_floating_geometry = fake_set_floating;
    docking.ui_aui_pane_set_flags = fake_set_flags;

    if (client.pane_caption(aui_manager_handle{}, *pane, nullptr, 0) != -1 || g_caption_get_calls != 0)
        return 30;
    if (client.pane_caption(*manager, *pane, nullptr, 0) != 10 || g_last_manager != manager_value ||
        g_last_window != window_value || g_caption_buffer != nullptr || g_caption_capacity != 0)
        return 31;
    char caption[32]{};
    if (client.pane_caption(*manager, *pane, caption, sizeof(caption)) != 10 ||
        std::strcmp(caption, "Pane title") != 0 || g_caption_buffer != caption || g_caption_capacity != sizeof(caption))
        return 32;
    char short_caption[5]{};
    if (client.pane_caption(*manager, *pane, short_caption, sizeof(short_caption)) != 10 ||
        std::strcmp(short_caption, "Pane") != 0)
        return 33;
    g_caption_get_result = -1;
    if (client.pane_caption(*manager, *pane, caption, sizeof(caption)) != -1 || g_caption_get_calls != 4)
        return 34;

    if (client.set_pane_caption(*manager, *pane, nullptr) != aui_operation_result::error || g_caption_set_calls != 0)
        return 35;
    g_caption_set_result = 1;
    if (client.set_pane_caption(*manager, *pane, "Properties") != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value ||
        std::strcmp(g_caption_input, "Properties") != 0)
        return 36;
    g_caption_set_result = 0;
    if (client.set_pane_caption(*manager, *pane, "Properties") != aui_operation_result::not_applied)
        return 37;
    g_caption_set_result = -1;
    if (client.set_pane_caption(*manager, *pane, "Properties") != aui_operation_result::error ||
        g_caption_set_calls != 3)
        return 38;

    if (client.set_pane_sizes(*manager, *pane, 640, 480, 320, 200, 900, 700) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_best_width != 640 ||
        g_best_height != 480 || g_min_width != 320 || g_min_height != 200 || g_max_width != 900 || g_max_height != 700)
        return 39;
    g_sizes_result = 0;
    if (client.set_pane_sizes(*manager, *pane, -1, -1, -1, -1, -1, -1) != aui_operation_result::not_applied)
        return 40;
    g_sizes_result = -1;
    if (client.set_pane_sizes(*manager, *pane, 1, 1, 2, 2, 1, 1) != aui_operation_result::error || g_sizes_calls != 3)
        return 41;

    if (client.set_floating_geometry(*manager, *pane, -20, 35, 800, 600) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_floating_x != -20 || g_floating_y != 35 ||
        g_floating_width != 800 || g_floating_height != 600)
        return 42;
    g_floating_result = 0;
    if (client.set_floating_geometry(*manager, *pane, 0, 0, -1, -1) != aui_operation_result::not_applied)
        return 43;
    g_floating_result = -1;
    if (client.set_floating_geometry(*manager, *pane, 0, 0, -1, 10) != aui_operation_result::error ||
        g_floating_calls != 3)
        return 44;

    if (client.set_pane_flags(*manager, *pane, 0x03u, 0x01u) != aui_operation_result::applied ||
        g_last_manager != manager_value || g_last_window != window_value || g_flag_mask != 0x03u ||
        g_flag_values != 0x01u)
        return 45;
    g_flags_result = 0;
    if (client.set_pane_flags(*manager, *pane, 0x03u, 0x02u) != aui_operation_result::not_applied)
        return 46;
    g_flags_result = -1;
    if (client.set_pane_flags(*manager, *pane, 0x01u, 0x02u) != aui_operation_result::error || g_flags_calls != 3)
        return 47;

    host.abi_version = 0;
    aui_client wrong_version(&host);
    char wrong_caption[8]{};
    KUA_AuiPaneState wrong_state{};
    wrong_state.is_ok = 91;
    KUA_AuiPaneDetails wrong_details{};
    wrong_details.best_width = 92;
    if (wrong_version.available() || wrong_version.manager_for(window_handle(5)).has_value() ||
        wrong_version.pane_caption(*manager, *pane, wrong_caption, sizeof(wrong_caption)) != -1 ||
        wrong_version.pane_state(*manager, *pane, wrong_state) != aui_operation_result::error ||
        wrong_version.save_perspective(*manager, nullptr, 0) != -1 ||
        wrong_version.load_perspective(*manager, "perspective", true) != aui_operation_result::error ||
        wrong_version.save_pane_info(*manager, *pane, nullptr, 0) != -1 ||
        wrong_version.load_pane_info(*manager, *pane, "pane-state") != aui_operation_result::error ||
        wrong_version.pane_details(*manager, *pane, wrong_details) != aui_operation_result::error ||
        wrong_version.insert_pane(*manager, *pane, *pane, kua::aui_insert_level::pane) != aui_operation_result::error ||
        wrong_version.apply_pane_preset(*manager, *pane, kua::aui_pane_preset::toolbar) !=
            aui_operation_result::error ||
        wrong_version.maximize_pane(*manager, *pane) != aui_operation_result::error ||
        wrong_version.restore_pane(*manager, *pane) != aui_operation_result::error ||
        wrong_version.restore_maximized_pane(*manager) != aui_operation_result::error ||
        wrong_version.set_pane_dock_location(*manager, *pane, kua::aui_direction::left, 0, 0, 0) !=
            aui_operation_result::error ||
        wrong_state.is_ok != 91 || wrong_details.best_width != 92 ||
        wrong_version.set_pane_caption(*manager, *pane, "Caption") != aui_operation_result::error ||
        wrong_version.set_pane_sizes(*manager, *pane, 1, 1, 1, 1, 1, 1) != aui_operation_result::error ||
        wrong_version.set_floating_geometry(*manager, *pane, 0, 0, -1, -1) != aui_operation_result::error ||
        wrong_version.set_pane_flags(*manager, *pane, 1, 1) != aui_operation_result::error ||
        wrong_version.set_pane_icon(*manager, *pane, icon_pixels, 2, 1, sizeof(icon_pixels)) !=
            aui_operation_result::error ||
        wrong_version.clear_pane_icon(*manager, *pane) != aui_operation_result::error)
        return 48;

    return 0;
}

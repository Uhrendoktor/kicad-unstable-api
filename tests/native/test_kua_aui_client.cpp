#include <kicad_unstable_api/aui_client.hpp>

#include <cstdint>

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

    host.abi_version = 0;
    aui_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.manager_for(window_handle(5)).has_value())
        return 27;

    return 0;
}

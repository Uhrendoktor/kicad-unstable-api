#include <kicad_unstable_api/menu_client.hpp>

#include <cstdint>

namespace
{
std::uint64_t g_menu_token{};
std::uint64_t g_binding_token{};
std::uint64_t g_last_frame{};
std::uint64_t g_last_menu{};
std::uint64_t g_last_window{};
std::uint64_t g_last_binding{};
std::int32_t g_last_command_id{};
std::int32_t g_last_x{};
std::int32_t g_last_y{};
std::uint32_t g_last_kind{};
const char* g_last_label{};
const char* g_last_help{};
const char* g_last_title{};
KUA_GuiCallback g_last_callback{};
void* g_last_user_data{};
std::int32_t g_append_result{1};
std::int32_t g_unbind_result{1};
std::int32_t g_popup_result{1};
std::int32_t g_destroy_result{1};
std::uint32_t g_create_calls{};
std::uint32_t g_append_calls{};
std::uint32_t g_bind_calls{};
std::uint32_t g_unbind_calls{};
std::uint32_t g_popup_calls{};
std::uint32_t g_destroy_calls{};

std::uint64_t fake_create(std::uint64_t frame)
{
    ++g_create_calls;
    g_last_frame = frame;
    return g_menu_token;
}

std::int32_t fake_append(std::uint64_t menu, std::int32_t id, const char* label, const char* help, std::uint32_t kind)
{
    ++g_append_calls;
    g_last_menu = menu;
    g_last_command_id = id;
    g_last_label = label;
    g_last_help = help;
    g_last_kind = kind;
    return g_append_result;
}

std::uint64_t fake_bind(std::uint64_t frame, std::int32_t id, KUA_GuiCallback callback, void* user_data)
{
    ++g_bind_calls;
    g_last_frame = frame;
    g_last_command_id = id;
    g_last_callback = callback;
    g_last_user_data = user_data;
    return g_binding_token;
}

std::int32_t fake_unbind(std::uint64_t binding)
{
    ++g_unbind_calls;
    g_last_binding = binding;
    return g_unbind_result;
}

std::int32_t fake_popup(std::uint64_t window, std::uint64_t menu, std::int32_t x, std::int32_t y)
{
    ++g_popup_calls;
    g_last_window = window;
    g_last_menu = menu;
    g_last_x = x;
    g_last_y = y;
    return g_popup_result;
}

std::int32_t fake_destroy(std::uint64_t menu)
{
    ++g_destroy_calls;
    g_last_menu = menu;
    return g_destroy_result;
}

void fake_callback(void* user_data)
{
    g_last_user_data = user_data;
}
} // namespace

int main()
{
    using kua::menu_client;
    using kua::menu_handle;
    using kua::menu_item_kind;
    using kua::menu_operation_result;
    using kua::window_handle;

    menu_client null_client(nullptr);
    if (null_client.available() || !
        !null_client.create(window_handle(1)).has_value())
        return 1;
    if (null_client.append_item(menu_handle(1), 10, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        null_client.unbind(kua::menu_binding_token(1)) != menu_operation_result::error)
        return 2;

    KUA_HostApi host{};
    KUA_MenusApi menus{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.menus = &menus;
    menu_client client(&host);
    if (!client.available())
        return 3;

    if (client.create(window_handle(7)).has_value() ||
        client.bind(window_handle(7), 12, fake_callback, nullptr).has_value() ||
        client.popup(window_handle(7), menu_handle(9), -1, -1) != menu_operation_result::error)
        return 4;

    menus.ui_menu_create = fake_create;
    menus.ui_menu_append = fake_append;
    menus.ui_menu_bind = fake_bind;
    menus.ui_menu_unbind = fake_unbind;
    menus.ui_menu_popup = fake_popup;
    menus.ui_menu_destroy = fake_destroy;

    if (client.create(window_handle{}).has_value() || g_create_calls != 0)
        return 5;
    g_menu_token = 0;
    if (client.create(window_handle(7)).has_value() || g_create_calls != 1 || g_last_frame != 7)
        return 6;

    constexpr std::uint64_t menu_value = UINT64_C(0x1020304050607080);
    g_menu_token = menu_value;
    const auto menu = client.create(window_handle(7));
    if (!menu || menu->value() != menu_value || g_create_calls != 2)
        return 7;

    if (client.append_item(menu_handle{}, 10, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        g_append_calls != 0)
        return 8;
    g_append_result = 1;
    const char* label = "Open";
    const char* help = "Open the document";
    if (client.append_item(*menu, 44, label, help, menu_item_kind::check) != menu_operation_result::applied ||
        g_last_menu != menu_value || g_last_command_id != 44 || g_last_label != label || g_last_help != help ||
        g_last_kind != KUA_UI_MENU_CHECK)
        return 9;
    g_append_result = -1;
    if (client.append_item(*menu, 45, "Bad", nullptr, menu_item_kind::normal) != menu_operation_result::error)
        return 10;
    if (client.append_item(*menu, 45, nullptr, nullptr, menu_item_kind::normal) != menu_operation_result::error ||
        g_append_calls != 2)
        return 11;

    if (client.bind(window_handle{}, 12, fake_callback, nullptr).has_value() || g_bind_calls != 0)
        return 12;
    g_binding_token = 0;
    if (client.bind(window_handle(7), 12, fake_callback, reinterpret_cast<void*>(std::uintptr_t{0x1234})).has_value() ||
        g_bind_calls != 1)
        return 13;
    constexpr std::uint64_t binding_value = UINT64_C(0x2233445566778899);
    g_binding_token = binding_value;
    void* user_data = reinterpret_cast<void*>(std::uintptr_t{0x5678});
    const auto binding = client.bind(window_handle(7), 12, fake_callback, user_data);
    if (!binding || binding->value() != binding_value || g_bind_calls != 2 || g_last_frame != 7 ||
        g_last_command_id != 12 || g_last_callback != fake_callback || g_last_user_data != user_data)
        return 14;
    if (client.bind(window_handle(7), 12, nullptr, user_data).has_value() || g_bind_calls != 2)
        return 15;

    if (client.unbind(kua::menu_binding_token{}) != menu_operation_result::error || g_unbind_calls != 0)
        return 16;
    g_unbind_result = 1;
    if (client.unbind(*binding) != menu_operation_result::applied || g_last_binding != binding_value)
        return 17;
    g_unbind_result = -1;
    if (client.unbind(*binding) != menu_operation_result::error || g_unbind_calls != 2)
        return 18;

    if (client.popup(window_handle(7), *menu, -1, 0) != menu_operation_result::error || g_popup_calls != 0)
        return 19;
    g_popup_result = 1;
    if (client.popup(window_handle(7), *menu, -1, -1) != menu_operation_result::applied ||
        g_last_window != 7 || g_last_menu != menu_value || g_last_x != -1 || g_last_y != -1)
        return 20;
    g_popup_result = 0;
    if (client.popup(window_handle(7), *menu, 10, 20) != menu_operation_result::not_applied ||
        g_last_x != 10 || g_last_y != 20)
        return 21;
    g_popup_result = -1;
    if (client.popup(window_handle{}, *menu, 10, 20) != menu_operation_result::error ||
        client.popup(window_handle(7), *menu, 10, 20) != menu_operation_result::error || g_popup_calls != 3)
        return 22;

    g_destroy_result = 1;
    if (client.destroy_detached(*menu) != menu_operation_result::applied || g_last_menu != menu_value)
        return 23;
    g_destroy_result = -1;
    if (client.destroy_detached(*menu) != menu_operation_result::error || g_destroy_calls != 2)
        return 24;
    if (client.destroy_detached(menu_handle{}) != menu_operation_result::error || g_destroy_calls != 2)
        return 25;

    host.abi_version = 0;
    menu_client wrong_version(&host);
    if (wrong_version.available() ||
        wrong_version.create(window_handle(7)).has_value() ||
        wrong_version.unbind(*binding) != menu_operation_result::error)
        return 26;

    return 0;
}
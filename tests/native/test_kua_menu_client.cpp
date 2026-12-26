#include <kicad_unstable_api/menu_client.hpp>

#include <cstdint>
#include <cstring>
#include <cstdio>

namespace
{
std::uint64_t g_menu_token{};
std::uint64_t g_binding_token{};
std::uint64_t g_menu_bar_token{};
std::uint64_t g_menu_bar_menu_token{};
std::uint64_t g_last_menu_bar{};
std::uint32_t g_last_menu_bar_index{};
char* g_last_menu_bar_label_buffer{};
std::uint32_t g_last_menu_bar_label_capacity{};
const char* g_last_menu_bar_title{};
std::int32_t g_menu_bar_count_result{2};
std::int32_t g_menu_bar_set_label_result{1};
std::int32_t g_menu_bar_get_label_result{1};
std::int32_t g_menu_delete_result{1};
std::uint32_t g_menu_bar_get_calls{};
std::uint32_t g_menu_bar_count_calls{};
std::uint32_t g_menu_bar_get_menu_calls{};
std::uint32_t g_menu_bar_set_label_calls{};
std::uint32_t g_menu_bar_get_label_calls{};
std::uint32_t g_menu_delete_calls{};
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

std::uint64_t fake_menu_bar_get(std::uint64_t frame)
{
    ++g_menu_bar_get_calls;
    g_last_frame = frame;
    return g_menu_bar_token;
}

std::int32_t fake_menu_bar_count(std::uint64_t menu_bar)
{
    ++g_menu_bar_count_calls;
    g_last_menu_bar = menu_bar;
    return g_menu_bar_count_result;
}

std::uint64_t fake_menu_bar_get_menu(std::uint64_t menu_bar, std::uint32_t index)
{
    ++g_menu_bar_get_menu_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    return g_menu_bar_menu_token;
}

std::int32_t fake_menu_bar_set_label(std::uint64_t menu_bar, std::uint32_t index, const char* title)
{
    ++g_menu_bar_set_label_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    g_last_menu_bar_title = title;
    return g_menu_bar_set_label_result;
}

std::int32_t fake_menu_bar_get_label(std::uint64_t menu_bar, std::uint32_t index, char* buffer,
                                     std::uint32_t capacity)
{
    ++g_menu_bar_get_label_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    g_last_menu_bar_label_buffer = buffer;
    g_last_menu_bar_label_capacity = capacity;
    if (g_menu_bar_get_label_result == 1 && buffer && capacity > 0) {
        const char title[] = "Tools";
        std::strncpy(buffer, title, capacity - 1);
        buffer[capacity - 1] = '\0';
    }
    return g_menu_bar_get_label_result;
}

std::int32_t fake_menu_delete(std::uint64_t menu, std::int32_t command_id)
{
    ++g_menu_delete_calls;
    g_last_menu = menu;
    g_last_command_id = command_id;
    return g_menu_delete_result;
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

std::int32_t g_item_count_result{3};
std::int32_t g_enable_item_result{1};
std::int32_t g_check_item_result{1};
std::int32_t g_item_enabled_result{1};
std::int32_t g_item_checked_result{1};
std::int32_t g_set_item_label_result{1};
std::int32_t g_get_item_label_result{1};
std::int32_t g_append_separator_result{1};
std::int32_t g_insert_separator_result{1};
std::int32_t g_insert_item_result{1};
std::uint32_t g_item_count_calls{};
std::uint32_t g_enable_item_calls{};
std::uint32_t g_check_item_calls{};
std::uint32_t g_item_enabled_calls{};
std::uint32_t g_item_checked_calls{};
std::uint32_t g_set_item_label_calls{};
std::uint32_t g_get_item_label_calls{};
std::uint32_t g_append_separator_calls{};
std::uint32_t g_insert_separator_calls{};
std::uint32_t g_insert_item_calls{};
std::int32_t g_last_item_id{};
std::int32_t g_last_item_enabled{};
std::int32_t g_last_item_checked{};
std::uint32_t g_last_item_index{};
char* g_last_label_buffer{};
std::uint32_t g_last_label_capacity{};

std::int32_t fake_item_count(std::uint64_t menu)
{
    ++g_item_count_calls;
    g_last_menu = menu;
    return g_item_count_result;
}

std::int32_t fake_enable_item(std::uint64_t menu, std::int32_t id, std::int32_t enabled)
{
    ++g_enable_item_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    g_last_item_enabled = enabled;
    return g_enable_item_result;
}

std::int32_t fake_check_item(std::uint64_t menu, std::int32_t id, std::int32_t checked)
{
    ++g_check_item_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    g_last_item_checked = checked;
    return g_check_item_result;
}

std::int32_t fake_item_enabled(std::uint64_t menu, std::int32_t id)
{
    ++g_item_enabled_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    return g_item_enabled_result;
}

std::int32_t fake_item_checked(std::uint64_t menu, std::int32_t id)
{
    ++g_item_checked_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    return g_item_checked_result;
}

std::int32_t fake_set_item_label(std::uint64_t menu, std::int32_t id, const char* label)
{
    ++g_set_item_label_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    g_last_label = label;
    return g_set_item_label_result;
}

std::int32_t fake_get_item_label(std::uint64_t menu, std::int32_t id, char* buffer, std::uint32_t capacity)
{
    ++g_get_item_label_calls;
    g_last_menu = menu;
    g_last_item_id = id;
    g_last_label_buffer = buffer;
    g_last_label_capacity = capacity;
    if (g_get_item_label_result != 1)
        return g_get_item_label_result;
    if (!buffer || capacity == 0)
        return -1;

    constexpr char label[] = "Open document";
    const std::uint32_t length = static_cast<std::uint32_t>(sizeof(label) - 1);
    const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
    std::memcpy(buffer, label, copied);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_append_separator(std::uint64_t menu)
{
    ++g_append_separator_calls;
    g_last_menu = menu;
    return g_append_separator_result;
}

std::int32_t fake_insert_separator(std::uint64_t menu, std::uint32_t index)
{
    ++g_insert_separator_calls;
    g_last_menu = menu;
    g_last_item_index = index;
    return g_insert_separator_result;
}

std::int32_t fake_insert_item(std::uint64_t menu, std::uint32_t index, std::int32_t id, const char* label,
                              const char* help, std::uint32_t kind)
{
    ++g_insert_item_calls;
    g_last_menu = menu;
    g_last_item_index = index;
    g_last_item_id = id;
    g_last_label = label;
    g_last_help = help;
    g_last_kind = kind;
    return g_insert_item_result;
}

void fake_callback(void* user_data) { g_last_user_data = user_data; }

int fail_check(int code) noexcept
{
    std::fprintf(stderr, "menu client test failed at check %d\n", code);
    return code;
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
    if (null_client.available() || null_client.create(window_handle(1)).has_value())
        return fail_check(1);
    if (null_client.append_item(menu_handle(1), 10, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        null_client.unbind(kua::menu_binding_token(1)) != menu_operation_result::error)
        return fail_check(2);

    KUA_HostApi host{};
    KUA_MenusApi menus{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.menus = &menus;
    menu_client client(&host);
    if (!client.available())
        return fail_check(3);

    if (client.create(window_handle(7)).has_value() ||
        client.bind(window_handle(7), 12, fake_callback, nullptr).has_value() ||
        client.popup(window_handle(7), menu_handle(9), -1, -1) != menu_operation_result::error ||
        client.get_menu_bar(window_handle(7)).has_value() ||
        client.menu_bar_count(kua::menu_bar_handle(3)).has_value() ||
        client.menu_bar_menu_at(kua::menu_bar_handle(3), 0).has_value() ||
        client.set_menu_bar_title(kua::menu_bar_handle(3), 0, "File") != menu_operation_result::error ||
        client.copy_menu_bar_title(kua::menu_bar_handle(3), 0, nullptr, 0) != menu_operation_result::error ||
        client.delete_item(menu_handle(9), 1) != menu_operation_result::error)
        return fail_check(4);

    menus.ui_menu_create = fake_create;
    menus.ui_menu_append = fake_append;
    menus.ui_menu_bind = fake_bind;
    menus.ui_menu_unbind = fake_unbind;
    menus.ui_menu_popup = fake_popup;
    menus.ui_menu_destroy = fake_destroy;
    menus.ui_menu_bar_get = fake_menu_bar_get;
    menus.ui_menu_bar_get_menu_count = fake_menu_bar_count;
    menus.ui_menu_bar_get_menu = fake_menu_bar_get_menu;
    menus.ui_menu_bar_set_label = fake_menu_bar_set_label;
    menus.ui_menu_bar_get_label = fake_menu_bar_get_label;
    menus.ui_menu_delete = fake_menu_delete;

    if (client.create(window_handle{}).has_value() || g_create_calls != 0)
        return fail_check(5);
    g_menu_token = 0;
    if (client.create(window_handle(7)).has_value() || g_create_calls != 1 || g_last_frame != 7)
        return fail_check(6);

    constexpr std::uint64_t menu_value = UINT64_C(0x1020304050607080);
    g_menu_token = menu_value;
    const auto menu = client.create(window_handle(7));
    if (!menu || menu->value() != menu_value || g_create_calls != 2)
        return fail_check(7);

    if (client.get_menu_bar(editor_frame_handle{}) || g_menu_bar_get_calls != 0)
        return fail_check(71);
    g_menu_bar_token = 0;
    if (client.get_menu_bar(editor_frame_handle(7)) || g_menu_bar_get_calls != 1 || g_last_frame != 7)
        return fail_check(72);
    constexpr std::uint64_t menu_bar_value = UINT64_C(0x8877665544332211);
    g_menu_bar_token = menu_bar_value;
    const auto menu_bar = client.get_menu_bar(editor_frame_handle(7));
    if (!menu_bar || menu_bar->value() != menu_bar_value || g_menu_bar_get_calls != 2)
        return fail_check(73);

    if (client.menu_bar_count(kua::menu_bar_handle{}) || g_menu_bar_count_calls != 0)
        return fail_check(74);
    g_menu_bar_count_result = -1;
    if (client.menu_bar_count(*menu_bar) || g_last_menu_bar != menu_bar_value || g_menu_bar_count_calls != 1)
        return fail_check(75);
    g_menu_bar_count_result = 0;
    if (client.menu_bar_count(*menu_bar) != std::optional<std::uint32_t>{0})
        return fail_check(76);
    g_menu_bar_count_result = 2;
    if (client.menu_bar_count(*menu_bar) != std::optional<std::uint32_t>{2})
        return fail_check(77);

    if (client.menu_bar_menu_at(kua::menu_bar_handle{}, 0) || g_menu_bar_get_menu_calls != 0)
        return fail_check(78);
    g_menu_bar_menu_token = 0;
    if (client.menu_bar_menu_at(*menu_bar, 1) || g_last_menu_bar != menu_bar_value ||
        g_last_menu_bar_index != 1 || g_menu_bar_get_menu_calls != 1)
        return fail_check(79);
    constexpr std::uint64_t attached_menu_value = UINT64_C(0x8877665544332212);
    g_menu_bar_menu_token = attached_menu_value;
    const auto attached_menu = client.menu_bar_menu_at(*menu_bar, 1);
    if (!attached_menu || attached_menu->value() != attached_menu_value || g_menu_bar_get_menu_calls != 2)
        return fail_check(80);

    if (client.set_menu_bar_title(kua::menu_bar_handle{}, 0, "File") != menu_operation_result::error ||
        client.set_menu_bar_title(*menu_bar, 0, nullptr) != menu_operation_result::error ||
        g_menu_bar_set_label_calls != 0)
        return fail_check(81);
    g_menu_bar_set_label_result = 1;
    const char* menu_title = "Project";
    if (client.set_menu_bar_title(*menu_bar, 3, menu_title) != menu_operation_result::applied ||
        g_last_menu_bar != menu_bar_value || g_last_menu_bar_index != 3 || g_last_menu_bar_title != menu_title)
        return fail_check(82);
    g_menu_bar_set_label_result = -1;
    if (client.set_menu_bar_title(*menu_bar, 3, "Project") != menu_operation_result::error)
        return fail_check(83);

    char menu_title_buffer[16]{};
    if (client.copy_menu_bar_title(kua::menu_bar_handle{}, 0, menu_title_buffer, sizeof(menu_title_buffer)) !=
            menu_operation_result::error ||
        client.copy_menu_bar_title(*menu_bar, 0, nullptr, sizeof(menu_title_buffer)) != menu_operation_result::error ||
        client.copy_menu_bar_title(*menu_bar, 0, menu_title_buffer, 0) != menu_operation_result::error ||
        g_menu_bar_get_label_calls != 0)
        return fail_check(84);
    g_menu_bar_get_label_result = 1;
    if (client.copy_menu_bar_title(*menu_bar, 4, menu_title_buffer, sizeof(menu_title_buffer)) !=
            menu_operation_result::applied ||
        std::strcmp(menu_title_buffer, "Tools") != 0 || g_last_menu_bar != menu_bar_value ||
        g_last_menu_bar_index != 4 || g_last_menu_bar_label_buffer != menu_title_buffer ||
        g_last_menu_bar_label_capacity != sizeof(menu_title_buffer))
        return fail_check(85);
    char short_menu_title[3]{};
    if (client.copy_menu_bar_title(*menu_bar, 4, short_menu_title, sizeof(short_menu_title)) !=
            menu_operation_result::applied ||
        std::strcmp(short_menu_title, "To") != 0 || g_last_menu_bar_label_buffer != short_menu_title ||
        g_last_menu_bar_label_capacity != sizeof(short_menu_title))
        return fail_check(86);
    g_menu_bar_get_label_result = -1;
    if (client.copy_menu_bar_title(*menu_bar, 4, menu_title_buffer, sizeof(menu_title_buffer)) !=
        menu_operation_result::error)
        return fail_check(87);

    if (client.delete_item(menu_handle{}, 44) != menu_operation_result::error || g_menu_delete_calls != 0)
        return fail_check(88);
    g_menu_delete_result = 1;
    if (client.delete_item(*menu, 44) != menu_operation_result::applied || g_last_menu != menu_value ||
        g_last_command_id != 44)
        return fail_check(89);
    g_menu_delete_result = -1;
    if (client.delete_item(*menu, 44) != menu_operation_result::error || g_menu_delete_calls != 2)
        return fail_check(90);

    if (client.append_item(menu_handle{}, 10, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        g_append_calls != 0)
        return fail_check(8);
    g_append_result = 1;
    const char* label = "Open";
    const char* help = "Open the document";
    if (client.append_item(*menu, 44, label, help, menu_item_kind::check) != menu_operation_result::applied ||
        g_last_menu != menu_value || g_last_command_id != 44 || g_last_label != label || g_last_help != help ||
        g_last_kind != KUA_UI_MENU_CHECK)
        return fail_check(9);
    g_append_result = -1;
    if (client.append_item(*menu, 45, "Bad", nullptr, menu_item_kind::normal) != menu_operation_result::error)
        return fail_check(10);
    if (client.append_item(*menu, 45, nullptr, nullptr, menu_item_kind::normal) != menu_operation_result::error ||
        g_append_calls != 2)
        return fail_check(11);

    if (client.bind(window_handle{}, 12, fake_callback, nullptr).has_value() || g_bind_calls != 0)
        return fail_check(12);
    g_binding_token = 0;
    if (client.bind(window_handle(7), 12, fake_callback, reinterpret_cast<void*>(std::uintptr_t{0x1234})).has_value() ||
        g_bind_calls != 1)
        return fail_check(13);
    constexpr std::uint64_t binding_value = UINT64_C(0x2233445566778899);
    g_binding_token = binding_value;
    void* user_data = reinterpret_cast<void*>(std::uintptr_t{0x5678});
    const auto binding = client.bind(window_handle(7), 12, fake_callback, user_data);
    if (!binding || binding->value() != binding_value || g_bind_calls != 2 || g_last_frame != 7 ||
        g_last_command_id != 12 || g_last_callback != fake_callback || g_last_user_data != user_data)
        return fail_check(14);
    if (client.bind(window_handle(7), 12, nullptr, user_data).has_value() || g_bind_calls != 2)
        return fail_check(15);

    if (client.unbind(kua::menu_binding_token{}) != menu_operation_result::error || g_unbind_calls != 0)
        return fail_check(16);
    g_unbind_result = 1;
    if (client.unbind(*binding) != menu_operation_result::applied || g_last_binding != binding_value)
        return fail_check(17);
    g_unbind_result = -1;
    if (client.unbind(*binding) != menu_operation_result::error || g_unbind_calls != 2)
        return fail_check(18);

    if (client.popup(window_handle(7), *menu, -1, 0) != menu_operation_result::error || g_popup_calls != 0)
        return fail_check(19);
    g_popup_result = 1;
    if (client.popup(window_handle(7), *menu, -1, -1) != menu_operation_result::applied || g_last_window != 7 ||
        g_last_menu != menu_value || g_last_x != -1 || g_last_y != -1)
        return fail_check(20);
    g_popup_result = 0;
    if (client.popup(window_handle(7), *menu, 10, 20) != menu_operation_result::not_applied || g_last_x != 10 ||
        g_last_y != 20)
        return fail_check(21);
    g_popup_result = -1;
    if (client.popup(window_handle{}, *menu, 10, 20) != menu_operation_result::error ||
        client.popup(window_handle(7), *menu, 10, 20) != menu_operation_result::error || g_popup_calls != 3)
        return fail_check(22);

    g_destroy_result = 1;
    if (client.destroy_detached(*menu) != menu_operation_result::applied || g_last_menu != menu_value)
        return fail_check(23);
    g_destroy_result = -1;
    if (client.destroy_detached(*menu) != menu_operation_result::error || g_destroy_calls != 2)
        return fail_check(24);
    if (client.destroy_detached(menu_handle{}) != menu_operation_result::error || g_destroy_calls != 2)
        return fail_check(25);

    // Missing menu-item operations fail without calling the host.
    if (client.item_count(*menu).has_value() || client.append_separator(*menu) != menu_operation_result::error ||
        client.insert_item(*menu, 0, 20, "Inserted", nullptr, menu_item_kind::normal) != menu_operation_result::error ||
        client.insert_separator(*menu, 0) != menu_operation_result::error ||
        client.enable_item(*menu, 44, true) != menu_operation_result::error ||
        client.check_item(*menu, 44, true) != menu_operation_result::error ||
        client.item_enabled(*menu, 44).has_value() || client.item_checked(*menu, 44).has_value() ||
        client.set_item_label(*menu, 44, "Changed") != menu_operation_result::error ||
        client.get_item_label(*menu, 44, nullptr, 0) != menu_operation_result::error)
        return fail_check(27);

    menus.ui_menu_get_item_count = fake_item_count;
    menus.ui_menu_append_separator = fake_append_separator;
    menus.ui_menu_insert = fake_insert_item;
    menus.ui_menu_insert_separator = fake_insert_separator;
    menus.ui_menu_enable = fake_enable_item;
    menus.ui_menu_check = fake_check_item;
    menus.ui_menu_is_enabled = fake_item_enabled;
    menus.ui_menu_is_checked = fake_item_checked;
    menus.ui_menu_set_label = fake_set_item_label;
    menus.ui_menu_get_label = fake_get_item_label;

    // Item count is an optional non-negative count; zero is a valid empty menu.
    if (client.item_count(menu_handle{}) || g_item_count_calls != 0)
        return fail_check(28);
    if (client.item_count(*menu) != std::optional<std::uint32_t>{3} || g_last_menu != menu_value)
        return fail_check(29);
    g_item_count_result = 0;
    if (client.item_count(*menu) != std::optional<std::uint32_t>{0})
        return fail_check(30);
    g_item_count_result = -1;
    if (client.item_count(*menu).has_value() || g_item_count_calls != 3)
        return fail_check(31);

    if (client.append_separator(menu_handle{}) != menu_operation_result::error || g_append_separator_calls != 0)
        return fail_check(32);
    g_append_separator_result = 1;
    if (client.append_separator(*menu) != menu_operation_result::applied || g_last_menu != menu_value)
        return fail_check(33);
    g_append_separator_result = 0;
    if (client.append_separator(*menu) != menu_operation_result::not_applied)
        return fail_check(34);
    g_append_separator_result = -1;
    if (client.append_separator(*menu) != menu_operation_result::error || g_append_separator_calls != 3)
        return fail_check(35);

    if (client.insert_separator(menu_handle{}, 2) != menu_operation_result::error || g_insert_separator_calls != 0)
        return fail_check(36);
    g_insert_separator_result = 1;
    if (client.insert_separator(*menu, 2) != menu_operation_result::applied || g_last_item_index != 2)
        return fail_check(37);
    g_insert_separator_result = 0;
    if (client.insert_separator(*menu, 1) != menu_operation_result::not_applied || g_last_item_index != 1)
        return fail_check(38);
    g_insert_separator_result = -1;
    if (client.insert_separator(*menu, 0) != menu_operation_result::error || g_insert_separator_calls != 3)
        return fail_check(39);

    if (client.insert_item(menu_handle{}, 2, 70, "Inserted", nullptr, menu_item_kind::radio) !=
            menu_operation_result::error ||
        client.insert_item(*menu, 2, 70, nullptr, nullptr, menu_item_kind::radio) != menu_operation_result::error ||
        g_insert_item_calls != 0)
        return fail_check(40);
    const char* inserted_label = "Preferences";
    const char* inserted_help = "Open preferences";
    g_insert_item_result = 1;
    if (client.insert_item(*menu, 2, 70, inserted_label, inserted_help, menu_item_kind::radio) !=
            menu_operation_result::applied ||
        g_last_menu != menu_value || g_last_item_index != 2 || g_last_item_id != 70 || g_last_label != inserted_label ||
        g_last_help != inserted_help || g_last_kind != KUA_UI_MENU_RADIO)
        return fail_check(41);
    g_insert_item_result = 0;
    if (client.insert_item(*menu, 0, 71, "No insert", nullptr, menu_item_kind::normal) !=
        menu_operation_result::not_applied)
        return fail_check(42);
    g_insert_item_result = -1;
    if (client.insert_item(*menu, 0, 72, "Invalid", nullptr, menu_item_kind::normal) != menu_operation_result::error ||
        g_insert_item_calls != 3)
        return fail_check(43);

    // Menu enable is a strict 1/-1 operation: zero is treated as an error.
    if (client.enable_item(menu_handle{}, 44, true) != menu_operation_result::error || g_enable_item_calls != 0)
        return fail_check(44);
    g_enable_item_result = 1;
    if (client.enable_item(*menu, 44, true) != menu_operation_result::applied || g_last_menu != menu_value ||
        g_last_item_id != 44 || g_last_item_enabled != 1)
        return fail_check(45);
    if (client.enable_item(*menu, 44, false) != menu_operation_result::applied || g_last_item_enabled != 0)
        return fail_check(46);
    g_enable_item_result = 0;
    if (client.enable_item(*menu, 44, true) != menu_operation_result::error)
        return fail_check(47);
    g_enable_item_result = -1;
    if (client.enable_item(*menu, 44, true) != menu_operation_result::error || g_enable_item_calls != 4)
        return fail_check(48);

    if (client.check_item(menu_handle{}, 45, true) != menu_operation_result::error || g_check_item_calls != 0)
        return fail_check(49);
    g_check_item_result = 1;
    if (client.check_item(*menu, 45, true) != menu_operation_result::applied || g_last_menu != menu_value ||
        g_last_item_id != 45 || g_last_item_checked != 1)
        return fail_check(50);
    g_check_item_result = 0;
    if (client.check_item(*menu, 45, false) != menu_operation_result::not_applied || g_last_item_checked != 0)
        return fail_check(51);
    g_check_item_result = -1;
    if (client.check_item(*menu, 45, true) != menu_operation_result::error || g_check_item_calls != 3)
        return fail_check(52);

    if (client.item_enabled(menu_handle{}, 46).has_value() || g_item_enabled_calls != 0)
        return fail_check(53);
    g_item_enabled_result = 1;
    if (client.item_enabled(*menu, 46) != std::optional<bool>{true} || g_last_item_id != 46)
        return fail_check(54);
    g_item_enabled_result = 0;
    if (client.item_enabled(*menu, 46) != std::optional<bool>{false})
        return fail_check(55);
    g_item_enabled_result = -1;
    if (client.item_enabled(*menu, 46).has_value() || g_item_enabled_calls != 3)
        return fail_check(56);

    if (client.item_checked(menu_handle{}, 47).has_value() || g_item_checked_calls != 0)
        return fail_check(57);
    g_item_checked_result = 1;
    if (client.item_checked(*menu, 47) != std::optional<bool>{true} || g_last_item_id != 47)
        return fail_check(58);
    g_item_checked_result = 0;
    if (client.item_checked(*menu, 47) != std::optional<bool>{false})
        return fail_check(59);
    g_item_checked_result = -1;
    if (client.item_checked(*menu, 47).has_value() || g_item_checked_calls != 3)
        return fail_check(60);

    // Label setters/getters are strict 1/-1 operations with caller-owned bounded buffers.
    if (client.set_item_label(menu_handle{}, 48, "Renamed") != menu_operation_result::error ||
        client.set_item_label(*menu, 48, nullptr) != menu_operation_result::error || g_set_item_label_calls != 0)
        return fail_check(61);
    g_set_item_label_result = 1;
    if (client.set_item_label(*menu, 48, "Renamed") != menu_operation_result::applied || g_last_menu != menu_value ||
        g_last_item_id != 48 || std::strcmp(g_last_label, "Renamed") != 0)
        return fail_check(62);
    g_set_item_label_result = 0;
    if (client.set_item_label(*menu, 48, "Renamed") != menu_operation_result::error)
        return fail_check(63);
    g_set_item_label_result = -1;
    if (client.set_item_label(*menu, 48, "Renamed") != menu_operation_result::error || g_set_item_label_calls != 3)
        return fail_check(64);

    char item_label_buffer[32]{};
    if (client.get_item_label(menu_handle{}, 48, item_label_buffer, sizeof(item_label_buffer)) !=
        menu_operation_result::error)
        return fail_check(65);
    if (client.get_item_label(*menu, 48, nullptr, sizeof(item_label_buffer)) != menu_operation_result::error ||
        client.get_item_label(*menu, 48, item_label_buffer, 0) != menu_operation_result::error ||
        g_get_item_label_calls != 0)
        return fail_check(66);
    g_get_item_label_result = 1;
    if (client.get_item_label(*menu, 48, item_label_buffer, sizeof(item_label_buffer)) !=
            menu_operation_result::applied ||
        std::strcmp(item_label_buffer, "Open document") != 0 || g_last_menu != menu_value || g_last_item_id != 48 ||
        g_last_label_buffer != item_label_buffer || g_last_label_capacity != sizeof(item_label_buffer))
        return fail_check(67);
    char short_item_label[5]{};
    if (client.get_item_label(*menu, 48, short_item_label, sizeof(short_item_label)) !=
            menu_operation_result::applied ||
        std::strcmp(short_item_label, "Open") != 0 || g_last_label_buffer != short_item_label ||
        g_last_label_capacity != sizeof(short_item_label))
        return fail_check(68);
    g_get_item_label_result = -1;
    if (client.get_item_label(*menu, 48, item_label_buffer, sizeof(item_label_buffer)) != menu_operation_result::error)
        return fail_check(69);

    host.abi_version = 0;
    menu_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.create(window_handle(7)).has_value() ||
        wrong_version.unbind(*binding) != menu_operation_result::error || wrong_version.item_count(*menu).has_value() ||
        wrong_version.append_separator(*menu) != menu_operation_result::error ||
        wrong_version.insert_item(*menu, 0, 1, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        wrong_version.insert_separator(*menu, 0) != menu_operation_result::error ||
        wrong_version.enable_item(*menu, 1, true) != menu_operation_result::error ||
        wrong_version.check_item(*menu, 1, true) != menu_operation_result::error ||
        wrong_version.item_enabled(*menu, 1).has_value() || wrong_version.item_checked(*menu, 1).has_value() ||
        wrong_version.set_item_label(*menu, 1, "Item") != menu_operation_result::error ||
        wrong_version.get_item_label(*menu, 1, item_label_buffer, sizeof(item_label_buffer)) !=
            menu_operation_result::error ||
        wrong_version.get_menu_bar(window_handle(7)).has_value() ||
        wrong_version.menu_bar_count(*menu_bar).has_value() ||
        wrong_version.menu_bar_menu_at(*menu_bar, 0).has_value() ||
        wrong_version.set_menu_bar_title(*menu_bar, 0, "File") != menu_operation_result::error ||
        wrong_version.copy_menu_bar_title(*menu_bar, 0, item_label_buffer, sizeof(item_label_buffer)) !=
            menu_operation_result::error ||
        wrong_version.delete_item(*menu, 44) != menu_operation_result::error)
        return fail_check(70);

    return 0;
}

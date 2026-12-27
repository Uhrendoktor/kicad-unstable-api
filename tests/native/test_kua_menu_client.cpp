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

std::uint32_t g_menu_bar_append_calls{}, g_menu_bar_insert_calls{}, g_menu_bar_remove_calls{}, g_menu_bar_replace_calls{};
std::int32_t g_menu_bar_append_result{1}, g_menu_bar_insert_result{1}, g_menu_bar_remove_result{1},
    g_menu_bar_replace_result{1};
std::uint64_t g_replaced_menu_token{UINT64_C(0x8877665544332299)};
std::uint32_t g_append_submenu_calls{}, g_insert_submenu_calls{}, g_item_details_calls{};
std::int32_t g_append_submenu_result{1}, g_insert_submenu_result{1}, g_item_details_result{1};
std::uint64_t g_last_submenu{};
std::uint32_t g_item_details_kind{KUA_UI_MENU_RADIO};
char* g_item_details_label_buffer{};
std::uint32_t g_item_details_label_capacity{};
char* g_item_details_help_buffer{};
std::uint32_t g_item_details_help_capacity{};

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

std::int32_t fake_menu_bar_get_label(std::uint64_t menu_bar, std::uint32_t index, char* buffer, std::uint32_t capacity)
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


std::int32_t fake_menu_bar_append(std::uint64_t menu_bar, std::uint64_t menu, const char* title)
{
    ++g_menu_bar_append_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu = menu;
    g_last_menu_bar_title = title;
    return g_menu_bar_append_result;
}

std::int32_t fake_menu_bar_insert(std::uint64_t menu_bar, std::uint32_t index, std::uint64_t menu, const char* title)
{
    ++g_menu_bar_insert_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    g_last_menu = menu;
    g_last_menu_bar_title = title;
    return g_menu_bar_insert_result;
}

std::int32_t fake_menu_bar_remove(std::uint64_t menu_bar, std::uint32_t index)
{
    ++g_menu_bar_remove_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    return g_menu_bar_remove_result;
}

std::int32_t fake_menu_bar_replace(std::uint64_t menu_bar, std::uint32_t index, std::uint64_t menu,
                                   const char* title, std::uint64_t* replaced_menu)
{
    ++g_menu_bar_replace_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_bar_index = index;
    g_last_menu = menu;
    g_last_menu_bar_title = title;
    if (g_menu_bar_replace_result == 1 && replaced_menu)
        *replaced_menu = g_replaced_menu_token;
    return g_menu_bar_replace_result;
}

std::int32_t fake_append_submenu(std::uint64_t parent_menu, std::uint64_t submenu, std::int32_t id,
                                 const char* label, const char* help)
{
    ++g_append_submenu_calls;
    g_last_menu = parent_menu;
    g_last_submenu = submenu;
    g_last_command_id = id;
    g_last_label = label;
    g_last_help = help;
    return g_append_submenu_result;
}

std::int32_t fake_insert_submenu(std::uint64_t parent_menu, std::uint32_t index, std::uint64_t submenu,
                                 std::int32_t id, const char* label, const char* help)
{
    ++g_insert_submenu_calls;
    g_last_menu = parent_menu;
    g_last_item_index = index;
    g_last_submenu = submenu;
    g_last_command_id = id;
    g_last_label = label;
    g_last_help = help;
    return g_insert_submenu_result;
}

std::int32_t fake_item_details(std::uint64_t menu, std::uint32_t index, std::int32_t* item_id, std::uint32_t* kind,
                               std::int32_t* enabled, std::int32_t* checked, std::int32_t* has_submenu, char* label,
                               std::uint32_t label_capacity, char* help, std::uint32_t help_capacity)
{
    ++g_item_details_calls;
    g_last_menu = menu;
    g_last_item_index = index;
    g_item_details_label_buffer = label;
    g_item_details_label_capacity = label_capacity;
    g_item_details_help_buffer = help;
    g_item_details_help_capacity = help_capacity;
    if (g_item_details_result != 1)
        return g_item_details_result;

    constexpr char item_label[] = "Open document";
    constexpr char item_help[] = "Open the project";
    if (!item_id || !kind || !enabled || !checked || !has_submenu || !label || !help ||
        label_capacity < sizeof(item_label) || help_capacity < sizeof(item_help))
        return -1;

    std::memcpy(label, item_label, sizeof(item_label));
    std::memcpy(help, item_help, sizeof(item_help));
    *item_id = 74;
    *kind = g_item_details_kind;
    *enabled = 1;
    *checked = 0;
    *has_submenu = 1;
    return 1;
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
    menus.ui_menu_bar_append = fake_menu_bar_append;
    menus.ui_menu_bar_insert = fake_menu_bar_insert;
    menus.ui_menu_bar_remove = fake_menu_bar_remove;
    menus.ui_menu_bar_replace = fake_menu_bar_replace;
    menus.ui_menu_append_submenu = fake_append_submenu;
    menus.ui_menu_insert_submenu = fake_insert_submenu;
    menus.ui_menu_get_item_details = fake_item_details;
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

    if (client.get_menu_bar(kua::editor_frame_handle{}) || g_menu_bar_get_calls != 0)
        return fail_check(71);
    g_menu_bar_token = 0;
    if (client.get_menu_bar(kua::editor_frame_handle(7)) || g_menu_bar_get_calls != 1 || g_last_frame != 7)
        return fail_check(72);
    constexpr std::uint64_t menu_bar_value = UINT64_C(0x8877665544332211);
    g_menu_bar_token = menu_bar_value;
    const auto menu_bar = client.get_menu_bar(kua::editor_frame_handle(7));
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
    if (client.menu_bar_menu_at(*menu_bar, 1) || g_last_menu_bar != menu_bar_value || g_last_menu_bar_index != 1 ||
        g_menu_bar_get_menu_calls != 1)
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


    // Menu-bar attachment operations preserve tri-state results and ownership handles.
    if (client.append_menu(kua::menu_bar_handle{}, *menu, "File") != menu_operation_result::error ||
        client.append_menu(*menu_bar, menu_handle{}, "File") != menu_operation_result::error ||
        client.append_menu(*menu_bar, *menu, nullptr) != menu_operation_result::error || g_menu_bar_append_calls != 0)
        return fail_check(91);
    g_menu_bar_append_result = 1;
    if (client.append_menu(*menu_bar, *menu, "File") != menu_operation_result::applied ||
        g_last_menu_bar != menu_bar_value || g_last_menu != menu_value || std::strcmp(g_last_menu_bar_title, "File") != 0)
        return fail_check(92);
    g_menu_bar_append_result = 0;
    if (client.append_menu(*menu_bar, *menu, "File") != menu_operation_result::not_applied)
        return fail_check(93);
    g_menu_bar_append_result = -1;
    if (client.append_menu(*menu_bar, *menu, "File") != menu_operation_result::error || g_menu_bar_append_calls != 3)
        return fail_check(94);

    if (client.insert_menu(kua::menu_bar_handle{}, 0, *menu, "Tools") != menu_operation_result::error ||
        client.insert_menu(*menu_bar, 0, menu_handle{}, "Tools") != menu_operation_result::error ||
        client.insert_menu(*menu_bar, 0, *menu, nullptr) != menu_operation_result::error || g_menu_bar_insert_calls != 0)
        return fail_check(95);
    g_menu_bar_insert_result = 1;
    if (client.insert_menu(*menu_bar, 2, *menu, "Tools") != menu_operation_result::applied ||
        g_last_menu_bar != menu_bar_value || g_last_menu_bar_index != 2 || g_last_menu != menu_value)
        return fail_check(96);
    g_menu_bar_insert_result = 0;
    if (client.insert_menu(*menu_bar, 2, *menu, "Tools") != menu_operation_result::not_applied)
        return fail_check(97);
    g_menu_bar_insert_result = -1;
    if (client.insert_menu(*menu_bar, 2, *menu, "Tools") != menu_operation_result::error ||
        g_menu_bar_insert_calls != 3)
        return fail_check(98);

    if (client.remove_menu_at(kua::menu_bar_handle{}, 0) != menu_operation_result::error ||
        g_menu_bar_remove_calls != 0)
        return fail_check(99);
    g_menu_bar_remove_result = 1;
    if (client.remove_menu_at(*menu_bar, 1) != menu_operation_result::applied || g_last_menu_bar != menu_bar_value ||
        g_last_menu_bar_index != 1)
        return fail_check(100);
    g_menu_bar_remove_result = 0;
    if (client.remove_menu_at(*menu_bar, 1) != menu_operation_result::not_applied)
        return fail_check(101);
    g_menu_bar_remove_result = -1;
    if (client.remove_menu_at(*menu_bar, 1) != menu_operation_result::error || g_menu_bar_remove_calls != 3)
        return fail_check(102);

    menu_handle displaced_menu(99);
    if (client.replace_menu(kua::menu_bar_handle{}, 0, *menu, "Replaced", &displaced_menu) !=
            menu_operation_result::error ||
        client.replace_menu(*menu_bar, 0, menu_handle{}, "Replaced", &displaced_menu) != menu_operation_result::error ||
        client.replace_menu(*menu_bar, 0, *menu, nullptr, &displaced_menu) != menu_operation_result::error ||
        client.replace_menu(*menu_bar, 0, *menu, "Replaced", nullptr) != menu_operation_result::error ||
        g_menu_bar_replace_calls != 0)
        return fail_check(103);
    g_menu_bar_replace_result = 1;
    if (client.replace_menu(*menu_bar, 3, *menu, "Replaced", &displaced_menu) != menu_operation_result::applied ||
        displaced_menu.value() != g_replaced_menu_token || g_last_menu_bar != menu_bar_value ||
        g_last_menu_bar_index != 3 || g_last_menu != menu_value)
        return fail_check(104);
    const auto previous_displaced = displaced_menu.value();
    g_menu_bar_replace_result = 0;
    if (client.replace_menu(*menu_bar, 3, *menu, "Replaced", &displaced_menu) != menu_operation_result::not_applied ||
        displaced_menu.value() != previous_displaced)
        return fail_check(105);
    g_menu_bar_replace_result = -1;
    if (client.replace_menu(*menu_bar, 3, *menu, "Replaced", &displaced_menu) != menu_operation_result::error ||
        displaced_menu.value() != previous_displaced || g_menu_bar_replace_calls != 3)
        return fail_check(106);

    // Submenu attachment transfers ownership only on success and keeps editor-scoped handles.
    const menu_handle submenu(UINT64_C(0x9988776655443322));
    if (client.append_submenu(menu_handle{}, submenu, 80, "Sub", nullptr) != menu_operation_result::error ||
        client.append_submenu(*menu, menu_handle{}, 80, "Sub", nullptr) != menu_operation_result::error ||
        client.append_submenu(*menu, *menu, 80, "Sub", nullptr) != menu_operation_result::error ||
        client.append_submenu(*menu, submenu, 80, nullptr, nullptr) != menu_operation_result::error ||
        g_append_submenu_calls != 0)
        return fail_check(107);
    g_append_submenu_result = 1;
    if (client.append_submenu(*menu, submenu, 80, "Sub", "Help") != menu_operation_result::applied ||
        g_last_menu != menu_value || g_last_submenu != submenu.value() || g_last_command_id != 80 ||
        std::strcmp(g_last_label, "Sub") != 0 || std::strcmp(g_last_help, "Help") != 0)
        return fail_check(108);
    g_append_submenu_result = 0;
    if (client.append_submenu(*menu, submenu, 80, "Sub") != menu_operation_result::not_applied)
        return fail_check(109);
    g_append_submenu_result = -1;
    if (client.append_submenu(*menu, submenu, 80, "Sub") != menu_operation_result::error ||
        g_append_submenu_calls != 3)
        return fail_check(110);

    if (client.insert_submenu(menu_handle{}, 0, submenu, 81, "Sub", nullptr) != menu_operation_result::error ||
        client.insert_submenu(*menu, 0, menu_handle{}, 81, "Sub", nullptr) != menu_operation_result::error ||
        client.insert_submenu(*menu, 0, *menu, 81, "Sub", nullptr) != menu_operation_result::error ||
        client.insert_submenu(*menu, 0, submenu, 81, nullptr, nullptr) != menu_operation_result::error ||
        g_insert_submenu_calls != 0)
        return fail_check(111);
    g_insert_submenu_result = 1;
    if (client.insert_submenu(*menu, 4, submenu, 81, "Sub", "Help") != menu_operation_result::applied ||
        g_last_menu != menu_value || g_last_item_index != 4 || g_last_submenu != submenu.value() ||
        g_last_command_id != 81)
        return fail_check(112);
    g_insert_submenu_result = 0;
    if (client.insert_submenu(*menu, 4, submenu, 81, "Sub") != menu_operation_result::not_applied)
        return fail_check(113);
    g_insert_submenu_result = -1;
    if (client.insert_submenu(*menu, 4, submenu, 81, "Sub") != menu_operation_result::error ||
        g_insert_submenu_calls != 3)
        return fail_check(114);

    // Item snapshots expose borrowed views into the buffers supplied by the caller.
    char details_label[32]{};
    char details_help[32]{};
    if (client.item_details(menu_handle{}, 0, details_label, sizeof(details_label), details_help,
                            sizeof(details_help)) ||
        client.item_details(*menu, 0, nullptr, sizeof(details_label), details_help, sizeof(details_help)) ||
        client.item_details(*menu, 0, details_label, 0, details_help, sizeof(details_help)) ||
        client.item_details(*menu, 0, details_label, sizeof(details_label), nullptr, sizeof(details_help)) ||
        client.item_details(*menu, 0, details_label, sizeof(details_label), details_help, 0) ||
        g_item_details_calls != 0)
        return fail_check(115);
    const auto item_snapshot =
        client.item_details(*menu, 5, details_label, sizeof(details_label), details_help, sizeof(details_help));
    if (!item_snapshot || item_snapshot->command_id != 74 ||
        item_snapshot->kind != kua::menu_item_details_kind::radio || !item_snapshot->enabled ||
        item_snapshot->checked || !item_snapshot->has_submenu || item_snapshot->label != "Open document" ||
        item_snapshot->help != "Open the project" || g_last_menu != menu_value || g_last_item_index != 5 ||
        g_item_details_label_buffer != details_label || g_item_details_label_capacity != sizeof(details_label) ||
        g_item_details_help_buffer != details_help || g_item_details_help_capacity != sizeof(details_help))
        return fail_check(116);
    g_item_details_kind = KUA_UI_MENU_SEPARATOR;
    const auto separator_snapshot =
        client.item_details(*menu, 6, details_label, sizeof(details_label), details_help, sizeof(details_help));
    if (!separator_snapshot || separator_snapshot->kind != kua::menu_item_details_kind::separator)
        return fail_check(117);
    g_item_details_result = -1;
    if (client.item_details(*menu, 7, details_label, sizeof(details_label), details_help, sizeof(details_help)) ||
        g_item_details_calls != 3)
        return fail_check(118);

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
        wrong_version.delete_item(*menu, 44) != menu_operation_result::error ||
        wrong_version.append_menu(*menu_bar, *menu, "File") != menu_operation_result::error ||
        wrong_version.insert_menu(*menu_bar, 0, *menu, "File") != menu_operation_result::error ||
        wrong_version.remove_menu_at(*menu_bar, 0) != menu_operation_result::error ||
        wrong_version.replace_menu(*menu_bar, 0, *menu, "File", &displaced_menu) != menu_operation_result::error ||
        wrong_version.append_submenu(*menu, submenu, 1, "Sub") != menu_operation_result::error ||
        wrong_version.insert_submenu(*menu, 0, submenu, 1, "Sub") != menu_operation_result::error ||
        wrong_version.item_details(*menu, 0, details_label, sizeof(details_label), details_help,
                                   sizeof(details_help)))
        return fail_check(70);

    return 0;
}

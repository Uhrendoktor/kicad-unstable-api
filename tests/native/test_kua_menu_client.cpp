#include <kicad_unstable_api/menu_client.hpp>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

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

std::uint64_t g_last_menu_bar{};
std::uint32_t g_last_menu_index{};
std::uint32_t g_menu_bar_get_calls{};
std::uint32_t g_menu_bar_count_calls{};
std::uint32_t g_menu_bar_menu_calls{};
std::uint32_t g_menu_bar_label_calls{};
std::uint32_t g_menu_item_count_calls{};
std::uint32_t g_menu_item_label_calls{};
std::uint32_t g_menu_item_enabled_calls{};
std::uint32_t g_menu_item_checked_calls{};

std::uint64_t fake_menu_bar_get(std::uint64_t frame)
{
    ++g_menu_bar_get_calls;
    g_last_frame = frame;
    if (frame == 7)
        return UINT64_C(8101);
    if (frame == 8)
        return UINT64_C(8202);
    return 0;
}

std::int32_t fake_menu_bar_get_count(std::uint64_t menu_bar)
{
    ++g_menu_bar_count_calls;
    g_last_menu_bar = menu_bar;
    if (menu_bar == UINT64_C(8101))
        return 2;
    if (menu_bar == UINT64_C(8202))
        return 0;
    return -1;
}

std::uint64_t fake_menu_bar_get_menu(std::uint64_t menu_bar, std::uint32_t index)
{
    ++g_menu_bar_menu_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_index = index;
    if (menu_bar == UINT64_C(8101) && index == 0)
        return UINT64_C(8110);
    if (menu_bar == UINT64_C(8101) && index == 1)
        return UINT64_C(8120);
    return 0;
}

std::int32_t fake_copy_menu_text(const char* value, char* buffer, std::uint32_t capacity)
{
    if (!value || !buffer || capacity == 0)
        return -1;

    const auto length = std::strlen(value);
    const auto copied = std::min(length, static_cast<std::size_t>(capacity - 1));
    std::copy_n(value, copied, buffer);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_menu_bar_get_label(std::uint64_t menu_bar, std::uint32_t index, char* buffer,
                                     std::uint32_t capacity)
{
    ++g_menu_bar_label_calls;
    g_last_menu_bar = menu_bar;
    g_last_menu_index = index;
    if (menu_bar != UINT64_C(8101))
        return -1;
    if (index == 0)
        return fake_copy_menu_text("File", buffer, capacity);
    if (index == 1)
        return fake_copy_menu_text("Edit", buffer, capacity);
    return -1;
}

std::int32_t fake_menu_get_item_count(std::uint64_t menu)
{
    ++g_menu_item_count_calls;
    g_last_menu = menu;
    if (menu == UINT64_C(8110))
        return 3;
    if (menu == UINT64_C(8120))
        return 0;
    return -1;
}

std::int32_t fake_menu_get_label(std::uint64_t menu, std::int32_t command_id, char* buffer,
                                 std::uint32_t capacity)
{
    ++g_menu_item_label_calls;
    g_last_menu = menu;
    g_last_command_id = command_id;
    if (menu != UINT64_C(8110))
        return -1;
    if (command_id == 42)
        return fake_copy_menu_text("Open", buffer, capacity);
    if (command_id == 43)
        return fake_copy_menu_text("Save", buffer, capacity);
    return -1;
}

std::int32_t fake_menu_is_enabled(std::uint64_t menu, std::int32_t command_id)
{
    ++g_menu_item_enabled_calls;
    g_last_menu = menu;
    g_last_command_id = command_id;
    if (menu != UINT64_C(8110))
        return -1;
    if (command_id == 42)
        return 1;
    if (command_id == 43)
        return 0;
    return -1;
}

std::int32_t fake_menu_is_checked(std::uint64_t menu, std::int32_t command_id)
{
    ++g_menu_item_checked_calls;
    g_last_menu = menu;
    g_last_command_id = command_id;
    if (menu != UINT64_C(8110))
        return -1;
    if (command_id == 42)
        return 0;
    if (command_id == 43)
        return 1;
    return -1;
}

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

void fake_callback(void* user_data) { g_last_user_data = user_data; }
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
        return 1;
    if (null_client.append_item(menu_handle(1), 10, "Item", nullptr, menu_item_kind::normal) !=
            menu_operation_result::error ||
        null_client.unbind(kua::menu_binding_token(1)) != menu_operation_result::error)
        return 2;

    if (null_client.get_menu_bar(kua::editor_frame_handle(1)).has_value() ||
        null_client.menu_bar_count(kua::menu_bar_handle(1)).has_value() ||
        null_client.menu_bar_menu_at(kua::menu_bar_handle(1), 0).has_value() ||
        null_client.item_count(menu_handle(1)).has_value() ||
        null_client.item_enabled(menu_handle(1), 42).has_value() ||
        null_client.item_checked(menu_handle(1), 42).has_value())
        return 27;

    char unavailable_text[8]{};
    if (null_client.copy_menu_bar_title(kua::menu_bar_handle(1), 0, unavailable_text,
                                        static_cast<std::uint32_t>(sizeof(unavailable_text))) !=
            menu_operation_result::error ||
        null_client.get_item_label(menu_handle(1), 42, unavailable_text,
                                   static_cast<std::uint32_t>(sizeof(unavailable_text))) !=
            menu_operation_result::error)
        return 28;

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

    if (client.get_menu_bar(kua::editor_frame_handle(7)).has_value() ||
        client.menu_bar_count(kua::menu_bar_handle(8101)).has_value() ||
        client.item_count(menu_handle(8110)).has_value())
        return 29;

    menus.ui_menu_create = fake_create;
    menus.ui_menu_append = fake_append;
    menus.ui_menu_bind = fake_bind;
    menus.ui_menu_unbind = fake_unbind;
    menus.ui_menu_popup = fake_popup;
    menus.ui_menu_destroy = fake_destroy;
    menus.ui_menu_bar_get = &fake_menu_bar_get;
    menus.ui_menu_bar_get_menu_count = &fake_menu_bar_get_count;
    menus.ui_menu_bar_get_menu = &fake_menu_bar_get_menu;
    menus.ui_menu_bar_get_label = &fake_menu_bar_get_label;
    menus.ui_menu_get_item_count = &fake_menu_get_item_count;
    menus.ui_menu_get_label = &fake_menu_get_label;
    menus.ui_menu_is_enabled = &fake_menu_is_enabled;
    menus.ui_menu_is_checked = &fake_menu_is_checked;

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

    // Read-only menu-bar and menu snapshots preserve empty counts, copied text,
    // and false-versus-error state without creating or owning native menus.
    const auto missing_bar = client.get_menu_bar(kua::editor_frame_handle{});
    if (missing_bar.has_value() || g_menu_bar_get_calls != 0)
        return 30;

    const auto bar = client.get_menu_bar(kua::editor_frame_handle(7));
    if (!bar || bar->value() != UINT64_C(8101) || g_menu_bar_get_calls != 1 || g_last_frame != 7)
        return 31;

    if (client.menu_bar_count(kua::menu_bar_handle{}).has_value() || g_menu_bar_count_calls != 0)
        return 32;
    const auto bar_count = client.menu_bar_count(*bar);
    if (!bar_count || *bar_count != 2 || g_last_menu_bar != UINT64_C(8101))
        return 33;
    const auto empty_bar = client.get_menu_bar(kua::editor_frame_handle(8));
    if (!empty_bar || empty_bar->value() != UINT64_C(8202))
        return 34;
    const auto empty_bar_count = client.menu_bar_count(*empty_bar);
    if (!empty_bar_count || *empty_bar_count != 0)
        return 35;
    if (client.menu_bar_count(kua::menu_bar_handle(UINT64_C(8999))).has_value())
        return 36;

    if (client.menu_bar_menu_at(kua::menu_bar_handle{}, 0).has_value() || g_menu_bar_menu_calls != 0)
        return 37;
    const auto file_menu = client.menu_bar_menu_at(*bar, 0);
    const auto edit_menu = client.menu_bar_menu_at(*bar, 1);
    const auto missing_menu = client.menu_bar_menu_at(*bar, 99);
    if (!file_menu || file_menu->value() != UINT64_C(8110) ||
        !edit_menu || edit_menu->value() != UINT64_C(8120) ||
        missing_menu.has_value() || g_last_menu_index != 99)
        return 38;
    if (client.menu_bar_menu_at(*empty_bar, 0).has_value())
        return 39;

    char title[16]{};
    if (client.copy_menu_bar_title(kua::menu_bar_handle{}, 0, title,
                                   static_cast<std::uint32_t>(sizeof(title))) != menu_operation_result::error ||
        g_menu_bar_label_calls != 0)
        return 40;
    if (client.copy_menu_bar_title(*bar, 0, nullptr, static_cast<std::uint32_t>(sizeof(title))) !=
            menu_operation_result::error ||
        client.copy_menu_bar_title(*bar, 0, title, 0) != menu_operation_result::error ||
        g_menu_bar_label_calls != 0)
        return 41;
    if (client.copy_menu_bar_title(*bar, 0, title, static_cast<std::uint32_t>(sizeof(title))) !=
            menu_operation_result::applied ||
        std::string(title) != "File")
        return 42;
    char short_title[3]{};
    if (client.copy_menu_bar_title(*bar, 1, short_title, static_cast<std::uint32_t>(sizeof(short_title))) !=
            menu_operation_result::applied ||
        std::string(short_title) != "Ed")
        return 43;
    if (client.copy_menu_bar_title(*bar, 99, title, static_cast<std::uint32_t>(sizeof(title))) !=
        menu_operation_result::error)
        return 44;

    if (client.item_count(menu_handle{}).has_value() || g_menu_item_count_calls != 0)
        return 45;
    const auto file_item_count = client.item_count(*file_menu);
    const auto edit_item_count = client.item_count(*edit_menu);
    if (!file_item_count || *file_item_count != 3 || !edit_item_count || *edit_item_count != 0 ||
        client.item_count(menu_handle(UINT64_C(8999))).has_value())
        return 46;

    char item_label[16]{};
    if (client.get_item_label(menu_handle{}, 42, item_label, static_cast<std::uint32_t>(sizeof(item_label))) !=
            menu_operation_result::error ||
        g_menu_item_label_calls != 0)
        return 47;
    if (client.get_item_label(*file_menu, 42, item_label, static_cast<std::uint32_t>(sizeof(item_label))) !=
            menu_operation_result::applied ||
        std::string(item_label) != "Open")
        return 48;
    char short_item_label[3]{};
    if (client.get_item_label(*file_menu, 43, short_item_label,
                              static_cast<std::uint32_t>(sizeof(short_item_label))) != menu_operation_result::applied ||
        std::string(short_item_label) != "Sa")
        return 49;
    if (client.get_item_label(*file_menu, 99, item_label, static_cast<std::uint32_t>(sizeof(item_label))) !=
        menu_operation_result::error)
        return 50;

    if (client.item_enabled(menu_handle{}, 42).has_value() ||
        client.item_checked(menu_handle{}, 42).has_value())
        return 51;
    const auto open_enabled = client.item_enabled(*file_menu, 42);
    const auto save_disabled = client.item_enabled(*file_menu, 43);
    const auto open_unchecked = client.item_checked(*file_menu, 42);
    const auto save_checked = client.item_checked(*file_menu, 43);
    if (!open_enabled || !*open_enabled || !save_disabled || *save_disabled ||
        !open_unchecked || *open_unchecked || !save_checked || !*save_checked ||
        client.item_enabled(*file_menu, 99).has_value() ||
        client.item_checked(*file_menu, 99).has_value())
        return 52;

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
    if (client.popup(window_handle(7), *menu, -1, -1) != menu_operation_result::applied || g_last_window != 7 ||
        g_last_menu != menu_value || g_last_x != -1 || g_last_y != -1)
        return 20;
    g_popup_result = 0;
    if (client.popup(window_handle(7), *menu, 10, 20) != menu_operation_result::not_applied || g_last_x != 10 ||
        g_last_y != 20)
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
    if (wrong_version.available() || wrong_version.create(window_handle(7)).has_value() ||
        wrong_version.get_menu_bar(kua::editor_frame_handle(7)).has_value() ||
        wrong_version.menu_bar_count(kua::menu_bar_handle(UINT64_C(8101))).has_value() ||
        wrong_version.unbind(*binding) != menu_operation_result::error)
        return 26;

    return 0;
}

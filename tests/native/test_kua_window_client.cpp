#include <kicad_unstable_api/window_client.hpp>

#include <cstdint>
#include <cstring>

namespace
{
std::uint64_t g_created_handle{};
std::uint64_t g_last_parent{};
std::uint32_t g_last_kind{};
std::int32_t g_last_id{};
std::int32_t g_last_style{};
std::int32_t g_last_show{};
std::uint64_t g_last_window{};
const char* g_last_text{};
std::int32_t g_show_result{1};
std::int32_t g_destroy_result{1};
std::int32_t g_text_result{1};
std::uint32_t g_create_calls{};
std::uint32_t g_show_calls{};
std::uint32_t g_destroy_calls{};
std::uint32_t g_text_calls{};

std::uint64_t fake_create(std::uint64_t parent, std::uint32_t kind, std::int32_t id, const char* text,
                          std::int32_t style)
{
    ++g_create_calls;
    g_last_parent = parent;
    g_last_kind = kind;
    g_last_id = id;
    g_last_text = text;
    g_last_style = style;
    return g_created_handle;
}

std::int32_t fake_show(std::uint64_t window, std::int32_t show)
{
    ++g_show_calls;
    g_last_window = window;
    g_last_show = show;
    return g_show_result;
}

std::int32_t fake_destroy(std::uint64_t window)
{
    ++g_destroy_calls;
    g_last_window = window;
    return g_destroy_result;
}

std::int32_t fake_set_text(std::uint64_t window, const char* text)
{
    ++g_text_calls;
    g_last_window = window;
    g_last_text = text;
    return g_text_result;
}

std::int32_t g_text_control_set_result{1};
std::int32_t g_text_control_get_result{1};
std::int32_t g_check_box_set_result{1};
std::int32_t g_check_box_get_result{1};
std::uint32_t g_text_control_set_calls{};
std::uint32_t g_text_control_get_calls{};
std::uint32_t g_check_box_set_calls{};
std::uint32_t g_check_box_get_calls{};
const char* g_text_control_input{};
char* g_text_control_output{};
std::uint32_t g_text_control_capacity{};
std::int32_t g_check_box_value{};

std::int32_t fake_text_control_set(std::uint64_t text_ctrl, const char* value)
{
    ++g_text_control_set_calls;
    g_last_window = text_ctrl;
    g_text_control_input = value;
    return g_text_control_set_result;
}

std::int32_t fake_text_control_get(std::uint64_t text_ctrl, char* buffer, std::uint32_t capacity)
{
    ++g_text_control_get_calls;
    g_last_window = text_ctrl;
    g_text_control_output = buffer;
    g_text_control_capacity = capacity;
    if (g_text_control_get_result != 1)
        return g_text_control_get_result;
    if (!buffer || capacity == 0)
        return -1;

    constexpr char value[] = "native text";
    const std::uint32_t length = static_cast<std::uint32_t>(sizeof(value) - 1);
    const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
    std::memcpy(buffer, value, copied);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_check_box_set(std::uint64_t check_box, std::int32_t checked)
{
    ++g_check_box_set_calls;
    g_last_window = check_box;
    g_check_box_value = checked;
    return g_check_box_set_result;
}

std::int32_t fake_check_box_get(std::uint64_t check_box)
{
    ++g_check_box_get_calls;
    g_last_window = check_box;
    return g_check_box_get_result;
}

std::int32_t g_choice_append_result{1};
std::int32_t g_choice_clear_result{1};
std::int32_t g_choice_count_result{3};
std::int32_t g_choice_set_selection_result{1};
std::int32_t g_choice_selection_result{1};
std::int32_t g_choice_string_result{1};
std::uint32_t g_choice_append_calls{};
std::uint32_t g_choice_clear_calls{};
std::uint32_t g_choice_count_calls{};
std::uint32_t g_choice_set_selection_calls{};
std::uint32_t g_choice_selection_calls{};
std::uint32_t g_choice_string_calls{};
const char* g_choice_item{};
std::int32_t g_choice_last_selection{};
char* g_choice_string_buffer{};
std::uint32_t g_choice_string_capacity{};
const char* g_choice_string_value = "Second item";

std::int32_t fake_choice_append(std::uint64_t choice, const char* item)
{
    ++g_choice_append_calls;
    g_last_window = choice;
    g_choice_item = item;
    return g_choice_append_result;
}

std::int32_t fake_choice_clear(std::uint64_t choice)
{
    ++g_choice_clear_calls;
    g_last_window = choice;
    return g_choice_clear_result;
}

std::int32_t fake_choice_count(std::uint64_t choice)
{
    ++g_choice_count_calls;
    g_last_window = choice;
    return g_choice_count_result;
}

std::int32_t fake_choice_set_selection(std::uint64_t choice, std::int32_t selection)
{
    ++g_choice_set_selection_calls;
    g_last_window = choice;
    g_choice_last_selection = selection;
    return g_choice_set_selection_result;
}

std::int32_t fake_choice_selection(std::uint64_t choice)
{
    ++g_choice_selection_calls;
    g_last_window = choice;
    return g_choice_selection_result;
}

std::int32_t fake_choice_string_selection(std::uint64_t choice, char* buffer, std::uint32_t capacity)
{
    ++g_choice_string_calls;
    g_last_window = choice;
    g_choice_string_buffer = buffer;
    g_choice_string_capacity = capacity;
    if (g_choice_string_result != 1)
        return g_choice_string_result;
    if (!buffer || capacity == 0)
        return -1;

    std::uint32_t length = 0;
    while (g_choice_string_value[length] != '\0')
        ++length;
    const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
    std::memcpy(buffer, g_choice_string_value, copied);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t g_enable_result{1};
std::int32_t g_raise_result{1};
std::int32_t g_focus_result{1};
std::int32_t g_size_result{1};
std::int32_t g_position_result{1};
std::int32_t g_last_enabled{};
std::int32_t g_last_width{};
std::int32_t g_last_height{};
std::int32_t g_last_x{};
std::int32_t g_last_y{};
std::uint32_t g_enable_calls{};
std::uint32_t g_raise_calls{};
std::uint32_t g_focus_calls{};
std::uint32_t g_size_calls{};
std::uint32_t g_position_calls{};

std::int32_t g_get_size_result{1};
std::int32_t g_get_position_result{1};
std::uint32_t g_get_size_calls{};
std::uint32_t g_get_position_calls{};

std::int32_t fake_enable(std::uint64_t window, std::int32_t enabled)
{
    ++g_enable_calls;
    g_last_window = window;
    g_last_enabled = enabled;
    return g_enable_result;
}

std::int32_t fake_raise(std::uint64_t window)
{
    ++g_raise_calls;
    g_last_window = window;
    return g_raise_result;
}

std::int32_t fake_focus(std::uint64_t window)
{
    ++g_focus_calls;
    g_last_window = window;
    return g_focus_result;
}

std::int32_t fake_set_size(std::uint64_t window, std::int32_t width, std::int32_t height)
{
    ++g_size_calls;
    g_last_window = window;
    g_last_width = width;
    g_last_height = height;
    return g_size_result;
}

std::int32_t fake_set_position(std::uint64_t window, std::int32_t x, std::int32_t y)
{
    ++g_position_calls;
    g_last_window = window;
    g_last_x = x;
    g_last_y = y;
    return g_position_result;
}

std::int32_t fake_get_size(std::uint64_t window, std::int32_t* width, std::int32_t* height)
{
    ++g_get_size_calls;
    g_last_window = window;
    if (g_get_size_result != 1)
        return g_get_size_result;
    if (!width || !height || width == height)
        return -1;

    *width = 640;
    *height = 480;
    return 1;
}

std::int32_t fake_get_position(std::uint64_t window, std::int32_t* x, std::int32_t* y)
{
    ++g_get_position_calls;
    g_last_window = window;
    if (g_get_position_result != 1)
        return g_get_position_result;
    if (!x || !y || x == y)
        return -1;

    *x = 17;
    *y = 29;
    return 1;
}
} // namespace

int main()
{
    using kua::window_client;
    using kua::window_handle;
    using kua::window_operation_result;

    window_client null_client(nullptr);
    if (null_client.available() || null_client.create(window_handle(1), 2, -1, "child", 0).has_value())
        return 1;
    if (null_client.show(window_handle(1), true) != window_operation_result::error ||
        null_client.destroy(window_handle(1)) != window_operation_result::error)
        return 2;

    KUA_HostApi host{};
    KUA_WindowsApi windows{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.windows = &windows;
    window_client client(&host);
    if (!client.available())
        return 3;

    // An empty capability table is harmless: absent functions map to failure without a call.
    if (client.create(window_handle(1), 2, -1, "child", 0).has_value() ||
        client.show(window_handle(1), true) != window_operation_result::error)
        return 4;

    windows.ui_window_create = fake_create;
    windows.ui_window_show = fake_show;
    windows.ui_window_destroy = fake_destroy;
    windows.ui_window_set_text = fake_set_text;

    if (client.create(window_handle{}, 2, -1, "child", 0).has_value() || g_create_calls != 0)
        return 5;

    g_created_handle = 0;
    if (client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, nullptr, 0).has_value() || g_create_calls != 1)
        return 6;

    constexpr std::uint64_t created_token = UINT64_C(0x1020304050607080);
    g_created_handle = created_token;
    const char* construction_text = "plugin child";
    const auto child = client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, construction_text, 23);
    if (!child || child->value() != created_token || g_create_calls != 2 || g_last_parent != 7 ||
        g_last_kind != KUA_UI_WINDOW_PANEL || g_last_id != -1 || g_last_style != 23 || g_last_text != construction_text)
        return 7;


    // Missing getter callbacks fail locally without changing caller-owned output storage.
    std::int32_t initial_width = 101;
    std::int32_t initial_height = 202;
    std::int32_t initial_x = 303;
    std::int32_t initial_y = 404;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error ||
        initial_width != 101 || initial_height != 202 || initial_x != 303 || initial_y != 404 ||
        g_get_size_calls != 0 || g_get_position_calls != 0)
        return 101;

    windows.ui_window_get_size = fake_get_size;
    windows.ui_window_get_position = fake_get_position;

    if (client.show(*child, true) != window_operation_result::applied || g_last_window != created_token ||
        g_last_show != 1)
        return 8;
    g_show_result = 0;
    if (client.show(*child, false) != window_operation_result::not_applied || g_last_show != 0)
        return 9;
    g_show_result = -1;
    if (client.show(*child, true) != window_operation_result::error)
        return 10;
    if (client.show(window_handle{}, true) != window_operation_result::error || g_show_calls != 3)
        return 11;

    g_destroy_result = 1;
    if (client.destroy(*child) != window_operation_result::applied || g_last_window != created_token)
        return 12;
    g_destroy_result = 0;
    if (client.destroy(*child) != window_operation_result::not_applied)
        return 13;
    g_destroy_result = -1;
    if (client.destroy(*child) != window_operation_result::error)
        return 14;
    if (client.destroy(window_handle{}) != window_operation_result::error || g_destroy_calls != 3)
        return 15;

    const char* label = "renamed";
    g_text_result = 1;
    if (client.set_text(*child, label) != window_operation_result::applied || g_last_text != label ||
        g_last_window != created_token)
        return 16;
    g_text_result = -1;
    if (client.set_text(*child, label) != window_operation_result::error)
        return 17;
    if (client.set_text(*child, nullptr) != window_operation_result::error || g_text_calls != 2)
        return 18;

    // The simple window controls preserve the C ABI's 1/-1 status and forward arguments unchanged.
    if (client.enable(*child, true) != window_operation_result::error ||
        client.raise(*child) != window_operation_result::error ||
        client.set_focus(*child) != window_operation_result::error ||
        client.set_size(*child, 400, 240) != window_operation_result::error ||
        client.set_position(*child, 17, 29) != window_operation_result::error)
        return 19;

    windows.ui_window_enable = fake_enable;
    windows.ui_window_raise = fake_raise;
    windows.ui_window_set_focus = fake_focus;
    windows.ui_window_set_size = fake_set_size;
    windows.ui_window_set_position = fake_set_position;

    if (client.enable(window_handle{}, true) != window_operation_result::error ||
        client.raise(window_handle{}) != window_operation_result::error ||
        client.set_focus(window_handle{}) != window_operation_result::error ||
        client.set_size(window_handle{}, 400, 240) != window_operation_result::error ||
        client.set_position(window_handle{}, 17, 29) != window_operation_result::error || g_enable_calls != 0 ||
        g_raise_calls != 0 || g_focus_calls != 0 || g_size_calls != 0 || g_position_calls != 0)
        return 20;

    if (client.enable(*child, true) != window_operation_result::applied || g_last_window != created_token ||
        g_last_enabled != 1)
        return 21;
    if (client.enable(*child, false) != window_operation_result::applied || g_last_enabled != 0 || g_enable_calls != 2)
        return 22;
    g_enable_result = 0;
    if (client.enable(*child, true) != window_operation_result::error)
        return 23;
    g_enable_result = -1;
    if (client.enable(*child, true) != window_operation_result::error || g_enable_calls != 4)
        return 24;

    if (client.raise(*child) != window_operation_result::applied || g_last_window != created_token)
        return 25;
    g_raise_result = -1;
    if (client.raise(*child) != window_operation_result::error || g_raise_calls != 2)
        return 26;

    if (client.set_focus(*child) != window_operation_result::applied || g_last_window != created_token)
        return 27;
    g_focus_result = -1;
    if (client.set_focus(*child) != window_operation_result::error || g_focus_calls != 2)
        return 28;

    if (client.set_size(*child, 400, 240) != window_operation_result::applied || g_last_window != created_token ||
        g_last_width != 400 || g_last_height != 240)
        return 29;
    g_size_result = -1;
    if (client.set_size(*child, 1, 2) != window_operation_result::error || g_size_calls != 2)
        return 30;

    if (client.set_position(*child, 17, 29) != window_operation_result::applied || g_last_window != created_token ||
        g_last_x != 17 || g_last_y != 29)
        return 31;
    g_position_result = -1;
    if (client.set_position(*child, -9, 8) != window_operation_result::error || g_position_calls != 2)
        return 32;

    if (client.get_size(window_handle{}, &initial_width, &initial_height) != window_operation_result::error ||
        client.get_size(*child, nullptr, &initial_height) != window_operation_result::error ||
        client.get_size(*child, &initial_width, nullptr) != window_operation_result::error ||
        client.get_position(window_handle{}, &initial_x, &initial_y) != window_operation_result::error ||
        client.get_position(*child, nullptr, &initial_y) != window_operation_result::error ||
        client.get_position(*child, &initial_x, nullptr) != window_operation_result::error ||
        g_get_size_calls != 0 || g_get_position_calls != 0)
        return 102;

    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::applied ||
        initial_width != 640 || initial_height != 480 || g_last_window != created_token || g_get_size_calls != 1)
        return 103;
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::applied ||
        initial_x != 17 || initial_y != 29 || g_last_window != created_token || g_get_position_calls != 1)
        return 104;

    initial_width = 505;
    initial_height = 606;
    g_get_size_result = -1;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        initial_width != 505 || initial_height != 606)
        return 105;
    g_get_size_result = 0;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        initial_width != 505 || initial_height != 606 || g_get_size_calls != 3)
        return 106;
    g_get_size_result = 1;
    std::int32_t aliased_size = 707;
    if (client.get_size(*child, &aliased_size, &aliased_size) != window_operation_result::error ||
        aliased_size != 707 || g_get_size_calls != 4)
        return 107;

    initial_x = 808;
    initial_y = 909;
    g_get_position_result = -1;
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error ||
        initial_x != 808 || initial_y != 909)
        return 108;
    g_get_position_result = 0;
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error ||
        initial_x != 808 || initial_y != 909 || g_get_position_calls != 3)
        return 109;
    g_get_position_result = 1;
    std::int32_t aliased_position = 1001;
    if (client.get_position(*child, &aliased_position, &aliased_position) != window_operation_result::error ||
        aliased_position != 1001 || g_get_position_calls != 4)
        return 110;

    // Text controls and checkboxes preserve their operation-specific C ABI results.
    char initial_control_buffer[32]{};
    if (client.set_text_control_value(*child, "title") != window_operation_result::error ||
        client.get_text_control_value(*child, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        client.set_check_box_value(*child, true) != window_operation_result::error ||
        client.check_box_value(*child).has_value() || g_text_control_set_calls != 0 || g_text_control_get_calls != 0 ||
        g_check_box_set_calls != 0 || g_check_box_get_calls != 0)
        return 34;

    windows.ui_text_ctrl_set_value = fake_text_control_set;
    windows.ui_text_ctrl_get_value = fake_text_control_get;
    windows.ui_check_box_set_value = fake_check_box_set;
    windows.ui_check_box_get_value = fake_check_box_get;

    if (client.set_text_control_value(window_handle{}, "title") != window_operation_result::error ||
        client.get_text_control_value(window_handle{}, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        client.set_check_box_value(window_handle{}, true) != window_operation_result::error ||
        client.check_box_value(window_handle{}).has_value() || g_text_control_set_calls != 0 ||
        g_text_control_get_calls != 0 || g_check_box_set_calls != 0 || g_check_box_get_calls != 0)
        return 35;

    const char* control_input = "editor field";
    if (client.set_text_control_value(*child, control_input) != window_operation_result::applied ||
        g_last_window != created_token || g_text_control_input != control_input)
        return 36;
    g_text_control_set_result = 0;
    if (client.set_text_control_value(*child, control_input) != window_operation_result::error)
        return 37;
    g_text_control_set_result = -1;
    if (client.set_text_control_value(*child, control_input) != window_operation_result::error ||
        client.set_text_control_value(*child, nullptr) != window_operation_result::error ||
        g_text_control_set_calls != 3)
        return 38;

    char control_buffer[32]{};
    if (client.get_text_control_value(*child, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::applied ||
        std::strcmp(control_buffer, "native text") != 0 || g_last_window != created_token ||
        g_text_control_output != control_buffer || g_text_control_capacity != sizeof(control_buffer))
        return 39;
    char short_control_buffer[5]{};
    if (client.get_text_control_value(*child, short_control_buffer, sizeof(short_control_buffer)) !=
            window_operation_result::applied ||
        std::strcmp(short_control_buffer, "nati") != 0 || g_text_control_output != short_control_buffer ||
        g_text_control_capacity != sizeof(short_control_buffer))
        return 40;
    const std::uint32_t control_get_calls_before_invalid = g_text_control_get_calls;
    if (client.get_text_control_value(*child, nullptr, sizeof(control_buffer)) != window_operation_result::error ||
        client.get_text_control_value(*child, control_buffer, 0) != window_operation_result::error ||
        client.get_text_control_value(window_handle{}, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        g_text_control_get_calls != control_get_calls_before_invalid)
        return 41;
    g_text_control_get_result = -1;
    if (client.get_text_control_value(*child, control_buffer, sizeof(control_buffer)) != window_operation_result::error)
        return 42;

    if (client.set_check_box_value(*child, true) != window_operation_result::applied ||
        g_last_window != created_token || g_check_box_value != 1)
        return 43;
    if (client.set_check_box_value(*child, false) != window_operation_result::applied || g_check_box_value != 0)
        return 44;
    g_check_box_set_result = -1;
    if (client.set_check_box_value(*child, true) != window_operation_result::error || g_check_box_set_calls != 3)
        return 45;

    g_check_box_get_result = 1;
    if (client.check_box_value(*child) != std::optional<bool>{true} || g_last_window != created_token)
        return 46;
    g_check_box_get_result = 0;
    if (client.check_box_value(*child) != std::optional<bool>{false})
        return 47;
    g_check_box_get_result = -1;
    if (client.check_box_value(*child).has_value())
        return 48;
    g_check_box_get_result = 2;
    if (client.check_box_value(*child).has_value() || g_check_box_get_calls != 4)
        return 49;

    // Choice wrappers preserve strict 1/-1 calls, optional counts and ambiguous raw selection indices.
    if (client.append_choice_item(*child, "One") != window_operation_result::error ||
        client.clear_choice(*child) != window_operation_result::error || client.choice_count(*child).has_value() ||
        client.set_choice_selection(*child, 0) != window_operation_result::error ||
        client.choice_selection(*child) != -1 ||
        client.get_choice_string_selection(*child, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        g_choice_append_calls != 0 || g_choice_clear_calls != 0 || g_choice_count_calls != 0 ||
        g_choice_set_selection_calls != 0 || g_choice_selection_calls != 0 || g_choice_string_calls != 0)
        return 51;

    windows.ui_choice_append = fake_choice_append;
    windows.ui_choice_clear = fake_choice_clear;
    windows.ui_choice_get_count = fake_choice_count;
    windows.ui_choice_set_selection = fake_choice_set_selection;
    windows.ui_choice_get_selection = fake_choice_selection;
    windows.ui_choice_get_string_selection = fake_choice_string_selection;

    if (client.append_choice_item(window_handle{}, "One") != window_operation_result::error ||
        client.clear_choice(window_handle{}) != window_operation_result::error ||
        client.choice_count(window_handle{}).has_value() ||
        client.set_choice_selection(window_handle{}, 0) != window_operation_result::error ||
        client.choice_selection(window_handle{}) != -1 ||
        client.get_choice_string_selection(window_handle{}, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        g_choice_append_calls != 0 || g_choice_clear_calls != 0 || g_choice_count_calls != 0 ||
        g_choice_set_selection_calls != 0 || g_choice_selection_calls != 0 || g_choice_string_calls != 0)
        return 52;

    const char* appended_choice_item = "Board";
    if (client.append_choice_item(*child, appended_choice_item) != window_operation_result::applied ||
        g_last_window != created_token || g_choice_item != appended_choice_item)
        return 53;
    g_choice_append_result = -1;
    if (client.append_choice_item(*child, "Rejected") != window_operation_result::error ||
        client.append_choice_item(*child, nullptr) != window_operation_result::error || g_choice_append_calls != 2)
        return 54;

    if (client.clear_choice(*child) != window_operation_result::applied || g_last_window != created_token)
        return 55;
    g_choice_clear_result = -1;
    if (client.clear_choice(*child) != window_operation_result::error || g_choice_clear_calls != 2)
        return 56;

    if (client.choice_count(*child) != std::optional<std::uint32_t>{3} || g_last_window != created_token)
        return 57;
    g_choice_count_result = 0;
    if (client.choice_count(*child) != std::optional<std::uint32_t>{0})
        return 58;
    g_choice_count_result = -1;
    if (client.choice_count(*child).has_value() || g_choice_count_calls != 3)
        return 59;

    if (client.set_choice_selection(*child, 1) != window_operation_result::applied || g_last_window != created_token ||
        g_choice_last_selection != 1)
        return 60;
    if (client.set_choice_selection(*child, -1) != window_operation_result::applied || g_choice_last_selection != -1)
        return 61;
    g_choice_set_selection_result = -1;
    if (client.set_choice_selection(*child, 99) != window_operation_result::error || g_choice_set_selection_calls != 3)
        return 62;

    g_choice_selection_result = 2;
    if (client.choice_selection(*child) != 2 || g_last_window != created_token)
        return 63;
    g_choice_selection_result = -1;
    if (client.choice_selection(*child) != -1 || g_choice_selection_calls != 2)
        return 64;

    char choice_text[32]{};
    if (client.get_choice_string_selection(*child, choice_text, sizeof(choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(choice_text, "Second item") != 0 || g_last_window != created_token ||
        g_choice_string_buffer != choice_text || g_choice_string_capacity != sizeof(choice_text))
        return 65;
    char short_choice_text[5]{};
    if (client.get_choice_string_selection(*child, short_choice_text, sizeof(short_choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(short_choice_text, "Seco") != 0 || g_choice_string_buffer != short_choice_text ||
        g_choice_string_capacity != sizeof(short_choice_text))
        return 66;
    g_choice_string_value = "";
    if (client.get_choice_string_selection(*child, choice_text, sizeof(choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(choice_text, "") != 0)
        return 67;
    const std::uint32_t choice_string_calls_before_invalid = g_choice_string_calls;
    if (client.get_choice_string_selection(*child, nullptr, sizeof(choice_text)) != window_operation_result::error ||
        client.get_choice_string_selection(*child, choice_text, 0) != window_operation_result::error ||
        g_choice_string_calls != choice_string_calls_before_invalid)
        return 68;
    g_choice_string_result = -1;
    if (client.get_choice_string_selection(*child, choice_text, sizeof(choice_text)) !=
            window_operation_result::error ||
        g_choice_string_calls != choice_string_calls_before_invalid + 1)
        return 69;

    host.abi_version = 0;
    window_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.show(*child, true) != window_operation_result::error ||
        wrong_version.set_text_control_value(*child, "title") != window_operation_result::error ||
        wrong_version.get_text_control_value(*child, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        wrong_version.set_check_box_value(*child, true) != window_operation_result::error ||
        wrong_version.check_box_value(*child).has_value() ||
        wrong_version.append_choice_item(*child, "One") != window_operation_result::error ||
        wrong_version.clear_choice(*child) != window_operation_result::error ||
        wrong_version.choice_count(*child).has_value() ||
        wrong_version.set_choice_selection(*child, 0) != window_operation_result::error ||
        wrong_version.choice_selection(*child) != -1 ||
        wrong_version.get_choice_string_selection(*child, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        wrong_version.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        wrong_version.get_position(*child, &initial_x, &initial_y) != window_operation_result::error)
        return 70;

    return 0;
}

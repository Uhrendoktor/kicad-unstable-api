#include <kicad_unstable_api/window_client.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>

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

std::int32_t g_list_column_index{};
std::int32_t g_list_inserted_index{};
std::int32_t g_list_set_text_result{1};
std::int32_t g_list_get_text_result{1};
std::int32_t g_list_delete_result{1};
std::int32_t g_list_clear_result{1};
std::int32_t g_list_count_result{2};
std::int32_t g_list_set_selected_result{1};
std::int32_t g_list_selected_result{1};
std::uint32_t g_list_column_calls{};
std::uint32_t g_list_insert_calls{};
std::uint32_t g_list_set_text_calls{};
std::uint32_t g_list_get_text_calls{};
std::uint32_t g_list_delete_calls{};
std::uint32_t g_list_clear_calls{};
std::uint32_t g_list_count_calls{};
std::uint32_t g_list_set_selected_calls{};
std::uint32_t g_list_selected_calls{};
const char* g_list_heading{};
const char* g_list_insert_text{};
const char* g_list_cell_text{};
char* g_list_output{};
std::uint32_t g_list_output_capacity{};
std::uint32_t g_list_row{};
std::uint32_t g_list_column{};
std::int32_t g_list_width{};
std::int32_t g_list_last_selected{};

std::int32_t fake_list_append_column(std::uint64_t list, const char* heading, std::int32_t width)
{
    ++g_list_column_calls;
    g_last_window = list;
    g_list_heading = heading;
    g_list_width = width;
    return g_list_column_index;
}

std::int32_t fake_list_insert_item(std::uint64_t list, std::uint32_t index, const char* text)
{
    ++g_list_insert_calls;
    g_last_window = list;
    g_list_row = index;
    g_list_insert_text = text;
    return g_list_inserted_index;
}

std::int32_t fake_list_set_item_text(std::uint64_t list, std::uint32_t row, std::uint32_t column, const char* text)
{
    ++g_list_set_text_calls;
    g_last_window = list;
    g_list_row = row;
    g_list_column = column;
    g_list_cell_text = text;
    return g_list_set_text_result;
}

std::int32_t fake_list_get_item_text(std::uint64_t list, std::uint32_t row, std::uint32_t column, char* buffer,
                                     std::uint32_t capacity)
{
    ++g_list_get_text_calls;
    g_last_window = list;
    g_list_row = row;
    g_list_column = column;
    g_list_output = buffer;
    g_list_output_capacity = capacity;
    if (g_list_get_text_result != 1 || !buffer || capacity == 0)
        return g_list_get_text_result == 1 ? -1 : g_list_get_text_result;
    constexpr char value[] = "native row";
    const std::uint32_t length = static_cast<std::uint32_t>(sizeof(value) - 1);
    const std::uint32_t copied = capacity - 1 < length ? capacity - 1 : length;
    std::memcpy(buffer, value, copied);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_list_delete_item(std::uint64_t list, std::uint32_t row)
{
    ++g_list_delete_calls;
    g_last_window = list;
    g_list_row = row;
    return g_list_delete_result;
}

std::int32_t fake_list_clear_items(std::uint64_t list)
{
    ++g_list_clear_calls;
    g_last_window = list;
    return g_list_clear_result;
}

std::int32_t fake_list_item_count(std::uint64_t list)
{
    ++g_list_count_calls;
    g_last_window = list;
    return g_list_count_result;
}

std::int32_t fake_list_set_item_selected(std::uint64_t list, std::uint32_t row, std::int32_t selected)
{
    ++g_list_set_selected_calls;
    g_last_window = list;
    g_list_row = row;
    g_list_last_selected = selected;
    return g_list_set_selected_result;
}

std::int32_t fake_list_get_selected_item(std::uint64_t list)
{
    ++g_list_selected_calls;
    g_last_window = list;
    return g_list_selected_result;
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

std::int32_t g_children_query_count{2};
std::int32_t g_children_copy_count{2};
std::uint32_t g_children_calls{};
std::uint64_t g_child_tokens[2]{UINT64_C(0x7001), UINT64_C(0x7002)};
std::int32_t fake_children(std::uint64_t parent, std::uint64_t* handles, std::uint32_t capacity)
{
    g_last_window = parent;
    ++g_children_calls;
    if (!handles)
        return g_children_query_count;
    const auto count = std::min(capacity, static_cast<std::uint32_t>(g_children_query_count));
    for (std::uint32_t i = 0; i < count; ++i)
        handles[i] = g_child_tokens[i];
    return g_children_copy_count;
}

std::int32_t g_top_level_query_count{1};
std::int32_t g_top_level_copy_count{1};
std::uint32_t g_top_level_calls{};
std::uint64_t g_top_level_tokens[2]{UINT64_C(0x7101), UINT64_C(0x7102)};
std::int32_t fake_top_level_windows(std::uint64_t frame, std::uint64_t* handles, std::uint32_t capacity)
{
    g_last_window = frame;
    ++g_top_level_calls;
    if (!handles)
        return g_top_level_query_count;
    const auto count = std::min(capacity, static_cast<std::uint32_t>(g_top_level_query_count));
    for (std::uint32_t i = 0; i < count; ++i)
        handles[i] = g_top_level_tokens[i];
    return g_top_level_copy_count;
}

std::uint32_t g_class_name_calls{};
char* g_class_name_buffer{};
std::uint32_t g_class_name_capacity{};
std::int32_t g_class_name_result{1};
std::int32_t fake_class_name(std::uint64_t window, char* buffer, std::uint32_t capacity)
{
    ++g_class_name_calls;
    g_last_window = window;
    g_class_name_buffer = buffer;
    g_class_name_capacity = capacity;
    if (g_class_name_result == 1 && buffer && capacity > 0) {
        constexpr char value[] = "wxPanel";
        const auto count = std::min<std::size_t>(sizeof(value) - 1, capacity - 1);
        std::memcpy(buffer, value, count);
        buffer[count] = '\0';
    }
    return g_class_name_result;
}

std::uint32_t g_sizer_create_kind{};
std::int32_t g_sizer_orientation{}, g_sizer_rows{}, g_sizer_cols{}, g_sizer_vgap{}, g_sizer_hgap{};
std::uint32_t g_sizer_create_calls{};
std::uint64_t g_sizer_create_result{UINT64_C(0x7201)};
std::uint64_t fake_sizer_create(std::uint32_t kind, std::int32_t orientation, std::int32_t rows, std::int32_t cols,
                                std::int32_t vgap, std::int32_t hgap)
{
    ++g_sizer_create_calls;
    g_sizer_create_kind = kind;
    g_sizer_orientation = orientation;
    g_sizer_rows = rows;
    g_sizer_cols = cols;
    g_sizer_vgap = vgap;
    g_sizer_hgap = hgap;
    return g_sizer_create_result;
}

std::uint64_t g_sizer_parent{}, g_sizer_child{};
std::int32_t g_sizer_proportion{}, g_sizer_flags{}, g_sizer_border{};
std::uint32_t g_sizer_add_calls{};
std::int32_t g_sizer_add_result{1};
std::int32_t fake_sizer_add(std::uint64_t sizer, std::uint64_t child, std::int32_t proportion, std::int32_t flags,
                            std::int32_t border)
{
    ++g_sizer_add_calls;
    g_sizer_parent = sizer;
    g_sizer_child = child;
    g_sizer_proportion = proportion;
    g_sizer_flags = flags;
    g_sizer_border = border;
    return g_sizer_add_result;
}

std::uint32_t g_set_sizer_calls{};
std::uint64_t g_set_sizer_window{}, g_set_sizer_sizer{};
std::int32_t g_set_sizer_result{1};
std::int32_t fake_set_sizer(std::uint64_t window, std::uint64_t sizer)
{
    ++g_set_sizer_calls;
    g_set_sizer_window = window;
    g_set_sizer_sizer = sizer;
    return g_set_sizer_result;
}

std::uint32_t g_layout_calls{};
std::uint64_t g_layout_window{};
std::int32_t g_layout_result{1};
std::int32_t fake_layout(std::uint64_t window)
{
    ++g_layout_calls;
    g_layout_window = window;
    return g_layout_result;
}

std::uint32_t g_notebook_calls{};
std::uint64_t g_notebook{}, g_notebook_page{};
std::uint32_t g_notebook_index{};
const char* g_notebook_text{};
std::int32_t g_notebook_flag{};
std::int32_t g_notebook_result{1};
std::int32_t fake_notebook_add_page(std::uint64_t notebook, std::uint64_t page, const char* label, std::int32_t select)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_page = page;
    g_notebook_text = label;
    g_notebook_flag = select;
    return g_notebook_result;
}
std::int32_t fake_notebook_insert_page(std::uint64_t notebook, std::uint32_t index, std::uint64_t page,
                                       const char* label, std::int32_t select)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    g_notebook_page = page;
    g_notebook_text = label;
    g_notebook_flag = select;
    return g_notebook_result;
}
std::int32_t fake_notebook_remove_page(std::uint64_t notebook, std::uint32_t index)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    return g_notebook_result;
}
std::int32_t fake_notebook_delete_page(std::uint64_t notebook, std::uint32_t index)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    return g_notebook_result;
}
std::int32_t g_notebook_page_count{3};
std::int32_t fake_notebook_page_count(std::uint64_t notebook)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    return g_notebook_page_count;
}
std::int32_t g_notebook_set_selection_result{1};
std::int32_t g_notebook_selection_index{};
std::int32_t fake_notebook_set_selection(std::uint64_t notebook, std::int32_t index)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_selection_index = index;
    return g_notebook_set_selection_result;
}
std::int32_t fake_notebook_page_text(std::uint64_t notebook, std::uint32_t index, char* buffer, std::uint32_t capacity)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    if (buffer && capacity > 0) {
        constexpr char value[] = "Notebook page";
        const auto count = std::min<std::size_t>(sizeof(value) - 1, capacity - 1);
        std::memcpy(buffer, value, count);
        buffer[count] = '\0';
    }
    return g_notebook_result;
}
std::uint64_t g_notebook_page_handle{UINT64_C(0x7301)};
std::uint64_t fake_notebook_page(std::uint64_t notebook, std::uint32_t index)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    return g_notebook_page_handle;
}
std::int32_t g_notebook_selection_value{1};
std::int32_t fake_notebook_selection(std::uint64_t notebook)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    return g_notebook_selection_value;
}
std::int32_t fake_notebook_set_page_text(std::uint64_t notebook, std::uint32_t index, const char* text)
{
    ++g_notebook_calls;
    g_notebook = notebook;
    g_notebook_index = index;
    g_notebook_text = text;
    return g_notebook_result;
}

std::uint64_t g_observer_token{UINT64_C(0x7401)};
std::uint64_t g_observer_frame{};
KUA_UiWindowEventCallback g_observer_callback{};
void* g_observer_user_data{};
std::uint32_t g_observe_calls{};
std::int32_t g_unobserve_result{1};
std::uint32_t g_unobserve_calls{};
std::uint64_t fake_window_observe(std::uint64_t frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    ++g_observe_calls;
    g_observer_frame = frame;
    g_observer_callback = callback;
    g_observer_user_data = user_data;
    return g_observer_token;
}
std::int32_t fake_window_unobserve(std::uint64_t token)
{
    ++g_unobserve_calls;
    return token == g_observer_token ? g_unobserve_result : -1;
}

void fake_window_event_callback(std::uint64_t, std::uint32_t, void*) {}

int exercise_extended_window_client(kua::window_client& client, KUA_WindowsApi& windows, kua::window_handle child)
{
    using kua::sizer_handle;
    using kua::window_handle;
    using kua::window_observer_token;
    using kua::window_operation_result;

    windows.ui_window_get_children = fake_children;
    windows.ui_window_get_top_level_windows = fake_top_level_windows;
    windows.ui_window_get_class_name = fake_class_name;
    windows.ui_sizer_create = fake_sizer_create;
    windows.ui_sizer_add = fake_sizer_add;
    windows.ui_window_set_sizer = fake_set_sizer;
    windows.ui_window_layout = fake_layout;
    windows.ui_notebook_add_page = fake_notebook_add_page;
    windows.ui_notebook_insert_page = fake_notebook_insert_page;
    windows.ui_notebook_remove_page = fake_notebook_remove_page;
    windows.ui_notebook_delete_page = fake_notebook_delete_page;
    windows.ui_notebook_get_page_count = fake_notebook_page_count;
    windows.ui_notebook_set_selection = fake_notebook_set_selection;
    windows.ui_notebook_get_page_text = fake_notebook_page_text;
    windows.ui_notebook_get_page = fake_notebook_page;
    windows.ui_notebook_get_selection = fake_notebook_selection;
    windows.ui_notebook_set_page_text = fake_notebook_set_page_text;
    windows.ui_window_observe = fake_window_observe;
    windows.ui_window_unobserve = fake_window_unobserve;

    // Hierarchy reads are copied as complete, owned snapshots.
    g_children_query_count = 2;
    g_children_copy_count = 2;
    g_children_calls = 0;
    auto children = client.children(child);
    if (!children || children->size() != 2 || children->at(0).value() != g_child_tokens[0] ||
        children->at(1).value() != g_child_tokens[1] || g_children_calls != 2)
        return 101;
    g_children_calls = 0;
    g_children_copy_count = 3;
    if (client.children(child).has_value() || g_children_calls != 2)
        return 102;
    g_children_calls = 0;
    g_children_query_count = 0;
    auto no_children = client.children(child);
    if (!no_children || !no_children->empty() || g_children_calls != 1)
        return 103;
    g_children_query_count = 2;
    g_children_copy_count = 2;
    g_children_calls = 0;
    g_children_query_count = -1;
    if (client.children(child).has_value() || g_children_calls != 1)
        return 104;
    g_children_query_count = 2;
    g_children_calls = 0;

    g_top_level_calls = 0;
    auto top = client.top_level_windows(window_handle(0x7501));
    if (!top || top->size() != 1 || top->front().value() != g_top_level_tokens[0] || g_top_level_calls != 2)
        return 104;
    g_top_level_calls = 0;
    g_top_level_copy_count = 2;
    if (client.top_level_windows(window_handle(0x7501)).has_value() || g_top_level_calls != 2)
        return 105;
    g_top_level_calls = 0;
    g_top_level_query_count = -1;
    if (client.top_level_windows(window_handle(0x7501)).has_value() || g_top_level_calls != 1)
        return 106;
    g_top_level_query_count = 1;
    g_top_level_copy_count = 1;

    char class_name[5]{};
    if (client.class_name(child, class_name, sizeof(class_name)) != window_operation_result::applied ||
        std::strcmp(class_name, "wxPa") != 0 || g_class_name_buffer != class_name ||
        g_class_name_capacity != sizeof(class_name))
        return 107;
    g_class_name_result = -1;
    if (client.class_name(child, class_name, sizeof(class_name)) != window_operation_result::error)
        return 108;
    g_class_name_result = 1;
    if (client.class_name(child, nullptr, sizeof(class_name)) != window_operation_result::error ||
        client.class_name(child, class_name, 0) != window_operation_result::error)
        return 109;

    // Sizers preserve the typed handle domains while forwarding native parameters.
    g_sizer_create_result = 0;
    if (client.create_sizer(KUA_UI_SIZER_BOX, 4, 0, 0, 0, 0).has_value())
        return 109;
    g_sizer_create_result = UINT64_C(0x7201);
    auto sizer = client.create_sizer(KUA_UI_SIZER_FLEX_GRID, 0, 2, 3, 4, 5);
    if (!sizer || sizer->value() != g_sizer_create_result || g_sizer_create_kind != KUA_UI_SIZER_FLEX_GRID ||
        g_sizer_orientation != 0 || g_sizer_rows != 2 || g_sizer_cols != 3 || g_sizer_vgap != 4 || g_sizer_hgap != 5)
        return 110;
    if (client.add_to_sizer(sizer_handle{}, child, 1, 2, 3) != window_operation_result::error ||
        client.add_to_sizer(*sizer, window_handle{}, 1, 2, 3) != window_operation_result::error ||
        client.add_to_sizer(*sizer, sizer_handle{}, 1, 2, 3) != window_operation_result::error)
        return 111;
    if (client.add_to_sizer(*sizer, child, 2, 0x40, 6) != window_operation_result::applied ||
        g_sizer_parent != sizer->value() || g_sizer_child != child.value() || g_sizer_proportion != 2 ||
        g_sizer_flags != 0x40 || g_sizer_border != 6)
        return 112;
    if (client.add_to_sizer(*sizer, sizer_handle(0x7202), 3, 0x80, 7) != window_operation_result::applied ||
        g_sizer_child != UINT64_C(0x7202))
        return 113;
    g_sizer_add_result = 0;
    if (client.add_to_sizer(*sizer, child, 1, 0, 0) != window_operation_result::error)
        return 114;
    g_sizer_add_result = -1;
    if (client.add_to_sizer(*sizer, child, 1, 0, 0) != window_operation_result::error)
        return 146;
    g_sizer_add_result = 1;

    if (client.set_sizer(window_handle{}, *sizer) != window_operation_result::error ||
        client.set_sizer(child, sizer_handle{}) != window_operation_result::error)
        return 115;
    if (client.set_sizer(child, *sizer) != window_operation_result::applied || g_set_sizer_window != child.value() ||
        g_set_sizer_sizer != sizer->value())
        return 116;
    g_set_sizer_result = 0;
    if (client.set_sizer(child, *sizer) != window_operation_result::error)
        return 117;
    g_set_sizer_result = -1;
    if (client.set_sizer(child, *sizer) != window_operation_result::error)
        return 147;
    g_set_sizer_result = 1;

    if (client.layout(window_handle{}) != window_operation_result::error)
        return 118;
    g_layout_result = 1;
    if (client.layout(child) != window_operation_result::applied)
        return 119;
    g_layout_result = 0;
    if (client.layout(child) != window_operation_result::not_applied)
        return 120;
    g_layout_result = -1;
    if (client.layout(child) != window_operation_result::error)
        return 121;
    g_layout_result = 1;

    // Notebook methods preserve each callback's 1/0/-1 or value-return contract.
    constexpr window_handle notebook(UINT64_C(0x7601));
    constexpr window_handle page(UINT64_C(0x7602));
    g_notebook_result = 1;
    if (client.notebook_add_page(notebook, page, "Sheet", true) != window_operation_result::applied ||
        g_notebook != notebook.value() || g_notebook_page != page.value() ||
        std::strcmp(g_notebook_text, "Sheet") != 0 || g_notebook_flag != 1)
        return 122;
    if (client.notebook_insert_page(notebook, 2, page, "Second", false) != window_operation_result::applied ||
        g_notebook_index != 2 || g_notebook_flag != 0)
        return 123;
    g_notebook_result = 0;
    if (client.notebook_add_page(notebook, page, "Sheet", false) != window_operation_result::not_applied ||
        client.notebook_insert_page(notebook, 3, page, "Third", true) != window_operation_result::not_applied ||
        client.notebook_remove_page(notebook, 0) != window_operation_result::not_applied ||
        client.notebook_delete_page(notebook, 0) != window_operation_result::not_applied ||
        client.notebook_set_page_text(notebook, 0, "Renamed") != window_operation_result::not_applied)
        return 124;
    g_notebook_result = -1;
    if (client.notebook_add_page(notebook, page, "Sheet", false) != window_operation_result::error ||
        client.notebook_insert_page(notebook, 3, page, "Third", true) != window_operation_result::error ||
        client.notebook_remove_page(notebook, 0) != window_operation_result::error ||
        client.notebook_delete_page(notebook, 0) != window_operation_result::error ||
        client.notebook_set_page_text(notebook, 0, "Renamed") != window_operation_result::error)
        return 125;
    g_notebook_result = 1;
    if (client.notebook_add_page(window_handle{}, page, "Sheet", true) != window_operation_result::error ||
        client.notebook_add_page(notebook, page, nullptr, true) != window_operation_result::error ||
        client.notebook_insert_page(notebook, 1, window_handle{}, "Sheet", true) != window_operation_result::error)
        return 126;

    g_notebook_page_count = 0;
    auto page_count = client.notebook_page_count(notebook);
    if (!page_count || *page_count != 0)
        return 127;
    g_notebook_page_count = 3;
    page_count = client.notebook_page_count(notebook);
    if (!page_count || *page_count != 3)
        return 128;
    g_notebook_page_count = -1;
    if (client.notebook_page_count(notebook).has_value())
        return 129;
    g_notebook_page_count = 3;

    if (client.notebook_set_selection(window_handle{}, 0) != window_operation_result::error ||
        client.notebook_set_selection(notebook, 2) != window_operation_result::applied ||
        g_notebook_selection_index != 2)
        return 130;
    g_notebook_set_selection_result = 0;
    if (client.notebook_set_selection(notebook, 0) != window_operation_result::error)
        return 131;
    g_notebook_set_selection_result = -1;
    if (client.notebook_set_selection(notebook, 0) != window_operation_result::error)
        return 148;
    g_notebook_set_selection_result = 1;

    char page_text[8]{};
    if (client.notebook_page_text(notebook, 1, page_text, sizeof(page_text)) != window_operation_result::applied ||
        std::strcmp(page_text, "Noteboo") != 0)
        return 132;
    g_notebook_result = 0;
    if (client.notebook_page_text(notebook, 1, page_text, sizeof(page_text)) != window_operation_result::error)
        return 133;
    g_notebook_result = -1;
    if (client.notebook_page_text(notebook, 1, page_text, sizeof(page_text)) != window_operation_result::error)
        return 149;
    g_notebook_result = 1;
    if (client.notebook_page_text(notebook, 1, nullptr, sizeof(page_text)) != window_operation_result::error ||
        client.notebook_page_text(notebook, 1, page_text, 0) != window_operation_result::error)
        return 150;
    auto page_handle = client.notebook_page(notebook, 1);
    if (!page_handle || page_handle->value() != g_notebook_page_handle)
        return 134;
    g_notebook_page_handle = 0;
    if (client.notebook_page(notebook, 1).has_value())
        return 135;
    g_notebook_page_handle = UINT64_C(0x7301);
    if (client.notebook_selection(notebook) != 1)
        return 136;
    g_notebook_selection_value = -1;
    if (client.notebook_selection(notebook) != -1 || client.notebook_selection(window_handle{}) != -1)
        return 137;
    g_notebook_selection_value = 1;
    if (client.notebook_set_page_text(notebook, 2, nullptr) != window_operation_result::error)
        return 138;

    // Observer tokens are explicit; user_data remains the extension's responsibility.
    int user_data = 7;
    g_observer_token = 0;
    if (client.observe_windows(window_handle(0x7501), &fake_window_event_callback, &user_data).has_value())
        return 139;
    g_observer_token = UINT64_C(0x7401);
    auto observer = client.observe_windows(window_handle(0x7501), &fake_window_event_callback, &user_data);
    if (!observer || observer->value() != g_observer_token || g_observer_frame != UINT64_C(0x7501) ||
        g_observer_callback != &fake_window_event_callback || g_observer_user_data != &user_data)
        return 140;
    if (client.observe_windows(window_handle(0x7501), nullptr, &user_data).has_value() ||
        client.observe_windows(window_handle{}, &fake_window_event_callback, &user_data).has_value())
        return 141;
    if (client.unobserve_window(window_observer_token{}) != window_operation_result::error)
        return 142;
    g_unobserve_result = 0;
    if (client.unobserve_window(*observer) != window_operation_result::error)
        return 143;
    g_unobserve_result = 1;
    if (client.unobserve_window(*observer) != window_operation_result::applied)
        return 144;
    g_unobserve_result = -1;
    if (client.unobserve_window(*observer) != window_operation_result::error)
        return 145;
    g_unobserve_result = 1;

    return 0;
}

} // namespace

int main()
{
    const auto report_failure = [](int code) {
        std::fprintf(stderr, "window client test failed: %d\n", code);
        return code;
    };

    using kua::window_client;
    using kua::window_handle;
    using kua::window_operation_result;

    window_client null_client(nullptr);
    if (null_client.available() || null_client.create(window_handle(1), 2, -1, "child", 0).has_value())
        return report_failure(1);
    if (null_client.show(window_handle(1), true) != window_operation_result::error ||
        null_client.destroy(window_handle(1)) != window_operation_result::error)
        return report_failure(2);

    KUA_HostApi host{};
    KUA_WindowsApi windows{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.windows = &windows;
    window_client client(&host);
    if (!client.available())
        return report_failure(3);

    // An empty capability table is harmless: absent functions map to failure without a call.
    if (client.create(window_handle(1), 2, -1, "child", 0).has_value() ||
        client.show(window_handle(1), true) != window_operation_result::error ||
        client.children(window_handle(1)).has_value() || client.top_level_windows(window_handle(1)).has_value() ||
        client.create_sizer(KUA_UI_SIZER_BOX, 4, 0, 0, 0, 0).has_value() ||
        client.layout(window_handle(1)) != window_operation_result::error ||
        client.notebook_page_count(window_handle(1)).has_value())
        return report_failure(4);

    windows.ui_window_create = fake_create;
    windows.ui_window_show = fake_show;
    windows.ui_window_destroy = fake_destroy;
    windows.ui_window_set_text = fake_set_text;

    if (client.create(window_handle{}, 2, -1, "child", 0).has_value() || g_create_calls != 0)
        return report_failure(5);

    g_created_handle = 0;
    if (client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, nullptr, 0).has_value() || g_create_calls != 1)
        return report_failure(6);

    constexpr std::uint64_t created_token = UINT64_C(0x1020304050607080);
    g_created_handle = created_token;
    const char* construction_text = "plugin child";
    const auto child = client.create(window_handle(7), KUA_UI_WINDOW_PANEL, -1, construction_text, 23);
    if (!child || child->value() != created_token || g_create_calls != 2 || g_last_parent != 7 ||
        g_last_kind != KUA_UI_WINDOW_PANEL || g_last_id != -1 || g_last_style != 23 || g_last_text != construction_text)
        return report_failure(7);

    // Missing getter callbacks fail locally without changing caller-owned output storage.
    std::int32_t initial_width = 101;
    std::int32_t initial_height = 202;
    std::int32_t initial_x = 303;
    std::int32_t initial_y = 404;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error || initial_width != 101 ||
        initial_height != 202 || initial_x != 303 || initial_y != 404 || g_get_size_calls != 0 ||
        g_get_position_calls != 0)
        return report_failure(101);

    windows.ui_window_get_size = fake_get_size;
    windows.ui_window_get_position = fake_get_position;

    if (client.show(*child, true) != window_operation_result::applied || g_last_window != created_token ||
        g_last_show != 1)
        return report_failure(8);
    g_show_result = 0;
    if (client.show(*child, false) != window_operation_result::not_applied || g_last_show != 0)
        return report_failure(9);
    g_show_result = -1;
    if (client.show(*child, true) != window_operation_result::error)
        return report_failure(10);
    if (client.show(window_handle{}, true) != window_operation_result::error || g_show_calls != 3)
        return report_failure(11);

    g_destroy_result = 1;
    if (client.destroy(*child) != window_operation_result::applied || g_last_window != created_token)
        return report_failure(12);
    g_destroy_result = 0;
    if (client.destroy(*child) != window_operation_result::not_applied)
        return report_failure(13);
    g_destroy_result = -1;
    if (client.destroy(*child) != window_operation_result::error)
        return report_failure(14);
    if (client.destroy(window_handle{}) != window_operation_result::error || g_destroy_calls != 3)
        return report_failure(15);

    const char* label = "renamed";
    g_text_result = 1;
    if (client.set_text(*child, label) != window_operation_result::applied || g_last_text != label ||
        g_last_window != created_token)
        return report_failure(16);
    g_text_result = -1;
    if (client.set_text(*child, label) != window_operation_result::error)
        return report_failure(17);
    if (client.set_text(*child, nullptr) != window_operation_result::error || g_text_calls != 2)
        return report_failure(18);

    // The simple window controls preserve the C ABI's 1/-1 status and forward arguments unchanged.
    if (client.enable(*child, true) != window_operation_result::error ||
        client.raise(*child) != window_operation_result::error ||
        client.set_focus(*child) != window_operation_result::error ||
        client.set_size(*child, 400, 240) != window_operation_result::error ||
        client.set_position(*child, 17, 29) != window_operation_result::error)
        return report_failure(19);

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
        return report_failure(20);

    if (client.enable(*child, true) != window_operation_result::applied || g_last_window != created_token ||
        g_last_enabled != 1)
        return report_failure(21);
    if (client.enable(*child, false) != window_operation_result::applied || g_last_enabled != 0 || g_enable_calls != 2)
        return report_failure(22);
    g_enable_result = 0;
    if (client.enable(*child, true) != window_operation_result::error)
        return report_failure(23);
    g_enable_result = -1;
    if (client.enable(*child, true) != window_operation_result::error || g_enable_calls != 4)
        return report_failure(24);

    if (client.raise(*child) != window_operation_result::applied || g_last_window != created_token)
        return report_failure(25);
    g_raise_result = -1;
    if (client.raise(*child) != window_operation_result::error || g_raise_calls != 2)
        return report_failure(26);

    if (client.set_focus(*child) != window_operation_result::applied || g_last_window != created_token)
        return report_failure(27);
    g_focus_result = -1;
    if (client.set_focus(*child) != window_operation_result::error || g_focus_calls != 2)
        return report_failure(28);

    if (client.set_size(*child, 400, 240) != window_operation_result::applied || g_last_window != created_token ||
        g_last_width != 400 || g_last_height != 240)
        return report_failure(29);
    g_size_result = -1;
    if (client.set_size(*child, 1, 2) != window_operation_result::error || g_size_calls != 2)
        return report_failure(30);

    if (client.set_position(*child, 17, 29) != window_operation_result::applied || g_last_window != created_token ||
        g_last_x != 17 || g_last_y != 29)
        return report_failure(31);
    g_position_result = -1;
    if (client.set_position(*child, -9, 8) != window_operation_result::error || g_position_calls != 2)
        return report_failure(32);

    if (client.get_size(window_handle{}, &initial_width, &initial_height) != window_operation_result::error ||
        client.get_size(*child, nullptr, &initial_height) != window_operation_result::error ||
        client.get_size(*child, &initial_width, nullptr) != window_operation_result::error ||
        client.get_position(window_handle{}, &initial_x, &initial_y) != window_operation_result::error ||
        client.get_position(*child, nullptr, &initial_y) != window_operation_result::error ||
        client.get_position(*child, &initial_x, nullptr) != window_operation_result::error || g_get_size_calls != 0 ||
        g_get_position_calls != 0)
        return report_failure(102);

    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::applied ||
        initial_width != 640 || initial_height != 480 || g_last_window != created_token || g_get_size_calls != 1)
        return report_failure(103);
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::applied || initial_x != 17 ||
        initial_y != 29 || g_last_window != created_token || g_get_position_calls != 1)
        return report_failure(104);

    initial_width = 505;
    initial_height = 606;
    g_get_size_result = -1;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        initial_width != 505 || initial_height != 606)
        return report_failure(105);
    g_get_size_result = 0;
    if (client.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        initial_width != 505 || initial_height != 606 || g_get_size_calls != 3)
        return report_failure(106);
    g_get_size_result = 1;
    std::int32_t aliased_size = 707;
    if (client.get_size(*child, &aliased_size, &aliased_size) != window_operation_result::error ||
        aliased_size != 707 || g_get_size_calls != 4)
        return report_failure(107);

    initial_x = 808;
    initial_y = 909;
    g_get_position_result = -1;
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error || initial_x != 808 ||
        initial_y != 909)
        return report_failure(108);
    g_get_position_result = 0;
    if (client.get_position(*child, &initial_x, &initial_y) != window_operation_result::error || initial_x != 808 ||
        initial_y != 909 || g_get_position_calls != 3)
        return report_failure(109);
    g_get_position_result = 1;
    std::int32_t aliased_position = 1001;
    if (client.get_position(*child, &aliased_position, &aliased_position) != window_operation_result::error ||
        aliased_position != 1001 || g_get_position_calls != 4)
        return report_failure(110);

    // Text controls and checkboxes preserve their operation-specific C ABI results.
    char initial_control_buffer[32]{};
    if (client.set_text_control_value(*child, "title") != window_operation_result::error ||
        client.get_text_control_value(*child, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        client.set_check_box_value(*child, true) != window_operation_result::error ||
        client.check_box_value(*child).has_value() || g_text_control_set_calls != 0 || g_text_control_get_calls != 0 ||
        g_check_box_set_calls != 0 || g_check_box_get_calls != 0)
        return report_failure(34);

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
        return report_failure(35);

    const char* control_input = "editor field";
    if (client.set_text_control_value(*child, control_input) != window_operation_result::applied ||
        g_last_window != created_token || g_text_control_input != control_input)
        return report_failure(36);
    g_text_control_set_result = 0;
    if (client.set_text_control_value(*child, control_input) != window_operation_result::error)
        return report_failure(37);
    g_text_control_set_result = -1;
    if (client.set_text_control_value(*child, control_input) != window_operation_result::error ||
        client.set_text_control_value(*child, nullptr) != window_operation_result::error ||
        g_text_control_set_calls != 3)
        return report_failure(38);

    char control_buffer[32]{};
    if (client.get_text_control_value(*child, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::applied ||
        std::strcmp(control_buffer, "native text") != 0 || g_last_window != created_token ||
        g_text_control_output != control_buffer || g_text_control_capacity != sizeof(control_buffer))
        return report_failure(39);
    char short_control_buffer[5]{};
    if (client.get_text_control_value(*child, short_control_buffer, sizeof(short_control_buffer)) !=
            window_operation_result::applied ||
        std::strcmp(short_control_buffer, "nati") != 0 || g_text_control_output != short_control_buffer ||
        g_text_control_capacity != sizeof(short_control_buffer))
        return report_failure(40);
    const std::uint32_t control_get_calls_before_invalid = g_text_control_get_calls;
    if (client.get_text_control_value(*child, nullptr, sizeof(control_buffer)) != window_operation_result::error ||
        client.get_text_control_value(*child, control_buffer, 0) != window_operation_result::error ||
        client.get_text_control_value(window_handle{}, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        g_text_control_get_calls != control_get_calls_before_invalid)
        return report_failure(41);
    g_text_control_get_result = -1;
    if (client.get_text_control_value(*child, control_buffer, sizeof(control_buffer)) != window_operation_result::error)
        return report_failure(42);

    if (client.set_check_box_value(*child, true) != window_operation_result::applied ||
        g_last_window != created_token || g_check_box_value != 1)
        return report_failure(43);
    if (client.set_check_box_value(*child, false) != window_operation_result::applied || g_check_box_value != 0)
        return report_failure(44);
    g_check_box_set_result = -1;
    if (client.set_check_box_value(*child, true) != window_operation_result::error || g_check_box_set_calls != 3)
        return report_failure(45);

    g_check_box_get_result = 1;
    if (client.check_box_value(*child) != std::optional<bool>{true} || g_last_window != created_token)
        return report_failure(46);
    g_check_box_get_result = 0;
    if (client.check_box_value(*child) != std::optional<bool>{false})
        return report_failure(47);
    g_check_box_get_result = -1;
    if (client.check_box_value(*child).has_value())
        return report_failure(48);
    g_check_box_get_result = 2;
    if (client.check_box_value(*child).has_value() || g_check_box_get_calls != 4)
        return report_failure(49);

    // Choice wrappers preserve strict 1/-1 calls, optional counts and ambiguous raw selection indices.
    if (client.append_choice_item(*child, "One") != window_operation_result::error ||
        client.clear_choice(*child) != window_operation_result::error || client.choice_count(*child).has_value() ||
        client.set_choice_selection(*child, 0) != window_operation_result::error ||
        client.choice_selection(*child) != -1 ||
        client.get_choice_string_selection(*child, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        g_choice_append_calls != 0 || g_choice_clear_calls != 0 || g_choice_count_calls != 0 ||
        g_choice_set_selection_calls != 0 || g_choice_selection_calls != 0 || g_choice_string_calls != 0)
        return report_failure(51);

    windows.ui_choice_append = fake_choice_append;
    windows.ui_choice_clear = fake_choice_clear;
    windows.ui_choice_get_count = fake_choice_count;
    windows.ui_choice_set_selection = fake_choice_set_selection;
    windows.ui_choice_get_selection = fake_choice_selection;
    windows.ui_choice_get_string_selection = fake_choice_string_selection;
    if (client.append_list_column(window_handle{}, "Name", 120).has_value() ||
        client.insert_list_item(window_handle{}, 0, "R1").has_value() ||
        client.set_list_item_text(window_handle{}, 0, 0, "value") != window_operation_result::error ||
        client.get_list_item_text(window_handle{}, 0, 0, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        client.delete_list_item(window_handle{}, 0) != window_operation_result::error ||
        client.clear_list_items(window_handle{}) != window_operation_result::error ||
        client.list_item_count(window_handle{}).has_value() ||
        client.set_list_item_selected(window_handle{}, 0, true) != window_operation_result::error ||
        client.selected_list_item(window_handle{}) != -1 || g_list_column_calls != 0 || g_list_insert_calls != 0 ||
        g_list_set_text_calls != 0 || g_list_get_text_calls != 0 || g_list_delete_calls != 0 ||
        g_list_clear_calls != 0 || g_list_count_calls != 0 || g_list_set_selected_calls != 0 ||
        g_list_selected_calls != 0)
        return report_failure(71);

    windows.ui_list_ctrl_append_column = fake_list_append_column;
    windows.ui_list_ctrl_insert_item = fake_list_insert_item;
    windows.ui_list_ctrl_set_item_text = fake_list_set_item_text;
    windows.ui_list_ctrl_get_item_text = fake_list_get_item_text;
    windows.ui_list_ctrl_delete_item = fake_list_delete_item;
    windows.ui_list_ctrl_delete_all_items = fake_list_clear_items;
    windows.ui_list_ctrl_get_item_count = fake_list_item_count;
    windows.ui_list_ctrl_set_item_selected = fake_list_set_item_selected;
    windows.ui_list_ctrl_get_selected_item = fake_list_get_selected_item;

    if (client.append_choice_item(window_handle{}, "One") != window_operation_result::error ||
        client.clear_choice(window_handle{}) != window_operation_result::error ||
        client.choice_count(window_handle{}).has_value() ||
        client.set_choice_selection(window_handle{}, 0) != window_operation_result::error ||
        client.choice_selection(window_handle{}) != -1 ||
        client.get_choice_string_selection(window_handle{}, initial_control_buffer, sizeof(initial_control_buffer)) !=
            window_operation_result::error ||
        g_choice_append_calls != 0 || g_choice_clear_calls != 0 || g_choice_count_calls != 0 ||
        g_choice_set_selection_calls != 0 || g_choice_selection_calls != 0 || g_choice_string_calls != 0)
        return report_failure(52);

    const char* appended_choice_item = "Board";
    if (client.append_choice_item(*child, appended_choice_item) != window_operation_result::applied ||
        g_last_window != created_token || g_choice_item != appended_choice_item)
        return report_failure(53);
    g_choice_append_result = -1;
    if (client.append_choice_item(*child, "Rejected") != window_operation_result::error ||
        client.append_choice_item(*child, nullptr) != window_operation_result::error || g_choice_append_calls != 2)
        return report_failure(54);

    if (client.clear_choice(*child) != window_operation_result::applied || g_last_window != created_token)
        return report_failure(55);
    g_choice_clear_result = -1;
    if (client.clear_choice(*child) != window_operation_result::error || g_choice_clear_calls != 2)
        return report_failure(56);

    if (client.choice_count(*child) != std::optional<std::uint32_t>{3} || g_last_window != created_token)
        return report_failure(57);
    g_choice_count_result = 0;
    if (client.choice_count(*child) != std::optional<std::uint32_t>{0})
        return report_failure(58);
    g_choice_count_result = -1;
    if (client.choice_count(*child).has_value() || g_choice_count_calls != 3)
        return report_failure(59);

    if (client.set_choice_selection(*child, 1) != window_operation_result::applied || g_last_window != created_token ||
        g_choice_last_selection != 1)
        return report_failure(60);
    if (client.set_choice_selection(*child, -1) != window_operation_result::applied || g_choice_last_selection != -1)
        return report_failure(61);
    g_choice_set_selection_result = -1;
    if (client.set_choice_selection(*child, 99) != window_operation_result::error || g_choice_set_selection_calls != 3)
        return report_failure(62);

    g_choice_selection_result = 2;
    if (client.choice_selection(*child) != 2 || g_last_window != created_token)
        return report_failure(63);
    g_choice_selection_result = -1;
    if (client.choice_selection(*child) != -1 || g_choice_selection_calls != 2)
        return report_failure(64);

    char choice_text[32]{};
    if (client.get_choice_string_selection(*child, choice_text, sizeof(choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(choice_text, "Second item") != 0 || g_last_window != created_token ||
        g_choice_string_buffer != choice_text || g_choice_string_capacity != sizeof(choice_text))
        return report_failure(65);
    char short_choice_text[5]{};
    if (client.get_choice_string_selection(*child, short_choice_text, sizeof(short_choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(short_choice_text, "Seco") != 0 || g_choice_string_buffer != short_choice_text ||
        g_choice_string_capacity != sizeof(short_choice_text))
        return report_failure(66);
    g_choice_string_value = "";
    if (client.get_choice_string_selection(*child, choice_text, sizeof(choice_text)) !=
            window_operation_result::applied ||
        std::strcmp(choice_text, "") != 0)
        return report_failure(67);
    const std::uint32_t choice_string_calls_before_invalid = g_choice_string_calls;
    if (client.get_choice_string_selection(*child, nullptr, sizeof(choice_text)) != window_operation_result::error ||
        client.get_choice_string_selection(*child, choice_text, 0) != window_operation_result::error ||
        g_choice_string_calls != choice_string_calls_before_invalid)
        return report_failure(68);
    g_choice_string_result = -1;
    const auto rejected_choice_string = client.get_choice_string_selection(*child, choice_text, sizeof(choice_text));
    if (rejected_choice_string != window_operation_result::error ||
        g_choice_string_calls != choice_string_calls_before_invalid + 1) {
        std::fprintf(stderr, "choice string rejection: result=%d calls=%u expected=%u\n",
                     static_cast<int>(rejected_choice_string), g_choice_string_calls,
                     choice_string_calls_before_invalid + 1);
        return report_failure(69);
    }

    const char* list_heading = "Reference";
    const auto list_column = client.append_list_column(*child, list_heading, 120);
    if (!list_column || *list_column != 0 || g_last_window != created_token || g_list_heading != list_heading ||
        g_list_width != 120)
        return report_failure(72);
    g_list_column_index = -1;
    if (client.append_list_column(*child, "Rejected", -5).has_value() ||
        client.append_list_column(*child, nullptr, 80).has_value() || g_list_column_calls != 2)
        return report_failure(73);
    g_list_column_index = 1;
    const auto second_list_column = client.append_list_column(*child, "Value", -1);
    if (!second_list_column || *second_list_column != 1 || g_list_width != -1)
        return report_failure(74);

    const char* list_row_text = "R1";
    const auto inserted_list_row = client.insert_list_item(*child, 0, list_row_text);
    if (!inserted_list_row || *inserted_list_row != 0 || g_last_window != created_token || g_list_row != 0 ||
        g_list_insert_text != list_row_text)
        return report_failure(75);
    g_list_inserted_index = -1;
    if (client.insert_list_item(*child, 2, "R2").has_value() ||
        client.insert_list_item(*child, 0, nullptr).has_value() || g_list_insert_calls != 2)
        return report_failure(76);

    const char* list_cell = "10k";
    if (client.set_list_item_text(*child, 0, 1, list_cell) != window_operation_result::applied ||
        g_last_window != created_token || g_list_row != 0 || g_list_column != 1 || g_list_cell_text != list_cell)
        return report_failure(77);
    g_list_set_text_result = 0;
    if (client.set_list_item_text(*child, 0, 1, list_cell) != window_operation_result::not_applied)
        return report_failure(78);
    g_list_set_text_result = -1;
    if (client.set_list_item_text(*child, 9, 0, list_cell) != window_operation_result::error ||
        client.set_list_item_text(*child, 0, 0, nullptr) != window_operation_result::error ||
        g_list_set_text_calls != 3)
        return report_failure(79);
    g_list_set_text_result = 1;

    char list_text[32]{};
    if (client.get_list_item_text(*child, 0, 1, list_text, sizeof(list_text)) != window_operation_result::applied ||
        std::strcmp(list_text, "native row") != 0 || g_last_window != created_token || g_list_output != list_text ||
        g_list_output_capacity != sizeof(list_text) || g_list_row != 0 || g_list_column != 1)
        return report_failure(80);
    char short_list_text[5]{};
    if (client.get_list_item_text(*child, 0, 1, short_list_text, sizeof(short_list_text)) !=
            window_operation_result::applied ||
        std::strcmp(short_list_text, "nati") != 0 || g_list_output != short_list_text)
        return report_failure(81);
    const std::uint32_t list_get_calls_before_invalid = g_list_get_text_calls;
    if (client.get_list_item_text(*child, 0, 1, nullptr, sizeof(list_text)) != window_operation_result::error ||
        client.get_list_item_text(*child, 0, 1, list_text, 0) != window_operation_result::error ||
        g_list_get_text_calls != list_get_calls_before_invalid)
        return report_failure(82);
    g_list_get_text_result = -1;
    if (client.get_list_item_text(*child, 0, 1, list_text, sizeof(list_text)) != window_operation_result::error)
        return report_failure(83);
    g_list_get_text_result = 1;

    if (client.delete_list_item(*child, 0) != window_operation_result::applied || g_last_window != created_token ||
        g_list_row != 0)
        return report_failure(84);
    g_list_delete_result = 0;
    if (client.delete_list_item(*child, 0) != window_operation_result::not_applied)
        return report_failure(85);
    g_list_delete_result = -1;
    if (client.delete_list_item(*child, 99) != window_operation_result::error || g_list_delete_calls != 3)
        return report_failure(86);
    g_list_delete_result = 1;

    if (client.clear_list_items(*child) != window_operation_result::applied || g_last_window != created_token)
        return report_failure(87);
    g_list_clear_result = 0;
    if (client.clear_list_items(*child) != window_operation_result::not_applied)
        return report_failure(88);
    g_list_clear_result = -1;
    if (client.clear_list_items(*child) != window_operation_result::error || g_list_clear_calls != 3)
        return report_failure(89);
    g_list_clear_result = 1;

    if (client.list_item_count(*child) != std::optional<std::uint32_t>{2} || g_last_window != created_token)
        return report_failure(90);
    g_list_count_result = 0;
    if (client.list_item_count(*child) != std::optional<std::uint32_t>{0})
        return report_failure(91);
    g_list_count_result = -1;
    if (client.list_item_count(*child).has_value() || g_list_count_calls != 3)
        return report_failure(92);
    g_list_count_result = 2;

    if (client.set_list_item_selected(*child, 1, true) != window_operation_result::applied ||
        g_last_window != created_token || g_list_row != 1 || g_list_last_selected != 1)
        return report_failure(93);
    g_list_set_selected_result = 0;
    if (client.set_list_item_selected(*child, 1, false) != window_operation_result::not_applied ||
        g_list_last_selected != 0)
        return report_failure(94);
    g_list_set_selected_result = -1;
    if (client.set_list_item_selected(*child, 100, true) != window_operation_result::error ||
        g_list_set_selected_calls != 3)
        return report_failure(95);
    g_list_set_selected_result = 1;

    g_list_selected_result = 1;
    if (client.selected_list_item(*child) != 1 || g_last_window != created_token)
        return report_failure(96);
    g_list_selected_result = -1;
    if (client.selected_list_item(*child) != -1 || g_list_selected_calls != 2)
        return report_failure(97);

    if (const int extended_result = exercise_extended_window_client(client, windows, *child); extended_result != 0)
        return report_failure(extended_result);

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
        wrong_version.append_list_column(*child, "Reference", 100).has_value() ||
        wrong_version.insert_list_item(*child, 0, "R1").has_value() ||
        wrong_version.set_list_item_text(*child, 0, 0, "value") != window_operation_result::error ||
        wrong_version.get_list_item_text(*child, 0, 0, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        wrong_version.delete_list_item(*child, 0) != window_operation_result::error ||
        wrong_version.clear_list_items(*child) != window_operation_result::error ||
        wrong_version.list_item_count(*child).has_value() ||
        wrong_version.set_list_item_selected(*child, 0, true) != window_operation_result::error ||
        wrong_version.selected_list_item(*child) != -1 ||
        wrong_version.get_size(*child, &initial_width, &initial_height) != window_operation_result::error ||
        wrong_version.get_position(*child, &initial_x, &initial_y) != window_operation_result::error ||
        wrong_version.children(*child).has_value() || wrong_version.top_level_windows(*child).has_value() ||
        wrong_version.class_name(*child, control_buffer, sizeof(control_buffer)) != window_operation_result::error ||
        wrong_version.create_sizer(KUA_UI_SIZER_BOX, 4, 0, 0, 0, 0).has_value() ||
        wrong_version.add_to_sizer(kua::sizer_handle(1), *child, 0, 0, 0) != window_operation_result::error ||
        wrong_version.set_sizer(*child, kua::sizer_handle(1)) != window_operation_result::error ||
        wrong_version.layout(*child) != window_operation_result::error ||
        wrong_version.notebook_add_page(*child, *child, "Page", true) != window_operation_result::error ||
        wrong_version.notebook_insert_page(*child, 0, *child, "Page", true) != window_operation_result::error ||
        wrong_version.notebook_remove_page(*child, 0) != window_operation_result::error ||
        wrong_version.notebook_delete_page(*child, 0) != window_operation_result::error ||
        wrong_version.notebook_page_count(*child).has_value() ||
        wrong_version.notebook_set_selection(*child, 0) != window_operation_result::error ||
        wrong_version.notebook_page_text(*child, 0, control_buffer, sizeof(control_buffer)) !=
            window_operation_result::error ||
        wrong_version.notebook_page(*child, 0).has_value() || wrong_version.notebook_selection(*child) != -1 ||
        wrong_version.notebook_set_page_text(*child, 0, "Page") != window_operation_result::error ||
        wrong_version.observe_windows(*child, &fake_window_event_callback, nullptr).has_value() ||
        wrong_version.unobserve_window(kua::window_observer_token(1)) != window_operation_result::error)
        return report_failure(70);

    return 0;
}

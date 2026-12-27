#include "plugin_runtime.hpp"
#include "kua_python_sdk.hpp"

#include <pybind11/stl.h>

#include <algorithm>

#include <atomic>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#ifndef KUA_ACTION_PLUGIN_PATH
#error "KUA_ACTION_PLUGIN_PATH must identify the action-inventory example KUA extension."
#endif

#ifndef KUA_SHEET_PLUGIN_PATH
#error "KUA_SHEET_PLUGIN_PATH must identify the schematic-sheet-paths example KUA extension."
#endif
#ifndef KUA_PYTHON_SDK_STUB_PATH
#error "KUA_PYTHON_SDK_STUB_PATH must identify the generated kua.pyi file."
#endif

namespace
{

constexpr const char* kActionPluginId = "org.kicad-unstable-api.action-inventory";
constexpr const char* kActionModuleName = "kua_action_inventory";
constexpr const char* kSheetPluginId = "org.kicad-unstable-api.schematic-sheet-paths";
constexpr const char* kSheetModuleName = "kua_schematic_sheet_paths";

std::thread::id g_gui_thread;
std::mutex g_log_mutex;
std::vector<std::pair<std::int32_t, std::string>> g_log_messages;

std::uint64_t g_window_parent{};
std::uint64_t g_window_token{};
std::uint32_t g_window_kind{};
std::int32_t g_window_id{};
std::int32_t g_window_style{};
std::string g_window_create_text;
std::string g_window_set_text;
bool g_window_destroyed{};
std::uint32_t g_window_create_calls{};
std::uint32_t g_window_show_calls{};
std::uint32_t g_window_destroy_calls{};
std::uint32_t g_window_set_text_calls{};
std::uint64_t g_window_children_parent{};
std::uint32_t g_window_children_calls{};

std::uint32_t g_window_layout_calls{};
std::uint64_t g_window_layout_last{};

using sizer_create_record =
    std::tuple<std::uint32_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t>;
using sizer_add_record = std::tuple<std::uint64_t, std::uint64_t, std::int32_t, std::int32_t, std::int32_t>;
using sizer_root_record = std::pair<std::uint64_t, std::uint64_t>;
std::vector<sizer_create_record> g_sizer_create_history;
std::vector<sizer_add_record> g_sizer_add_history;
std::vector<sizer_root_record> g_sizer_root_history;
std::uint64_t g_sizer_next_token{UINT64_C(0x5000)};

struct fake_notebook_state
{
    std::vector<std::uint64_t> pages;
    std::vector<std::string> labels;
    std::int32_t selection{-1};
};

std::map<std::uint64_t, fake_notebook_state> g_notebooks;
std::map<std::uint64_t, std::uint64_t> g_window_parents;
std::map<std::uint64_t, std::uint32_t> g_notebook_page_numbers;
std::set<std::uint64_t> g_live_windows;

std::uint64_t g_aui_last_window{};
std::uint64_t g_aui_last_manager{};
std::uint32_t g_aui_last_index{};

std::uint64_t g_menu_last_frame{};
std::uint64_t g_menu_last_bar{};
std::uint64_t g_menu_last_menu{};
std::uint32_t g_menu_last_index{};
std::int32_t g_menu_last_command{};

struct fake_property_grid_values
{
    std::string status;
    bool status_exists{};
    bool enabled{};
    std::int64_t count{};
    double rate{};
};

std::map<std::uint64_t, fake_property_grid_values> g_property_grids;
std::uint64_t g_properties_last_frame{};
std::uint64_t g_properties_last_panel{};
std::uint64_t g_properties_last_grid{};
std::string g_properties_last_label;
std::string g_properties_last_name;
std::string g_properties_last_text;
std::int32_t g_properties_last_bool{};
std::int64_t g_properties_last_int{};
double g_properties_last_float{};
std::string g_properties_last_attribute;
std::string g_properties_last_attribute_text;
std::int32_t g_properties_attribute_bool{1};
std::int64_t g_properties_attribute_int{};
double g_properties_attribute_float{};
bool g_properties_attribute_cleared{};

fake_property_grid_values* find_fake_property_grid(std::uint64_t grid)
{
    const auto found = g_property_grids.find(grid);
    return found == g_property_grids.end() ? nullptr : &found->second;
}

void fake_core_log(std::int32_t level, const char* message)
{
    std::lock_guard lock(g_log_mutex);
    g_log_messages.emplace_back(level, message ? message : "");
}

std::uint64_t fake_window_create(std::uint64_t parent, std::uint32_t kind, std::int32_t id, const char* text,
                                 std::int32_t style)
{
    if (std::this_thread::get_id() != g_gui_thread || !text)
        return 0;

    std::uint64_t token = 0;
    if (kind == KUA_UI_WINDOW_NOTEBOOK && parent == 101) {
        token = 1301;
        g_notebooks[token] = fake_notebook_state{};
    } else if (kind == KUA_UI_WINDOW_NOTEBOOK && parent == 202) {
        token = 1402;
        g_notebooks[token] = fake_notebook_state{};
    } else if (parent == 1301) {
        token = 2301 + g_notebook_page_numbers[parent]++;
    } else if (parent == 1402) {
        token = 2401 + g_notebook_page_numbers[parent]++;
    } else if (parent == 101) {
        token = 1101;
    } else if (parent == 202) {
        token = 1202;
    } else if (parent == 1101) {
        token = 2101;
    } else if (parent == 1202) {
        token = 2202;
    } else {
        return 0;
    }

    ++g_window_create_calls;
    g_window_parent = parent;
    g_window_kind = kind;
    g_window_id = id;
    g_window_style = style;
    g_window_create_text = text;
    g_window_token = token;
    g_window_destroyed = false;
    g_window_parents[token] = parent;
    g_live_windows.insert(token);
    return g_window_token;
}

std::int32_t fake_window_show(std::uint64_t window, std::int32_t visible)
{
    ++g_window_show_calls;
    if (std::this_thread::get_id() != g_gui_thread || g_live_windows.find(window) == g_live_windows.end())
        return -1;
    return visible != 0 ? 1 : 0;
}

std::int32_t fake_window_destroy(std::uint64_t window)
{
    ++g_window_destroy_calls;
    if (std::this_thread::get_id() != g_gui_thread || g_live_windows.find(window) == g_live_windows.end())
        return -1;
    g_live_windows.erase(window);
    g_window_destroyed = true;
    return 1;
}

std::int32_t fake_window_set_text(std::uint64_t window, const char* text)
{
    ++g_window_set_text_calls;
    if (std::this_thread::get_id() != g_gui_thread || g_live_windows.find(window) == g_live_windows.end() || !text)
        return -1;
    g_window_set_text = text;
    return 1;
}

std::int32_t fake_window_layout(std::uint64_t window)
{
    ++g_window_layout_calls;
    g_window_layout_last = window;
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;
    if (window == 1101)
        return 1;
    if (window == 1202)
        return 0;
    return -1;
}

std::int32_t fake_notebook_add_page(std::uint64_t notebook, std::uint64_t page, const char* label, std::int32_t select)
{
    if (std::this_thread::get_id() != g_gui_thread || !label || g_notebooks.find(notebook) == g_notebooks.end() ||
        g_live_windows.find(page) == g_live_windows.end() || g_window_parents[page] != notebook)
        return -1;

    auto& state = g_notebooks[notebook];
    if (std::find(state.pages.begin(), state.pages.end(), page) != state.pages.end())
        return -1;
    state.pages.push_back(page);
    state.labels.emplace_back(label);
    if (select != 0 || state.selection < 0)
        state.selection = static_cast<std::int32_t>(state.pages.size() - 1);
    return 1;
}

std::int32_t fake_notebook_insert_page(std::uint64_t notebook, std::uint32_t index, std::uint64_t page,
                                       const char* label, std::int32_t select)
{
    if (std::this_thread::get_id() != g_gui_thread || !label || g_notebooks.find(notebook) == g_notebooks.end() ||
        g_live_windows.find(page) == g_live_windows.end() || g_window_parents[page] != notebook)
        return -1;

    auto& state = g_notebooks[notebook];
    if (index > state.pages.size() || std::find(state.pages.begin(), state.pages.end(), page) != state.pages.end())
        return -1;
    state.pages.insert(state.pages.begin() + index, page);
    state.labels.insert(state.labels.begin() + index, label);
    if (select != 0)
        state.selection = static_cast<std::int32_t>(index);
    else if (state.selection >= static_cast<std::int32_t>(index))
        ++state.selection;
    else if (state.selection < 0)
        state.selection = 0;
    return 1;
}

std::int32_t fake_notebook_remove_page(std::uint64_t notebook, std::uint32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    auto& state = g_notebooks[notebook];
    if (index >= state.pages.size())
        return -1;
    state.pages.erase(state.pages.begin() + index);
    state.labels.erase(state.labels.begin() + index);
    if (state.pages.empty())
        state.selection = -1;
    else if (state.selection == static_cast<std::int32_t>(index))
        state.selection =
            std::min<std::int32_t>(static_cast<std::int32_t>(index), static_cast<std::int32_t>(state.pages.size() - 1));
    else if (state.selection > static_cast<std::int32_t>(index))
        --state.selection;
    return 1;
}

std::int32_t fake_notebook_delete_page(std::uint64_t notebook, std::uint32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    auto& state = g_notebooks[notebook];
    if (index >= state.pages.size())
        return -1;
    const auto page = state.pages[index];
    state.pages.erase(state.pages.begin() + index);
    state.labels.erase(state.labels.begin() + index);
    g_live_windows.erase(page);
    if (state.pages.empty())
        state.selection = -1;
    else if (state.selection == static_cast<std::int32_t>(index))
        state.selection =
            std::min<std::int32_t>(static_cast<std::int32_t>(index), static_cast<std::int32_t>(state.pages.size() - 1));
    else if (state.selection > static_cast<std::int32_t>(index))
        --state.selection;
    return 1;
}

std::int32_t fake_notebook_page_count(std::uint64_t notebook)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    return static_cast<std::int32_t>(g_notebooks[notebook].pages.size());
}

std::int32_t fake_notebook_set_selection(std::uint64_t notebook, std::int32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    auto& state = g_notebooks[notebook];
    if (index < 0 || static_cast<std::size_t>(index) >= state.pages.size())
        return -1;
    state.selection = index;
    return 1;
}

std::int32_t fake_notebook_get_selection(std::uint64_t notebook)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    return g_notebooks[notebook].selection;
}

std::uint64_t fake_notebook_get_page(std::uint64_t notebook, std::uint32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread || g_notebooks.find(notebook) == g_notebooks.end())
        return 0;
    const auto& pages = g_notebooks[notebook].pages;
    return index < pages.size() ? pages[index] : 0;
}

std::int32_t fake_notebook_get_page_text(std::uint64_t notebook, std::uint32_t index, char* buffer,
                                         std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !buffer || capacity == 0 ||
        g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    const auto& labels = g_notebooks[notebook].labels;
    if (index >= labels.size())
        return -1;
    const auto copied = std::min<std::size_t>(labels[index].size(), capacity - 1);
    std::copy_n(labels[index].data(), copied, buffer);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_notebook_set_page_text(std::uint64_t notebook, std::uint32_t index, const char* text)
{
    if (std::this_thread::get_id() != g_gui_thread || !text || g_notebooks.find(notebook) == g_notebooks.end())
        return -1;
    auto& labels = g_notebooks[notebook].labels;
    if (index >= labels.size())
        return -1;
    labels[index] = text;
    return 1;
}

std::uint64_t fake_sizer_create(std::uint32_t kind, std::int32_t orientation, std::int32_t rows, std::int32_t cols,
                                std::int32_t vgap, std::int32_t hgap)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;
    g_sizer_create_history.emplace_back(kind, orientation, rows, cols, vgap, hgap);
    return ++g_sizer_next_token;
}

std::int32_t fake_sizer_add(std::uint64_t sizer, std::uint64_t child, std::int32_t proportion, std::int32_t flags,
                            std::int32_t border)
{
    if (std::this_thread::get_id() != g_gui_thread || sizer == 0 || child == 0 || proportion < 0 || border < 0)
        return -1;
    g_sizer_add_history.emplace_back(sizer, child, proportion, flags, border);
    return 1;
}

std::int32_t fake_window_set_sizer(std::uint64_t window, std::uint64_t sizer)
{
    if (std::this_thread::get_id() != g_gui_thread || window == 0 || sizer == 0)
        return -1;
    g_sizer_root_history.emplace_back(window, sizer);
    return 1;
}

std::int32_t fake_window_get_children(std::uint64_t parent, std::uint64_t* handles, std::uint32_t capacity)
{
    ++g_window_children_calls;
    g_window_children_parent = parent;
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    constexpr std::uint64_t kSchematicChildren[] = {10101, 10102};
    if (parent == 101) {
        if (handles)
            std::copy_n(kSchematicChildren, std::min<std::uint32_t>(2, capacity), handles);
        return 2;
    }
    if (parent == 202)
        return 0;
    return -1;
}

std::uint64_t fake_aui_get_manager(std::uint64_t window)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;

    g_aui_last_window = window;
    if (window == 101)
        return 9101;
    if (window == 202)
        return 9202;
    return 0;
}

std::int32_t fake_aui_get_pane_count(std::uint64_t manager)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_aui_last_manager = manager;
    if (manager == 9101)
        return 2;
    if (manager == 9202)
        return 0;
    return -1;
}

std::uint64_t fake_aui_get_pane_window(std::uint64_t manager, std::uint32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;

    g_aui_last_manager = manager;
    g_aui_last_index = index;
    if (manager == 9101 && index == 0)
        return 1101;
    if (manager == 9101 && index == 1)
        return 1102;
    return 0;
}

std::int32_t fake_copy_menu_text(const std::string& text, char* buffer, std::uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;

    const auto copied = std::min(text.size(), static_cast<std::size_t>(capacity - 1));
    std::copy_n(text.data(), copied, buffer);
    buffer[copied] = '\0';
    return 1;
}

std::uint64_t fake_menu_bar_get(std::uint64_t frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;

    g_menu_last_frame = frame;
    if (frame == 101)
        return 8101;
    if (frame == 202)
        return 8202;
    return 0;
}

std::int32_t fake_menu_bar_get_menu_count(std::uint64_t menu_bar)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_bar = menu_bar;
    if (menu_bar == 8101)
        return 2;
    if (menu_bar == 8202)
        return 0;
    return -1;
}

std::uint64_t fake_menu_bar_get_menu(std::uint64_t menu_bar, std::uint32_t index)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;

    g_menu_last_bar = menu_bar;
    g_menu_last_index = index;
    g_menu_last_menu = 0;
    if (menu_bar == 8101 && index == 0)
        g_menu_last_menu = 8110;
    else if (menu_bar == 8101 && index == 1)
        g_menu_last_menu = 8120;
    return g_menu_last_menu;
}

std::int32_t fake_menu_bar_get_label(std::uint64_t menu_bar, std::uint32_t index, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_bar = menu_bar;
    g_menu_last_index = index;
    if (menu_bar != 8101)
        return -1;
    if (index == 0)
        return fake_copy_menu_text("File", buffer, capacity);
    if (index == 1)
        return fake_copy_menu_text("Edit", buffer, capacity);
    return -1;
}

std::int32_t fake_menu_get_item_count(std::uint64_t menu)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_menu = menu;
    if (menu == 8110)
        return 3;
    if (menu == 8120)
        return 0;
    return -1;
}

std::int32_t fake_menu_get_label(std::uint64_t menu, std::int32_t command_id, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_menu = menu;
    g_menu_last_command = command_id;
    if (menu != 8110)
        return -1;
    if (command_id == 42)
        return fake_copy_menu_text("Open", buffer, capacity);
    if (command_id == 43)
        return fake_copy_menu_text("Save", buffer, capacity);
    return -1;
}

std::int32_t fake_menu_is_enabled(std::uint64_t menu, std::int32_t command_id)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_menu = menu;
    g_menu_last_command = command_id;
    if (menu != 8110)
        return -1;
    if (command_id == 42)
        return 1;
    if (command_id == 43)
        return 0;
    return -1;
}

std::int32_t fake_menu_is_checked(std::uint64_t menu, std::int32_t command_id)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    g_menu_last_menu = menu;
    g_menu_last_command = command_id;
    if (menu != 8110)
        return -1;
    if (command_id == 42)
        return 0;
    if (command_id == 43)
        return 1;
    return -1;
}

std::uint64_t fake_properties_get_panel(std::uint64_t editor_frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;
    if (editor_frame == 101) {
        g_properties_last_frame = editor_frame;
        return UINT64_C(9301);
    }
    if (editor_frame == 202) {
        g_properties_last_frame = editor_frame;
        return UINT64_C(9302);
    }
    return 0;
}

std::uint64_t fake_properties_get_grid(std::uint64_t panel)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return 0;
    if (panel == UINT64_C(9301)) {
        g_properties_last_panel = panel;
        g_property_grids.try_emplace(UINT64_C(9401));
        return UINT64_C(9401);
    }
    if (panel == UINT64_C(9302)) {
        g_properties_last_panel = panel;
        g_property_grids.try_emplace(UINT64_C(9402));
        return UINT64_C(9402);
    }
    return 0;
}

std::int32_t fake_property_append_string(std::uint64_t grid, const char* label, const char* name, const char* value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !label || !name || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_label = label;
    g_properties_last_name = name;
    g_properties_last_text = value;
    if (std::string(name) != "status")
        return -1;
    state->status = value;
    state->status_exists = true;
    return 1;
}

std::int32_t fake_property_append_bool(std::uint64_t grid, const char* label, const char* name, std::int32_t value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !label || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_label = label;
    g_properties_last_name = name;
    g_properties_last_bool = value;
    if (std::string(name) != "enabled")
        return -1;
    state->enabled = value != 0;
    return 1;
}

std::int32_t fake_property_append_int(std::uint64_t grid, const char* label, const char* name, std::int64_t value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !label || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_label = label;
    g_properties_last_name = name;
    g_properties_last_int = value;
    if (std::string(name) != "count")
        return -1;
    state->count = value;
    return 1;
}

std::int32_t fake_property_append_float(std::uint64_t grid, const char* label, const char* name, double value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !label || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_label = label;
    g_properties_last_name = name;
    g_properties_last_float = value;
    if (std::string(name) != "rate")
        return -1;
    state->rate = value;
    return 1;
}

std::int32_t fake_property_set_string(std::uint64_t grid, const char* name, const char* value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name || !value || !state->status_exists ||
        std::string(name) != "status")
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_text = value;
    state->status = value;
    return 1;
}

std::int32_t fake_property_get_string(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name || !buffer || capacity == 0 ||
        !state->status_exists || std::string(name) != "status")
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    const auto copied = std::min(state->status.size(), static_cast<std::size_t>(capacity - 1));
    std::copy_n(state->status.data(), copied, buffer);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_property_delete(std::uint64_t grid, const char* name)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    if (std::string(name) == "status" && state->status_exists) {
        state->status_exists = false;
        return 1;
    }
    return 0;
}

std::int32_t fake_property_set_bool(std::uint64_t grid, const char* name, std::int32_t value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_bool = value;
    if (std::string(name) == "enabled") {
        state->enabled = value != 0;
        return 1;
    }
    if (std::string(name) == "count")
        return 0;
    return -1;
}

std::int32_t fake_property_get_bool(std::uint64_t grid, const char* name, std::int32_t* value)
{
    const auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    if (std::string(name) == "enabled") {
        *value = state->enabled ? 1 : 0;
        return 1;
    }
    if (std::string(name) == "count")
        return 0;
    return -1;
}

std::int32_t fake_property_set_int(std::uint64_t grid, const char* name, std::int64_t value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_int = value;
    if (std::string(name) == "count") {
        state->count = value;
        return 1;
    }
    if (std::string(name) == "enabled")
        return 0;
    return -1;
}

std::int32_t fake_property_get_int(std::uint64_t grid, const char* name, std::int64_t* value)
{
    const auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    if (std::string(name) == "count") {
        *value = state->count;
        return 1;
    }
    if (std::string(name) == "enabled")
        return 0;
    return -1;
}

std::int32_t fake_property_set_float(std::uint64_t grid, const char* name, double value)
{
    auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_float = value;
    if (std::string(name) == "rate") {
        state->rate = value;
        return 1;
    }
    if (std::string(name) == "enabled")
        return 0;
    return -1;
}

std::int32_t fake_property_get_float(std::uint64_t grid, const char* name, double* value)
{
    const auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    if (std::string(name) == "rate") {
        *value = state->rate;
        return 1;
    }
    if (std::string(name) == "enabled")
        return 0;
    return -1;
}

std::int32_t fake_property_index(std::uint64_t grid, const char* name)
{
    const auto* state = find_fake_property_grid(grid);
    if (std::this_thread::get_id() != g_gui_thread || !state || !name)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    return std::string(name) == "status" && state->status_exists ? 0 : -1;
}


std::int32_t copy_fake_property_text(const std::string& value, char* buffer, std::uint32_t capacity)
{
    if (!buffer || capacity == 0)
        return -1;
    const auto copied = std::min(value.size(), static_cast<std::size_t>(capacity - 1));
    std::copy_n(value.data(), copied, buffer);
    buffer[copied] = '\0';
    return 1;
}

std::int32_t fake_property_set_label(std::uint64_t grid, const char* name, const char* label)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !label)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_label = label;
    return std::string(name) == "status" ? 1 : -1;
}

std::int32_t fake_property_get_label(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name ||
        std::string(name) != "status")
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    return copy_fake_property_text("Status label", buffer, capacity);
}

std::int32_t fake_property_set_help(std::uint64_t grid, const char* name, const char* help)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !help)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_text = help;
    return std::string(name) == "status" ? 1 : -1;
}

std::int32_t fake_property_get_help(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name ||
        std::string(name) != "status")
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    return copy_fake_property_text("Help text", buffer, capacity);
}

std::int32_t fake_property_set_attribute_string(std::uint64_t grid, const char* name, const char* attribute,
                                                const char* value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) ||
        !name || !attribute || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    g_properties_last_attribute_text = value;
    g_properties_attribute_cleared = false;
    return 1;
}

std::int32_t fake_property_get_attribute_string(std::uint64_t grid, const char* name, const char* attribute,
                                                char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) ||
        !name || !attribute)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    if (g_properties_attribute_cleared)
        return 0;
    return copy_fake_property_text(g_properties_last_attribute_text, buffer, capacity);
}

std::int32_t fake_property_set_attribute_bool(std::uint64_t grid, const char* name, const char* attribute,
                                              std::int32_t value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !attribute)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    g_properties_attribute_bool = value;
    return 1;
}

std::int32_t fake_property_get_attribute_bool(std::uint64_t grid, const char* name, const char* attribute,
                                              std::int32_t* value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name ||
        !attribute || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    *value = g_properties_attribute_bool;
    return 1;
}

std::int32_t fake_property_set_attribute_int(std::uint64_t grid, const char* name, const char* attribute,
                                             std::int64_t value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !attribute)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    g_properties_attribute_int = value;
    return 1;
}

std::int32_t fake_property_get_attribute_int(std::uint64_t grid, const char* name, const char* attribute,
                                             std::int64_t* value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name ||
        !attribute || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    *value = g_properties_attribute_int;
    return 1;
}

std::int32_t fake_property_set_attribute_float(std::uint64_t grid, const char* name, const char* attribute,
                                               double value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !attribute)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    g_properties_attribute_float = value;
    return 1;
}

std::int32_t fake_property_get_attribute_float(std::uint64_t grid, const char* name, const char* attribute,
                                               double* value)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name ||
        !attribute || !value)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    *value = g_properties_attribute_float;
    return 1;
}

std::int32_t fake_property_clear_attribute(std::uint64_t grid, const char* name, const char* attribute)
{
    if (std::this_thread::get_id() != g_gui_thread || !find_fake_property_grid(grid) || !name || !attribute)
        return -1;
    g_properties_last_grid = grid;
    g_properties_last_name = name;
    g_properties_last_attribute = attribute;
    g_properties_attribute_cleared = true;
    return 1;
}

std::string fake_document_path(std::uint64_t editor_frame)
{
    if (editor_frame == 101)
        return "/project/action-"
               "\xCE\xA9"
               ".kicad_sch";
    if (editor_frame == 202)
        return "/project/board.kicad_pcb";
    return {};
}

std::int32_t fake_document_get_path(std::uint64_t editor_frame, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    const std::string path = fake_document_path(editor_frame);
    if (path.empty())
        return -1;
    if (!buffer)
        return capacity == 0 ? static_cast<std::int32_t>(path.size()) : -1;
    if (capacity == 0)
        return -1;

    const auto copied = std::min(path.size(), static_cast<std::size_t>(capacity - 1));
    std::copy_n(path.data(), copied, buffer);
    buffer[copied] = '\0';
    return static_cast<std::int32_t>(path.size());
}

std::int32_t fake_document_is_modified(std::uint64_t editor_frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;
    if (editor_frame == 101)
        return 1;
    if (editor_frame == 202)
        return 0;
    return -1;
}

std::int32_t fake_selection_get_count(std::uint64_t editor_frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;
    if (editor_frame == 101)
        return 2;
    if (editor_frame == 202)
        return 1;
    return -1;
}

std::int32_t fake_selection_get_item_identity(std::uint64_t editor_frame, std::uint32_t index, char* item_uuid,
                                              std::uint32_t item_uuid_capacity, char* item_class,
                                              std::uint32_t item_class_capacity, char* document_uuid,
                                              std::uint32_t document_uuid_capacity, char* sheet_path,
                                              std::uint32_t sheet_path_capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !item_uuid || item_uuid_capacity == 0 || !item_class ||
        item_class_capacity == 0 || !document_uuid || document_uuid_capacity == 0 || !sheet_path ||
        sheet_path_capacity == 0)
        return -1;

    std::string uuid;
    std::string item_type;
    std::string document;
    std::string sheet;
    if (editor_frame == 101 && index == 0) {
        uuid = "selection-symbol-001";
        item_type = "SCH_SYMBOL";
        document = "schematic-root-001";
        sheet = "/root/1";
    } else if (editor_frame == 101 && index == 1) {
        uuid = "selection-text-002";
        item_type = "SCH_TEXT";
        document = "schematic-root-001";
        sheet = "/root/1";
    } else if (editor_frame == 202 && index == 0) {
        uuid = "selection-track-001";
        item_type = "PCB_TRACK";
        document = "board-root-001";
        sheet.clear();
    } else {
        return -1;
    }

    // Validate every output before writing any buffer, matching the C ABI's
    // all-or-nothing identity copy contract.
    if (uuid.size() >= item_uuid_capacity || item_type.size() >= item_class_capacity ||
        document.size() >= document_uuid_capacity || sheet.size() >= sheet_path_capacity)
        return -1;

    const auto copy = [](const std::string& value, char* buffer) {
        std::copy(value.begin(), value.end(), buffer);
        buffer[value.size()] = '\0';
    };
    copy(uuid, item_uuid);
    copy(item_type, item_class);
    copy(document, document_uuid);
    copy(sheet, sheet_path);
    return 1;
}

void require(bool condition, const std::string& message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Callback> void run_worker(Callback&& callback, std::atomic<int>& failures)
{
    try {
        callback();
    } catch (const std::exception& error) {
        std::cerr << "worker failed: " << error.what() << '\n';
        failures.fetch_add(1, std::memory_order_relaxed);
    } catch (...) {
        std::cerr << "worker failed with a non-standard exception\n";
        failures.fetch_add(1, std::memory_order_relaxed);
    }
}

void verify_example_plugins()
{
    g_gui_thread = std::this_thread::get_id();

    KUA_CoreApi core_api{};
    core_api.abi_version = KUA_EXTENSION_ABI_V1;
    core_api.host_build_tag = "embedded-python-sdk-fixture";
    core_api.log = &fake_core_log;

    KUA_WindowsApi windows_api{};
    windows_api.ui_window_create = &fake_window_create;
    windows_api.ui_window_show = &fake_window_show;
    windows_api.ui_window_destroy = &fake_window_destroy;
    windows_api.ui_window_set_text = &fake_window_set_text;
    windows_api.ui_window_get_children = &fake_window_get_children;
    windows_api.ui_window_layout = &fake_window_layout;
    windows_api.ui_sizer_create = &fake_sizer_create;
    windows_api.ui_sizer_add = &fake_sizer_add;
    windows_api.ui_window_set_sizer = &fake_window_set_sizer;
    windows_api.ui_notebook_add_page = &fake_notebook_add_page;
    windows_api.ui_notebook_insert_page = &fake_notebook_insert_page;
    windows_api.ui_notebook_remove_page = &fake_notebook_remove_page;
    windows_api.ui_notebook_delete_page = &fake_notebook_delete_page;
    windows_api.ui_notebook_get_page_count = &fake_notebook_page_count;
    windows_api.ui_notebook_set_selection = &fake_notebook_set_selection;
    windows_api.ui_notebook_get_selection = &fake_notebook_get_selection;
    windows_api.ui_notebook_get_page = &fake_notebook_get_page;
    windows_api.ui_notebook_get_page_text = &fake_notebook_get_page_text;
    windows_api.ui_notebook_set_page_text = &fake_notebook_set_page_text;

    KUA_EditorApi editor_api{};
    editor_api.ui_document_get_path = &fake_document_get_path;
    editor_api.ui_document_is_modified = &fake_document_is_modified;
    editor_api.ui_selection_get_count = &fake_selection_get_count;
    editor_api.ui_selection_get_item_identity = &fake_selection_get_item_identity;

    KUA_DockingApi docking_api{};
    docking_api.ui_aui_get_manager = &fake_aui_get_manager;
    docking_api.ui_aui_get_pane_count = &fake_aui_get_pane_count;
    docking_api.ui_aui_get_pane_window = &fake_aui_get_pane_window;

    KUA_PropertiesApi properties_api{};
    properties_api.ui_properties_get_panel = &fake_properties_get_panel;
    properties_api.ui_properties_get_grid = &fake_properties_get_grid;
    properties_api.ui_property_grid_append_string = &fake_property_append_string;
    properties_api.ui_property_grid_append_bool = &fake_property_append_bool;
    properties_api.ui_property_grid_append_int = &fake_property_append_int;
    properties_api.ui_property_grid_append_float = &fake_property_append_float;
    properties_api.ui_property_grid_set_string = &fake_property_set_string;
    properties_api.ui_property_grid_get_string = &fake_property_get_string;
    properties_api.ui_property_grid_delete = &fake_property_delete;
    properties_api.ui_property_grid_set_bool = &fake_property_set_bool;
    properties_api.ui_property_grid_get_bool = &fake_property_get_bool;
    properties_api.ui_property_grid_set_int = &fake_property_set_int;
    properties_api.ui_property_grid_get_int = &fake_property_get_int;
    properties_api.ui_property_grid_set_float = &fake_property_set_float;
    properties_api.ui_property_grid_get_float = &fake_property_get_float;
    properties_api.ui_property_grid_get_property_index = &fake_property_index;
    properties_api.ui_property_grid_set_label = &fake_property_set_label;
    properties_api.ui_property_grid_get_label = &fake_property_get_label;
    properties_api.ui_property_grid_set_help = &fake_property_set_help;
    properties_api.ui_property_grid_get_help = &fake_property_get_help;
    properties_api.ui_property_grid_set_attribute_string = &fake_property_set_attribute_string;
    properties_api.ui_property_grid_get_attribute_string = &fake_property_get_attribute_string;
    properties_api.ui_property_grid_set_attribute_bool = &fake_property_set_attribute_bool;
    properties_api.ui_property_grid_get_attribute_bool = &fake_property_get_attribute_bool;
    properties_api.ui_property_grid_set_attribute_int = &fake_property_set_attribute_int;
    properties_api.ui_property_grid_get_attribute_int = &fake_property_get_attribute_int;
    properties_api.ui_property_grid_set_attribute_float = &fake_property_set_attribute_float;
    properties_api.ui_property_grid_get_attribute_float = &fake_property_get_attribute_float;
    properties_api.ui_property_grid_clear_attribute = &fake_property_clear_attribute;

    KUA_MenusApi menus_api{};
    menus_api.ui_menu_bar_get = &fake_menu_bar_get;
    menus_api.ui_menu_bar_get_menu_count = &fake_menu_bar_get_menu_count;
    menus_api.ui_menu_bar_get_menu = &fake_menu_bar_get_menu;
    menus_api.ui_menu_bar_get_label = &fake_menu_bar_get_label;
    menus_api.ui_menu_get_item_count = &fake_menu_get_item_count;
    menus_api.ui_menu_get_label = &fake_menu_get_label;
    menus_api.ui_menu_is_enabled = &fake_menu_is_enabled;
    menus_api.ui_menu_is_checked = &fake_menu_is_checked;

    KUA_HostApi action_host{};
    action_host.abi_version = KUA_EXTENSION_ABI_V1;
    action_host.host_build_tag = "embedded-python-sdk-action-host";
    action_host.editor_kind = KUA_EDITOR_SCHEMATIC;
    action_host.core = &core_api;
    action_host.editor = &editor_api;
    action_host.windows = &windows_api;
    action_host.docking = &docking_api;
    action_host.menus = &menus_api;
    action_host.properties = &properties_api;

    KUA_HostApi sheet_host{};
    sheet_host.abi_version = KUA_EXTENSION_ABI_V1;
    sheet_host.host_build_tag = "embedded-python-sdk-sheet-host";
    sheet_host.editor_kind = KUA_EDITOR_PCB;
    sheet_host.core = &core_api;
    sheet_host.editor = &editor_api;
    sheet_host.windows = &windows_api;
    sheet_host.docking = &docking_api;
    sheet_host.menus = &menus_api;
    sheet_host.properties = &properties_api;

    kua::embedded_python::plugin_runtime runtime;

    runtime.load_plugin(kActionPluginId, kActionModuleName, KUA_ACTION_PLUGIN_PATH, &action_host);
    runtime.load_plugin(kSheetPluginId, kSheetModuleName, KUA_SHEET_PLUGIN_PATH, &sheet_host);
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});
    runtime.set_editor_context(kSheetPluginId, KUA_EditorContext{KUA_EDITOR_PCB, 202});

    require(runtime.plugin_count() == 2, "runtime did not register both existing example plugins");

    // Confirm the SDK facade is generated and exercised in each plugin's own-GIL subinterpreter.
    // Also confirm each Python extension module is the same dual-entry-point binary
    // whose KUA_GetExtension descriptor was loaded first by the native loader.
    require(runtime.call<std::string>(kActionPluginId, "plugin_id") == kActionPluginId,
            "action-inventory example reported a different extension identity");
    require(runtime.call<std::string>(kSheetPluginId, "plugin_id") == kSheetPluginId,
            "schematic-sheet-paths example reported a different extension identity");

    require(runtime.call<std::string>(kActionPluginId, "native_api_family") == "native action descriptors",
            "action-inventory example module returned the wrong KUA API family");
    require(runtime.call<std::string>(kSheetPluginId, "native_api_family") == "schematic sheet-instance paths",
            "schematic-sheet-paths example module returned the wrong KUA API family");

    require(runtime.call<std::int64_t>(kActionPluginId, "native_operation", 5, 17) == 22,
            "action-inventory example native operation returned an incorrect result");
    require(runtime.call<std::int64_t>(kSheetPluginId, "native_operation", 5, 3) == 15,
            "schematic-sheet-paths example native operation returned an incorrect result");

    require(runtime.call<std::string>(kActionPluginId, "format_value", "action", 7) == "action:7",
            "action-inventory module did not convert C++ string and integer arguments");
    require(runtime.call<std::string>(kSheetPluginId, "format_value", "sheet", 9) == "sheet:9",
            "schematic-sheet-paths module did not convert C++ string and integer arguments");

    const std::string scoped_family = runtime.with_interpreter(kSheetPluginId, [](pybind11::module_& module) {
        return module.attr("native_api_family")().cast<std::string>();
    });
    require(scoped_family == "schematic sheet-instance paths",
            "with_interpreter did not expose the selected plugin module in its scope");

    // The common built-in 'kua' module is initialized separately inside both
    // subinterpreters. The fixture's Python code imports it and exercises only
    // copied values, opaque tokens and narrow C ABI clients.
    const auto action_context =
        runtime.call<std::pair<std::uint32_t, std::uint64_t>>(kActionPluginId, "sdk_editor_context");
    const auto sheet_context =
        runtime.call<std::pair<std::uint32_t, std::uint64_t>>(kSheetPluginId, "sdk_editor_context");
    require(action_context == std::make_pair(static_cast<std::uint32_t>(KUA_EDITOR_SCHEMATIC), std::uint64_t{101}),
            "action-inventory Python SDK did not receive a copied typed editor context");
    require(sheet_context == std::make_pair(static_cast<std::uint32_t>(KUA_EDITOR_PCB), std::uint64_t{202}),
            "schematic-sheet-paths Python SDK did not receive its own editor context");

    const auto sdk_docs = runtime.call<std::pair<std::string, std::string>>(kActionPluginId, "sdk_documentation");
    require(sdk_docs.first.find("modified") != std::string::npos && sdk_docs.second.find("UTF-8") != std::string::npos,
            "Doxygen documentation was not carried into the generated Python method docstrings");

    using sdk_surface_counts = std::tuple<std::int32_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t>;
    const auto action_surface = runtime.call<sdk_surface_counts>(kActionPluginId, "sdk_generated_surface_parity",
                                                                 std::string(KUA_PYTHON_SDK_STUB_PATH));
    const auto sheet_surface = runtime.call<sdk_surface_counts>(kSheetPluginId, "sdk_generated_surface_parity",
                                                                std::string(KUA_PYTHON_SDK_STUB_PATH));
    constexpr sdk_surface_counts kExpectedSurface{43, 99, 45, 23, 4};
    require(action_surface == kExpectedSurface,
            "action-inventory runtime SDK surface differs from generated class/member/signature/doc declarations");
    require(sheet_surface == kExpectedSurface,
            "schematic-sheet-paths runtime SDK surface differs from generated class/member/signature/doc declarations");
    require(action_surface == sheet_surface,
            "the two plugin subinterpreters expose different generated KUA SDK surfaces");

    using sdk_window_children_result = std::tuple<bool, bool, std::vector<std::uint64_t>, bool, std::int32_t>;
    g_window_children_calls = 0;
    const auto action_children = runtime.call<sdk_window_children_result>(kActionPluginId, "sdk_window_children");
    require(action_children == sdk_window_children_result{true, true, {10101, 10102}, false, 0},
            "action-inventory child-window snapshot did not preserve copied tokens or invalid-parent status");
    require(g_window_children_parent == 101 && g_window_children_calls == 2,
            "action-inventory child-window snapshot did not query and copy using its editor parent");

    g_window_children_calls = 0;
    const auto sheet_children = runtime.call<sdk_window_children_result>(kSheetPluginId, "sdk_window_children");
    require(sheet_children == sdk_window_children_result{true, true, {}, false, 0},
            "schematic-sheet-paths did not distinguish a valid zero-child snapshot from an invalid parent");
    require(g_window_children_parent == 202 && g_window_children_calls == 1,
            "schematic-sheet-paths child-window snapshot did not query its own editor parent");

    using sdk_aui_result = std::tuple<bool, bool, std::uint64_t, bool, std::uint32_t, bool, std::uint64_t, bool,
                                      std::uint64_t, bool, bool>;
    const auto action_aui = runtime.call<sdk_aui_result>(kActionPluginId, "sdk_aui_operations");
    require(action_aui == sdk_aui_result{true, true, 9101, true, 2, true, 1101, true, 1102, false, true},
            "action-inventory Python AUI client did not preserve manager/count/pane tokens or invalid sentinels");
    require(g_aui_last_window == 101 && g_aui_last_manager == 9101 && g_aui_last_index == 99,
            "action-inventory Python AUI client did not forward editor, manager and pane index values");

    const auto sheet_aui = runtime.call<sdk_aui_result>(kSheetPluginId, "sdk_aui_operations");
    require(sheet_aui == sdk_aui_result{true, true, 9202, true, 0, false, 0, false, 0, false, true},
            "schematic-sheet-paths Python AUI client did not distinguish a valid zero-pane manager");
    require(g_aui_last_window == 202 && g_aui_last_manager == 9202 && g_aui_last_index == 99,
            "schematic-sheet-paths Python AUI client forwarded incorrect editor/manager/index values");

    require(runtime.call<bool>(kActionPluginId, "sdk_menu_operations"),
            "action-inventory Python menu snapshot fixture failed");
    require(g_menu_last_frame == 101 && g_menu_last_bar == 8101 && g_menu_last_menu == 8110 && g_menu_last_index == 1 &&
                g_menu_last_command == 99,
            "action-inventory Python menu client did not forward frame, bar, menu, index or command ID values");

    require(runtime.call<bool>(kSheetPluginId, "sdk_menu_operations"),
            "schematic-sheet-paths Python menu snapshot fixture failed");
    require(g_menu_last_frame == 202 && g_menu_last_bar == 8202 && g_menu_last_menu == 0 && g_menu_last_index == 0,
            "schematic-sheet-paths Python menu client did not preserve the empty menu-bar snapshot");

    require(runtime.call<bool>(kActionPluginId, "sdk_property_operations"),
            "action-inventory Python Properties value operations failed");
    require(g_properties_last_frame == 101 && g_properties_last_panel == UINT64_C(9301) &&
                g_properties_last_grid == UINT64_C(9401) && g_properties_last_name == "missing" &&
                g_properties_last_text == "action-updated",
            "action-inventory Python Properties client did not preserve editor/panel/grid identity or string updates");

    require(runtime.call<bool>(kSheetPluginId, "sdk_property_operations"),
            "schematic-sheet-paths Python Properties value operations failed");
    require(g_properties_last_frame == 202 && g_properties_last_panel == UINT64_C(9302) &&
                g_properties_last_grid == UINT64_C(9402) && g_properties_last_name == "missing" &&
                g_properties_last_text == "board-updated",
            "schematic-sheet-paths Python Properties client did not preserve its own editor/panel/grid identity");
    require(g_properties_last_grid == UINT64_C(9402) && g_properties_last_name == "status" &&
                g_properties_last_attribute == "unit" && g_properties_attribute_cleared,
            "schematic-sheet-paths Properties client did not forward label/help/typed-attribute operations");

    using sdk_window_result = std::tuple<bool, bool, std::uint64_t, std::int32_t, std::int32_t, std::int32_t,
                                         std::int32_t, std::int32_t, bool>;
    const auto action_windows = runtime.call<sdk_window_result>(kActionPluginId, "sdk_window_operations");
    require(action_windows == sdk_window_result{true, true, 1101, 1, 0, 1, 1, -1, true},
            "action-inventory Python window client returned incorrect handles or operation results");
    require(g_window_parent == 101 && g_window_kind == KUA_UI_WINDOW_PANEL && g_window_id == -1 &&
                g_window_style == 23 && g_window_create_text == "Python-created KUA child" &&
                g_window_set_text == "Updated Python child",
            "action-inventory Python window client did not forward its native construction/text values");

    const auto sheet_windows = runtime.call<sdk_window_result>(kSheetPluginId, "sdk_window_operations");
    require(sheet_windows == sdk_window_result{true, true, 1202, 1, 0, 1, 1, -1, true},
            "schematic-sheet-paths Python window client returned incorrect handles or operation results");
    require(g_window_parent == 202 && g_window_kind == KUA_UI_WINDOW_PANEL && g_window_id == -1 &&
                g_window_style == 23 && g_window_create_text == "Python-created KUA child" &&
                g_window_set_text == "Updated Python child",
            "schematic-sheet-paths Python window client did not forward its native construction/text values");

    using sdk_sizer_result = std::tuple<bool, bool, bool, std::uint64_t, std::uint64_t, bool, std::int32_t,
                                        std::int32_t, std::int32_t, std::int32_t>;
    // Exercise native sizer composition and window layout independently in both plugin interpreters.
    const auto action_sizers = runtime.call<sdk_sizer_result>(kActionPluginId, "sdk_sizer_operations");
    require(action_sizers == sdk_sizer_result{true, true, true, UINT64_C(0x5001), UINT64_C(0x5002), true, 1, 1, 1, 1},
            "action-inventory Python sizer client did not preserve handles, ownership calls or layout status");
    require(g_window_parent == 1101 && g_window_kind == KUA_UI_WINDOW_STATIC_TEXT &&
                g_window_create_text == "Sizer-managed label" && g_window_layout_last == 1101,
            "action-inventory sizer fixture did not create its child under the panel or lay out the panel");

    const auto sheet_sizers = runtime.call<sdk_sizer_result>(kSheetPluginId, "sdk_sizer_operations");
    require(sheet_sizers == sdk_sizer_result{true, true, true, UINT64_C(0x5003), UINT64_C(0x5004), true, 1, 1, 1, 0},
            "schematic-sheet-paths Python sizer client did not preserve handles, ownership calls or no-change layout");
    require(g_window_parent == 1202 && g_window_kind == KUA_UI_WINDOW_STATIC_TEXT &&
                g_window_create_text == "Sizer-managed label" && g_window_layout_last == 1202,
            "schematic-sheet-paths sizer fixture did not create its child under the panel or lay out the panel");

    require(g_sizer_create_history.size() == 4 &&
                g_sizer_create_history[0] == sizer_create_record{KUA_UI_SIZER_BOX, 0x0008, 0, 0, 0, 0} &&
                g_sizer_create_history[1] == sizer_create_record{KUA_UI_SIZER_FLEX_GRID, 0, 0, 1, 12, 4} &&
                g_sizer_create_history[2] == sizer_create_record{KUA_UI_SIZER_BOX, 0x0008, 0, 0, 0, 0} &&
                g_sizer_create_history[3] == sizer_create_record{KUA_UI_SIZER_FLEX_GRID, 0, 0, 1, 12, 4},
            "Python sizer client did not forward exact box/grid creation values");
    require(g_sizer_add_history.size() == 4 &&
                g_sizer_add_history[0] == sizer_add_record{UINT64_C(0x5002), 2101, 1, 0x2000, 5} &&
                g_sizer_add_history[1] == sizer_add_record{UINT64_C(0x5002), UINT64_C(0x5001), 0, 0x2000, 0} &&
                g_sizer_add_history[2] == sizer_add_record{UINT64_C(0x5004), 2202, 1, 0x2000, 5} &&
                g_sizer_add_history[3] == sizer_add_record{UINT64_C(0x5004), UINT64_C(0x5003), 0, 0x2000, 0},
            "Python sizer client did not forward window/sizer children, flags, proportions or borders");
    require(g_sizer_root_history == std::vector<sizer_root_record>{{1101, UINT64_C(0x5002)}, {1202, UINT64_C(0x5004)}},
            "Python sizer client did not attach each root sizer to the matching panel");

    // Exercise native notebook ownership and page lifecycle in each editor's own subinterpreter.
    // The smoke fixture returns a boolean only after validating every notebook lifecycle invariant.
    require(runtime.call<bool>(kActionPluginId, "sdk_notebook_operations"),
            "action-inventory Python notebook client did not preserve page lifecycle semantics");
    require(runtime.call<bool>(kSheetPluginId, "sdk_notebook_operations"),
            "schematic-sheet-paths Python notebook client did not preserve page lifecycle semantics");

    require(g_notebooks.size() == 2 && g_notebooks.at(1301).pages.empty() && g_notebooks.at(1301).labels.empty() &&
                g_notebooks.at(1402).pages.empty() && g_notebooks.at(1402).labels.empty(),
            "notebook page state leaked between editor/plugin fixtures or failed to delete its final page");
    require(g_live_windows.find(2302) != g_live_windows.end() && g_live_windows.find(2402) != g_live_windows.end(),
            "RemovePage destroyed a detached page window that should remain alive");
    require(g_live_windows.find(2301) == g_live_windows.end() && g_live_windows.find(2401) == g_live_windows.end(),
            "DeletePage failed to invalidate the deleted page window handles");

    const auto action_versions =
        runtime.call<std::pair<std::int32_t, std::uint32_t>>(kActionPluginId, "sdk_api_versions");
    const auto sheet_versions =
        runtime.call<std::pair<std::int32_t, std::uint32_t>>(kSheetPluginId, "sdk_api_versions");
    require(action_versions == std::make_pair(1, KUA_EXTENSION_ABI_V1),
            "action plugin Python SDK and host ABI versions were not exposed independently");
    require(sheet_versions == std::make_pair(1, KUA_EXTENSION_ABI_V1),
            "sheet plugin Python SDK version leaked or did not match the host ABI");

    const auto action_metadata =
        runtime.call<std::tuple<std::uint32_t, std::string, std::uint32_t>>(kActionPluginId, "sdk_host_metadata");
    const auto sheet_metadata =
        runtime.call<std::tuple<std::uint32_t, std::string, std::uint32_t>>(kSheetPluginId, "sdk_host_metadata");
    require(action_metadata == std::make_tuple(KUA_EXTENSION_ABI_V1, "embedded-python-sdk-action-host",
                                               static_cast<std::uint32_t>(KUA_EDITOR_SCHEMATIC)),
            "action-inventory host metadata was not copied into its Python facade");
    require(sheet_metadata == std::make_tuple(KUA_EXTENSION_ABI_V1, "embedded-python-sdk-sheet-host",
                                              static_cast<std::uint32_t>(KUA_EDITOR_PCB)),
            "schematic-sheet-paths host metadata leaked from another plugin");

    const auto action_path = runtime.call<std::pair<std::int32_t, std::string>>(kActionPluginId, "sdk_document_path");
    const auto sheet_path = runtime.call<std::pair<std::int32_t, std::string>>(kSheetPluginId, "sdk_document_path");
    require(action_path ==
                std::make_pair(static_cast<std::int32_t>(std::string("/project/action-\xCE\xA9.kicad_sch").size()),
                               std::string("/project/action-\xCE\xA9.kicad_sch")),
            "action-inventory Python SDK did not copy the UTF-8 document path or preserve its byte length");
    require(sheet_path == std::make_pair(static_cast<std::int32_t>(std::string("/project/board.kicad_pcb").size()),
                                         std::string("/project/board.kicad_pcb")),
            "schematic-sheet-paths Python SDK did not return its own document path");

    require(runtime.call<std::int32_t>(kActionPluginId, "sdk_selection_count") == 2,
            "action plugin Python SDK returned an incorrect native selection count");
    require(runtime.call<std::int32_t>(kSheetPluginId, "sdk_selection_count") == 1,
            "sheet plugin Python SDK returned an incorrect native selection count");

    using selection_result = kua::python_sdk::SelectionItemResult;
    const auto action_item = runtime.call<selection_result>(kActionPluginId, "sdk_selection_item_at", 0);
    require(action_item.status == 1 && action_item.has_item,
            "action plugin did not return a copied selected-item identity");
    require(action_item.item.uuid == "selection-symbol-001" && action_item.item.item_class == "SCH_SYMBOL" &&
                action_item.item.document_uuid == "schematic-root-001" && action_item.item.sheet_path == "/root/1",
            "action plugin selected-item value did not preserve the four UTF-8 identity fields");

    const auto sheet_item = runtime.call<selection_result>(kSheetPluginId, "sdk_selection_item_at", 0);
    require(sheet_item.status == 1 && sheet_item.has_item,
            "sheet plugin did not return a copied selected-item identity");
    require(sheet_item.item.uuid == "selection-track-001" && sheet_item.item.item_class == "PCB_TRACK" &&
                sheet_item.item.document_uuid == "board-root-001" && sheet_item.item.sheet_path.empty(),
            "sheet plugin selection identity did not preserve PCB document/sheet semantics");

    const auto invalid_selection = runtime.call<selection_result>(kActionPluginId, "sdk_selection_item_at", 99);
    require(invalid_selection.status == -1 && !invalid_selection.has_item,
            "invalid selection index did not preserve the C ABI error without returning a partial value");

    require(runtime.call<std::int32_t>(kActionPluginId, "sdk_document_is_modified") == 1,
            "Python editor client did not preserve the modified-state value 1");
    require(runtime.call<std::int32_t>(kSheetPluginId, "sdk_document_is_modified") == 0,
            "Python editor client coerced the clean-state value 0");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 999});
    require(runtime.call<std::int32_t>(kActionPluginId, "sdk_document_is_modified") == -1,
            "Python editor client did not preserve the invalid/stale-handle value -1");
    require(runtime.call<std::pair<std::int32_t, std::string>>(kActionPluginId, "sdk_document_path").first == -1,
            "Python editor client did not preserve an invalid document-path result");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});

    runtime.call<void>(kActionPluginId, "sdk_log", 2, "action plugin Python SDK log");
    runtime.call<void>(kSheetPluginId, "sdk_log", 3, "sheet plugin Python SDK log");
    {
        std::lock_guard lock(g_log_mutex);
        require(g_log_messages.size() == 2, "Python core client did not forward both log calls");
        require(g_log_messages[0] == std::make_pair(2, std::string("action plugin Python SDK log")),
                "action plugin log message or severity was changed");
        require(g_log_messages[1] == std::make_pair(3, std::string("sheet plugin Python SDK log")),
                "sheet plugin log message or severity was changed");
    }

    require(runtime.call<std::int64_t>(kActionPluginId, "sdk_increment") == 1,
            "action plugin Python helper module did not start with a fresh module state");
    require(runtime.call<std::int64_t>(kSheetPluginId, "sdk_increment") == 1,
            "sheet plugin imported another interpreter's Python helper module state");
    require(runtime.call<std::int64_t>(kActionPluginId, "sdk_increment") == 2,
            "action plugin Python helper module did not preserve its local state");

    // A void invocation is useful for setters and lifecycle operations; its
    // Python return object is discarded while the correct interpreter is active.
    runtime.call<void>(kActionPluginId, "set_counter", 7);
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 8,
            "void invocation did not execute a Python setter");
    runtime.call<void>(kActionPluginId, "set_counter", 0);

    // The function object and its captured state are created separately by
    // PYBIND11_MODULE in each subinterpreter. They must not be shared.
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 1,
            "action-inventory example did not start with its own module counter");
    require(runtime.call<std::int64_t>(kSheetPluginId, "next_counter") == 1,
            "schematic-sheet-paths example did not start with its own module counter");
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 2,
            "action-inventory module state did not persist within its interpreter");

    bool python_exception_contained = false;
    try {
        (void)runtime.call<std::int64_t>(kSheetPluginId, "raise_error");
    } catch (const std::runtime_error& error) {
        python_exception_contained =
            std::string(error.what()).find("expected schematic-sheet-paths example exception") != std::string::npos;
    }
    require(python_exception_contained, "native exception was not translated and contained by the plugin runtime");

    // Exercise both plugin interpreters at once from independent native
    // worker threads. Each call activates the correct interpreter/GIL;
    // no Python objects or exception objects cross the thread boundary.
    std::atomic<int> failures{};
    constexpr int kCallsPerPlugin = 96;
    std::thread action_worker([&] {
        run_worker(
            [&] {
                require(runtime.call<std::int32_t>(kActionPluginId, "sdk_document_is_modified") == -1,
                        "Python editor client failed to preserve the host's off-GUI-thread rejection");
                require(runtime.call<std::int32_t>(kActionPluginId, "sdk_selection_count") == -1,
                        "Python selection client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kActionPluginId, "sdk_aui_thread_guard"),
                        "Python AUI client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kActionPluginId, "sdk_menu_thread_guard"),
                        "Python menu client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kActionPluginId, "sdk_property_thread_guard"),
                        "Python Properties client failed to preserve off-GUI-thread rejection");
                const auto selection = runtime.call<selection_result>(kActionPluginId, "sdk_selection_item_at", 0);
                if (selection.status != -1 || selection.has_item)
                    throw std::runtime_error("Python selection identity did not preserve off-GUI-thread rejection");
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call<std::int64_t>(kActionPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 3))
                        throw std::runtime_error("action-inventory interpreter counter was not sequential");
                }
            },
            failures);
    });
    std::thread sheet_worker([&] {
        run_worker(
            [&] {
                require(runtime.call<std::int32_t>(kSheetPluginId, "sdk_document_is_modified") == -1,
                        "sheet Python editor client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kSheetPluginId, "sdk_aui_thread_guard"),
                        "sheet Python AUI client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kSheetPluginId, "sdk_menu_thread_guard"),
                        "sheet Python menu client failed to preserve off-GUI-thread rejection");
                require(runtime.call<bool>(kSheetPluginId, "sdk_property_thread_guard"),
                        "sheet Python Properties client failed to preserve off-GUI-thread rejection");
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call<std::int64_t>(kSheetPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 2))
                        throw std::runtime_error("schematic-sheet-paths interpreter counter was not sequential");
                }
            },
            failures);
    });

    action_worker.join();
    sheet_worker.join();

    require(failures.load(std::memory_order_relaxed) == 0,
            "concurrent native worker calls failed or crossed plugin interpreter state");
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == kCallsPerPlugin + 3,
            "action-inventory final interpreter counter is incorrect");
    require(runtime.call<std::int64_t>(kSheetPluginId, "next_counter") == kCallsPerPlugin + 2,
            "schematic-sheet-paths final interpreter counter is incorrect");

    runtime.unload_plugin(kSheetPluginId);
    require(runtime.plugin_count() == 1, "schematic-sheet-paths interpreter did not unload");
    runtime.unload_plugin(kActionPluginId);
    require(runtime.plugin_count() == 0, "action-inventory interpreter did not unload");

    std::cout << "PASS existing KUA C example plugins: native loading, CPython extension import, "
                 "own-GIL module isolation, concurrent worker calls, exception containment and teardown\n";
}

} // namespace

int main()
{
    try {
        verify_example_plugins();
        std::cout << "PASS embedded CPython KUA plugin runtime integration probe\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL embedded CPython KUA plugin runtime integration probe: " << error.what() << '\n';
        return 1;
    }
}

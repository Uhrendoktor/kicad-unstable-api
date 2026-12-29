#include <kicad_unstable_api/plugin_metadata.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern "C" const KUA_ExtensionApi* KUA_GetExtension(uint32_t requested_abi);

namespace
{
constexpr uint64_t kEditorFrame = UINT64_C(0x100);
constexpr uint64_t kObserverToken = UINT64_C(0x200);
constexpr uint64_t kFirstWindowHandle = UINT64_C(0x1000);

std::vector<std::string> g_calls;
uint64_t g_next_handle = kFirstWindowHandle;
KUA_UiWindowEventCallback g_window_callback = nullptr;
void* g_window_callback_data = nullptr;
int32_t g_notebook_page_count = 0;
int32_t g_notebook_selection = 0;
std::string g_notebook_page_text;
int32_t g_list_column_count = 0;
int32_t g_list_item_count = 0;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            std::fprintf(stderr, "check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);                       \
            return __LINE__;                                                                                           \
        }                                                                                                              \
    } while (false)

void record(const char* operation) { g_calls.emplace_back(operation); }

void copy_utf8(char* destination, uint32_t capacity, const char* value)
{
    if (!destination || capacity == 0)
        return;

    const size_t length = std::min(static_cast<size_t>(capacity - 1), std::strlen(value));
    std::memcpy(destination, value, length);
    destination[length] = '\0';
}

void host_log(int32_t, const char*) { record("log"); }

uint64_t window_observe(uint64_t editor_frame, KUA_UiWindowEventCallback callback, void* user_data)
{
    record("observe");
    if (editor_frame != kEditorFrame || !callback || !user_data)
        return 0;

    g_window_callback = callback;
    g_window_callback_data = user_data;
    return kObserverToken;
}

int32_t window_unobserve(uint64_t token)
{
    record("unobserve");
    return token == kObserverToken ? 1 : -1;
}

uint64_t window_create(uint64_t, uint32_t, int32_t, const char*, int32_t)
{
    record("create");
    return g_next_handle++;
}

int32_t window_destroy(uint64_t)
{
    record("destroy");
    return 1;
}

int32_t window_set_position(uint64_t, int32_t, int32_t)
{
    record("set_position");
    return 1;
}

int32_t window_set_size(uint64_t, int32_t, int32_t)
{
    record("set_size");
    return 1;
}

int32_t window_set_text(uint64_t, const char*)
{
    record("set_text");
    return 1;
}

int32_t window_show(uint64_t, int32_t)
{
    record("show");
    return 1;
}

int32_t window_raise(uint64_t)
{
    record("raise");
    return 1;
}

int32_t window_enable(uint64_t, int32_t)
{
    record("enable");
    return 1;
}

int32_t window_set_focus(uint64_t)
{
    record("set_focus");
    return 1;
}

int32_t window_get_size(uint64_t, int32_t* width, int32_t* height)
{
    record("get_size");
    if (!width || !height)
        return -1;
    *width = 380;
    *height = 160;
    return 1;
}

int32_t window_get_position(uint64_t, int32_t* x, int32_t* y)
{
    record("get_position");
    if (!x || !y)
        return -1;
    *x = 24;
    *y = 24;
    return 1;
}

uint64_t sizer_create(uint32_t, int32_t, int32_t, int32_t, int32_t, int32_t)
{
    record("sizer_create");
    return g_next_handle++;
}

int32_t sizer_add(uint64_t, uint64_t, int32_t, int32_t, int32_t)
{
    record("sizer_add");
    return 1;
}

int32_t window_set_sizer(uint64_t, uint64_t)
{
    record("set_sizer");
    return 1;
}

int32_t window_layout(uint64_t)
{
    record("layout");
    return 1;
}

int32_t notebook_add_page(uint64_t, uint64_t, const char*, int32_t select)
{
    record("notebook_add_page");
    ++g_notebook_page_count;
    if (select)
        g_notebook_selection = g_notebook_page_count - 1;
    return 1;
}

int32_t notebook_insert_page(uint64_t, uint32_t index, uint64_t, const char*, int32_t select)
{
    record("notebook_insert_page");
    ++g_notebook_page_count;
    if (select)
        g_notebook_selection = static_cast<int32_t>(index);
    return 1;
}

int32_t notebook_get_page_count(uint64_t)
{
    record("notebook_get_page_count");
    return g_notebook_page_count;
}

int32_t notebook_get_selection(uint64_t)
{
    record("notebook_get_selection");
    return g_notebook_selection;
}

uint64_t notebook_get_page(uint64_t, uint32_t index)
{
    record("notebook_get_page");
    return kFirstWindowHandle + 100 + index;
}

int32_t notebook_set_page_text(uint64_t, uint32_t, const char* text)
{
    record("notebook_set_page_text");
    g_notebook_page_text = text ? text : "";
    return 1;
}

int32_t notebook_get_page_text(uint64_t, uint32_t, char* buffer, uint32_t capacity)
{
    record("notebook_get_page_text");
    if (!buffer || capacity == 0)
        return -1;
    copy_utf8(buffer, capacity, g_notebook_page_text.c_str());
    return 1;
}

int32_t notebook_set_selection(uint64_t, int32_t index)
{
    record("notebook_set_selection");
    g_notebook_selection = index;
    return 1;
}

int32_t notebook_remove_page(uint64_t, uint32_t)
{
    record("notebook_remove_page");
    if (g_notebook_page_count <= 0)
        return -1;
    --g_notebook_page_count;
    g_notebook_selection = 0;
    return 1;
}

int32_t notebook_delete_page(uint64_t, uint32_t)
{
    record("notebook_delete_page");
    if (g_notebook_page_count <= 0)
        return -1;
    --g_notebook_page_count;
    g_notebook_selection = 0;
    return 1;
}

int32_t text_ctrl_set_value(uint64_t, const char*)
{
    record("text_ctrl_set_value");
    return 1;
}

int32_t text_ctrl_get_value(uint64_t, char* buffer, uint32_t capacity)
{
    record("text_ctrl_get_value");
    if (!buffer || capacity == 0)
        return -1;
    copy_utf8(buffer, capacity, "Updated through the test host");
    return 1;
}

int32_t check_box_set_value(uint64_t, int32_t)
{
    record("check_box_set_value");
    return 1;
}

int32_t check_box_get_value(uint64_t)
{
    record("check_box_get_value");
    return 1;
}

int32_t choice_clear(uint64_t)
{
    record("choice_clear");
    return 1;
}

int32_t choice_append(uint64_t, const char*)
{
    record("choice_append");
    return 1;
}

int32_t choice_set_selection(uint64_t, int32_t)
{
    record("choice_set_selection");
    return 1;
}

int32_t choice_get_count(uint64_t)
{
    record("choice_get_count");
    return 2;
}

int32_t choice_get_selection(uint64_t)
{
    record("choice_get_selection");
    return 1;
}

int32_t list_ctrl_append_column(uint64_t, const char*, int32_t)
{
    record("list_ctrl_append_column");
    return g_list_column_count++;
}

int32_t list_ctrl_insert_item(uint64_t, uint32_t index, const char*)
{
    record("list_ctrl_insert_item");
    ++g_list_item_count;
    return static_cast<int32_t>(index);
}

int32_t list_ctrl_set_item_text(uint64_t, uint32_t, uint32_t, const char*)
{
    record("list_ctrl_set_item_text");
    return 1;
}

int32_t list_ctrl_get_item_text(uint64_t, uint32_t, uint32_t, char* buffer, uint32_t capacity)
{
    record("list_ctrl_get_item_text");
    if (!buffer || capacity == 0)
        return -1;
    copy_utf8(buffer, capacity, "10k");
    return 1;
}

int32_t list_ctrl_delete_item(uint64_t, uint32_t)
{
    record("list_ctrl_delete_item");
    if (g_list_item_count <= 0)
        return -1;
    --g_list_item_count;
    return 1;
}

int32_t list_ctrl_delete_all_items(uint64_t)
{
    record("list_ctrl_delete_all_items");
    g_list_item_count = 0;
    return 1;
}

int32_t list_ctrl_get_item_count(uint64_t)
{
    record("list_ctrl_get_item_count");
    return g_list_item_count;
}

int32_t list_ctrl_set_item_selected(uint64_t, uint32_t, int32_t)
{
    record("list_ctrl_set_item_selected");
    return 1;
}

int32_t list_ctrl_get_selected_item(uint64_t)
{
    record("list_ctrl_get_selected_item");
    return 1;
}

int32_t choice_get_string_selection(uint64_t, char* buffer, uint32_t capacity)
{
    record("choice_get_string_selection");
    if (!buffer || capacity == 0)
        return -1;
    copy_utf8(buffer, capacity, "PCB Editor");
    return 1;
}

size_t find_call(const char* name)
{
    const auto found = std::find(g_calls.begin(), g_calls.end(), name);
    return found == g_calls.end() ? g_calls.size() : static_cast<size_t>(found - g_calls.begin());
}

int32_t count_call(const char* name) { return static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), name)); }

} // namespace

int main()
{
    KUA_CoreApi core{};
    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.log = &host_log;

    KUA_WindowsApi windows{};
    windows.ui_window_observe = &window_observe;
    windows.ui_window_unobserve = &window_unobserve;
    windows.ui_window_create = &window_create;
    windows.ui_window_destroy = &window_destroy;
    windows.ui_window_set_position = &window_set_position;
    windows.ui_window_set_size = &window_set_size;
    windows.ui_window_set_text = &window_set_text;
    windows.ui_window_show = &window_show;
    windows.ui_window_raise = &window_raise;
    windows.ui_window_enable = &window_enable;
    windows.ui_window_set_focus = &window_set_focus;
    windows.ui_window_get_size = &window_get_size;
    windows.ui_window_get_position = &window_get_position;
    windows.ui_sizer_create = &sizer_create;
    windows.ui_sizer_add = &sizer_add;
    windows.ui_window_set_sizer = &window_set_sizer;
    windows.ui_window_layout = &window_layout;
    windows.ui_notebook_add_page = &notebook_add_page;
    windows.ui_notebook_insert_page = &notebook_insert_page;
    windows.ui_notebook_get_page_count = &notebook_get_page_count;
    windows.ui_notebook_get_selection = &notebook_get_selection;
    windows.ui_notebook_get_page = &notebook_get_page;
    windows.ui_notebook_set_page_text = &notebook_set_page_text;
    windows.ui_notebook_get_page_text = &notebook_get_page_text;
    windows.ui_notebook_set_selection = &notebook_set_selection;
    windows.ui_notebook_remove_page = &notebook_remove_page;
    windows.ui_notebook_delete_page = &notebook_delete_page;
    windows.ui_text_ctrl_set_value = &text_ctrl_set_value;
    windows.ui_text_ctrl_get_value = &text_ctrl_get_value;
    windows.ui_check_box_set_value = &check_box_set_value;
    windows.ui_check_box_get_value = &check_box_get_value;
    windows.ui_choice_clear = &choice_clear;
    windows.ui_choice_append = &choice_append;
    windows.ui_choice_set_selection = &choice_set_selection;
    windows.ui_choice_get_count = &choice_get_count;
    windows.ui_choice_get_selection = &choice_get_selection;
    windows.ui_choice_get_string_selection = &choice_get_string_selection;
    windows.ui_list_ctrl_append_column = &list_ctrl_append_column;
    windows.ui_list_ctrl_insert_item = &list_ctrl_insert_item;
    windows.ui_list_ctrl_set_item_text = &list_ctrl_set_item_text;
    windows.ui_list_ctrl_get_item_text = &list_ctrl_get_item_text;
    windows.ui_list_ctrl_delete_item = &list_ctrl_delete_item;
    windows.ui_list_ctrl_delete_all_items = &list_ctrl_delete_all_items;
    windows.ui_list_ctrl_get_item_count = &list_ctrl_get_item_count;
    windows.ui_list_ctrl_set_item_selected = &list_ctrl_set_item_selected;
    windows.ui_list_ctrl_get_selected_item = &list_ctrl_get_selected_item;

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    host.windows = &windows;

    const KUA_ExtensionApi* extension = KUA_GetExtension(KUA_EXTENSION_ABI_V1);
    CHECK(extension != nullptr);
    CHECK(extension->initialize != nullptr);
    CHECK(extension->on_editor_window_created != nullptr);
    CHECK(extension->on_editor_reset != nullptr);
    CHECK(extension->shutdown != nullptr);
    CHECK(extension->initialize(&host) != 0);

    KUA_EditorContext context{};
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = kEditorFrame;

    extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(g_window_callback_data != nullptr);
    CHECK(find_call("observe") < find_call("create"));

    // A reset for another editor must not release this editor's child panel.
    const size_t before_mismatched_reset = g_calls.size();
    extension->on_editor_reset(KUA_EDITOR_PCB);
    CHECK(g_calls.size() == before_mismatched_reset);

    // Normal reset removes the observer first, then destroys the child panel.
    extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(find_call("unobserve") < find_call("destroy"));
    CHECK(find_call("unobserve") < g_calls.size());
    CHECK(find_call("destroy") < g_calls.size());

#if KUA_C11_SAMPLE_LIFECYCLE_KIND == 1
    CHECK(count_call("create") == 3);
    CHECK(count_call("sizer_create") == 1);
    CHECK(count_call("sizer_add") == 2);
    CHECK(count_call("set_sizer") == 1);
    CHECK(count_call("layout") == 1);
#elif KUA_C11_SAMPLE_LIFECYCLE_KIND == 2
    CHECK(count_call("create") == 4);
    CHECK(count_call("notebook_add_page") == 2);
    CHECK(count_call("notebook_insert_page") == 1);
    CHECK(count_call("notebook_remove_page") == 1);
    CHECK(count_call("notebook_delete_page") == 1);
    CHECK(count_call("notebook_get_page_text") == 1);
    CHECK(g_notebook_page_count == 1);
#elif KUA_C11_SAMPLE_LIFECYCLE_KIND == 3
    CHECK(count_call("create") == 6);
    CHECK(count_call("text_ctrl_set_value") == 1);
    CHECK(count_call("check_box_set_value") == 1);
    CHECK(count_call("choice_append") == 2);
    CHECK(count_call("get_size") == 1);
    CHECK(count_call("get_position") == 1);
    CHECK(count_call("set_focus") == 1);
    CHECK(count_call("list_ctrl_append_column") == 2);
    CHECK(count_call("list_ctrl_insert_item") == 2);
    CHECK(count_call("list_ctrl_set_item_text") == 1);
    CHECK(count_call("list_ctrl_get_item_text") == 1);
    CHECK(count_call("list_ctrl_set_item_selected") == 1);
    CHECK(count_call("list_ctrl_get_selected_item") == 1);
    CHECK(count_call("list_ctrl_get_item_count") == 2);
    CHECK(count_call("list_ctrl_delete_item") == 1);
    CHECK(count_call("list_ctrl_delete_all_items") == 1);
    CHECK(g_list_column_count == 2);
    CHECK(g_list_item_count == 0);
#else
#error "KUA_C11_SAMPLE_LIFECYCLE_KIND must select one of the compiled C11 sample modules"
#endif

    // A second frame is now created and observed independently.
    g_window_callback = nullptr;
    g_window_callback_data = nullptr;
    extension->on_editor_window_created(&context);
    CHECK(g_window_callback != nullptr);
    CHECK(g_window_callback_data != nullptr);
    const int32_t unobserve_before_destroy_event =
        static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), "unobserve"));
    const int32_t destroy_before_destroy_event =
        static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), "destroy"));

    // Unrelated notifications are ignored and do not release the live frame.
    g_window_callback(kEditorFrame + 1, KUA_UI_WINDOW_DESTROYING, g_window_callback_data);
    g_window_callback(kEditorFrame, KUA_UI_WINDOW_SHOWN, g_window_callback_data);
    extension->on_editor_reset(KUA_EDITOR_PCB);
    CHECK(static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), "unobserve")) ==
          unobserve_before_destroy_event);
    CHECK(static_cast<int32_t>(std::count(g_calls.begin(), g_calls.end(), "destroy")) == destroy_before_destroy_event);

    // The parent-frame DESTROYING callback clears copied handles only. The parent
    // owns child destruction, so neither the observer nor child panel is destroyed here.
    const size_t before_frame_destroy = g_calls.size();
    g_window_callback(kEditorFrame, KUA_UI_WINDOW_DESTROYING, g_window_callback_data);
    CHECK(g_calls.size() == before_frame_destroy);
    extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_calls.size() == before_frame_destroy);

    // Final host shutdown must not call UI functions after normal callbacks are disabled.
    extension->shutdown();
    CHECK(g_calls.size() == before_frame_destroy);
    return 0;
}

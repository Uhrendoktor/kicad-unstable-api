/* Pinned clang-format pass requested by the PR source workflow. */
/*
 * Compile the real window-hierarchy inspector with its opt-in Symbol Editor
 * branch enabled and verify that it uses only the returned opaque root handle.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR 1
#define static
#include "../../examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c"
#undef static

typedef enum CallKind
{
    CALL_SYMBOL_EDITOR_OPEN = 1,
    CALL_TOP_LEVEL_ENUMERATE,
    CALL_CHILD_ENUMERATE,
    CALL_CLASS_NAME,
    CALL_SIZE,
    CALL_POSITION
} CallKind;

typedef struct RecordedCall
{
    CallKind kind;
    uint64_t first;
    uint64_t second;
} RecordedCall;

static RecordedCall g_calls[16];
static size_t g_call_count;
static char g_logs[16][256];
static size_t g_log_count;
static uint64_t g_open_result;
static uint64_t g_symbol_editor_root = UINT64_C(0x900);
static uint64_t g_top_level_window = UINT64_C(0x901);

#define CHECK(condition)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            (void)fprintf(stderr, "check failed at %s:%d: %s\\n", __FILE__, __LINE__, #condition);                    \
            return __LINE__;                                                                                          \
        }                                                                                                              \
    } while (0)

static void record_call(CallKind kind, uint64_t first, uint64_t second)
{
    if (g_call_count < sizeof(g_calls) / sizeof(g_calls[0]))
    {
        g_calls[g_call_count].kind = kind;
        g_calls[g_call_count].first = first;
        g_calls[g_call_count].second = second;
        ++g_call_count;
    }
}

static void test_log(int32_t level, const char* message)
{
    (void)level;
    if (g_log_count < sizeof(g_logs) / sizeof(g_logs[0]))
    {
        (void)snprintf(g_logs[g_log_count], sizeof(g_logs[g_log_count]), "%s", message ? message : "");
        ++g_log_count;
    }
}

static uint64_t test_symbol_editor_open(uint64_t eeschema_frame)
{
    record_call(CALL_SYMBOL_EDITOR_OPEN, eeschema_frame, 0);
    return g_open_result;
}

static int32_t test_top_level_windows(uint64_t root, uint64_t* windows, uint32_t capacity)
{
    record_call(CALL_TOP_LEVEL_ENUMERATE, root, capacity);
    if (capacity > 0)
        windows[0] = g_top_level_window;
    return 1;
}

static int32_t test_children(uint64_t window, uint64_t* children, uint32_t capacity)
{
    (void)children;
    (void)capacity;
    record_call(CALL_CHILD_ENUMERATE, window, 0);
    return 0;
}

static int32_t test_class_name(uint64_t window, char* output, uint32_t capacity)
{
    record_call(CALL_CLASS_NAME, window, capacity);
    if (capacity < 8)
        return 0;
    (void)snprintf(output, capacity, "%s", "wxFrame");
    return 1;
}

static int32_t test_size(uint64_t window, int32_t* width, int32_t* height)
{
    record_call(CALL_SIZE, window, 0);
    *width = 800;
    *height = 600;
    return 1;
}

static int32_t test_position(uint64_t window, int32_t* x, int32_t* y)
{
    record_call(CALL_POSITION, window, 0);
    *x = 10;
    *y = 20;
    return 1;
}

static void reset_harness(KUA_HostApi* host, KUA_CoreApi* core, KUA_WindowsApi* windows, KUA_EditorApi* editor)
{
    (void)memset(g_calls, 0, sizeof(g_calls));
    (void)memset(g_logs, 0, sizeof(g_logs));
    g_call_count = 0;
    g_log_count = 0;
    g_open_result = g_symbol_editor_root;

    (void)memset(core, 0, sizeof(*core));
    (void)memset(windows, 0, sizeof(*windows));
    (void)memset(editor, 0, sizeof(*editor));
    (void)memset(host, 0, sizeof(*host));

    core->log = test_log;
    windows->ui_window_get_top_level_windows = test_top_level_windows;
    windows->ui_window_get_children = test_children;
    windows->ui_window_get_class_name = test_class_name;
    windows->ui_window_get_size = test_size;
    windows->ui_window_get_position = test_position;
    editor->ui_symbol_editor_open = test_symbol_editor_open;
    host->core = core;
    host->windows = windows;
    host->editor = editor;
    g_host = host;
}

static int has_log(const char* fragment)
{
    size_t i;
    for (i = 0; i < g_log_count; ++i) {
        if (strstr(g_logs[i], fragment) != NULL)
            return 1;
    }
    return 0;
}

int main(void)
{
    KUA_HostApi host;
    KUA_CoreApi core;
    KUA_WindowsApi windows;
    KUA_EditorApi editor;

    /* Successful open/reuse must enumerate only the opaque root returned by KiCad. */
    reset_harness(&host, &core, &windows, &editor);
    inspect_symbol_editor(UINT64_C(0x100));
    CHECK(g_call_count == 6);
    CHECK(g_calls[0].kind == CALL_SYMBOL_EDITOR_OPEN && g_calls[0].first == UINT64_C(0x100));
    CHECK(g_calls[1].kind == CALL_TOP_LEVEL_ENUMERATE && g_calls[1].first == g_symbol_editor_root);
    CHECK(g_calls[2].kind == CALL_CHILD_ENUMERATE && g_calls[2].first == g_top_level_window);
    CHECK(g_calls[3].kind == CALL_CLASS_NAME && g_calls[3].first == g_top_level_window);
    CHECK(g_calls[4].kind == CALL_SIZE && g_calls[4].first == g_top_level_window);
    CHECK(g_calls[5].kind == CALL_POSITION && g_calls[5].first == g_top_level_window);
    CHECK(has_log("native Symbol Editor opened or reused"));
    CHECK(has_log("editor=3 top_level_total=1"));

    /* A failed open/reuse must not attempt to enumerate an invalid root. */
    reset_harness(&host, &core, &windows, &editor);
    g_open_result = 0;
    inspect_symbol_editor(UINT64_C(0x100));
    CHECK(g_call_count == 1);
    CHECK(g_calls[0].kind == CALL_SYMBOL_EDITOR_OPEN);
    CHECK(has_log("could not be opened or reused"));

    shutdown_extension();
    CHECK(g_host == NULL);
    return 0;
}

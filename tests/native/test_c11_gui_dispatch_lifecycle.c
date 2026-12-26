/* Pinned clang-format pass requested by the PR source workflow. */
/*
 * Compile the real GUI-dispatch example into this harness and invoke its
 * deferred callback lifecycle against a deterministic fake host.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define static
#include "../../examples/c/gui-dispatch/gui_dispatch.c"
#undef static

typedef struct RecordedLog
{
    int32_t level;
    char message[192];
} RecordedLog;

static RecordedLog g_logs[16];
static size_t g_log_count;
static KUA_GuiCallback g_queued_callback;
static void* g_queued_user_data;
static int32_t g_queue_result;
static size_t g_queue_count;

#define CHECK(condition)                                                                                               \
    do                                                                                                                 \
    {                                                                                                                  \
        if (!(condition))                                                                                              \
        {                                                                                                              \
            (void)fprintf(stderr, "check failed at %s:%d: %s\\n", __FILE__, __LINE__, #condition);                    \
            return __LINE__;                                                                                          \
        }                                                                                                              \
    } while (0)

static void test_log(int32_t level, const char* message)
{
    if (g_log_count < sizeof(g_logs) / sizeof(g_logs[0]))
    {
        g_logs[g_log_count].level = level;
        (void)snprintf(g_logs[g_log_count].message, sizeof(g_logs[g_log_count].message), "%s", message ? message : "");
        ++g_log_count;
    }
}

static int32_t test_post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    ++g_queue_count;
    g_queued_callback = callback;
    g_queued_user_data = user_data;
    return g_queue_result;
}

static void reset_harness(void)
{
    (void)memset(&g_dispatch_state, 0, sizeof(g_dispatch_state));
    (void)memset(g_logs, 0, sizeof(g_logs));
    g_log_count = 0;
    g_queued_callback = NULL;
    g_queued_user_data = NULL;
    g_queue_result = 1;
    g_queue_count = 0;
}

static int has_log(const char* fragment)
{
    size_t i;
    for (i = 0; i < g_log_count; ++i)
    {
        if (strstr(g_logs[i].message, fragment) != NULL)
            return 1;
    }
    return 0;
}

int main(void)
{
    KUA_CoreApi core = {0};
    KUA_DispatchApi dispatch = {0};
    KUA_HostApi host = {0};
    KUA_EditorContext context = {0};
    void* queued_user_data;

    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.log = test_log;
    dispatch.post_to_gui = test_post_to_gui;
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    host.dispatch = &dispatch;
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = UINT64_C(0x1234);

    /* A successful post queues work; it does not invoke the callback inline. */
    reset_harness();
    CHECK(initialize(&host) == 1);
    on_editor_window_created(&context);
    CHECK(g_queue_count == 1);
    CHECK(g_queued_callback == on_deferred_gui_callback);
    CHECK(g_queued_user_data == &g_dispatch_state);
    CHECK(g_dispatch_state.pending == 1);
    CHECK(has_log("callback-queued"));
    CHECK(!has_log("callback-ran"));

    /* A second editor notification cannot overwrite outstanding static user_data. */
    on_editor_window_created(&context);
    CHECK(g_queue_count == 1);
    CHECK(has_log("callback-already-pending"));

    g_queued_callback(g_queued_user_data);
    CHECK(g_dispatch_state.pending == 0);
    CHECK(has_log("callback-ran"));

    /* A shutdown that suppresses queued delivery leaves user_data alive and inert. */
    reset_harness();
    CHECK(initialize(&host) == 1);
    on_editor_window_created(&context);
    CHECK(g_queue_count == 1);
    queued_user_data = g_queued_user_data;
    {
        size_t logs_before_shutdown_callback;
        shutdown_extension();
        CHECK(g_dispatch_state.host == NULL);
        CHECK(g_dispatch_state.pending == 1);
        logs_before_shutdown_callback = g_log_count;
        g_queued_callback(queued_user_data);
        CHECK(g_log_count == logs_before_shutdown_callback);
        CHECK(g_dispatch_state.pending == 1);
    }

    /* A rejected queue clears pending state and reports the rejection. */
    reset_harness();
    g_queue_result = 0;
    CHECK(initialize(&host) == 1);
    on_editor_window_created(&context);
    CHECK(g_queue_count == 1);
    CHECK(g_dispatch_state.pending == 0);
    CHECK(has_log("queue-rejected|result=0"));

    /* A callback with unrelated user_data is ignored. */
    {
        DeferredDispatchState other = {0};
        size_t logs_before_invalid_callback = g_log_count;
        on_deferred_gui_callback(&other);
        CHECK(g_log_count == logs_before_invalid_callback);
    }

    shutdown_extension();
    CHECK(g_dispatch_state.host == NULL);
    return 0;
}

/* Pinned clang-format pass requested by the PR source workflow. */
/*
 * Compile the real selection-framing example and exercise its menu ownership
 * cleanup against a deterministic fake KUA host.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define static
#include "../../examples/c/selection-framing/selection_framing.c"
#undef static

typedef enum CallKind
{
    CALL_UNBIND = 1,
    CALL_COUNT,
    CALL_GET_MENU,
    CALL_REMOVE,
    CALL_DESTROY,
    CALL_UNOBSERVE
} CallKind;

typedef struct RecordedCall
{
    CallKind kind;
    uint64_t first;
    uint64_t second;
} RecordedCall;

static RecordedCall g_calls[32];
static size_t g_call_count;
static uint64_t g_menu_at_index[8];
static int32_t g_menu_count;
static int32_t g_remove_result;
static int32_t g_destroy_result;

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
    (void)message;
}

static int32_t test_menu_unbind(uint64_t binding)
{
    record_call(CALL_UNBIND, binding, 0);
    return 1;
}

static int32_t test_menu_count(uint64_t menu_bar)
{
    record_call(CALL_COUNT, menu_bar, 0);
    return g_menu_count;
}

static uint64_t test_menu_at(uint64_t menu_bar, uint32_t index)
{
    record_call(CALL_GET_MENU, menu_bar, index);
    return index < 8 ? g_menu_at_index[index] : 0;
}

static int32_t test_menu_remove(uint64_t menu_bar, uint32_t index)
{
    record_call(CALL_REMOVE, menu_bar, index);
    return g_remove_result;
}

static int32_t test_menu_destroy(uint64_t menu)
{
    record_call(CALL_DESTROY, menu, 0);
    return g_destroy_result;
}

static int32_t test_window_unobserve(uint64_t observer)
{
    record_call(CALL_UNOBSERVE, observer, 0);
    return 1;
}

static void reset_harness(KUA_HostApi* host, KUA_CoreApi* core, KUA_MenusApi* menus, KUA_WindowsApi* windows)
{
    (void)memset(g_calls, 0, sizeof(g_calls));
    (void)memset(g_watches, 0, sizeof(g_watches));
    (void)memset(g_menu_at_index, 0, sizeof(g_menu_at_index));
    g_call_count = 0;
    g_menu_count = 0;
    g_remove_result = 1;
    g_destroy_result = 1;

    (void)memset(core, 0, sizeof(*core));
    (void)memset(menus, 0, sizeof(*menus));
    (void)memset(windows, 0, sizeof(*windows));
    (void)memset(host, 0, sizeof(*host));
    core->log = test_log;
    menus->ui_menu_unbind = test_menu_unbind;
    menus->ui_menu_bar_get_menu_count = test_menu_count;
    menus->ui_menu_bar_get_menu = test_menu_at;
    menus->ui_menu_bar_remove = test_menu_remove;
    menus->ui_menu_destroy = test_menu_destroy;
    windows->ui_window_unobserve = test_window_unobserve;
    host->core = core;
    host->menus = menus;
    host->windows = windows;
    g_host = host;
}

static SelectionFocusWatch* seed_watch(void)
{
    SelectionFocusWatch* watch = &g_watches[0];
    (void)memset(watch, 0, sizeof(*watch));
    watch->active = 1;
    watch->menu_attached = 1;
    watch->editor_kind = KUA_EDITOR_SCHEMATIC;
    watch->editor_frame = UINT64_C(0x100);
    watch->menu_bar = UINT64_C(0x200);
    watch->menu_bar_index = 1;
    watch->menu = UINT64_C(0x300);
    watch->menu_binding = UINT64_C(0x400);
    watch->window_observer = UINT64_C(0x500);
    return watch;
}

int main(void)
{
    KUA_HostApi host;
    KUA_CoreApi core;
    KUA_MenusApi menus;
    KUA_WindowsApi windows;
    SelectionFocusWatch* watch;

    /* A stale recorded index must never remove or destroy an unrelated menu. */
    reset_harness(&host, &core, &menus, &windows);
    watch = seed_watch();
    g_menu_count = 2;
    g_menu_at_index[0] = UINT64_C(0x900);
    g_menu_at_index[1] = UINT64_C(0x901);
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == 5);
    CHECK(g_calls[0].kind == CALL_UNBIND);
    CHECK(g_calls[1].kind == CALL_COUNT);
    CHECK(g_calls[2].kind == CALL_GET_MENU && g_calls[2].second == 0);
    CHECK(g_calls[3].kind == CALL_GET_MENU && g_calls[3].second == 1);
    CHECK(g_calls[4].kind == CALL_GET_MENU && g_calls[4].second == 1);
    CHECK(watch->active == 1);
    CHECK(watch->menu_attached == 1);
    CHECK(watch->menu == UINT64_C(0x300));
    CHECK(watch->window_observer == UINT64_C(0x500));

    /* Exact handle discovery removes that handle, then destroys and unobserves. */
    reset_harness(&host, &core, &menus, &windows);
    watch = seed_watch();
    g_menu_count = 2;
    g_menu_at_index[0] = UINT64_C(0x300);
    g_menu_at_index[1] = UINT64_C(0x901);
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == 6);
    CHECK(g_calls[0].kind == CALL_UNBIND);
    CHECK(g_calls[1].kind == CALL_COUNT);
    CHECK(g_calls[2].kind == CALL_GET_MENU && g_calls[2].second == 0);
    CHECK(g_calls[3].kind == CALL_REMOVE && g_calls[3].second == 0);
    CHECK(g_calls[4].kind == CALL_DESTROY && g_calls[4].first == UINT64_C(0x300));
    CHECK(g_calls[5].kind == CALL_UNOBSERVE && g_calls[5].first == UINT64_C(0x500));
    CHECK(watch->active == 0);

    /* Recorded-index fallback is permitted only when that slot still has the exact handle. */
    reset_harness(&host, &core, &menus, &windows);
    watch = seed_watch();
    g_menu_count = 0;
    g_menu_at_index[1] = UINT64_C(0x300);
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == 6);
    CHECK(g_calls[0].kind == CALL_UNBIND);
    CHECK(g_calls[1].kind == CALL_COUNT);
    CHECK(g_calls[2].kind == CALL_GET_MENU && g_calls[2].second == 1);
    CHECK(g_calls[3].kind == CALL_REMOVE && g_calls[3].second == 1);
    CHECK(g_calls[4].kind == CALL_DESTROY && g_calls[4].first == UINT64_C(0x300));
    CHECK(g_calls[5].kind == CALL_UNOBSERVE);
    CHECK(watch->active == 0);

    /* Failed removal retains the menu owner and observer so a later reset can retry. */
    reset_harness(&host, &core, &menus, &windows);
    watch = seed_watch();
    g_menu_count = 2;
    g_menu_at_index[1] = UINT64_C(0x300);
    g_remove_result = 0;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(watch->active == 1);
    CHECK(watch->menu_attached == 1);
    CHECK(watch->menu == UINT64_C(0x300));
    CHECK(watch->window_observer == UINT64_C(0x500));
    CHECK(g_call_count == 5);
    CHECK(g_calls[4].kind == CALL_REMOVE);

    g_remove_result = 1;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(watch->active == 0);
    CHECK(g_calls[g_call_count - 1].kind == CALL_UNOBSERVE);

    /* Failed destroy after a successful detach also retains the owner record for retry. */
    reset_harness(&host, &core, &menus, &windows);
    watch = seed_watch();
    g_menu_count = 2;
    g_menu_at_index[1] = UINT64_C(0x300);
    g_destroy_result = -1;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(watch->active == 1);
    CHECK(watch->menu_attached == 0);
    CHECK(watch->menu == UINT64_C(0x300));
    CHECK(watch->window_observer == UINT64_C(0x500));

    g_destroy_result = 1;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(watch->active == 0);
    CHECK(g_calls[g_call_count - 1].kind == CALL_UNOBSERVE);
    g_host = NULL;
    return 0;
}

/* Pinned clang-format pass requested by the PR source workflow. */
/*
 * Compile the real menu-popup example into this harness and execute its
 * nested-popup reset and frame-destruction lifecycle against a fake host.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define static
#include "../../examples/c/menu-popup-replace/menu_popup_replace.c"
#undef static

typedef enum CallKind
{
    CALL_CREATE = 1,
    CALL_APPEND,
    CALL_POPUP,
    CALL_POST,
    CALL_UNBIND,
    CALL_MENU_COUNT,
    CALL_MENU_AT,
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
static KUA_GuiCallback g_queued_callback;
static void* g_queued_user_data;
static int32_t g_post_result;
static uint64_t g_main_menu;
static MenuPresentationWatch* g_active_watch;
static int g_popup_mode;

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

static uint64_t test_menu_create(uint64_t frame)
{
    record_call(CALL_CREATE, frame, 0);
    return UINT64_C(0x900);
}

static int32_t test_menu_append(uint64_t menu, int32_t id, const char* label, const char* help, uint32_t kind)
{
    (void)id;
    (void)label;
    (void)help;
    (void)kind;
    record_call(CALL_APPEND, menu, 0);
    return 1;
}

static int32_t test_menu_popup(uint64_t frame, uint64_t menu, int32_t x, int32_t y)
{
    (void)x;
    (void)y;
    record_call(CALL_POPUP, frame, menu);
    if (g_popup_mode == 1)
        on_editor_reset(g_active_watch->editor_kind);
    else if (g_popup_mode == 2)
        on_window_event(g_active_watch->editor_frame, KUA_UI_WINDOW_DESTROYING, g_active_watch);
    return 1;
}

static int32_t test_post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    record_call(CALL_POST, 0, 0);
    g_queued_callback = callback;
    g_queued_user_data = user_data;
    return g_post_result;
}

static int32_t test_menu_unbind(uint64_t binding)
{
    record_call(CALL_UNBIND, binding, 0);
    return 1;
}

static int32_t test_menu_bar_get_menu_count(uint64_t menu_bar)
{
    record_call(CALL_MENU_COUNT, menu_bar, 0);
    return 1;
}

static uint64_t test_menu_bar_get_menu(uint64_t menu_bar, uint32_t index)
{
    record_call(CALL_MENU_AT, menu_bar, index);
    return g_main_menu;
}

static int32_t test_menu_bar_remove(uint64_t menu_bar, uint32_t index)
{
    record_call(CALL_REMOVE, menu_bar, index);
    return 1;
}

static int32_t test_menu_destroy(uint64_t menu)
{
    record_call(CALL_DESTROY, menu, 0);
    return 1;
}

static int32_t test_window_unobserve(uint64_t observer)
{
    record_call(CALL_UNOBSERVE, observer, 0);
    return 1;
}

static void seed_watch(MenuPresentationWatch* watch)
{
    (void)memset(watch, 0, sizeof(*watch));
    watch->active = 1;
    watch->menu_attached = 1;
    watch->editor_kind = KUA_EDITOR_SCHEMATIC;
    watch->editor_frame = UINT64_C(0x100);
    watch->menu_bar = UINT64_C(0x200);
    watch->menu = UINT64_C(0x300);
    watch->detached_menu = UINT64_C(0x301);
    watch->generation = 42;
    watch->menu_binding = UINT64_C(0x500);
    watch->window_observer = UINT64_C(0x600);
    watch->command_id = KUA_MENU_COMMAND_BASE;
}

static void reset_harness(KUA_HostApi* host, KUA_CoreApi* core, KUA_MenusApi* menus,
                          KUA_WindowsApi* windows, KUA_DispatchApi* dispatch)
{
    (void)memset(g_calls, 0, sizeof(g_calls));
    (void)memset(g_watches, 0, sizeof(g_watches));
    (void)memset(g_deferred_cleanup, 0, sizeof(g_deferred_cleanup));
    g_call_count = 0;
    g_queued_callback = NULL;
    g_queued_user_data = NULL;
    g_post_result = 1;
    g_main_menu = UINT64_C(0x300);
    g_active_watch = &g_watches[0];
    g_popup_mode = 0;

    (void)memset(core, 0, sizeof(*core));
    (void)memset(menus, 0, sizeof(*menus));
    (void)memset(windows, 0, sizeof(*windows));
    (void)memset(dispatch, 0, sizeof(*dispatch));
    (void)memset(host, 0, sizeof(*host));

    core->log = test_log;
    menus->ui_menu_create = test_menu_create;
    menus->ui_menu_append = test_menu_append;
    menus->ui_menu_unbind = test_menu_unbind;
    menus->ui_menu_bar_get_menu_count = test_menu_bar_get_menu_count;
    menus->ui_menu_bar_get_menu = test_menu_bar_get_menu;
    menus->ui_menu_bar_remove = test_menu_bar_remove;
    menus->ui_menu_destroy = test_menu_destroy;
    menus->ui_menu_popup = test_menu_popup;
    windows->ui_window_unobserve = test_window_unobserve;
    dispatch->post_to_gui = test_post_to_gui;
    host->core = core;
    host->menus = menus;
    host->windows = windows;
    host->dispatch = dispatch;
    g_host = host;
    seed_watch(g_active_watch);
}

int main(void)
{
    KUA_HostApi host;
    KUA_CoreApi core;
    KUA_MenusApi menus;
    KUA_WindowsApi windows;
    KUA_DispatchApi dispatch;
    MenuPresentationWatch* watch;

    reset_harness(&host, &core, &menus, &windows, &dispatch);
    watch = g_active_watch;
    g_popup_mode = 1;

    /* Reset inside the nested popup must defer every cleanup call until it unwinds. */
    show_popup_menu(watch);
    CHECK(watch->active == 1);
    CHECK(watch->popup_active == 0);
    CHECK(watch->reset_pending == 1);
    CHECK(watch->cleanup_queued == 1);
    CHECK(g_call_count == 4);
    CHECK(g_calls[0].kind == CALL_CREATE);
    CHECK(g_calls[1].kind == CALL_APPEND);
    CHECK(g_calls[2].kind == CALL_POPUP);
    CHECK(g_calls[3].kind == CALL_POST);
    CHECK(g_queued_callback == on_deferred_reset_cleanup);

    g_queued_callback(g_queued_user_data);
    CHECK(watch->active == 0);
    CHECK(g_call_count == 12);
    CHECK(g_calls[4].kind == CALL_UNBIND && g_calls[4].first == UINT64_C(0x500));
    CHECK(g_calls[5].kind == CALL_MENU_COUNT && g_calls[5].first == UINT64_C(0x200));
    CHECK(g_calls[6].kind == CALL_MENU_AT && g_calls[6].second == 0);
    CHECK(g_calls[7].kind == CALL_REMOVE && g_calls[7].second == 0);
    CHECK(g_calls[8].kind == CALL_DESTROY && g_calls[8].first == UINT64_C(0x300));
    CHECK(g_calls[9].kind == CALL_DESTROY && g_calls[9].first == UINT64_C(0x301));
    CHECK(g_calls[10].kind == CALL_DESTROY && g_calls[10].first == UINT64_C(0x900));
    CHECK(g_calls[11].kind == CALL_UNOBSERVE && g_calls[11].first == UINT64_C(0x600));

    /* Frame destruction during the popup invalidates handles; no post-return UI call is allowed. */
    reset_harness(&host, &core, &menus, &windows, &dispatch);
    watch = g_active_watch;
    g_popup_mode = 2;
    show_popup_menu(watch);
    CHECK(watch->active == 0);
    CHECK(g_call_count == 3);
    CHECK(g_calls[0].kind == CALL_CREATE);
    CHECK(g_calls[1].kind == CALL_APPEND);
    CHECK(g_calls[2].kind == CALL_POPUP);

    /* A rejected deferred post retains the watch for frame-destruction cleanup. */
    reset_harness(&host, &core, &menus, &windows, &dispatch);
    watch = g_active_watch;
    g_popup_mode = 1;
    g_post_result = 0;
    show_popup_menu(watch);
    CHECK(watch->active == 1);
    CHECK(watch->reset_pending == 1);
    CHECK(watch->cleanup_queued == 0);
    CHECK(g_call_count == 4);
    on_window_event(watch->editor_frame, KUA_UI_WINDOW_DESTROYING, watch);
    CHECK(watch->active == 0);
    CHECK(g_call_count == 4);

    g_host = NULL;
    return 0;
}

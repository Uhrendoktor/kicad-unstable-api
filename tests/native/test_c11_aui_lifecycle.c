/* Pinned clang-format pass requested by the PR source workflow. */
/*
 * Compile the real AUI sample implementation into this harness so its private
 * per-editor state and lifecycle callbacks can be exercised without source-text
 * assertions or a live KiCad process.
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Pre-include every header used by the sample before exposing its private seam. */
#include <stdbool.h>
#include <stddef.h>

#define static
#include "../../examples/c/aui-pane-profile/aui_pane_profile.c"
#undef static

typedef enum CallKind
{
    CALL_UNOBSERVE = 1,
    CALL_DETACH,
    CALL_UPDATE,
    CALL_DESTROY
} CallKind;

typedef struct RecordedCall
{
    CallKind kind;
    uint64_t first;
    uint64_t second;
} RecordedCall;

static RecordedCall g_calls[32];
static size_t g_call_count;
static uint64_t g_fail_detach_window;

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

static int32_t test_window_unobserve(uint64_t observer)
{
    record_call(CALL_UNOBSERVE, observer, 0);
    return 1;
}

static int32_t test_window_destroy(uint64_t window)
{
    record_call(CALL_DESTROY, window, 0);
    return 1;
}

static int32_t test_aui_detach(uint64_t manager, uint64_t window)
{
    record_call(CALL_DETACH, manager, window);
    return window == g_fail_detach_window ? -1 : 1;
}

static int32_t test_aui_update(uint64_t manager)
{
    record_call(CALL_UPDATE, manager, 0);
    return 1;
}

static void reset_calls(void)
{
    (void)memset(g_calls, 0, sizeof(g_calls));
    g_call_count = 0;
}

static void seed_state(AuiProfileState* state, uint64_t frame, uint32_t editor_kind,
                       uint64_t observer, uint64_t manager, uint64_t primary, uint64_t secondary)
{
    (void)memset(state, 0, sizeof(*state));
    state->editor_frame = frame;
    state->editor_kind = editor_kind;
    state->window_observer = observer;
    state->manager = manager;
    state->primary_panel = primary;
    state->secondary_panel = secondary;
    state->active = 1;
}

int main(void)
{
    KUA_WindowsApi windows = {0};
    KUA_DockingApi docking = {0};
    KUA_HostApi host = {0};
    AuiProfileState* state = &g_states[0];
    const uint64_t frame = UINT64_C(0x100);
    const uint64_t observer = UINT64_C(0x200);
    const uint64_t manager = UINT64_C(0x300);
    const uint64_t primary = UINT64_C(0x401);
    const uint64_t secondary = UINT64_C(0x402);

    windows.ui_window_unobserve = test_window_unobserve;
    windows.ui_window_destroy = test_window_destroy;
    docking.ui_aui_detach_pane = test_aui_detach;
    docking.ui_aui_update = test_aui_update;
    host.windows = &windows;
    host.docking = &docking;
    g_host = &host;

    seed_state(state, frame, KUA_EDITOR_SCHEMATIC, observer, manager, primary, secondary);

    /* A reset for the other editor must not release this editor's panes. */
    on_editor_reset(KUA_EDITOR_PCB);
    CHECK(g_call_count == 0);
    CHECK(state->active == 1);

    /* Normal editor reset unobserves, then detaches/updates/destroys each child. */
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == 7);
    CHECK(g_calls[0].kind == CALL_UNOBSERVE && g_calls[0].first == observer);
    CHECK(g_calls[1].kind == CALL_DETACH && g_calls[1].first == manager && g_calls[1].second == secondary);
    CHECK(g_calls[2].kind == CALL_UPDATE && g_calls[2].first == manager);
    CHECK(g_calls[3].kind == CALL_DESTROY && g_calls[3].first == secondary);
    CHECK(g_calls[4].kind == CALL_DETACH && g_calls[4].first == manager && g_calls[4].second == primary);
    CHECK(g_calls[5].kind == CALL_UPDATE && g_calls[5].first == manager);
    CHECK(g_calls[6].kind == CALL_DESTROY && g_calls[6].first == primary);
    CHECK(state->active == 0);

    /* A stale manager must not destroy a child still owned by its frame. */
    reset_calls();
    seed_state(state, frame, KUA_EDITOR_SCHEMATIC, observer, manager, primary, secondary);
    g_fail_detach_window = secondary;
    on_editor_reset(KUA_EDITOR_SCHEMATIC);
    CHECK(g_call_count == 5);
    CHECK(g_calls[0].kind == CALL_UNOBSERVE);
    CHECK(g_calls[1].kind == CALL_DETACH && g_calls[1].second == secondary);
    CHECK(g_calls[2].kind == CALL_DETACH && g_calls[2].second == primary);
    CHECK(g_calls[3].kind == CALL_UPDATE);
    CHECK(g_calls[4].kind == CALL_DESTROY && g_calls[4].first == primary);
    g_fail_detach_window = 0;

    /* Frame DESTROYING invalidates local handles only; parent owns child teardown. */
    reset_calls();
    seed_state(&g_states[1], frame + 1, KUA_EDITOR_PCB, observer + 1, manager + 1, primary + 1, secondary + 1);
    on_editor_frame_event(frame + 1, KUA_UI_WINDOW_DESTROYING, &g_states[1]);
    CHECK(g_call_count == 0);
    CHECK(g_states[1].active == 0);

    /* Final shutdown must not call KUA UI functions after callbacks are disabled. */
    seed_state(&g_states[2], frame + 2, KUA_EDITOR_PCB, observer + 2, manager + 2, primary + 2, secondary + 2);
    shutdown_extension();
    CHECK(g_call_count == 0);
    CHECK(g_host == NULL);
    CHECK(g_states[2].active == 0);
    return 0;
}

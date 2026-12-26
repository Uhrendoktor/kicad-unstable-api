/**
 * @page example_c_aui_pane_profile C11 AUI pane profile example
 *
 * # C11 AUI pane profile example
 *
 * This buildable C11 extension demonstrates the existing `KUA_DockingApi` against the Eeschema and PCB Editor frames' native `wxAuiManager`.
 *
 * ## Demonstrated operations
 *
 * The sample creates two extension-owned child panels, adds the first as a dockable pane and inserts the second relative to it. It then demonstrates:
 *
 * - Manager access, pane count/index enumeration and copied pane-state/details snapshots.
 * - Show/hide with explicit native `Update()` calls.
 * - Caption set/read, best/min/max pixel sizes, floating-frame geometry and a masked pane-flag update.
 * - Dock location changes between right and bottom, with updates and state read-back.
 * - Save/restore of one pane's serialized state and of the current manager perspective. The perspective round-trip uses an immediate snapshot from the same manager; it is not a request to restore persisted data from another editor/build.
 * - Maximize, per-pane restore, manager-wide restore-maximized and the native toolbar/center/default presets.
 * - A small caller-owned RGBA icon and explicit icon removal.
 * - Detach-before-destroy cleanup for the temporary inserted pane; the primary pane remains until editor reset or parent-frame teardown.
 *
 * The normal editor-reset callback detaches and destroys both extension-owned panes while KUA UI calls are still enabled. A frame-destroying observer only invalidates local state, leaving the host-owned frame/AUI manager to reclaim its child windows. The final shutdown callback performs no KUA UI operations: the runtime disables normal GUI callbacks before invoking it, so shutdown only clears local bookkeeping.
 *
 * The C extension keeps only opaque KUA manager/window handles and copied value structs. It does not retain `wxAuiManager*`, `wxAuiPaneInfo*` or `wxWindow*` pointers. Its panes use a unique per-manager name and deliberately omit the `DESTROY_ON_CLOSE` flag: the host remains responsible for the child window's lifecycle, and the extension detaches the pane before destroying its panel.
 *
 * ## Native layout boundaries
 *
 * AUI is shared editor layout state. The sample changes only its own uniquely named panes and restores the primary pane's docking location after exercising the setters. The manager-wide perspective is saved and immediately loaded back into that same manager; do not persist or replay a perspective string across different KiCad frames/builds because it describes all managed panes, not only extension-owned panes.
 *
 * `wxAuiPaneInfo::DefaultPane()` preserves its existing toolbar bit if the current pane is already a toolbar. The sample demonstrates the toolbar preset, then uses the center/default sequence to return the pane to an ordinary docked layout before cleanup.
 *
 * ## Build
 *
 * The parent CMake project includes this directory from `examples/c/CMakeLists.txt`. A normal C11 examples build therefore compiles `kua_aui_pane_profile` and copies the manifest to the extension output directory.
 *
 * ## Scope
 *
 * This is documentation and compile coverage for existing ABI v1 operations. It does not add host operations or claim that this example was loaded into a live editor by the generic smoke runner.
 *
 * @example examples/c/aui-pane-profile/aui_pane_profile.c
 */

/**
 * @file aui_pane_profile.c
 * @brief Demonstrate native wxAuiManager pane operations through the KUA C11 ABI.
 *
 * The extension owns two child panels, adds them to the editor's existing AUI
 * manager, exercises pane snapshots/layout/serialization, then removes the
 * temporary inserted pane. The primary pane remains until reset/shutdown.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_AUI_PROFILE_STATE_CAPACITY 8u
#define KUA_AUI_CAPTION_CAPACITY 128u
#define KUA_AUI_PANE_INFO_CAPACITY 4096u
#define KUA_AUI_PERSPECTIVE_CAPACITY 16384u

typedef struct AuiProfileState
{
    uint64_t editor_frame;
    uint64_t manager;
    uint64_t primary_panel;
    uint64_t secondary_panel;
    uint64_t window_observer;
    uint32_t editor_kind;
    uint32_t active;
} AuiProfileState;

static const KUA_HostApi* g_host;
static AuiProfileState g_states[KUA_AUI_PROFILE_STATE_CAPACITY];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static int require_one(const char* operation, int32_t result)
{
    char message[256];

    if (result == 1)
        return 1;

    (void)snprintf(message, sizeof(message), "aui-pane-profile: %s returned %d (expected 1)", operation, (int)result);
    log_message(3, message);
    return 0;
}

static AuiProfileState* find_state(uint64_t editor_frame)
{
    uint32_t i;

    for (i = 0; i < KUA_AUI_PROFILE_STATE_CAPACITY; ++i) {
        if (g_states[i].active && g_states[i].editor_frame == editor_frame)
            return &g_states[i];
    }

    return NULL;
}

static AuiProfileState* allocate_state(uint64_t editor_frame, uint32_t editor_kind)
{
    uint32_t i;

    for (i = 0; i < KUA_AUI_PROFILE_STATE_CAPACITY; ++i) {
        if (!g_states[i].active) {
            (void)memset(&g_states[i], 0, sizeof(g_states[i]));
            g_states[i].active = 1;
            g_states[i].editor_frame = editor_frame;
            g_states[i].editor_kind = editor_kind;
            return &g_states[i];
        }
    }

    return NULL;
}

static void detach_and_destroy_window(uint64_t manager, uint64_t window)
{
    const KUA_DockingApi* docking;
    const KUA_WindowsApi* windows;
    int32_t detached;

    if (!window || !g_host || !g_host->docking || !g_host->windows)
        return;

    docking = g_host->docking;
    windows = g_host->windows;

    if (manager) {
        detached = docking->ui_aui_detach_pane(manager, window);
        if (detached < 0)
            return; /* The manager/frame is already stale; its owner destroys this child tree. */
        if (detached > 0)
            (void)docking->ui_aui_update(manager);
    }

    (void)windows->ui_window_destroy(window);
}

static void destroy_state(AuiProfileState* state)
{
    if (!state || !state->active) {
        if (state)
            (void)memset(state, 0, sizeof(*state));
        return;
    }

    /* Stop observing before destroying the extension-owned children. */
    if (state->window_observer && g_host && g_host->windows)
        (void)g_host->windows->ui_window_unobserve(state->window_observer);
    state->window_observer = 0;

    /* Detach before destroying; the manager must never retain a deleted child window. */
    detach_and_destroy_window(state->manager, state->secondary_panel);
    detach_and_destroy_window(state->manager, state->primary_panel);
    (void)memset(state, 0, sizeof(*state));
}

static int create_panel_label(uint64_t panel, const char* text)
{
    const KUA_WindowsApi* windows = g_host->windows;
    const uint64_t label = windows->ui_window_create(panel, KUA_UI_WINDOW_STATIC_TEXT, -1, text, 0);

    if (!label)
        return 0;

    return windows->ui_window_set_position(label, 12, 12) == 1 && windows->ui_window_set_size(label, 280, 24) == 1 ? 1
                                                                                                                   : 0;
}

static void on_editor_frame_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    AuiProfileState* state = (AuiProfileState*)user_data;

    if (state && state->active && event_kind == KUA_UI_WINDOW_DESTROYING && window == state->editor_frame) {
        /* The host is revoking all frame-scoped handles. Do not call KUA UI APIs here. */
        (void)memset(state, 0, sizeof(*state));
    }
}

static int read_caption(const KUA_DockingApi* docking, uint64_t manager, uint64_t panel, char* buffer,
                        uint32_t capacity)
{
    const int32_t length = docking->ui_aui_pane_get_caption(manager, panel, buffer, capacity);
    return length >= 0 && buffer && capacity > 0 && memchr(buffer, '\0', capacity) != NULL;
}

static int inspect_pane(AuiProfileState* state)
{
    const KUA_DockingApi* api = g_host->docking;
    KUA_AuiPaneState pane_state = {0};
    KUA_AuiPaneState secondary_state = {0};
    KUA_AuiPaneDetails details = {0};
    KUA_AuiPaneDetails icon_details = {0};
    KUA_AuiPaneDetails no_icon_details = {0};
    KUA_AuiPaneDetails maximized_details = {0};
    KUA_AuiPaneDetails restored_details = {0};
    KUA_AuiPaneDetails toolbar_details = {0};
    KUA_AuiPaneDetails center_details = {0};
    KUA_AuiPaneDetails final_details = {0};
    char caption[KUA_AUI_CAPTION_CAPACITY] = {0};
    char pane_info[KUA_AUI_PANE_INFO_CAPACITY] = {0};
    char perspective[KUA_AUI_PERSPECTIVE_CAPACITY] = {0};
    int32_t pane_info_required;
    int32_t perspective_required;
    int32_t pane_count;
    int32_t enumerated = 0;
    int32_t primary_found = 0;
    int32_t secondary_found = 0;
    int32_t i;
    const uint8_t icon_rgba[16] = {40, 120, 220, 255, 40, 180, 120, 255, 220, 140, 40, 255, 220, 60, 120, 180};
    const uint32_t mutable_flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_PIN_BUTTON | KUA_AUI_CAPTION_VISIBLE |
                                   KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE | KUA_AUI_RESIZABLE | KUA_AUI_FLOATABLE |
                                   KUA_AUI_DOCKABLE | KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_MINIMIZE_BUTTON |
                                   KUA_AUI_GRIPPER | KUA_AUI_GRIPPER_TOP | KUA_AUI_TOP_DOCKABLE |
                                   KUA_AUI_BOTTOM_DOCKABLE | KUA_AUI_LEFT_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;

    pane_count = api->ui_aui_get_pane_count(state->manager);
    if (pane_count < 2)
        return 0;

    for (i = 0; i < pane_count; ++i) {
        const uint64_t window = api->ui_aui_get_pane_window(state->manager, (uint32_t)i);
        if (!window)
            continue;
        ++enumerated;
        if (window == state->primary_panel)
            primary_found = 1;
        if (window == state->secondary_panel)
            secondary_found = 1;
    }

    if (!primary_found || !secondary_found || api->ui_aui_get_pane_window(state->manager, (uint32_t)pane_count) != 0 ||
        enumerated < 2)
        return 0;

    if (!require_one("ui_aui_get_pane_state(primary)",
                     api->ui_aui_get_pane_state(state->manager, state->primary_panel, &pane_state)) ||
        !require_one("ui_aui_get_pane_state(secondary)",
                     api->ui_aui_get_pane_state(state->manager, state->secondary_panel, &secondary_state)) ||
        pane_state.is_ok != 1 || pane_state.is_shown != 1 || pane_state.direction != KUA_AUI_RIGHT ||
        secondary_state.is_ok != 1)
        return 0;

    if (!require_one("ui_aui_pane_show(hide)", api->ui_aui_pane_show(state->manager, state->primary_panel, 0)) ||
        !require_one("ui_aui_update(hide)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_get_pane_state(hidden)",
                     api->ui_aui_get_pane_state(state->manager, state->primary_panel, &pane_state)) ||
        pane_state.is_shown != 0)
        return 0;

    if (!require_one("ui_aui_pane_show(show)", api->ui_aui_pane_show(state->manager, state->primary_panel, 1)) ||
        !require_one("ui_aui_update(show)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_get_pane_state(shown)",
                     api->ui_aui_get_pane_state(state->manager, state->primary_panel, &pane_state)) ||
        pane_state.is_shown != 1)
        return 0;

    if (!require_one("ui_aui_pane_set_caption", api->ui_aui_pane_set_caption(state->manager, state->primary_panel,
                                                                             "KUA AUI profile (caption updated)")) ||
        !read_caption(api, state->manager, state->primary_panel, caption, sizeof(caption)) ||
        strcmp(caption, "KUA AUI profile (caption updated)") != 0)
        return 0;

    if (!require_one("ui_aui_pane_set_sizes",
                     api->ui_aui_pane_set_sizes(state->manager, state->primary_panel, 320, 220, 160, 120, 800, 600)) ||
        !require_one("ui_aui_pane_set_floating_geometry",
                     api->ui_aui_pane_set_floating_geometry(state->manager, state->primary_panel, 40, 50, 720, 480)) ||
        !require_one("ui_aui_pane_set_flags",
                     api->ui_aui_pane_set_flags(state->manager, state->primary_panel, mutable_flags, mutable_flags)) ||
        !require_one("ui_aui_pane_get_details",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &details)))
        return 0;

    if (details.best_width != 320 || details.best_height != 220 || details.min_width != 160 ||
        details.min_height != 120 || details.max_width != 800 || details.max_height != 600 ||
        details.floating_x != 40 || details.floating_y != 50 || details.floating_width != 720 ||
        details.floating_height != 480 || details.close_button != 1 || details.caption_visible != 1 ||
        details.pane_border != 1 || details.maximize_button != 1 || details.pin_button != 1 || details.has_gripper != 1)
        return 0;

    if (!require_one(
            "ui_aui_pane_set_dock_location(bottom)",
            api->ui_aui_pane_set_dock_location(state->manager, state->primary_panel, KUA_AUI_BOTTOM, 2, 0, 0)) ||
        !require_one("ui_aui_update(bottom)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_get_pane_state(bottom)",
                     api->ui_aui_get_pane_state(state->manager, state->primary_panel, &pane_state)) ||
        pane_state.direction != KUA_AUI_BOTTOM || pane_state.layer != 2)
        return 0;

    if (!require_one(
            "ui_aui_pane_set_dock_location(right)",
            api->ui_aui_pane_set_dock_location(state->manager, state->primary_panel, KUA_AUI_RIGHT, 1, 0, 0)) ||
        !require_one("ui_aui_update(right)", api->ui_aui_update(state->manager)))
        return 0;

    pane_info_required = api->ui_aui_save_pane_info(state->manager, state->primary_panel, NULL, 0);
    if (pane_info_required <= 0 || (uint32_t)pane_info_required >= sizeof(pane_info))
        return 0;

    if (api->ui_aui_save_pane_info(state->manager, state->primary_panel, pane_info, sizeof(pane_info)) !=
            pane_info_required ||
        strlen(pane_info) != (size_t)pane_info_required ||
        !require_one("ui_aui_pane_set_caption(temporary)",
                     api->ui_aui_pane_set_caption(state->manager, state->primary_panel, "Temporary")) ||
        !require_one("ui_aui_load_pane_info",
                     api->ui_aui_load_pane_info(state->manager, state->primary_panel, pane_info)) ||
        !read_caption(api, state->manager, state->primary_panel, caption, sizeof(caption)) ||
        strcmp(caption, "KUA AUI profile (caption updated)") != 0)
        return 0;

    if (!require_one("ui_aui_maximize_pane", api->ui_aui_maximize_pane(state->manager, state->primary_panel)) ||
        !require_one("ui_aui_pane_get_details(maximized)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &maximized_details)) ||
        maximized_details.is_maximized != 1 ||
        !require_one("ui_aui_restore_pane", api->ui_aui_restore_pane(state->manager, state->primary_panel)) ||
        !require_one("ui_aui_pane_get_details(restored)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &restored_details)) ||
        restored_details.is_maximized != 0 ||
        !require_one("ui_aui_maximize_pane(second)", api->ui_aui_maximize_pane(state->manager, state->primary_panel)) ||
        !require_one("ui_aui_restore_maximized_pane", api->ui_aui_restore_maximized_pane(state->manager)) ||
        !require_one("ui_aui_pane_get_details(restore maximized)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &final_details)) ||
        final_details.is_maximized != 0)
        return 0;

    if (!require_one(
            "ui_aui_pane_apply_preset(toolbar)",
            api->ui_aui_pane_apply_preset(state->manager, state->primary_panel, KUA_AUI_PANE_PRESET_TOOLBAR)) ||
        !require_one("ui_aui_update(toolbar)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_pane_get_details(toolbar)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &toolbar_details)) ||
        toolbar_details.is_toolbar != 1)
        return 0;

    /* wxAuiPaneInfo::DefaultPane() preserves its existing toolbar bit. */
    if (!require_one(
            "ui_aui_pane_apply_preset(default)",
            api->ui_aui_pane_apply_preset(state->manager, state->primary_panel, KUA_AUI_PANE_PRESET_DEFAULT)) ||
        !require_one("ui_aui_update(default)", api->ui_aui_update(state->manager)))
        return 0;

    if (!require_one("ui_aui_pane_apply_preset(center)",
                     api->ui_aui_pane_apply_preset(state->manager, state->primary_panel, KUA_AUI_PANE_PRESET_CENTER)) ||
        !require_one("ui_aui_update(center)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_pane_get_details(center)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &center_details)) ||
        center_details.is_toolbar != 0)
        return 0;

    if (!require_one(
            "ui_aui_pane_apply_preset(default after center)",
            api->ui_aui_pane_apply_preset(state->manager, state->primary_panel, KUA_AUI_PANE_PRESET_DEFAULT)) ||
        !require_one("ui_aui_update(default after center)", api->ui_aui_update(state->manager)) ||
        !require_one(
            "ui_aui_pane_set_dock_location(restore right)",
            api->ui_aui_pane_set_dock_location(state->manager, state->primary_panel, KUA_AUI_RIGHT, 1, 0, 0)) ||
        !require_one("ui_aui_update(restore right)", api->ui_aui_update(state->manager)))
        return 0;

    if (!require_one("ui_aui_pane_set_icon", api->ui_aui_pane_set_icon(state->manager, state->primary_panel, icon_rgba,
                                                                       2, 2, sizeof(icon_rgba))) ||
        !require_one("ui_aui_update(icon)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_pane_get_details(icon)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &icon_details)) ||
        icon_details.has_icon != 1 ||
        !require_one("ui_aui_pane_clear_icon", api->ui_aui_pane_clear_icon(state->manager, state->primary_panel)) ||
        !require_one("ui_aui_update(clear icon)", api->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_pane_get_details(no icon)",
                     api->ui_aui_pane_get_details(state->manager, state->primary_panel, &no_icon_details)) ||
        no_icon_details.has_icon != 0)
        return 0;

    perspective_required = api->ui_aui_save_perspective(state->manager, NULL, 0);
    if (perspective_required <= 0 || (uint32_t)perspective_required >= sizeof(perspective) ||
        api->ui_aui_save_perspective(state->manager, perspective, sizeof(perspective)) != perspective_required ||
        strlen(perspective) != (size_t)perspective_required ||
        !require_one("ui_aui_load_perspective", api->ui_aui_load_perspective(state->manager, perspective, 1)))
        return 0;

    return 1;
}

static void inspect_aui_editor(const KUA_EditorContext* context)
{
    const KUA_DockingApi* docking;
    const KUA_WindowsApi* windows;
    AuiProfileState* state;
    KUA_AuiPaneOptions options = {0};

    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    if (find_state(context->editor_window))
        return;

    state = allocate_state(context->editor_window, context->editor_kind);
    if (!state) {
        log_message(2, "aui-pane-profile: state table is full; skipping this editor frame");
        return;
    }

    docking = g_host->docking;
    windows = g_host->windows;
    state->window_observer = windows->ui_window_observe(context->editor_window, on_editor_frame_event, state);
    if (!state->window_observer) {
        log_message(2, "aui-pane-profile: could not observe editor-frame destruction");
        (void)memset(state, 0, sizeof(*state));
        return;
    }

    state->manager = docking->ui_aui_get_manager(context->editor_window);
    if (!state->manager) {
        log_message(2, "aui-pane-profile: no native AUI manager is available for this editor frame");
        goto failed;
    }

    state->primary_panel = windows->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    state->secondary_panel = windows->ui_window_create(context->editor_window, KUA_UI_WINDOW_PANEL, -1, NULL, 0);
    if (!state->primary_panel || !state->secondary_panel ||
        !create_panel_label(state->primary_panel, "Extension-owned native AUI pane (primary)") ||
        !create_panel_label(state->secondary_panel, "Extension-owned inserted pane"))
        goto failed;

    options.name = "kua.example.aui.profile";
    options.caption = "KUA C11 AUI Pane Profile";
    options.direction = KUA_AUI_RIGHT;
    options.layer = 1;
    options.row = 0;
    options.position = 0;
    options.best_width = 320;
    options.best_height = 220;
    options.min_width = 160;
    options.min_height = 120;
    options.flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_PIN_BUTTON | KUA_AUI_CAPTION_VISIBLE | KUA_AUI_PANE_BORDER |
                    KUA_AUI_MOVABLE | KUA_AUI_RESIZABLE | KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE |
                    KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_MINIMIZE_BUTTON | KUA_AUI_GRIPPER | KUA_AUI_GRIPPER_TOP |
                    KUA_AUI_TOP_DOCKABLE | KUA_AUI_BOTTOM_DOCKABLE | KUA_AUI_LEFT_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;

    if (!require_one("ui_aui_add_pane", docking->ui_aui_add_pane(state->manager, state->primary_panel, &options)) ||
        !require_one("ui_aui_update(add primary)", docking->ui_aui_update(state->manager)) ||
        !require_one("ui_aui_insert_pane", docking->ui_aui_insert_pane(state->manager, state->secondary_panel,
                                                                       state->primary_panel, KUA_AUI_INSERT_ROW)) ||
        !require_one("ui_aui_update(insert secondary)", docking->ui_aui_update(state->manager)) || !inspect_pane(state))
        goto failed;

    /* The second pane demonstrated relative insertion; remove it from the manager now. */
    if (!require_one("ui_aui_detach_pane(secondary)",
                     docking->ui_aui_detach_pane(state->manager, state->secondary_panel)) ||
        !require_one("ui_aui_update(detach secondary)", docking->ui_aui_update(state->manager)))
        goto failed;
    if (!require_one("ui_window_destroy(secondary)", windows->ui_window_destroy(state->secondary_panel)))
        goto failed;

    state->secondary_panel = 0;
    state->active = 1;
    log_message(1, "aui-pane-profile: native pane operations demonstrated; primary pane remains until editor "
                   "reset/frame teardown");
    return;

failed:
    log_message(2, "aui-pane-profile: native AUI operation failed; cleaning up owned panels");
    destroy_state(state);
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->windows ||
        !host->docking)
        return 0;

#define KUA_REQUIRE_DOCKING_API(member)                                                                                \
    do {                                                                                                               \
        if (!host->docking->member)                                                                                    \
            return 0;                                                                                                  \
    } while (0)
#define KUA_REQUIRE_WINDOW_API(member)                                                                                 \
    do {                                                                                                               \
        if (!host->windows->member)                                                                                    \
            return 0;                                                                                                  \
    } while (0)

    KUA_REQUIRE_DOCKING_API(ui_aui_get_manager);
    KUA_REQUIRE_DOCKING_API(ui_aui_add_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_detach_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_update);
    KUA_REQUIRE_DOCKING_API(ui_aui_get_pane_state);
    KUA_REQUIRE_DOCKING_API(ui_aui_insert_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_show);
    KUA_REQUIRE_DOCKING_API(ui_aui_save_perspective);
    KUA_REQUIRE_DOCKING_API(ui_aui_load_perspective);
    KUA_REQUIRE_DOCKING_API(ui_aui_get_pane_count);
    KUA_REQUIRE_DOCKING_API(ui_aui_get_pane_window);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_get_details);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_get_caption);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_caption);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_sizes);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_floating_geometry);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_flags);
    KUA_REQUIRE_DOCKING_API(ui_aui_save_pane_info);
    KUA_REQUIRE_DOCKING_API(ui_aui_load_pane_info);
    KUA_REQUIRE_DOCKING_API(ui_aui_maximize_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_restore_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_restore_maximized_pane);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_apply_preset);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_icon);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_clear_icon);
    KUA_REQUIRE_DOCKING_API(ui_aui_pane_set_dock_location);

    KUA_REQUIRE_WINDOW_API(ui_window_create);
    KUA_REQUIRE_WINDOW_API(ui_window_destroy);
    KUA_REQUIRE_WINDOW_API(ui_window_observe);
    KUA_REQUIRE_WINDOW_API(ui_window_unobserve);
    KUA_REQUIRE_WINDOW_API(ui_window_set_position);
    KUA_REQUIRE_WINDOW_API(ui_window_set_size);
#undef KUA_REQUIRE_DOCKING_API
#undef KUA_REQUIRE_WINDOW_API

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context) { inspect_aui_editor(context); }

static void on_editor_reset(uint32_t editor_kind)
{
    uint32_t i;

    for (i = 0; i < KUA_AUI_PROFILE_STATE_CAPACITY; ++i) {
        if (g_states[i].active && g_states[i].editor_kind == editor_kind)
            destroy_state(&g_states[i]);
    }
}

static void shutdown_extension(void)
{
    /*
     * The runtime disables normal KUA callbacks before invoking shutdown.
     * Editor resets perform native detach/destroy while APIs are still active;
     * frame destruction lets the native parent reclaim its child windows.
     * At final shutdown only discard our local bookkeeping.
     */
    (void)memset(g_states, 0, sizeof(g_states));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

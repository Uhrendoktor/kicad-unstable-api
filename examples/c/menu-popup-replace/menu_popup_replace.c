/**
 * @page example_c_menu_popup_replace C11 menu replacement and popup
 *
 * @brief Exercise menu-bar replacement, native menu ownership and popup.
 * 
 * The extension creates a KUA-owned menu, installs it in an editor menu bar,
 * binds commands, updates labels and state, then opens a detached popup.
 * It demonstrates replacement and restoration without deleting KiCad-owned
 * menus or retaining native menu pointers.
 * 
 * @see KUA_MenusApi
 * @see KUA_HostApi::menus
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_MENU_WATCH_LIMIT 8u
#define KUA_MENU_COMMAND_BASE 0x4B560000

typedef struct MenuPresentationWatch
{
    int active;
    int menu_attached;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t menu_bar;
    uint64_t menu;
    uint64_t detached_menu;
    uint64_t popup_menu;
    uint64_t generation;
    int popup_active;
    int reset_pending;
    int cleanup_queued;
    uint64_t menu_binding;
    uint64_t window_observer;
    int32_t command_id;
} MenuPresentationWatch;

typedef struct DeferredCleanupContext
{
    MenuPresentationWatch* watch;
    uint64_t generation;
} DeferredCleanupContext;

static const KUA_HostApi* g_host;
static MenuPresentationWatch g_watches[KUA_MENU_WATCH_LIMIT];
static DeferredCleanupContext g_deferred_cleanup[KUA_MENU_WATCH_LIMIT];
static uint64_t g_next_generation;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_watch(MenuPresentationWatch* watch)
{
    uint64_t generation;
    int cleanup_queued;

    if (!watch)
        return;

    generation = watch->generation;
    cleanup_queued = watch->cleanup_queued;
    memset(watch, 0, sizeof(*watch));
    watch->generation = generation;
    watch->cleanup_queued = cleanup_queued;
}

static MenuPresentationWatch* allocate_watch(void)
{
    for (uint32_t i = 0; i < KUA_MENU_WATCH_LIMIT; ++i) {
        if (!g_watches[i].active && g_watches[i].editor_frame == 0 && !g_watches[i].cleanup_queued)
            return &g_watches[i];
    }

    return NULL;
}

static int destroy_detached_menu(MenuPresentationWatch* watch)
{
    int32_t result;

    if (!watch || !g_host || watch->detached_menu == 0)
        return 1;

    result = g_host->menus->ui_menu_destroy(watch->detached_menu);
    if (result != 1) {
        log_message(2, "menu-popup-replace: detached menu could not be destroyed yet");
        return 0;
    }

    watch->detached_menu = 0;
    return 1;
}

static int destroy_popup_menu(MenuPresentationWatch* watch)
{
    if (!watch || !g_host || watch->popup_menu == 0)
        return 1;

    if (g_host->menus->ui_menu_destroy(watch->popup_menu) != 1)
        return 0;

    watch->popup_menu = 0;
    return 1;
}

static int detach_and_destroy_menu(MenuPresentationWatch* watch)
{
    int32_t count;
    int32_t removed = 0;

    if (!watch || !g_host || watch->menu == 0)
        return 1;

    if (watch->menu_attached) {
        count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
        if (count < 0)
            return 0;

        for (int32_t index = 0; index < count; ++index) {
            if (g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)index) == watch->menu) {
                removed = g_host->menus->ui_menu_bar_remove(watch->menu_bar, (uint32_t)index);
                break;
            }
        }

        if (removed != 1)
            return 0;

        watch->menu_attached = 0;
    }

    if (g_host->menus->ui_menu_destroy(watch->menu) != 1)
        return 0;

    watch->menu = 0;
    return 1;
}

static int stop_watch(MenuPresentationWatch* watch)
{
    if (!watch || !g_host)
        return 0;

    /* Keep the trigger menu alive until its nested popup command callback has unwound. */
    if (watch->popup_active) {
        watch->reset_pending = 1;
        return 0;
    }

    if (watch->menu_binding) {
        if (g_host->menus->ui_menu_unbind(watch->menu_binding) != 1)
            return 0;
        watch->menu_binding = 0;
    }

    if (!detach_and_destroy_menu(watch) || !destroy_detached_menu(watch) || !destroy_popup_menu(watch))
        return 0;

    if (watch->window_observer) {
        if (g_host->windows->ui_window_unobserve(watch->window_observer) != 1)
            return 0;
        watch->window_observer = 0;
    }

    clear_watch(watch);
    return 1;
}

static void on_deferred_reset_cleanup(void* user_data)
{
    DeferredCleanupContext* context = (DeferredCleanupContext*)user_data;
    MenuPresentationWatch* watch;

    if (!context || !context->watch)
        return;

    watch = context->watch;
    context->watch = NULL;

    if (!watch->cleanup_queued)
        return;

    watch->cleanup_queued = 0;
    if (!watch->active || watch->generation != context->generation)
        return;

    if (watch->popup_active) {
        watch->reset_pending = 1;
        return;
    }

    if (!stop_watch(watch))
        log_message(2, "menu-popup-replace: deferred editor reset cleanup will retry at frame destruction");
}

static void queue_reset_cleanup(MenuPresentationWatch* watch)
{
    uint32_t index;

    if (!watch || !watch->active || watch->cleanup_queued || !g_host || !g_host->dispatch ||
        !g_host->dispatch->post_to_gui)
        return;

    for (index = 0; index < KUA_MENU_WATCH_LIMIT; ++index) {
        if (&g_watches[index] == watch)
            break;
    }

    if (index >= KUA_MENU_WATCH_LIMIT)
        return;

    g_deferred_cleanup[index].watch = watch;
    g_deferred_cleanup[index].generation = watch->generation;
    watch->cleanup_queued = 1;

    if (g_host->dispatch->post_to_gui(on_deferred_reset_cleanup, &g_deferred_cleanup[index]) != 1) {
        g_deferred_cleanup[index].watch = NULL;
        watch->cleanup_queued = 0;
        log_message(2, "menu-popup-replace: deferred cleanup could not be queued; "
                       "retaining watch until frame destruction");
    }
}

static void show_popup_menu(void* user_data)
{
    MenuPresentationWatch* watch = (MenuPresentationWatch*)user_data;
    uint64_t generation;
    int32_t append_result;
    int32_t popup_result;
    int32_t destroy_result;
    char message[192];

    if (!watch || !watch->active || !g_host || !watch->editor_frame || watch->popup_active || watch->popup_menu)
        return;

    generation = watch->generation;
    watch->popup_menu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (!watch->popup_menu) {
        log_message(2, "menu-popup-replace: could not create detached popup menu");
        return;
    }

    append_result = g_host->menus->ui_menu_append(watch->popup_menu, watch->command_id + 1, "Popup command",
                                                  "Dismiss this native popup menu", KUA_UI_MENU_NORMAL);
    if (append_result != 1) {
        if (watch->active && watch->generation == generation)
            (void)destroy_popup_menu(watch);
        log_message(2, "menu-popup-replace: could not add popup menu item");
        return;
    }

    /* The editor root is a borrowed KUA window handle from KUA_EditorContext. */
    watch->popup_active = 1;
    popup_result = g_host->menus->ui_menu_popup(watch->editor_frame, watch->popup_menu, -1, -1);

    /* A DESTROYING observer may have invalidated this watch while the popup loop ran. */
    if (!watch->active || watch->generation != generation)
        return;

    watch->popup_active = 0;
    if (watch->reset_pending) {
        queue_reset_cleanup(watch);
        return;
    }

    destroy_result = destroy_popup_menu(watch);
    (void)snprintf(message, sizeof(message), "menu-popup-replace: popup_result=%d detached_menu_destroy=%d",
                   (int)popup_result, (int)destroy_result);
    log_message(popup_result == 1 && destroy_result == 1 ? 1 : 2, message);
}

static void on_window_event(uint64_t window, uint32_t event_kind, void* user_data)
{
    MenuPresentationWatch* watch = (MenuPresentationWatch*)user_data;

    if (!watch || watch < g_watches || watch >= g_watches + KUA_MENU_WATCH_LIMIT || !watch->active ||
        window != watch->editor_frame || event_kind != KUA_UI_WINDOW_DESTROYING)
        return;

    /* The host revokes the frame-scoped menu/window handles as the root is destroyed. */
    clear_watch(watch);
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->menus ||
        !host->windows || !host->dispatch || !host->dispatch->post_to_gui)
        return 0;

    if (!host->menus->ui_menu_bar_get || !host->menus->ui_menu_create || !host->menus->ui_menu_append ||
        !host->menus->ui_menu_bar_append || !host->menus->ui_menu_bar_replace ||
        !host->menus->ui_menu_bar_get_menu_count || !host->menus->ui_menu_bar_get_menu ||
        !host->menus->ui_menu_bar_remove || !host->menus->ui_menu_destroy || !host->menus->ui_menu_bind ||
        !host->menus->ui_menu_unbind || !host->menus->ui_menu_popup || !host->windows->ui_window_observe ||
        !host->windows->ui_window_unobserve)
        return 0;

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    MenuPresentationWatch* watch;
    uint64_t original_menu = 0;
    uint64_t replacement_menu = 0;
    uint64_t displaced_menu = 0;
    int32_t initial_count;
    int32_t replace_result;
    int32_t final_count;
    int32_t append_result;
    uint64_t current_menu;
    char message[224];

    if (!g_host || !context || !context->editor_window ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    for (uint32_t i = 0; i < KUA_MENU_WATCH_LIMIT; ++i) {
        if (g_watches[i].active && g_watches[i].editor_frame == context->editor_window)
            return;
    }

    watch = allocate_watch();
    if (!watch) {
        log_message(2, "menu-popup-replace: no free editor watch slot");
        return;
    }

    clear_watch(watch);
    ++g_next_generation;
    if (g_next_generation == 0)
        ++g_next_generation;
    watch->generation = g_next_generation;
    watch->active = 1;
    watch->editor_kind = context->editor_kind;
    watch->editor_frame = context->editor_window;
    watch->command_id = KUA_MENU_COMMAND_BASE + (int32_t)(watch - g_watches);
    watch->window_observer = g_host->windows->ui_window_observe(watch->editor_frame, on_window_event, watch);
    if (!watch->window_observer)
        goto failed;
    watch->menu_bar = g_host->menus->ui_menu_bar_get(watch->editor_frame);
    if (!watch->menu_bar)
        goto failed;

    initial_count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
    if (initial_count < 0)
        goto failed;

    /* Append a disposable menu first so Replace never touches a KiCad-owned menu. */
    original_menu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (!original_menu)
        goto failed;

    watch->menu = original_menu;
    append_result = g_host->menus->ui_menu_append(original_menu, watch->command_id + 2, "Temporary original",
                                                  "Replaced during this example", KUA_UI_MENU_NORMAL);
    if (append_result != 1)
        goto failed;

    append_result = g_host->menus->ui_menu_bar_append(watch->menu_bar, original_menu, "Temporary menu");
    if (append_result != 1)
        goto failed;
    watch->menu_attached = 1;

    replacement_menu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (!replacement_menu)
        goto failed;

    append_result = g_host->menus->ui_menu_append(replacement_menu, watch->command_id, "Show popup menu",
                                                  "Open a detached native popup menu", KUA_UI_MENU_NORMAL);
    if (append_result != 1) {
        watch->detached_menu = replacement_menu;
        replacement_menu = 0;
        (void)destroy_detached_menu(watch);
        goto failed;
    }

    replace_result = g_host->menus->ui_menu_bar_replace(watch->menu_bar, (uint32_t)initial_count, replacement_menu,
                                                        "KUA Menus", &displaced_menu);
    if (replace_result != 1) {
        watch->detached_menu = replacement_menu;
        replacement_menu = 0;
        (void)destroy_detached_menu(watch);
        goto failed;
    }

    /* Replace transfers the new menu to the bar and returns the old menu detached. */
    watch->menu = replacement_menu;
    watch->menu_attached = 1;
    watch->detached_menu = displaced_menu ? displaced_menu : original_menu;

    if (!destroy_detached_menu(watch))
        goto failed;

    final_count = g_host->menus->ui_menu_bar_get_menu_count(watch->menu_bar);
    current_menu =
        final_count > initial_count ? g_host->menus->ui_menu_bar_get_menu(watch->menu_bar, (uint32_t)initial_count) : 0;
    if (final_count != initial_count + 1 || current_menu != replacement_menu)
        goto failed;

    watch->menu_binding = g_host->menus->ui_menu_bind(watch->editor_frame, watch->command_id, show_popup_menu, watch);
    if (!watch->menu_binding)
        goto failed;

    (void)snprintf(message, sizeof(message), "menu-popup-replace: installed replacement menu in editor=%u frame=%llu",
                   (unsigned int)watch->editor_kind, (unsigned long long)watch->editor_frame);
    log_message(1, message);
    return;

failed:
    if (replacement_menu && replacement_menu != watch->menu)
        (void)g_host->menus->ui_menu_destroy(replacement_menu);

    if (!stop_watch(watch))
        log_message(2, "menu-popup-replace: cleanup remains pending until frame destruction");
    log_message(3, "menu-popup-replace: could not install the menu presentation example");
}

static void on_editor_reset(uint32_t editor_kind)
{
    for (uint32_t i = 0; i < KUA_MENU_WATCH_LIMIT; ++i) {
        MenuPresentationWatch* watch = &g_watches[i];

        if (watch->active && watch->editor_kind == editor_kind && !stop_watch(watch)) {
            if (watch->popup_active)
                log_message(1, "menu-popup-replace: editor reset deferred until the nested popup command returns");
            else
                log_message(2, "menu-popup-replace: editor reset cleanup will retry at frame destruction");
        }
    }
}

static void shutdown_extension(void)
{
    /* Frame-scoped registrations are revoked before shutdown; make no UI calls here. */
    for (uint32_t i = 0; i < KUA_MENU_WATCH_LIMIT; ++i)
        clear_watch(&g_watches[i]);

    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

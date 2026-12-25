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
    int popup_active;
    int reset_pending;
    int deferred_reset_queued;
    uint32_t editor_kind;
    uint64_t editor_frame;
    uint64_t menu_bar;
    uint64_t menu;
    uint64_t detached_menu;
    uint64_t popup_menu;
    uint64_t menu_binding;
    uint64_t window_observer;
    int32_t command_id;
} MenuPresentationWatch;

static const KUA_HostApi* g_host;
static MenuPresentationWatch g_watches[KUA_MENU_WATCH_LIMIT];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void clear_watch(MenuPresentationWatch* watch)
{
    if (watch)
        memset(watch, 0, sizeof(*watch));
}

static MenuPresentationWatch* allocate_watch(void)
{
    for (uint32_t i = 0; i < KUA_MENU_WATCH_LIMIT; ++i) {
        if (!g_watches[i].active && g_watches[i].editor_frame == 0 && !g_watches[i].deferred_reset_queued)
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

static int destroy_popup_menu(MenuPresentationWatch* watch)
{
    if (!watch || !g_host || watch->popup_menu == 0)
        return 1;

    if (g_host->menus->ui_menu_destroy(watch->popup_menu) != 1)
        return 0;

    watch->popup_menu = 0;
    return 1;
}

static int stop_watch(MenuPresentationWatch* watch)
{
    if (!watch || !g_host)
        return 0;

    if (watch->popup_active) {
        watch->reset_pending = 1;
        return 0;
    }

    if (!destroy_popup_menu(watch))
        return 0;

    if (watch->menu_binding) {
        if (g_host->menus->ui_menu_unbind(watch->menu_binding) != 1)
            return 0;
        watch->menu_binding = 0;
    }

    if (!detach_and_destroy_menu(watch) || !destroy_detached_menu(watch))
        return 0;

    if (watch->window_observer) {
        if (g_host->windows->ui_window_unobserve(watch->window_observer) != 1)
            return 0;
        watch->window_observer = 0;
    }

    clear_watch(watch);
    return 1;
}

static void finish_deferred_reset(void* user_data)
{
    MenuPresentationWatch* watch = (MenuPresentationWatch*)user_data;

    if (!watch)
        return;

    watch->deferred_reset_queued = 0;
    if (!watch->active) {
        clear_watch(watch);
        return;
    }

    if (watch->popup_active || !watch->reset_pending || !g_host)
        return;

    watch->reset_pending = 0;
    if (!stop_watch(watch)) {
        if (watch->active)
            watch->reset_pending = 1;
        log_message(2, "menu-popup-replace: deferred reset cleanup remains pending until frame destruction");
    }
}

static void show_popup_menu(void* user_data)
{
    MenuPresentationWatch* watch = (MenuPresentationWatch*)user_data;
    int32_t append_result;
    int32_t popup_result;
    int32_t destroy_result;
    char message[192];

    if (!watch || !watch->active || !g_host || !watch->editor_frame || watch->popup_active ||
        watch->popup_menu != 0)
        return;

    watch->popup_menu = g_host->menus->ui_menu_create(watch->editor_frame);
    if (!watch->popup_menu) {
        log_message(2, "menu-popup-replace: could not create detached popup menu");
        return;
    }

    append_result = g_host->menus->ui_menu_append(watch->popup_menu, watch->command_id + 1, "Popup command",
                                                  "Dismiss this native popup menu", KUA_UI_MENU_NORMAL);
    if (append_result != 1) {
        if (!destroy_popup_menu(watch))
            log_message(2, "menu-popup-replace: failed to release a popup menu without its command item");
        log_message(2, "menu-popup-replace: could not add popup menu item");
        return;
    }

    /* The editor root is a borrowed KUA window handle from KUA_EditorContext. */
    watch->popup_active = 1;
    popup_result = g_host->menus->ui_menu_popup(watch->editor_frame, watch->popup_menu, -1, -1);

    /* DESTROYING may have cleared every frame-scoped handle during the nested popup loop. */
    if (!watch->active)
        return;

    watch->popup_active = 0;
    if (watch->reset_pending) {
        if (!g_host->dispatch || !g_host->dispatch->post_to_gui ||
            g_host->dispatch->post_to_gui(finish_deferred_reset, watch) != 1) {
            log_message(2, "menu-popup-replace: could not queue deferred reset cleanup");
        }
        else {
            watch->deferred_reset_queued = 1;
        }
        return;
    }

    destroy_result = destroy_popup_menu(watch) ? 1 : 0;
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

    /* The host revokes frame-scoped handles; reserve the slot until a queued reset callback is consumed. */
    {
        const int deferred_reset_queued = watch->deferred_reset_queued;
        clear_watch(watch);
        watch->deferred_reset_queued = deferred_reset_queued;
    }
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->dispatch ||
        !host->dispatch->post_to_gui || !host->menus || !host->windows)
        return 0;

    if (!host->menus->ui_menu_bar_get || !host->menus->ui_menu_create || !host->menus->ui_menu_append ||
        !host->menus->ui_menu_bar_append || !host->menus->ui_menu_bar_replace ||
        !host->menus->ui_menu_bar_get_menu_count || !host->menus->ui_menu_bar_get_menu ||
        !host->menus->ui_menu_bar_remove || !host->menus->ui_menu_destroy || !host->menus->ui_menu_bind ||
        !host->menus->ui_menu_unbind || !host->menus->ui_menu_popup || !host->windows->ui_window_observe ||
        !host->windows->ui_window_unobserve)
        return 0;

    memset(g_watches, 0, sizeof(g_watches));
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
        if (!watch->active || watch->editor_kind != editor_kind)
            continue;

        if (watch->popup_active) {
            watch->reset_pending = 1;
            log_message(1, "menu-popup-replace: reset deferred until the native popup loop returns");
            continue;
        }

        if (!stop_watch(watch))
            log_message(2, "menu-popup-replace: editor reset cleanup will retry at frame destruction");
    }
}

static void shutdown_extension(void)
{
    /* Frame-scoped registrations are revoked before shutdown; make no UI calls here. */
    memset(g_watches, 0, sizeof(g_watches));
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

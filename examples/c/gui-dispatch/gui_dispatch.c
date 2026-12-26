/**
 * @page example_c_gui_dispatch C11 GUI-thread dispatch example
 *
 * # GUI-thread dispatch (C11)
 *
 * This small C11 extension demonstrates the `KUA_DispatchApi.post_to_gui`
 * contract. When an editor lifecycle callback runs, the sample queues a second
 * callback for the KiCad GUI event loop. The KiCad log first records
 * `callback-queued`, then records `callback-ran` when the deferred callback is
 * delivered.
 *
 * A return value of `1` means the request was queued; it does not mean the
 * callback has already run. A return value of `0` means the host rejected the
 * request (for example, because dispatch is disabled during shutdown).
 *
 * The callback receives a static `user_data` structure owned by the extension.
 * It remains valid for the loaded module's lifetime, so the sample does not
 * allocate memory or retain a stack pointer for later delivery. Only one request
 * is outstanding at a time; the state is not overwritten while the callback is
 * pending.
 *
 * The API may be called from another thread, but this minimal example queues
 * from `on_editor_window_created` to show deferred execution without introducing
 * a platform-specific worker-thread implementation. The queued callback itself
 * always runs on the editor GUI thread.
 *
 * Queued callbacks have no cancellation token. If editor shutdown begins before
 * delivery, the host may suppress the callback. Keep `user_data` alive until it
 * runs or the extension/host shutdown path has made further delivery impossible.
 * The sample's static state is intentionally not freed from the shutdown
 * callback.
 *
 * The sample logs only copied editor identifiers; it does not use a window
 * handle after the callback, modify document data, or invoke editor UI operations.
 *
 * ## Build
 *
 * From the repository root:
 *
 * ```sh
 * cmake -S examples/c/gui-dispatch -B build/gui-dispatch -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/gui-dispatch --config Release --parallel
 * ```
 *
 * Install the generated module and manifest through the normal KUA plugin flow
 * in a disposable KiCad installation, then inspect the KiCad log for
 * `gui-dispatch:` records.
 *
 * @example examples/c/gui-dispatch/gui_dispatch.c
 */

/**
 * @file gui_dispatch.c
 * @brief Demonstrate deferred GUI-thread dispatch with the C11 KUA capability ABI.
 *
 * The extension queues one callback from its editor-created notification.
 * The callback runs later through the wxWidgets event loop; post_to_gui()
 * returning 1 means queued, not completed.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>

typedef struct DeferredDispatchState
{
    const KUA_HostApi* host;
    uint64_t editor_window;
    uint32_t editor_kind;
    uint32_t sequence;
    int pending;
} DeferredDispatchState;

/*
 * The queued callback receives this static object as user_data. It remains
 * alive for the lifetime of the loaded module; no heap allocation or
 * callback-scoped pointer is retained.
 */
static DeferredDispatchState g_dispatch_state;

static void log_message(int32_t level, const char* message)
{
    if (g_dispatch_state.host && g_dispatch_state.host->core && g_dispatch_state.host->core->log && message)
        g_dispatch_state.host->core->log(level, message);
}

static void on_deferred_gui_callback(void* user_data)
{
    DeferredDispatchState* state = (DeferredDispatchState*)user_data;
    char message[192];

    if (state != &g_dispatch_state || !state->host || !state->host->core || !state->host->core->log)
        return;

    state->pending = 0;
    (void)snprintf(message, sizeof(message), "gui-dispatch: callback-ran|sequence=%u|editor=%u|window=%llu",
                   (unsigned int)state->sequence, (unsigned int)state->editor_kind,
                   (unsigned long long)state->editor_window);
    state->host->core->log(1, message);
}

static int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->dispatch ||
        !host->dispatch->post_to_gui)
        return 0;

    g_dispatch_state.host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    char message[192];
    int32_t result;

    if (!g_dispatch_state.host || !context || !context->editor_window)
        return;

    /*
     * Keep one request outstanding so the static user_data cannot be
     * overwritten before the queued callback consumes it.
     */
    if (g_dispatch_state.pending) {
        log_message(1, "gui-dispatch: callback-already-pending");
        return;
    }

    ++g_dispatch_state.sequence;
    g_dispatch_state.editor_kind = context->editor_kind;
    g_dispatch_state.editor_window = context->editor_window;
    g_dispatch_state.pending = 1;

    result = g_dispatch_state.host->dispatch->post_to_gui(on_deferred_gui_callback, &g_dispatch_state);
    if (result != 1) {
        g_dispatch_state.pending = 0;
        (void)snprintf(message, sizeof(message), "gui-dispatch: queue-rejected|result=%d", (int)result);
        log_message(2, message);
        return;
    }

    (void)snprintf(message, sizeof(message), "gui-dispatch: callback-queued|sequence=%u|editor=%u",
                   (unsigned int)g_dispatch_state.sequence, (unsigned int)context->editor_kind);
    log_message(1, message);
}

static void shutdown_extension(void)
{
    /*
     * Do not free user_data here. The host may drop a queued callback once
     * shutdown begins; the static state remains valid until module unload.
     */
    g_dispatch_state.host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown_extension);

/**
 * @page example_c_action_inventory C11 action inventory example
 *
 * # C11 native action inventory
 *
 * This C11 extension demonstrates the read-only native action-descriptor API in
 * primary Eeschema and PCB Editor. When each editor frame becomes available, it
 * calls `ui_action_get_count` and copies up to the first 32 action descriptors
 * with `ui_action_get_descriptor`.
 *
 * For each copied action it logs:
 *
 * - the action name and optional action group;
 * - native action scope and activation/notification flags;
 * - toolbar-state flags and icon identifier;
 * - native action/UI command identifiers and explicit-UI-ID state;
 * - current and default primary/alternate hotkey key codes.
 *
 * The API filters null and repeated native action pointers before assigning
 * indices. Indices describe only the current filtered KIFACE action snapshot;
 * they are not persistent identifiers and must not be cached for later calls.
 * The sample copies strings and scalar fields immediately and retains no
 * `TOOL_ACTION*`, KIFACE pointer, or other native C++ object.
 *
 * The output is capped at 32 descriptors per editor to avoid flooding the KiCad
 * log. A truncated output is informational, not an enumeration failure.
 *
 * ## Important limits
 *
 * This is action discovery only. It does not execute actions, add/remove toolbar
 * buttons, bind menu commands to KiCad actions, or expose translated menu
 * labels/tooltips and native `ki::any` action parameters. The API's copied
 * toolbar-state metadata does not mutate a toolbar. Native action execution and
 * toolbar operations still require a KiCad-owned exported/virtual dispatch
 * service; see [the maintainer action-dispatch boundary note](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/native-tool-dispatch-proposal.md).
 *
 * ## Build
 *
 * From the repository root:
 *
 *     cmake -S examples/c/action-inventory -B build/action-inventory -DCMAKE_BUILD_TYPE=Release
 *     cmake --build build/action-inventory --parallel
 *
 * The build produces a native module under
 * `build/action-inventory/native/extensions/`. Install the generated manifest
 * and module with the usual KUA extension deployment mechanism for a matching
 * KiCad build.
 *
 * The sample is intentionally C11-only; it does not include KiCad C++ headers or
 * link against KiCad implementation symbols.
 *
 * @example examples/c/action-inventory/action_inventory.c
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_ACTION_NAME_CAPACITY 512u
#define KUA_ACTION_GROUP_CAPACITY 256u
#define KUA_ACTION_DISPLAY_LIMIT 32

static const KUA_HostApi* g_host;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static const char* scope_name(uint32_t scope)
{
    switch (scope) {
    case KUA_UI_ACTION_SCOPE_CONTEXT:
        return "context";
    case KUA_UI_ACTION_SCOPE_ACTIVE:
        return "active";
    case KUA_UI_ACTION_SCOPE_GLOBAL:
        return "global";
    default:
        return "unknown";
    }
}

static void inspect_actions(uint64_t editor_frame, uint32_t editor_kind)
{
    int32_t count = g_host->editor->ui_action_get_count(editor_frame);
    int32_t descriptor_errors = 0;
    int32_t described = 0;
    int32_t index;
    int32_t limit;
    char message[1024];

    if (count < 0) {
        (void)snprintf(message, sizeof(message),
                       "action-inventory: could not read action count for editor=%u (result=%d)",
                       (unsigned int)editor_kind, (int)count);
        log_message(3, message);
        return;
    }

    (void)snprintf(message, sizeof(message), "action-inventory: editor=%u exposes %d native action descriptor(s)",
                   (unsigned int)editor_kind, (int)count);
    log_message(1, message);

    limit = count < KUA_ACTION_DISPLAY_LIMIT ? count : KUA_ACTION_DISPLAY_LIMIT;

    for (index = 0; index < limit; ++index) {
        KUA_UiActionDescriptor descriptor;
        char action_name[KUA_ACTION_NAME_CAPACITY];
        char action_group[KUA_ACTION_GROUP_CAPACITY];
        int32_t result;

        memset(&descriptor, 0, sizeof(descriptor));

        action_name[0] = '\0';
        action_group[0] = '\0';

        result =
            g_host->editor->ui_action_get_descriptor(editor_frame, (uint32_t)index, &descriptor, action_name,
                                                     KUA_ACTION_NAME_CAPACITY, action_group, KUA_ACTION_GROUP_CAPACITY);

        if (result != 1) {
            ++descriptor_errors;
            (void)snprintf(message, sizeof(message), "action-inventory: editor=%u index=%d descriptor result=%d",
                           (unsigned int)editor_kind, (int)index, (int)result);
            log_message(2, message);
            continue;
        }

        ++described;
        (void)snprintf(message, sizeof(message),
                       "action-inventory: editor=%u index=%d name=%s group=%s scope=%s flags=0x%08x "
                       "toolbar=0x%08x icon=%u action_id=%d ui_id=%d custom_ui=%d "
                       "hotkey=%d/%d default_hotkey=%d/%d",
                       (unsigned int)editor_kind, (int)index, action_name, action_group[0] ? action_group : "(none)",
                       scope_name(descriptor.scope), (unsigned int)descriptor.flags,
                       (unsigned int)descriptor.toolbar_state, (unsigned int)descriptor.icon_id,
                       (int)descriptor.action_id, (int)descriptor.ui_id, (int)descriptor.has_custom_ui_id,
                       (int)descriptor.hotkey, (int)descriptor.hotkey_alt, (int)descriptor.default_hotkey,
                       (int)descriptor.default_hotkey_alt);
        log_message(1, message);
    }

    (void)snprintf(message, sizeof(message),
                   "action-inventory: editor=%u described=%d descriptor_errors=%d shown_limit=%d total=%d",
                   (unsigned int)editor_kind, (int)described, (int)descriptor_errors, (int)KUA_ACTION_DISPLAY_LIMIT,
                   (int)count);
    log_message(descriptor_errors ? 2 : 1, message);

    if (count > KUA_ACTION_DISPLAY_LIMIT)
        log_message(1,
                    "action-inventory: output capped; call the host API with later indices to inspect the remainder");
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->editor ||
        !host->editor->ui_action_get_count || !host->editor->ui_action_get_descriptor) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    uint64_t frame_handle;

    if (!g_host || !context || context->editor_window == 0 ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB)) {
        return;
    }

    frame_handle = context->editor_window;
    inspect_actions(frame_handle, context->editor_kind);
}

static void on_editor_reset(uint32_t editor_kind) { (void)editor_kind; }

static void shutdown_extension(void)
{
    /* The sample retains no frame handle or native action pointer between callbacks. */
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

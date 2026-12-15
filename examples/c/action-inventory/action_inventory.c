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
    if (g_host && g_host->log && message)
        g_host->log(level, message);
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
    int32_t count = g_host->ui_action_get_count(editor_frame);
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
        descriptor.struct_size = (uint32_t)sizeof(descriptor);

        action_name[0] = '\0';
        action_group[0] = '\0';

        result = g_host->ui_action_get_descriptor(editor_frame, (uint32_t)index, &descriptor, action_name,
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
    const size_t required_size =
        offsetof(KUA_HostApi, ui_action_get_descriptor) + sizeof(((KUA_HostApi*)0)->ui_action_get_descriptor);

    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || host->struct_size < required_size)
        return 0;

    if (!host->log || !host->ui_window_get_handle || !host->ui_action_get_count || !host->ui_action_get_descriptor) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    const size_t frame_end = offsetof(KUA_EditorContext, frame) + sizeof(((KUA_EditorContext*)0)->frame);
    uint64_t frame_handle;

    if (!g_host || !context || context->struct_size < frame_end || !context->frame ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB)) {
        return;
    }

    frame_handle = g_host->ui_window_get_handle(context->frame);
    if (frame_handle == 0) {
        log_message(3, "action-inventory: could not acquire the primary editor frame handle");
        return;
    }

    inspect_actions(frame_handle, context->editor_kind);
}

static void on_editor_reset(uint32_t editor_kind) { (void)editor_kind; }

static void shutdown_extension(void)
{
    /* The sample retains no frame handle or native action pointer between callbacks. */
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

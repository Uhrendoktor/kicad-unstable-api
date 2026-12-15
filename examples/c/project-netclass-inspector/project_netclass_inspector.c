#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_NET_CLASS_NAME_CAPACITY 256u

static const KUA_HostApi* g_host;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void inspect_project_net_classes(uint64_t editor_frame)
{
    int32_t count;
    uint32_t index;
    char message[640];

    count = g_host->editor->ui_project_get_net_class_count(editor_frame);
    if (count < 0) {
        log_message(2, "project-netclasses: project snapshot is unavailable");
        return;
    }

    (void)snprintf(message, sizeof(message), "project-netclasses: %d explicit class(es)", (int)count);
    log_message(1, message);

    for (index = 0; index < (uint32_t)count; ++index) {
        char name[KUA_NET_CLASS_NAME_CAPACITY];
        KUA_NetClassProperties properties;
        int32_t required;
        int32_t copied;
        int32_t result;

        required = g_host->editor->ui_project_get_net_class_name(editor_frame, index, NULL, 0);
        if (required < 0 || (uint32_t)required >= sizeof(name)) {
            (void)snprintf(message, sizeof(message),
                           "project-netclasses: index=%u name query failed (result=%d)",
                           (unsigned int)index, (int)required);
            log_message(2, message);
            continue;
        }

        memset(name, 0, sizeof(name));
        copied = g_host->editor->ui_project_get_net_class_name(editor_frame, index, name, (uint32_t)sizeof(name));
        if (copied != required) {
            (void)snprintf(message, sizeof(message),
                           "project-netclasses: index=%u name copy failed (result=%d)",
                           (unsigned int)index, (int)copied);
            log_message(2, message);
            continue;
        }

        memset(&properties, 0, sizeof(properties));
        result = g_host->editor->ui_project_get_net_class_properties(editor_frame, index, &properties);
        if (result != 1) {
            (void)snprintf(message, sizeof(message),
                           "project-netclasses: index=%u properties failed (result=%d)",
                           (unsigned int)index, (int)result);
            log_message(2, message);
            continue;
        }

        (void)snprintf(
            message, sizeof(message),
            "project-netclasses: index=%u name=%s default=%d clearance=%dIU track=%dIU "
            "via=%d/%dIU microvia=%d/%dIU diffpair=%d/%d/%dIU",
            (unsigned int)index, name, (int)properties.is_default,
            (int)properties.clearance_iu, (int)properties.track_width_iu,
            (int)properties.via_diameter_iu, (int)properties.via_drill_iu,
            (int)properties.microvia_diameter_iu, (int)properties.microvia_drill_iu,
            (int)properties.diff_pair_width_iu, (int)properties.diff_pair_gap_iu,
            (int)properties.diff_pair_via_gap_iu);
        log_message(1, message);
    }
}

static int initialize(const KUA_HostApi* host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 ||
        host->core == NULL || host->core->log == NULL || host->editor == NULL ||
        host->editor->ui_project_get_net_class_count == NULL ||
        host->editor->ui_project_get_net_class_name == NULL ||
        host->editor->ui_project_get_net_class_properties == NULL)
        return 0;

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    if (g_host == NULL || context == NULL || context->editor_window == 0)
        return;

    inspect_project_net_classes(context->editor_window);
}

static void shutdown_extension(void)
{
    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown_extension);

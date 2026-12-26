/**
 * @file project_netclass_inspector.c
 * @brief Read-only C11 example for the explicit project net-class snapshot.
 *
 * @details This extension enumerates the default net class and named classes
 * from the live KIWAY-owned project settings on Eeschema and PCB Editor.
 * Names are copied as UTF-8 strings using the required-length query and
 * bounded-copy form. Nine explicit PCB routing dimensions are copied into
 * KUA_NetClassProperties; -1 means that a dimension is not explicitly set.
 * All calls are synchronous on the owning editor GUI thread.
 *
 * The snapshot is intentionally not an effective-rule resolver. It omits
 * inherited values, net-to-class assignment matching, pattern/composite
 * classes, board-resolved values, schematic wire/bus widths, descriptions,
 * colors, line style and priority. It exposes no NETCLASS pointer and no
 * persistent project-settings handle.
 *
 * @page kua_project_netclass_inspector Project net-class snapshot example
 * @brief Enumerate and copy the project's explicit net-class routing values.
 *
 * The example checks the ABI version and all required capability pointers
 * during initialization. In each primary editor it calls
 * `ui_project_get_net_class_count`, performs a length query followed by a
 * bounded UTF-8 name copy, then reads the fixed-layout
 * `KUA_NetClassProperties` snapshot. The returned values are copied at call
 * time; extensions must query again after project settings change or reload.
 *
 * Index zero identifies the default class. Remaining classes follow the
 * native map's lexical name order. The snapshot contains these nine raw
 * internal-unit fields: clearance, track width, via diameter/drill, microvia
 * diameter/drill, differential-pair width/gap and differential-pair via gap.
 * An unset dimension is reported as -1. Zero is a valid explicit value.
 *
 * A zero result from the name operation means that the requested index is
 * out of range or project settings are unavailable. In that case the output
 * buffer is left unchanged. A negative result indicates invalid arguments,
 * frame/KIWAY resolution or calling-thread context. Properties are written
 * atomically only on success.
 *
 * @section kua_project_netclass_limitations Limitations
 *
 * This is a read-only settings snapshot, not an effective-rule resolver. It
 * does not return net assignments, pattern/composite-class matching,
 * inherited or board-resolved values, setters, a persistent NETCLASS handle,
 * or the rest of KiCad's NETCLASS metadata.
 *
 * @see KUA_NetClassProperties
 * @see KUA_EditorApi
 */
 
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
            (void)snprintf(message, sizeof(message), "project-netclasses: index=%u name query failed (result=%d)",
                           (unsigned int)index, (int)required);
            log_message(2, message);
            continue;
        }

        memset(name, 0, sizeof(name));
        copied = g_host->editor->ui_project_get_net_class_name(editor_frame, index, name, (uint32_t)sizeof(name));
        if (copied != required) {
            (void)snprintf(message, sizeof(message), "project-netclasses: index=%u name copy failed (result=%d)",
                           (unsigned int)index, (int)copied);
            log_message(2, message);
            continue;
        }

        memset(&properties, 0, sizeof(properties));
        result = g_host->editor->ui_project_get_net_class_properties(editor_frame, index, &properties);
        if (result != 1) {
            (void)snprintf(message, sizeof(message), "project-netclasses: index=%u properties failed (result=%d)",
                           (unsigned int)index, (int)result);
            log_message(2, message);
            continue;
        }

        (void)snprintf(message, sizeof(message),
                       "project-netclasses: index=%u name=%s default=%d clearance=%dIU track=%dIU "
                       "via=%d/%dIU microvia=%d/%dIU diffpair=%d/%d/%dIU",
                       (unsigned int)index, name, (int)properties.is_default, (int)properties.clearance_iu,
                       (int)properties.track_width_iu, (int)properties.via_diameter_iu, (int)properties.via_drill_iu,
                       (int)properties.microvia_diameter_iu, (int)properties.microvia_drill_iu,
                       (int)properties.diff_pair_width_iu, (int)properties.diff_pair_gap_iu,
                       (int)properties.diff_pair_via_gap_iu);
        log_message(1, message);
    }
}

static int initialize(const KUA_HostApi* host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 || host->core == NULL || host->core->log == NULL ||
        host->editor == NULL || host->editor->ui_project_get_net_class_count == NULL ||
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

static void shutdown_extension(void) { g_host = NULL; }

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown_extension);

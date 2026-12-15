#include <kicad_unstable_api/plugin_metadata.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define KUA_DOCUMENT_UUID_CAPACITY 64u
#define KUA_SHEET_PATH_CAPACITY 4096u

static const KUA_HostApi* g_host;

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static void inspect_sheet_paths(uint64_t editor_frame, uint32_t editor_kind)
{
    char document_uuid[KUA_DOCUMENT_UUID_CAPACITY];
    uint32_t count = 0;
    int32_t result;
    uint32_t index;
    char message[256];

    if (editor_kind != KUA_EDITOR_SCHEMATIC) {
        log_message(1, "sheet-paths: available only in the primary Eeschema editor");
        return;
    }

    memset(document_uuid, 0, sizeof(document_uuid));
    result = g_host->editor->ui_document_get_identity(editor_frame, document_uuid, sizeof(document_uuid));
    if (result < 0 || (size_t)result >= sizeof(document_uuid)) {
        log_message(2, "sheet-paths: could not read the active root schematic UUID");
        return;
    }

    result = g_host->editor->ui_schematic_get_sheet_path_count(editor_frame, document_uuid, &count);
    if (result != 1) {
        (void)snprintf(message, sizeof(message), "sheet-paths: count query failed (result=%d)", (int)result);
        log_message(2, message);
        return;
    }

    (void)snprintf(message, sizeof(message), "sheet-paths: Eeschema exposes %u sheet-instance path(s)",
                   (unsigned int)count);
    log_message(1, message);

    for (index = 0; index < count; ++index) {
        char path[KUA_SHEET_PATH_CAPACITY];
        int32_t path_length = g_host->editor->ui_schematic_get_sheet_path_at(
            editor_frame, document_uuid, index, path, sizeof(path));

        if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
            (void)snprintf(message, sizeof(message), "sheet-paths: index=%u query failed (result=%d)",
                           (unsigned int)index, (int)path_length);
            log_message(2, message);
            continue;
        }

        (void)snprintf(message, sizeof(message), "sheet-paths: index=%u path=%s", (unsigned int)index, path);
        log_message(1, message);
    }
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->editor ||
        !host->editor->ui_document_get_identity || !host->editor->ui_schematic_get_sheet_path_count ||
        !host->editor->ui_schematic_get_sheet_path_at) {
        return 0;
    }

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || context->editor_window == 0)
        return;

    inspect_sheet_paths(context->editor_window, context->editor_kind);
}

static void on_editor_reset(uint32_t editor_kind) { (void)editor_kind; }

static void shutdown_extension(void) { g_host = NULL; }

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

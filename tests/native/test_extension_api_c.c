#include "kicad_unstable_api/extension_api.h"

#include <stddef.h>
#include <stdint.h>

_Static_assert(KUA_EXTENSION_ABI_V1 == 1u, "Unexpected extension ABI version");
_Static_assert(sizeof(((KUA_HostApi*)0)->abi_version) == sizeof(uint32_t), "ABI version must be fixed-width");
_Static_assert(offsetof(KUA_HostApi, abi_version) == 0, "Root descriptor must begin with abi_version");
_Static_assert(offsetof(KUA_HostApi, core) > offsetof(KUA_HostApi, editor_kind),
               "Capability pointers must follow root metadata");
_Static_assert(offsetof(KUA_EditorContext, editor_window) > offsetof(KUA_EditorContext, editor_kind),
               "Editor context must expose the kind before the KUA handle");
_Static_assert(sizeof(((KUA_EditorContext*)0)->editor_window) == sizeof(uint64_t),
               "Editor context must use an opaque KUA handle");
_Static_assert(sizeof(KUA_CoreApi) >= sizeof(void (*)(int32_t, const char*)),
               "Core capability must contain its logging callback");
_Static_assert(sizeof(KUA_GraphicsApi) >= sizeof(void*),
               "Graphics capability must have a fixed C function-table layout");
_Static_assert(sizeof(KUA_WindowsApi) >= sizeof(void*), "Windows capability must have a fixed C function-table layout");
/* New Editor capability members must remain append-only to preserve all prior offsets. */
_Static_assert(offsetof(KUA_EditorApi, ui_document_get_item_bounds) > offsetof(KUA_EditorApi, ui_action_get_descriptor),
               "Document bounds must be appended to the editor capability");
_Static_assert(offsetof(KUA_EditorApi, ui_schematic_get_sheet_path_count) >
                   offsetof(KUA_EditorApi, ui_document_get_item_bounds),
               "Sheet path snapshot operations must append to the editor capability");
_Static_assert(offsetof(KUA_EditorApi, ui_schematic_get_sheet_path_at) >
                   offsetof(KUA_EditorApi, ui_schematic_get_sheet_path_count),
               "Indexed sheet path lookup must follow the count operation");
_Static_assert(offsetof(KUA_EditorApi, ui_document_get_builtin_field_value) >
                   offsetof(KUA_EditorApi, ui_schematic_get_sheet_path_at),
               "Built-in document fields must append after sheet path operations");
_Static_assert(KUA_UI_DOCUMENT_FIELD_REFERENCE == 1 && KUA_UI_DOCUMENT_FIELD_DESCRIPTION == 5,
               "KUA field-kind values must remain stable");

_Static_assert(offsetof(KUA_GraphicsApi, ui_canvas_query_unique_item_candidate) >
                   offsetof(KUA_GraphicsApi, ui_canvas_input_unsubscribe),
               "Canvas candidate lookup must be appended to the graphics capability");

static int32_t test_document_get_item_bounds(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                             const char* item_uuid, int32_t* has_bounds, double* left, double* top,
                                             double* right, double* bottom)
{
    (void)editor_frame;
    (void)document_uuid;
    (void)sheet_path;
    (void)item_uuid;
    (void)has_bounds;
    (void)left;
    (void)top;
    (void)right;
    (void)bottom;
    return 1;
}

static int32_t test_canvas_query_unique_item_candidate(
    uint64_t editor_frame, double world_x, double world_y, int32_t accuracy_iu, char* item_uuid,
    uint32_t item_uuid_capacity, char* item_class, uint32_t item_class_capacity, char* document_uuid,
    uint32_t document_uuid_capacity, char* sheet_path, uint32_t sheet_path_capacity, int32_t* view_layer,
    int32_t* has_bounds, double* left, double* top, double* right, double* bottom, uint32_t* candidate_count)
{
    (void)editor_frame;
    (void)world_x;
    (void)world_y;
    (void)accuracy_iu;
    (void)item_uuid;
    (void)item_uuid_capacity;
    (void)item_class;
    (void)item_class_capacity;
    (void)document_uuid;
    (void)document_uuid_capacity;
    (void)sheet_path;
    (void)sheet_path_capacity;
    (void)view_layer;
    (void)has_bounds;
    (void)left;
    (void)top;
    (void)right;
    (void)bottom;
    (void)candidate_count;
    return 1;
}

static int32_t test_builtin_field_value(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                        const char* item_uuid, uint32_t field_kind, int32_t* field_found, char* buffer,
                                        uint32_t capacity)
{
    static const char value[] = "value";
    uint32_t index;

    if (editor_frame != 7u || document_uuid == NULL || sheet_path == NULL || item_uuid == NULL || field_found == NULL ||
        (!buffer && capacity != 0u) || field_kind != KUA_UI_DOCUMENT_FIELD_VALUE)
        return -1;

    if (buffer && capacity > 0u) {
        const uint32_t copied = 5u < capacity - 1u ? 5u : capacity - 1u;
        for (index = 0; index < copied; ++index)
            buffer[index] = value[index];
        buffer[copied] = '\0';
    }

    *field_found = 1;
    return 5;
}

static int g_log_called;
static int g_post_called;

static void test_log(int32_t level, const char* message)
{
    if (level == 3 && message != NULL)
        g_log_called = 1;
}

static void test_gui_callback(void* user_data)
{
    if (user_data == (void*)(uintptr_t)0x1234)
        g_post_called = 1;
}

static int32_t test_initialize(const KUA_HostApi* host)
{
    return host != NULL && host->abi_version == KUA_EXTENSION_ABI_V1 && host->core != NULL && host->core->log != NULL
               ? 1
               : 0;
}

int main(void)
{
    KUA_CoreApi core = {0};
    KUA_DispatchApi dispatch = {0};
    KUA_EditorApi editor_api = {0};
    KUA_GraphicsApi graphics_api = {0};
    KUA_HostApi host = {0};
    KUA_EditorContext editor = {0};
    KUA_ExtensionApi extension = {0};

    core.log = test_log;
    dispatch.post_to_gui = NULL;
    editor_api.ui_document_get_item_bounds = test_document_get_item_bounds;
    editor_api.ui_document_get_builtin_field_value = test_builtin_field_value;
    graphics_api.ui_canvas_query_unique_item_candidate = test_canvas_query_unique_item_candidate;

    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.host_build_tag = "c-abi-test";
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
    host.core = &core;
    host.dispatch = &dispatch;
    host.editor = &editor_api;
    host.graphics = &graphics_api;

    editor.editor_kind = KUA_EDITOR_SCHEMATIC;
    editor.editor_window = UINT64_C(0x1020304050607080);

    extension.abi_version = KUA_EXTENSION_ABI_V1;
    extension.extension_id = "org.example.c-abi-test";
    extension.initialize = test_initialize;

    if (extension.initialize(&host) != 1)
        return 1;

    host.core->log(3, "C11 capability-table test");
    if (!g_log_called)
        return 2;

    if (editor.editor_kind != KUA_EDITOR_SCHEMATIC || editor.editor_window != UINT64_C(0x1020304050607080))
        return 3;

    if (host.editor != &editor_api || host.editor->ui_document_get_item_bounds == NULL ||
        host.editor->ui_document_get_builtin_field_value == NULL || host.graphics != &graphics_api ||
        host.graphics->ui_canvas_query_unique_item_candidate == NULL)
        return 4;
    if (host.windows != NULL)
        return 5; /* NULL means the optional capability is unavailable. */

    if (host.abi_version != KUA_EXTENSION_ABI_V1 || extension.abi_version != KUA_EXTENSION_ABI_V1)
        return 6;

    {
        int32_t field_found = 77;
        char field_value[16] = {0};
        char short_value[2] = {'x', 'x'};
        if (host.editor->ui_document_get_builtin_field_value(
                7u, "document", "sheet", "item", KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, NULL, 0u) != 5 ||
            field_found != 1)
            return 7;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                             sizeof(field_value)) != 5 ||
            field_found != 1 || field_value[0] != 'v' || field_value[4] != 'e' || field_value[5] != '\0')
            return 8;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, short_value,
                                                             sizeof(short_value)) != 5 ||
            field_found != 1 || short_value[0] != 'v' || short_value[1] != '\0')
            return 9;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(0u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                             sizeof(field_value)) != -1 ||
            field_found != 77)
            return 10;
    }

    (void)test_gui_callback;
    (void)g_post_called;
    return 0;
}

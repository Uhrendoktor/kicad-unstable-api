#include "kicad_unstable_api/extension_api.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
_Static_assert(offsetof(KUA_EditorApi, ui_project_get_net_class_count) >
                   offsetof(KUA_EditorApi, ui_schematic_get_sheet_path_at),
               "Project net-class count must append after sheet-path operations");
_Static_assert(offsetof(KUA_EditorApi, ui_project_get_net_class_name) >
                   offsetof(KUA_EditorApi, ui_project_get_net_class_count),
               "Project net-class name lookup must follow its count");
_Static_assert(offsetof(KUA_EditorApi, ui_project_get_net_class_properties) >
                   offsetof(KUA_EditorApi, ui_project_get_net_class_name),
               "Project net-class properties must follow its name lookup");
_Static_assert(sizeof(KUA_NetClassProperties) == 10u * sizeof(int32_t),
               "Project net-class snapshot must contain ten fixed-width integers");
_Static_assert(offsetof(KUA_NetClassProperties, diff_pair_via_gap_iu) == 9u * sizeof(int32_t),
               "Project net-class snapshot field order is part of the C ABI");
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

static int32_t test_project_get_net_class_count(uint64_t editor_frame)
{
    return editor_frame == UINT64_C(0x1020304050607080) ? 2 : -1;
}

static int32_t test_project_get_net_class_name(uint64_t editor_frame, uint32_t index, char* buffer, uint32_t capacity)
{
    const char* name;
    if (editor_frame != UINT64_C(0x1020304050607080) || (buffer == NULL && capacity != 0))
        return -1;

    name = index == 0 ? "Default" : (index == 1 ? "KUA_Test" : NULL);
    if (name == NULL)
        return 0;

    const size_t length = strlen(name);
    if (buffer != NULL && capacity != 0) {
        const size_t copied = length < capacity - 1 ? length : capacity - 1;
        memcpy(buffer, name, copied);
        buffer[copied] = '\0';
    }
    return (int32_t)length;
}

static int32_t test_project_get_net_class_properties(uint64_t editor_frame, uint32_t index,
                                                     KUA_NetClassProperties* properties)
{
    if (editor_frame != UINT64_C(0x1020304050607080) || properties == NULL)
        return -1;
    if (index > 1)
        return 0;

    KUA_NetClassProperties snapshot = {0};
    snapshot.is_default = index == 0 ? 1 : 0;
    snapshot.clearance_iu = index == 0 ? 200000 : 350000;
    snapshot.track_width_iu = index == 0 ? 200000 : 400000;
    snapshot.via_diameter_iu = index == 0 ? 600000 : 800000;
    snapshot.via_drill_iu = index == 0 ? 300000 : 400000;
    snapshot.microvia_diameter_iu = index == 0 ? 300000 : 350000;
    snapshot.microvia_drill_iu = index == 0 ? 100000 : -1;
    snapshot.diff_pair_width_iu = index == 0 ? 200000 : 300000;
    snapshot.diff_pair_gap_iu = index == 0 ? 250000 : 280000;
    snapshot.diff_pair_via_gap_iu = index == 0 ? 250000 : 320000;
    *properties = snapshot;
    return 1;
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
    editor_api.ui_project_get_net_class_count = test_project_get_net_class_count;
    editor_api.ui_project_get_net_class_name = test_project_get_net_class_name;
    editor_api.ui_project_get_net_class_properties = test_project_get_net_class_properties;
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

    if (extension.initialize(&host) != 1) {
        (void)fprintf(stderr, "c_extension_api_header: extension initialize failed\n");
        return 1;
    }

    host.core->log(3, "C11 capability-table test");
    if (!g_log_called) {
        (void)fprintf(stderr, "c_extension_api_header: core log callback was not invoked\n");
        return 2;
    }

    if (editor.editor_kind != KUA_EDITOR_SCHEMATIC || editor.editor_window != UINT64_C(0x1020304050607080)) {
        (void)fprintf(stderr, "c_extension_api_header: editor context fields mismatch\n");
        return 3;
    }

    if (host.editor != &editor_api || host.editor->ui_document_get_item_bounds == NULL ||
        host.editor->ui_project_get_net_class_count == NULL || host.editor->ui_project_get_net_class_name == NULL ||
        host.editor->ui_project_get_net_class_properties == NULL || host.graphics != &graphics_api ||
        host.graphics->ui_canvas_query_unique_item_candidate == NULL) {
        (void)fprintf(stderr, "c_extension_api_header: capability table pointer missing\n");
        return 4;
    }
    {
        KUA_NetClassProperties default_class = {0};
        KUA_NetClassProperties named_class = {0};
        char name[32] = {0};
        char named_name[16] = {0};
        char truncated_name[4] = {0}; /* Three bytes plus the required NUL terminator. */
        char missing_name[16] = "not-overwritten";
        const int32_t net_class_count = host.editor->ui_project_get_net_class_count(editor.editor_window);
        const int32_t default_name_length =
            host.editor->ui_project_get_net_class_name(editor.editor_window, 0, name, sizeof(name));
        const int32_t named_name_length = host.editor->ui_project_get_net_class_name(editor.editor_window, 1, NULL, 0);
        const int32_t named_copy_length =
            host.editor->ui_project_get_net_class_name(editor.editor_window, 1, named_name, sizeof(named_name));
        const int32_t truncated_copy_length =
            host.editor->ui_project_get_net_class_name(editor.editor_window, 1, truncated_name, sizeof(truncated_name));
        const int32_t missing_name_result =
            host.editor->ui_project_get_net_class_name(editor.editor_window, 2, missing_name, sizeof(missing_name));
        const int32_t default_properties_result =
            host.editor->ui_project_get_net_class_properties(editor.editor_window, 0, &default_class);
        const int32_t named_properties_result =
            host.editor->ui_project_get_net_class_properties(editor.editor_window, 1, &named_class);

        if (net_class_count != 2 || default_name_length != 7 || strcmp(name, "Default") != 0 ||
            named_name_length != 8 || named_copy_length != 8 || strcmp(named_name, "KUA_Test") != 0 ||
            truncated_copy_length != 8 || strcmp(truncated_name, "KUA") != 0 || missing_name_result != 0 ||
            strcmp(missing_name, "not-overwritten") != 0 || default_properties_result != 1 ||
            named_properties_result != 1 || default_class.is_default != 1 || named_class.is_default != 0 ||
            default_class.clearance_iu != 200000 || named_class.clearance_iu != 350000 ||
            named_class.microvia_drill_iu != -1) {
            (void)fprintf(stderr,
                          "c_extension_api_header: net-class snapshot mismatch count=%d name='%s' "
                          "default-name=%d named-name=%d default-props=%d named-props=%d "
                          "is-default=%d/%d clearance=%d/%d microvia-drill=%d\n",
                          net_class_count, name, default_name_length, named_name_length, default_properties_result,
                          named_properties_result, default_class.is_default, named_class.is_default,
                          default_class.clearance_iu, named_class.clearance_iu, named_class.microvia_drill_iu);
            return 7;
        }
    }

    if (host.windows != NULL)
        return 5; /* NULL means the optional capability is unavailable. */

    if (host.abi_version != KUA_EXTENSION_ABI_V1 || extension.abi_version != KUA_EXTENSION_ABI_V1)
        return 6;

    (void)test_gui_callback;
    (void)g_post_called;
    return 0;
}

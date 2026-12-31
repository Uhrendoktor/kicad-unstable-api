#include "kicad_unstable_api/schematic_tools.h"
#include "kicad_unstable_api/extension_api.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

_Static_assert(offsetof(KUA_SchematicToolsV1, place_symbol) == 0, "Schematic tools v1 prefix");
_Static_assert(KUA_EXTENSION_ABI_V1 == 1u, "Unexpected extension ABI version");
_Static_assert(sizeof(KUA_Status) == sizeof(int32_t), "KUA_Status must have a fixed 32-bit representation");
_Static_assert(KUA_STATUS_OK == 0 && KUA_STATUS_INVALID_ARGUMENT == -1 && KUA_STATUS_INVALID_HANDLE == -2 &&
                   KUA_STATUS_WRONG_THREAD == -3 && KUA_STATUS_UNSUPPORTED == -4 && KUA_STATUS_NOT_APPLICABLE == -5 &&
                   KUA_STATUS_NOT_FOUND == -6 && KUA_STATUS_INSUFFICIENT_BUFFER == -7 && KUA_STATUS_CANCELLED == -8 &&
                   KUA_STATUS_SHUTTING_DOWN == -9 && KUA_STATUS_INTERNAL_ERROR == -10 && KUA_STATUS_UNAVAILABLE == -11,
               "KUA status values are part of the public C contract");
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
_Static_assert(KUA_UI_WINDOW_LIST_CTRL == 10, "List control kind must remain stable");
_Static_assert(offsetof(KUA_WindowsApi, ui_list_ctrl_append_column) > offsetof(KUA_WindowsApi, ui_notebook_delete_page),
               "List control operations must append after the existing Windows capability table");
_Static_assert(offsetof(KUA_WindowsApi, ui_list_ctrl_get_selected_item) >
                   offsetof(KUA_WindowsApi, ui_list_ctrl_set_item_selected),
               "List selection query must remain last in the append-only list-control tail");
/* New Editor capability members must remain append-only to preserve all prior offsets. */
_Static_assert(offsetof(KUA_EditorApi, ui_symbol_editor_open_symbol) >
                   offsetof(KUA_EditorApi, ui_schematic_read_symbol),
               "symbol target must be appended to the editor table");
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
               "Project net-class snapshot operations must append after sheet paths");
_Static_assert(offsetof(KUA_EditorApi, ui_project_get_net_class_name) >
                   offsetof(KUA_EditorApi, ui_project_get_net_class_count),
               "Project net-class name lookup must follow the count operation");
_Static_assert(offsetof(KUA_EditorApi, ui_project_get_net_class_properties) >
                   offsetof(KUA_EditorApi, ui_project_get_net_class_name),
               "Project net-class properties must follow name lookup");
_Static_assert(sizeof(KUA_NetClassProperties) == 10u * sizeof(int32_t),
               "Project net-class snapshot must contain ten fixed-width integers");
_Static_assert(offsetof(KUA_NetClassProperties, diff_pair_via_gap_iu) == 9u * sizeof(int32_t),
               "Project net-class snapshot field order is part of the C ABI");
_Static_assert(offsetof(KUA_EditorApi, ui_document_get_builtin_field_value) >
                   offsetof(KUA_EditorApi, ui_project_get_net_class_properties),
               "Built-in document fields must append after project net-class snapshots");
_Static_assert(KUA_UI_DOCUMENT_FIELD_REFERENCE == 1 && KUA_UI_DOCUMENT_FIELD_VALUE == 2 &&
                   KUA_UI_DOCUMENT_FIELD_FOOTPRINT == 3 && KUA_UI_DOCUMENT_FIELD_DATASHEET == 4 &&
                   KUA_UI_DOCUMENT_FIELD_DESCRIPTION == 5,
               "KUA built-in field kind values must remain stable");

_Static_assert(offsetof(KUA_GraphicsApi, ui_canvas_query_unique_item_candidate) >
                   offsetof(KUA_GraphicsApi, ui_canvas_input_unsubscribe),
               "Canvas candidate lookup must be appended to the graphics capability");
_Static_assert(offsetof(KUA_HostApi, previews) > offsetof(KUA_HostApi, graphics),
               "Preview capability pointer must append to the root host descriptor");
_Static_assert(offsetof(KUA_PreviewApi, ui_preview_destroy) > offsetof(KUA_PreviewApi, ui_preview_set_viewport),
               "Preview destroy must follow common viewport operations");
_Static_assert(sizeof(KUA_PreviewOptions) == 2u * sizeof(uint32_t), "Preview options must use fixed-width fields");
_Static_assert(offsetof(KUA_PreviewViewport, center_x_iu) ==
                   ((sizeof(uint32_t) + _Alignof(double) - 1u) / _Alignof(double)) * _Alignof(double),
               "Viewport camera values must follow struct_size at natural double alignment");
_Static_assert(offsetof(KUA_PreviewViewport, scale) > offsetof(KUA_PreviewViewport, center_y_iu),
               "Viewport scale must follow the copied camera center");
_Static_assert(offsetof(KUA_PropertiesApi, ui_property_grid_set_read_only) >
                   offsetof(KUA_PropertiesApi, ui_property_grid_bind_changing_event),
               "PropertyGrid read-only operation must append to the Properties capability");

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

static int32_t test_preview_create(uint64_t editor_frame, uint64_t parent, uint32_t kind,
                                   const KUA_PreviewOptions* options, uint64_t* preview, uint64_t* window)
{
    if (editor_frame != 7u || parent != 8u || !options || options->struct_size != sizeof(*options) ||
        options->flags != 0u || !preview || !window || kind < KUA_PREVIEW_SYMBOL || kind > KUA_PREVIEW_PCB_LAYOUT)
        return -1;
    *preview = UINT64_C(0x12345678);
    *window = UINT64_C(0x12345679);
    return 1;
}

static int32_t test_preview_load_symbol(uint64_t preview, const char* library, const char* symbol, int32_t unit,
                                        uint32_t body_style)
{
    return preview == UINT64_C(0x12345678) && library && symbol && unit == 1 &&
                   body_style == KUA_PREVIEW_SYMBOL_BODY_NORMAL
               ? 1
               : -1;
}

static int32_t test_preview_load_schematic(uint64_t preview, const char* project, const char* schematic)
{
    return preview == UINT64_C(0x12345678) && project && schematic ? 1 : -1;
}

static int32_t test_preview_load_footprint(uint64_t preview, const char* library, const char* footprint)
{
    return preview == UINT64_C(0x12345678) && library && footprint ? 1 : -1;
}

static int32_t test_preview_load_pcb_layout(uint64_t preview, const char* project, const char* board)
{
    return preview == UINT64_C(0x12345678) && project && board ? 1 : -1;
}

static int32_t test_preview_fit(uint64_t preview) { return preview == UINT64_C(0x12345678) ? 1 : -1; }
static int32_t test_preview_refresh(uint64_t preview) { return preview == UINT64_C(0x12345678) ? 1 : -1; }

static int32_t test_preview_get_viewport(uint64_t preview, KUA_PreviewViewport* viewport)
{
    if (preview != UINT64_C(0x12345678) || !viewport || viewport->struct_size != sizeof(*viewport))
        return -1;
    viewport->center_x_iu = 125.0;
    viewport->center_y_iu = -250.0;
    viewport->scale = 0.5;
    return 1;
}

static int32_t test_preview_set_viewport(uint64_t preview, const KUA_PreviewViewport* viewport)
{
    return preview == UINT64_C(0x12345678) && viewport && viewport->struct_size == sizeof(*viewport) &&
                   viewport->scale > 0.0
               ? 1
               : -1;
}

static int32_t test_preview_destroy(uint64_t preview) { return preview == UINT64_C(0x12345678) ? 1 : -1; }

static int32_t test_project_get_net_class_count(uint64_t editor_frame) { return editor_frame != 0 ? 2 : -1; }

static int32_t test_project_get_net_class_name(uint64_t editor_frame, uint32_t index, char* buffer, uint32_t capacity)
{
    const char* name;
    size_t length;
    size_t copied;

    if (editor_frame == 0 || (!buffer && capacity != 0))
        return -1;
    if (index > 1)
        return 0;

    name = index == 0 ? "Default" : "KUA_Test";
    length = strlen(name);
    if (buffer && capacity > 0) {
        copied = length < (size_t)(capacity - 1) ? length : (size_t)(capacity - 1);
        memcpy(buffer, name, copied);
        buffer[copied] = '\0';
    }
    return (int32_t)length;
}

static int32_t test_project_get_net_class_properties(uint64_t editor_frame, uint32_t index,
                                                     KUA_NetClassProperties* properties)
{
    KUA_NetClassProperties snapshot = {0};

    if (editor_frame == 0 || properties == NULL)
        return -1;
    if (index > 1)
        return 0;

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
static KUA_GuiCallback g_queued_callback;
static void* g_queued_user_data;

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

static KUA_Status test_post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    if (!callback)
        return KUA_STATUS_INVALID_ARGUMENT;
    g_queued_callback = callback;
    g_queued_user_data = user_data;
    return KUA_STATUS_OK;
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
    KUA_PreviewApi previews_api = {0};
    KUA_HostApi host = {0};
    KUA_EditorContext editor = {0};
    KUA_ExtensionApi extension = {0};

    core.log = test_log;
    dispatch.post_to_gui = test_post_to_gui;
    editor_api.ui_document_get_item_bounds = test_document_get_item_bounds;
    editor_api.ui_document_get_builtin_field_value = test_builtin_field_value;
    editor_api.ui_project_get_net_class_count = test_project_get_net_class_count;
    editor_api.ui_project_get_net_class_name = test_project_get_net_class_name;
    editor_api.ui_project_get_net_class_properties = test_project_get_net_class_properties;
    previews_api.ui_preview_create = test_preview_create;
    previews_api.ui_preview_load_symbol = test_preview_load_symbol;
    previews_api.ui_preview_load_schematic = test_preview_load_schematic;
    previews_api.ui_preview_load_footprint = test_preview_load_footprint;
    previews_api.ui_preview_load_pcb_layout = test_preview_load_pcb_layout;
    previews_api.ui_preview_fit = test_preview_fit;
    previews_api.ui_preview_refresh = test_preview_refresh;
    previews_api.ui_preview_get_viewport = test_preview_get_viewport;
    previews_api.ui_preview_set_viewport = test_preview_set_viewport;
    previews_api.ui_preview_destroy = test_preview_destroy;
    graphics_api.ui_canvas_query_unique_item_candidate = test_canvas_query_unique_item_candidate;

    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.host_build_tag = "c-abi-test";
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
    host.core = &core;
    host.dispatch = &dispatch;
    host.editor = &editor_api;
    host.graphics = &graphics_api;
    host.previews = &previews_api;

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

    if (host.dispatch->post_to_gui(test_gui_callback, (void*)(uintptr_t)0x1234) != KUA_STATUS_OK || g_post_called ||
        g_queued_callback != test_gui_callback || g_queued_user_data != (void*)(uintptr_t)0x1234)
        return 20;
    g_queued_callback(g_queued_user_data);
    if (!g_post_called || host.dispatch->post_to_gui(NULL, NULL) != KUA_STATUS_INVALID_ARGUMENT)
        return 21;

    if (editor.editor_kind != KUA_EDITOR_SCHEMATIC || editor.editor_window != UINT64_C(0x1020304050607080))
        return 3;

    if (host.editor != &editor_api || host.editor->ui_document_get_item_bounds == NULL ||
        host.editor->ui_document_get_builtin_field_value == NULL || host.graphics != &graphics_api ||
        host.graphics->ui_canvas_query_unique_item_candidate == NULL || host.previews != &previews_api)
        return 4;
    if (host.windows != NULL)
        return 5; /* NULL means the optional capability is unavailable. */

    if (host.editor->ui_project_get_net_class_count == NULL || host.editor->ui_project_get_net_class_name == NULL ||
        host.editor->ui_project_get_net_class_properties == NULL)
        return 6;

    {
        const uint64_t frame = editor.editor_window;
        char default_name[16] = {0};
        char named_name[16] = {0};
        char truncated_name[2] = {'X', 'X'};
        KUA_NetClassProperties default_properties = {0};
        KUA_NetClassProperties named_properties = {0};
        KUA_NetClassProperties out_of_range = {0};
        KUA_NetClassProperties out_of_range_before;
        const int32_t count = host.editor->ui_project_get_net_class_count(frame);
        const int32_t default_length = host.editor->ui_project_get_net_class_name(frame, 0, NULL, 0);
        const int32_t default_read =
            host.editor->ui_project_get_net_class_name(frame, 0, default_name, (uint32_t)sizeof(default_name));
        const int32_t named_length = host.editor->ui_project_get_net_class_name(frame, 1, NULL, 0);
        const int32_t named_read =
            host.editor->ui_project_get_net_class_name(frame, 1, named_name, (uint32_t)sizeof(named_name));
        const int32_t truncated_read =
            host.editor->ui_project_get_net_class_name(frame, 1, truncated_name, (uint32_t)sizeof(truncated_name));
        char truncated_name_before[sizeof(truncated_name)];
        memcpy(truncated_name_before, truncated_name, sizeof(truncated_name));
        const int32_t default_result = host.editor->ui_project_get_net_class_properties(frame, 0, &default_properties);
        const int32_t named_result = host.editor->ui_project_get_net_class_properties(frame, 1, &named_properties);
        memset(&out_of_range, 0x5A, sizeof(out_of_range));
        out_of_range_before = out_of_range;
        const int32_t out_of_range_name =
            host.editor->ui_project_get_net_class_name(frame, 2, truncated_name, sizeof(truncated_name));
        if (count != 2 || default_length != 7 || default_read != 7 || strcmp(default_name, "Default") != 0 ||
            named_length != 8 || named_read != 8 || strcmp(named_name, "KUA_Test") != 0 || truncated_read != 8 ||
            truncated_name[0] != 'K' || truncated_name[1] != '\0' || default_result != 1 || named_result != 1 ||
            default_properties.is_default != 1 || default_properties.clearance_iu != 200000 ||
            named_properties.is_default != 0 || named_properties.microvia_drill_iu != -1 || out_of_range_name != 0 ||
            memcmp(truncated_name, truncated_name_before, sizeof(truncated_name)) != 0 ||
            host.editor->ui_project_get_net_class_properties(frame, 2, &out_of_range) != 0 ||
            memcmp(&out_of_range, &out_of_range_before, sizeof(out_of_range)) != 0 ||
            host.editor->ui_project_get_net_class_count(0) != -1 ||
            host.editor->ui_project_get_net_class_name(0, 0, NULL, 0) != -1 ||
            host.editor->ui_project_get_net_class_properties(0, 0, &out_of_range) != -1 ||
            host.editor->ui_project_get_net_class_properties(frame, 0, NULL) != -1)
            return 7;
    }

    {
        int32_t field_found = 77;
        char field_value[16] = {0};
        char short_value[2] = {'x', 'x'};
        if (host.editor->ui_document_get_builtin_field_value(
                7u, "document", "sheet", "item", KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, NULL, 0u) != 5 ||
            field_found != 1)
            return 9;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                             sizeof(field_value)) != 5 ||
            field_found != 1 || field_value[0] != 'v' || field_value[4] != 'e' || field_value[5] != '\0')
            return 10;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(7u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, short_value,
                                                             sizeof(short_value)) != 5 ||
            field_found != 1 || short_value[0] != 'v' || short_value[1] != '\0')
            return 11;
        field_found = 77;
        if (host.editor->ui_document_get_builtin_field_value(0u, "document", "sheet", "item",
                                                             KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, field_value,
                                                             sizeof(field_value)) != -1 ||
            field_found != 77)
            return 12;
    }

    if (host.abi_version != KUA_EXTENSION_ABI_V1 || extension.abi_version != KUA_EXTENSION_ABI_V1)
        return 8;
    {
        KUA_PreviewOptions options = {sizeof(KUA_PreviewOptions), 0u};
        KUA_PreviewViewport viewport = {sizeof(KUA_PreviewViewport), 0.0, 0.0, 1.0};
        uint64_t preview = 0, window = 0;
        if (host.previews->ui_preview_create(7u, 8u, KUA_PREVIEW_FOOTPRINT, &options, &preview, &window) != 1 ||
            preview != UINT64_C(0x12345678) || window != UINT64_C(0x12345679) ||
            host.previews->ui_preview_load_symbol(preview, "Device", "R", 1, KUA_PREVIEW_SYMBOL_BODY_NORMAL) != 1 ||
            host.previews->ui_preview_load_schematic(preview, "project.kicad_pro", "root.kicad_sch") != 1 ||
            host.previews->ui_preview_load_footprint(preview, "Resistor_SMD", "R_0603_1608Metric") != 1 ||
            host.previews->ui_preview_load_pcb_layout(preview, "project.kicad_pro", "layout.kicad_pcb") != 1 ||
            host.previews->ui_preview_fit(preview) != 1 || host.previews->ui_preview_refresh(preview) != 1 ||
            host.previews->ui_preview_get_viewport(preview, &viewport) != 1 || viewport.center_x_iu != 125.0 ||
            viewport.center_y_iu != -250.0 || viewport.scale != 0.5 ||
            host.previews->ui_preview_set_viewport(preview, &viewport) != 1 ||
            host.previews->ui_preview_destroy(preview) != 1)
            return 13;
    }

    (void)test_gui_callback;
    (void)g_post_called;
    return 0;
}

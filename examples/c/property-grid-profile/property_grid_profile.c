/**
 * @page example_c_property_grid_profile C11 PropertyGrid profile
 *
 * @brief Build a typed native Properties-grid profile from an extension.
 *
 * The sample creates categories and typed rows, sets values and attributes,
 * toggles a row's read-only state, inserts and deletes properties, and binds
 * notification and vetoable events.
 * It uses copied UTF-8 data and opaque KUA handles.
 *
 * The extension owns its rows and event tokens, not the native Properties
 * panel or wxPropertyGrid.
 *
 * @see KUA_PropertiesApi
 */
#include <kicad_unstable_api/plugin_metadata.h>

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KUA_PROFILE_CATEGORY "kua.example.profile"
#define KUA_PROFILE_STATUS "kua.example.status"
#define KUA_PROFILE_APPROVED "kua.example.approved"
#define KUA_PROFILE_ITERATIONS "kua.example.iterations"
#define KUA_PROFILE_TOLERANCE "kua.example.tolerance"

#define KUA_PROFILE_NAME "kua.profile.name"
#define KUA_PROFILE_ENABLED "kua.profile.enabled"
#define KUA_PROFILE_LIMIT "kua.profile.limit"
#define KUA_PROFILE_SCALE "kua.profile.scale"
#define KUA_PROFILE_PREFLIGHT "kua.profile.preflight"
#define KUA_PROFILE_READY "kua.profile.ready"
#define KUA_PROFILE_TIMEOUT "kua.profile.timeout"
#define KUA_PROFILE_MARGIN "kua.profile.margin"

static const KUA_HostApi* g_host;
static uint64_t g_grid_handles[4];
static uint64_t g_changed_bindings[4];
static uint64_t g_changing_bindings[4];

static void log_message(int32_t level, const char* message)
{
    if (g_host && g_host->core && g_host->core->log && message)
        g_host->core->log(level, message);
}

static int require_one(const char* operation, int32_t result)
{
    char message[256];

    if (result == 1)
        return 1;

    (void)snprintf(message, sizeof(message), "property-grid-profile: %s returned %d (expected 1)", operation,
                   (int)result);
    log_message(3, message);
    return 0;
}

static void unbind_editor_events(uint32_t editor_kind)
{
    if (!g_host || !g_host->properties || editor_kind >= 4u)
        return;

    if (g_changed_bindings[editor_kind] != 0) {
        (void)g_host->properties->ui_property_grid_unbind_event(g_changed_bindings[editor_kind]);
        g_changed_bindings[editor_kind] = 0;
    }

    if (g_changing_bindings[editor_kind] != 0) {
        (void)g_host->properties->ui_property_grid_unbind_event(g_changing_bindings[editor_kind]);
        g_changing_bindings[editor_kind] = 0;
    }
}

static void remove_profile_rows(uint32_t editor_kind)
{
    uint64_t grid;

    if (!g_host || !g_host->properties || editor_kind >= 4u)
        return;

    grid = g_grid_handles[editor_kind];
    if (grid == 0)
        return;

    unbind_editor_events(editor_kind);

    /* Deleting the category removes its child properties; root rows are removed separately. */
    (void)g_host->properties->ui_property_grid_delete(grid, KUA_PROFILE_CATEGORY);
    (void)g_host->properties->ui_property_grid_delete(grid, KUA_PROFILE_STATUS);
    (void)g_host->properties->ui_property_grid_delete(grid, KUA_PROFILE_APPROVED);
    (void)g_host->properties->ui_property_grid_delete(grid, KUA_PROFILE_ITERATIONS);
    (void)g_host->properties->ui_property_grid_delete(grid, KUA_PROFILE_TOLERANCE);
    g_grid_handles[editor_kind] = 0;
}

static void on_property_grid_event(uint64_t grid, uint32_t event_kind, const char* property_name, void* user_data)
{
    char message[384];

    (void)grid;
    (void)user_data;
    (void)snprintf(message, sizeof(message), "property-grid-profile: notification kind=%u property=%s",
                   (unsigned int)event_kind, property_name ? property_name : "(none)");
    log_message(1, message);
}

static int32_t on_property_grid_changing(uint64_t grid, const char* property_name, const char* proposed_value,
                                         void* user_data)
{
    char* end = NULL;
    long value;

    (void)grid;
    (void)user_data;

    /* Only the example's integer limit is constrained; all other edits are accepted. */
    if (!property_name || strcmp(property_name, KUA_PROFILE_LIMIT) != 0)
        return 1;
    if (!proposed_value || proposed_value[0] == '\0')
        return 0;

    errno = 0;
    value = strtol(proposed_value, &end, 10);
    if (errno != 0 || end == proposed_value)
        return 0;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')
        ++end;

    /* Return exactly 1 to accept a value from 0 through 100; every other result vetoes. */
    return (*end == '\0' && value >= 0 && value <= 100) ? 1 : 0;
}

static int inspect_property_grid(uint64_t editor_frame, uint32_t editor_kind)
{
    const KUA_PropertiesApi* api = g_host->properties;
    const uint64_t panel = api->ui_properties_get_panel(editor_frame);
    const uint64_t grid = panel ? api->ui_properties_get_grid(panel) : 0;
    char string_value[128];
    char label[128];
    char help[256];
    char attribute_text[128];
    int32_t bool_value = 0;
    int64_t int_value = 0;
    double float_value = 0.0;
    int32_t result;
    char message[256];

    if (panel == 0 || grid == 0) {
        (void)snprintf(message, sizeof(message),
                       "property-grid-profile: editor=%u has no available native Properties grid",
                       (unsigned int)editor_kind);
        log_message(2, message);
        return 0;
    }

    /* The grid handle is borrowed and owner-scoped. It is used only until editor reset. */
    g_grid_handles[editor_kind] = grid;
    unbind_editor_events(editor_kind);

    if (api->ui_property_grid_get_property_index(grid, KUA_PROFILE_CATEGORY) >= 0) {
        log_message(1, "property-grid-profile: example category already exists; skipping duplicate insertion");
        return 1;
    }

    if (!require_one("ui_property_grid_append_string",
                     api->ui_property_grid_append_string(grid, "KUA Example Status", KUA_PROFILE_STATUS, "Created")))
        goto failed;
    if (!require_one("ui_property_grid_append_bool",
                     api->ui_property_grid_append_bool(grid, "KUA Example Approved", KUA_PROFILE_APPROVED, 0)))
        goto failed;
    if (!require_one("ui_property_grid_append_int",
                     api->ui_property_grid_append_int(grid, "KUA Example Iterations", KUA_PROFILE_ITERATIONS, 8)))
        goto failed;
    if (!require_one("ui_property_grid_append_float",
                     api->ui_property_grid_append_float(grid, "KUA Example Tolerance", KUA_PROFILE_TOLERANCE, 0.25)))
        goto failed;

    if (!require_one("ui_property_grid_set_string",
                     api->ui_property_grid_set_string(grid, KUA_PROFILE_STATUS, "Ready")))
        goto failed;
    if (!require_one("ui_property_grid_get_string",
                     api->ui_property_grid_get_string(grid, KUA_PROFILE_STATUS, string_value, sizeof(string_value))))
        goto failed;
    if (strcmp(string_value, "Ready") != 0)
        goto failed;

    if (!require_one("ui_property_grid_set_bool", api->ui_property_grid_set_bool(grid, KUA_PROFILE_APPROVED, 1)))
        goto failed;
    if (!require_one("ui_property_grid_get_bool",
                     api->ui_property_grid_get_bool(grid, KUA_PROFILE_APPROVED, &bool_value)) ||
        bool_value != 1)
        goto failed;

    if (!require_one("ui_property_grid_set_int", api->ui_property_grid_set_int(grid, KUA_PROFILE_ITERATIONS, 12)))
        goto failed;
    if (!require_one("ui_property_grid_get_int",
                     api->ui_property_grid_get_int(grid, KUA_PROFILE_ITERATIONS, &int_value)) ||
        int_value != 12)
        goto failed;

    if (!require_one("ui_property_grid_set_float", api->ui_property_grid_set_float(grid, KUA_PROFILE_TOLERANCE, 0.5)))
        goto failed;
    if (!require_one("ui_property_grid_get_float",
                     api->ui_property_grid_get_float(grid, KUA_PROFILE_TOLERANCE, &float_value)) ||
        float_value < 0.499 || float_value > 0.501)
        goto failed;

    if (!require_one("ui_property_grid_set_label",
                     api->ui_property_grid_set_label(grid, KUA_PROFILE_STATUS, "Profile Status")))
        goto failed;
    if (!require_one("ui_property_grid_get_label",
                     api->ui_property_grid_get_label(grid, KUA_PROFILE_STATUS, label, sizeof(label))))
        goto failed;
    if (strcmp(label, "Profile Status") != 0)
        goto failed;

    if (!require_one(
            "ui_property_grid_set_help",
            api->ui_property_grid_set_help(grid, KUA_PROFILE_STATUS, "Status is owned by this extension example.")))
        goto failed;
    if (!require_one("ui_property_grid_get_help",
                     api->ui_property_grid_get_help(grid, KUA_PROFILE_STATUS, help, sizeof(help))))
        goto failed;
    if (strcmp(help, "Status is owned by this extension example.") != 0)
        goto failed;

    if (!require_one("ui_property_grid_set_attribute_string",
                     api->ui_property_grid_set_attribute_string(grid, KUA_PROFILE_STATUS, "KuaExampleNote",
                                                                "Copied string attribute")))
        goto failed;
    if (!require_one("ui_property_grid_get_attribute_string",
                     api->ui_property_grid_get_attribute_string(grid, KUA_PROFILE_STATUS, "KuaExampleNote",
                                                                attribute_text, sizeof(attribute_text))))
        goto failed;
    if (strcmp(attribute_text, "Copied string attribute") != 0)
        goto failed;

    if (!require_one("ui_property_grid_set_attribute_bool",
                     api->ui_property_grid_set_attribute_bool(grid, KUA_PROFILE_APPROVED, "KuaExamplePinned", 1)))
        goto failed;
    if (!require_one(
            "ui_property_grid_get_attribute_bool",
            api->ui_property_grid_get_attribute_bool(grid, KUA_PROFILE_APPROVED, "KuaExamplePinned", &bool_value)) ||
        bool_value != 1)
        goto failed;

    if (!require_one("ui_property_grid_set_attribute_int",
                     api->ui_property_grid_set_attribute_int(grid, KUA_PROFILE_ITERATIONS, "KuaExampleOrdinal", 7)))
        goto failed;
    if (!require_one(
            "ui_property_grid_get_attribute_int",
            api->ui_property_grid_get_attribute_int(grid, KUA_PROFILE_ITERATIONS, "KuaExampleOrdinal", &int_value)) ||
        int_value != 7)
        goto failed;

    if (!require_one("ui_property_grid_set_attribute_float",
                     api->ui_property_grid_set_attribute_float(grid, KUA_PROFILE_TOLERANCE, "KuaExampleWeight", 0.75)))
        goto failed;
    if (!require_one(
            "ui_property_grid_get_attribute_float",
            api->ui_property_grid_get_attribute_float(grid, KUA_PROFILE_TOLERANCE, "KuaExampleWeight", &float_value)) ||
        float_value < 0.749 || float_value > 0.751)
        goto failed;

    if (!require_one("ui_property_grid_clear_attribute",
                     api->ui_property_grid_clear_attribute(grid, KUA_PROFILE_STATUS, "KuaExampleNote")))
        goto failed;
    result = api->ui_property_grid_get_attribute_string(grid, KUA_PROFILE_STATUS, "KuaExampleNote", attribute_text,
                                                        sizeof(attribute_text));
    if (result != 0) {
        log_message(3, "property-grid-profile: cleared attribute was still present or returned an error");
        goto failed;
    }

    if (!require_one("ui_property_grid_append_category",
                     api->ui_property_grid_append_category(grid, "KUA Example Profile", KUA_PROFILE_CATEGORY)))
        goto failed;
    if (!require_one("ui_property_grid_append_string_in_category",
                     api->ui_property_grid_append_string_in_category(grid, KUA_PROFILE_CATEGORY, "Name",
                                                                     KUA_PROFILE_NAME, "Default")))
        goto failed;
    if (!require_one("ui_property_grid_append_bool_in_category",
                     api->ui_property_grid_append_bool_in_category(grid, KUA_PROFILE_CATEGORY, "Enabled",
                                                                   KUA_PROFILE_ENABLED, 1)))
        goto failed;
    if (!require_one(
            "ui_property_grid_append_int_in_category",
            api->ui_property_grid_append_int_in_category(grid, KUA_PROFILE_CATEGORY, "Limit", KUA_PROFILE_LIMIT, 24)))
        goto failed;
    if (!require_one("ui_property_grid_append_float_in_category",
                     api->ui_property_grid_append_float_in_category(grid, KUA_PROFILE_CATEGORY, "Scale",
                                                                    KUA_PROFILE_SCALE, 1.25)))
        goto failed;

    if (!require_one("ui_property_grid_set_string (category child)",
                     api->ui_property_grid_set_string(grid, KUA_PROFILE_NAME, "Default Profile")))
        goto failed;
    if (!require_one("ui_property_grid_get_string (category child)",
                     api->ui_property_grid_get_string(grid, KUA_PROFILE_NAME, string_value, sizeof(string_value))))
        goto failed;
    if (strcmp(string_value, "Default Profile") != 0)
        goto failed;

    if (!require_one("ui_property_grid_set_bool (category child)",
                     api->ui_property_grid_set_bool(grid, KUA_PROFILE_ENABLED, 0)))
        goto failed;
    if (!require_one("ui_property_grid_get_bool (category child)",
                     api->ui_property_grid_get_bool(grid, KUA_PROFILE_ENABLED, &bool_value)) ||
        bool_value != 0)
        goto failed;

    if (!require_one("ui_property_grid_set_int (category child)",
                     api->ui_property_grid_set_int(grid, KUA_PROFILE_LIMIT, 24)))
        goto failed;
    if (!require_one("ui_property_grid_get_int (category child)",
                     api->ui_property_grid_get_int(grid, KUA_PROFILE_LIMIT, &int_value)) ||
        int_value != 24)
        goto failed;

    if (!require_one("ui_property_grid_set_float (category child)",
                     api->ui_property_grid_set_float(grid, KUA_PROFILE_SCALE, 1.5)))
        goto failed;
    if (!require_one("ui_property_grid_get_float (category child)",
                     api->ui_property_grid_get_float(grid, KUA_PROFILE_SCALE, &float_value)) ||
        float_value < 1.499 || float_value > 1.501)
        goto failed;

    if (!require_one("ui_property_grid_insert_string_before",
                     api->ui_property_grid_insert_string_before(grid, KUA_PROFILE_LIMIT, "Preflight",
                                                                KUA_PROFILE_PREFLIGHT, "Pending")))
        goto failed;
    if (!require_one("ui_property_grid_insert_bool_before",
                     api->ui_property_grid_insert_bool_before(grid, KUA_PROFILE_LIMIT, "Ready", KUA_PROFILE_READY, 1)))
        goto failed;
    if (!require_one(
            "ui_property_grid_insert_int_before",
            api->ui_property_grid_insert_int_before(grid, KUA_PROFILE_LIMIT, "Timeout", KUA_PROFILE_TIMEOUT, 30)))
        goto failed;
    if (!require_one(
            "ui_property_grid_insert_float_before",
            api->ui_property_grid_insert_float_before(grid, KUA_PROFILE_LIMIT, "Margin", KUA_PROFILE_MARGIN, 0.1)))
        goto failed;

    result = api->ui_property_grid_get_property_index(grid, KUA_PROFILE_PREFLIGHT);
    if (result < 0) {
        log_message(3, "property-grid-profile: inserted child did not resolve to a sibling index");
        goto failed;
    }

    if (!require_one("ui_property_grid_delete", api->ui_property_grid_delete(grid, KUA_PROFILE_PREFLIGHT)))
        goto failed;
    result = api->ui_property_grid_delete(grid, KUA_PROFILE_PREFLIGHT);
    if (result != 0) {
        log_message(3, "property-grid-profile: deleting an absent row did not return 0");
        goto failed;
    }

    g_changed_bindings[editor_kind] =
        api->ui_property_grid_bind_event(grid, KUA_UI_PROPERTY_GRID_CHANGED, on_property_grid_event, NULL);
    if (g_changed_bindings[editor_kind] == 0) {
        log_message(3, "property-grid-profile: ui_property_grid_bind_event failed");
        goto failed;
    }

    if (!require_one("ui_property_grid_set_read_only",
                     api->ui_property_grid_set_read_only(grid, KUA_PROFILE_STATUS, 1)))
        goto failed;

    g_changing_bindings[editor_kind] = api->ui_property_grid_bind_changing_event(grid, on_property_grid_changing, NULL);
    if (g_changing_bindings[editor_kind] == 0) {
        log_message(3, "property-grid-profile: ui_property_grid_bind_changing_event failed");
        goto failed;
    }

    (void)snprintf(message, sizeof(message),
                   "property-grid-profile: editor=%u demonstrated the complete Properties table; edit %s to test "
                   "the 0..100 veto rule",
                   (unsigned int)editor_kind, KUA_PROFILE_LIMIT);
    log_message(1, message);
    return 1;

failed:
    remove_profile_rows(editor_kind);
    return 0;
}

static int initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->properties)
        return 0;

#define KUA_REQUIRE_PROPERTY_API(member)                                                                               \
    do {                                                                                                               \
        if (!host->properties->member)                                                                                 \
            return 0;                                                                                                  \
    } while (0)

    KUA_REQUIRE_PROPERTY_API(ui_properties_get_panel);
    KUA_REQUIRE_PROPERTY_API(ui_properties_get_grid);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_string);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_bool);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_int);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_float);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_string);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_string);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_delete);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_bool);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_bool);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_int);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_int);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_float);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_float);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_label);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_label);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_help);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_help);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_attribute_string);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_attribute_string);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_attribute_bool);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_attribute_bool);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_attribute_int);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_attribute_int);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_attribute_float);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_attribute_float);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_clear_attribute);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_category);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_string_in_category);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_bool_in_category);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_int_in_category);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_append_float_in_category);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_get_property_index);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_insert_string_before);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_insert_bool_before);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_insert_int_before);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_insert_float_before);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_bind_event);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_unbind_event);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_bind_changing_event);
    KUA_REQUIRE_PROPERTY_API(ui_property_grid_set_read_only);
#undef KUA_REQUIRE_PROPERTY_API

    g_host = host;
    return 1;
}

static void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || context->editor_window == 0 ||
        (context->editor_kind != KUA_EDITOR_SCHEMATIC && context->editor_kind != KUA_EDITOR_PCB))
        return;

    (void)inspect_property_grid(context->editor_window, context->editor_kind);
}

static void on_editor_reset(uint32_t editor_kind)
{
    /* Reset runs while the editor frame is still known to KUA; remove only rows owned by this sample. */
    remove_profile_rows(editor_kind);
}

static void shutdown_extension(void)
{
    uint32_t editor_kind;

    /* Native grid/frame destruction removes owner-scoped rows; unbind remains valid at KIFACE teardown. */
    for (editor_kind = KUA_EDITOR_SCHEMATIC; editor_kind <= KUA_EDITOR_PCB; ++editor_kind)
        unbind_editor_events(editor_kind);

    g_host = NULL;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension);

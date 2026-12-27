#include <kicad_unstable_api/properties_client.hpp>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
std::uint64_t g_panel_token{};
std::uint64_t g_grid_token{};
std::uint64_t g_binding_token{};
std::uint64_t g_last_handle{};
std::uint64_t g_last_binding{};
std::uint32_t g_last_event_kind{};
std::int32_t g_last_bool{};
std::int64_t g_last_int{};
double g_last_float{};
const char* g_last_label{};
const char* g_last_name{};
const char* g_last_text{};
const char* g_last_category{};
const char* g_last_before{};
KUA_UiPropertyGridEventCallback g_last_event_callback{};
KUA_UiPropertyGridChangingCallback g_last_changing_callback{};
void* g_last_user_data{};
std::int32_t g_result{1};
std::int32_t g_bool_result{1};
std::int32_t g_int_result{1};
std::int32_t g_float_result{1};
std::int32_t g_string_result{1};
std::int32_t g_delete_result{1};
std::int32_t g_index_result{0};
std::int32_t g_last_read_only{};
std::int32_t g_read_only_calls{};
std::int32_t g_bind_event_calls{};
std::int32_t g_bind_changing_calls{};
std::int32_t g_unbind_calls{};
std::int32_t g_unbind_result{1};
std::int32_t g_panel_calls{};
std::int32_t g_grid_calls{};

std::uint64_t fake_panel(std::uint64_t frame)
{
    ++g_panel_calls;
    g_last_handle = frame;
    return g_panel_token;
}

std::uint64_t fake_grid(std::uint64_t panel)
{
    ++g_grid_calls;
    g_last_handle = panel;
    return g_grid_token;
}

std::int32_t fake_append_string(std::uint64_t grid, const char* label, const char* name, const char* value)
{
    g_last_handle = grid;
    g_last_label = label;
    g_last_name = name;
    g_last_text = value;
    return g_result;
}

std::int32_t fake_append_bool(std::uint64_t grid, const char* label, const char* name, std::int32_t value)
{
    g_last_handle = grid;
    g_last_label = label;
    g_last_name = name;
    g_last_bool = value;
    return g_result;
}

std::int32_t fake_append_int(std::uint64_t grid, const char* label, const char* name, std::int64_t value)
{
    g_last_handle = grid;
    g_last_label = label;
    g_last_name = name;
    g_last_int = value;
    return g_result;
}

std::int32_t fake_append_float(std::uint64_t grid, const char* label, const char* name, double value)
{
    g_last_handle = grid;
    g_last_label = label;
    g_last_name = name;
    g_last_float = value;
    return g_result;
}

std::int32_t fake_append_category(std::uint64_t grid, const char* label, const char* name)
{
    g_last_handle = grid;
    g_last_label = label;
    g_last_name = name;
    return g_result;
}

std::int32_t fake_append_string_in_category(std::uint64_t grid, const char* category, const char* label,
                                            const char* name, const char* value)
{
    g_last_handle = grid;
    g_last_category = category;
    g_last_label = label;
    g_last_name = name;
    g_last_text = value;
    return g_result;
}

std::int32_t fake_append_bool_in_category(std::uint64_t grid, const char* category, const char* label, const char* name,
                                          std::int32_t value)
{
    g_last_handle = grid;
    g_last_category = category;
    g_last_label = label;
    g_last_name = name;
    g_last_bool = value;
    return g_result;
}

std::int32_t fake_append_int_in_category(std::uint64_t grid, const char* category, const char* label, const char* name,
                                         std::int64_t value)
{
    g_last_handle = grid;
    g_last_category = category;
    g_last_label = label;
    g_last_name = name;
    g_last_int = value;
    return g_result;
}

std::int32_t fake_append_float_in_category(std::uint64_t grid, const char* category, const char* label,
                                           const char* name, double value)
{
    g_last_handle = grid;
    g_last_category = category;
    g_last_label = label;
    g_last_name = name;
    g_last_float = value;
    return g_result;
}

std::int32_t fake_insert_string_before(std::uint64_t grid, const char* before_name, const char* label, const char* name,
                                       const char* value)
{
    g_last_handle = grid;
    g_last_before = before_name;
    g_last_label = label;
    g_last_name = name;
    g_last_text = value;
    return g_result;
}

std::int32_t fake_insert_bool_before(std::uint64_t grid, const char* before_name, const char* label, const char* name,
                                     std::int32_t value)
{
    g_last_handle = grid;
    g_last_before = before_name;
    g_last_label = label;
    g_last_name = name;
    g_last_bool = value;
    return g_result;
}

std::int32_t fake_insert_int_before(std::uint64_t grid, const char* before_name, const char* label, const char* name,
                                    std::int64_t value)
{
    g_last_handle = grid;
    g_last_before = before_name;
    g_last_label = label;
    g_last_name = name;
    g_last_int = value;
    return g_result;
}

std::int32_t fake_insert_float_before(std::uint64_t grid, const char* before_name, const char* label, const char* name,
                                      double value)
{
    g_last_handle = grid;
    g_last_before = before_name;
    g_last_label = label;
    g_last_name = name;
    g_last_float = value;
    return g_result;
}

std::int32_t fake_set_string(std::uint64_t grid, const char* name, const char* value)
{
    g_last_handle = grid;
    g_last_name = name;
    g_last_text = value;
    return g_result;
}

std::int32_t fake_set_read_only(std::uint64_t grid, const char* name, std::int32_t read_only)
{
    ++g_read_only_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_read_only = read_only;
    return g_result;
}

std::int32_t fake_get_string(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    g_last_handle = grid;
    g_last_name = name;
    if (g_string_result == 1 && capacity > 0) {
        const char* value = "native text";
        std::strncpy(buffer, value, capacity - 1);
        buffer[capacity - 1] = '\0';
    }
    return g_string_result;
}

std::int32_t fake_delete(std::uint64_t grid, const char* name)
{
    g_last_handle = grid;
    g_last_name = name;
    return g_delete_result;
}

std::int32_t g_label_set_result{1};
std::int32_t g_label_get_result{1};
std::int32_t g_help_set_result{1};
std::int32_t g_help_get_result{1};
std::uint32_t g_label_set_calls{};
std::uint32_t g_label_get_calls{};
std::uint32_t g_help_set_calls{};
std::uint32_t g_help_get_calls{};
const char* g_last_label_value{};
const char* g_last_help_value{};
char* g_label_buffer{};
std::uint32_t g_label_capacity{};
char* g_help_buffer{};
std::uint32_t g_help_capacity{};

std::int32_t g_attribute_set_result{1};
std::int32_t g_attribute_get_result{1};
std::uint32_t g_attribute_set_calls{};
std::uint32_t g_attribute_get_calls{};
std::uint32_t g_attribute_clear_calls{};
const char* g_last_attribute{};
const char* g_last_attribute_text{};
char* g_attribute_buffer{};
std::uint32_t g_attribute_capacity{};
std::int32_t g_attribute_bool_value{1};
std::int64_t g_attribute_int_value{INT64_C(0x1020304050607080)};
double g_attribute_float_value{6.25};

std::int32_t fake_set_label(std::uint64_t grid, const char* name, const char* label)
{
    ++g_label_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_label_value = label;
    return g_label_set_result;
}

std::int32_t fake_get_label(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    ++g_label_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_label_buffer = buffer;
    g_label_capacity = capacity;
    if (g_label_get_result == 1) {
        constexpr char value[] = "Label text";
        std::strncpy(buffer, value, capacity - 1);
        buffer[capacity - 1] = '\0';
    }
    return g_label_get_result;
}

std::int32_t fake_set_help(std::uint64_t grid, const char* name, const char* help)
{
    ++g_help_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_help_value = help;
    return g_help_set_result;
}

std::int32_t fake_get_help(std::uint64_t grid, const char* name, char* buffer, std::uint32_t capacity)
{
    ++g_help_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_help_buffer = buffer;
    g_help_capacity = capacity;
    if (g_help_get_result == 1) {
        constexpr char value[] = "Help text";
        std::strncpy(buffer, value, capacity - 1);
        buffer[capacity - 1] = '\0';
    }
    return g_help_get_result;
}

std::int32_t fake_set_attribute_string(std::uint64_t grid, const char* name, const char* attribute, const char* value)
{
    ++g_attribute_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    g_last_attribute_text = value;
    return g_attribute_set_result;
}

std::int32_t fake_get_attribute_string(std::uint64_t grid, const char* name, const char* attribute, char* buffer,
                                       std::uint32_t capacity)
{
    ++g_attribute_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    g_attribute_buffer = buffer;
    g_attribute_capacity = capacity;
    if (g_attribute_get_result == 1) {
        constexpr char value[] = "dark-mode";
        std::strncpy(buffer, value, capacity - 1);
        buffer[capacity - 1] = '\0';
    }
    return g_attribute_get_result;
}

std::int32_t fake_set_attribute_bool(std::uint64_t grid, const char* name, const char* attribute, std::int32_t value)
{
    ++g_attribute_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_set_result == 1)
        g_attribute_bool_value = value;
    return g_attribute_set_result;
}

std::int32_t fake_get_attribute_bool(std::uint64_t grid, const char* name, const char* attribute, std::int32_t* value)
{
    ++g_attribute_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_get_result == 1)
        *value = g_attribute_bool_value;
    return g_attribute_get_result;
}

std::int32_t fake_set_attribute_int(std::uint64_t grid, const char* name, const char* attribute, std::int64_t value)
{
    ++g_attribute_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_set_result == 1)
        g_attribute_int_value = value;
    return g_attribute_set_result;
}

std::int32_t fake_get_attribute_int(std::uint64_t grid, const char* name, const char* attribute, std::int64_t* value)
{
    ++g_attribute_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_get_result == 1)
        *value = g_attribute_int_value;
    return g_attribute_get_result;
}

std::int32_t fake_set_attribute_float(std::uint64_t grid, const char* name, const char* attribute, double value)
{
    ++g_attribute_set_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_set_result == 1)
        g_attribute_float_value = value;
    return g_attribute_set_result;
}

std::int32_t fake_get_attribute_float(std::uint64_t grid, const char* name, const char* attribute, double* value)
{
    ++g_attribute_get_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    if (g_attribute_get_result == 1)
        *value = g_attribute_float_value;
    return g_attribute_get_result;
}

std::int32_t fake_clear_attribute(std::uint64_t grid, const char* name, const char* attribute)
{
    ++g_attribute_clear_calls;
    g_last_handle = grid;
    g_last_name = name;
    g_last_attribute = attribute;
    return g_attribute_set_result;
}

std::int32_t fake_set_bool(std::uint64_t grid, const char* name, std::int32_t value)
{
    g_last_handle = grid;
    g_last_name = name;
    g_last_bool = value;
    return g_bool_result;
}

std::int32_t fake_get_bool(std::uint64_t grid, const char* name, std::int32_t* value)
{
    g_last_handle = grid;
    g_last_name = name;
    if (g_bool_result == 1)
        *value = 1;
    return g_bool_result;
}

std::int32_t fake_set_int(std::uint64_t grid, const char* name, std::int64_t value)
{
    g_last_handle = grid;
    g_last_name = name;
    g_last_int = value;
    return g_int_result;
}

std::int32_t fake_get_int(std::uint64_t grid, const char* name, std::int64_t* value)
{
    g_last_handle = grid;
    g_last_name = name;
    if (g_int_result == 1)
        *value = INT64_C(0x1020304050607080);
    return g_int_result;
}

std::int32_t fake_set_float(std::uint64_t grid, const char* name, double value)
{
    g_last_handle = grid;
    g_last_name = name;
    g_last_float = value;
    return g_float_result;
}

std::int32_t fake_get_float(std::uint64_t grid, const char* name, double* value)
{
    g_last_handle = grid;
    g_last_name = name;
    if (g_float_result == 1)
        *value = 3.25;
    return g_float_result;
}

std::int32_t fake_index(std::uint64_t grid, const char* name)
{
    g_last_handle = grid;
    g_last_name = name;
    return g_index_result;
}

std::uint64_t fake_bind_event(std::uint64_t grid, std::uint32_t event_kind, KUA_UiPropertyGridEventCallback callback,
                              void* user_data)
{
    ++g_bind_event_calls;
    g_last_handle = grid;
    g_last_event_kind = event_kind;
    g_last_event_callback = callback;
    g_last_user_data = user_data;
    return g_binding_token;
}

std::int32_t fake_unbind_event(std::uint64_t binding)
{
    ++g_unbind_calls;
    g_last_binding = binding;
    return g_unbind_result;
}

std::uint64_t fake_bind_changing(std::uint64_t grid, KUA_UiPropertyGridChangingCallback callback, void* user_data)
{
    ++g_bind_changing_calls;
    g_last_handle = grid;
    g_last_changing_callback = callback;
    g_last_user_data = user_data;
    return g_binding_token;
}

void fake_event_callback(std::uint64_t, std::uint32_t, const char*, void*) {}
std::int32_t fake_changing_callback(std::uint64_t, const char*, const char*, void*) { return 1; }
} // namespace

#define KUA_PROPERTIES_TEST_FAILURE(code) (std::fprintf(stderr, "Properties client test failure: %d\n", code), code)

int main()
{
    using kua::properties_client;
    using kua::property_grid_event_binding_token;
    using kua::property_grid_handle;
    using kua::property_operation_result;
    using kua::window_handle;

    properties_client null_client(nullptr);
    if (null_client.available() || null_client.panel_for(window_handle(1)).has_value() ||
        null_client.grid_for(window_handle(1)).has_value())
        return KUA_PROPERTIES_TEST_FAILURE(1);

    KUA_HostApi host{};
    KUA_PropertiesApi properties{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.properties = &properties;
    properties_client client(&host);
    if (!client.available())
        return KUA_PROPERTIES_TEST_FAILURE(2);

    if (client.panel_for(window_handle{}).has_value() || client.grid_for(window_handle(1)).has_value())
        return KUA_PROPERTIES_TEST_FAILURE(3);

    if (client.set_attribute_string(property_grid_handle{}, "Name", "unit", "mm") != property_operation_result::error ||
        client.set_attribute_bool(property_grid_handle(7), "Name", "enabled", true) !=
            property_operation_result::error ||
        client.get_attribute_bool(property_grid_handle(7), "Name", "visible").status !=
            property_operation_result::error ||
        client.clear_attribute(property_grid_handle(7), "Name", "unit") != property_operation_result::error ||
        client.set_read_only(property_grid_handle{}, "Name", true) != property_operation_result::error ||
        client.set_read_only(property_grid_handle(7), nullptr, true) != property_operation_result::error ||
        client.set_read_only(property_grid_handle(7), "Name", true) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(56);

    properties.ui_properties_get_panel = fake_panel;
    properties.ui_properties_get_grid = fake_grid;
    properties.ui_property_grid_append_string = fake_append_string;
    properties.ui_property_grid_append_bool = fake_append_bool;
    properties.ui_property_grid_append_int = fake_append_int;
    properties.ui_property_grid_append_float = fake_append_float;
    properties.ui_property_grid_append_category = fake_append_category;
    properties.ui_property_grid_append_string_in_category = fake_append_string_in_category;
    properties.ui_property_grid_append_bool_in_category = fake_append_bool_in_category;
    properties.ui_property_grid_append_int_in_category = fake_append_int_in_category;
    properties.ui_property_grid_append_float_in_category = fake_append_float_in_category;
    properties.ui_property_grid_insert_string_before = fake_insert_string_before;
    properties.ui_property_grid_insert_bool_before = fake_insert_bool_before;
    properties.ui_property_grid_insert_int_before = fake_insert_int_before;
    properties.ui_property_grid_insert_float_before = fake_insert_float_before;
    properties.ui_property_grid_set_string = fake_set_string;
    properties.ui_property_grid_set_read_only = fake_set_read_only;
    properties.ui_property_grid_get_string = fake_get_string;
    properties.ui_property_grid_delete = fake_delete;
    properties.ui_property_grid_set_bool = fake_set_bool;
    properties.ui_property_grid_get_bool = fake_get_bool;
    properties.ui_property_grid_set_int = fake_set_int;
    properties.ui_property_grid_get_int = fake_get_int;
    properties.ui_property_grid_set_float = fake_set_float;
    properties.ui_property_grid_get_float = fake_get_float;
    properties.ui_property_grid_get_property_index = fake_index;
    properties.ui_property_grid_bind_event = fake_bind_event;
    properties.ui_property_grid_bind_changing_event = fake_bind_changing;
    properties.ui_property_grid_unbind_event = fake_unbind_event;

    properties.ui_property_grid_set_attribute_string = fake_set_attribute_string;
    properties.ui_property_grid_get_attribute_string = fake_get_attribute_string;
    properties.ui_property_grid_set_attribute_bool = fake_set_attribute_bool;
    properties.ui_property_grid_get_attribute_bool = fake_get_attribute_bool;
    properties.ui_property_grid_set_attribute_int = fake_set_attribute_int;
    properties.ui_property_grid_get_attribute_int = fake_get_attribute_int;
    properties.ui_property_grid_set_attribute_float = fake_set_attribute_float;
    properties.ui_property_grid_get_attribute_float = fake_get_attribute_float;
    properties.ui_property_grid_clear_attribute = fake_clear_attribute;

    g_panel_token = 0;
    if (client.panel_for(window_handle(7)).has_value() || g_last_handle != 7)
        return KUA_PROPERTIES_TEST_FAILURE(4);
    constexpr std::uint64_t panel_value = UINT64_C(0x1122334455667788);
    g_panel_token = panel_value;
    const auto panel = client.panel_for(window_handle(7));
    if (!panel || panel->value() != panel_value)
        return KUA_PROPERTIES_TEST_FAILURE(5);

    g_grid_token = 0;
    if (client.grid_for(*panel).has_value() || g_last_handle != panel_value)
        return KUA_PROPERTIES_TEST_FAILURE(6);
    constexpr std::uint64_t grid_value = UINT64_C(0x8877665544332211);
    g_grid_token = grid_value;
    const auto grid = client.grid_for(*panel);
    if (!grid || grid->value() != grid_value)
        return KUA_PROPERTIES_TEST_FAILURE(7);

    if (client.append_string(property_grid_handle{}, "Label", "name", "value") != property_operation_result::error ||
        client.append_string(*grid, nullptr, "name", "value") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(8);
    g_result = 1;
    if (client.append_string(*grid, "Text", "Name", "Value") != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_label, "Text") != 0 ||
        std::strcmp(g_last_name, "Name") != 0 || std::strcmp(g_last_text, "Value") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(9);
    if (client.append_bool(*grid, "Enabled", "enabled", true) != property_operation_result::applied || g_last_bool != 1)
        return KUA_PROPERTIES_TEST_FAILURE(10);
    if (client.append_bool(*grid, "Enabled", "enabled", false) != property_operation_result::applied ||
        g_last_bool != 0)
        return KUA_PROPERTIES_TEST_FAILURE(11);
    if (client.append_int(*grid, "Count", "count", INT64_C(0x1020304050607080)) != property_operation_result::applied ||
        g_last_int != INT64_C(0x1020304050607080))
        return KUA_PROPERTIES_TEST_FAILURE(12);
    if (client.append_float(*grid, "Rate", "rate", 2.5) != property_operation_result::applied || g_last_float != 2.5)
        return KUA_PROPERTIES_TEST_FAILURE(13);

    if (client.append_category(*grid, "General", "general") != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_label, "General") != 0 ||
        std::strcmp(g_last_name, "general") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(57);
    if (client.append_string_in_category(*grid, "general", "Text", "Name", "Value") !=
            property_operation_result::applied ||
        std::strcmp(g_last_category, "general") != 0 || std::strcmp(g_last_label, "Text") != 0 ||
        std::strcmp(g_last_name, "Name") != 0 || std::strcmp(g_last_text, "Value") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(58);
    if (client.append_bool_in_category(*grid, "general", "Enabled", "enabled", true) !=
            property_operation_result::applied ||
        g_last_bool != 1 || std::strcmp(g_last_category, "general") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(59);
    if (client.append_bool_in_category(*grid, "general", "Disabled", "disabled", false) !=
            property_operation_result::applied ||
        g_last_bool != 0)
        return KUA_PROPERTIES_TEST_FAILURE(60);
    if (client.append_int_in_category(*grid, "general", "Count", "count", INT64_C(0x1020304050607080)) !=
            property_operation_result::applied ||
        g_last_int != INT64_C(0x1020304050607080))
        return KUA_PROPERTIES_TEST_FAILURE(61);
    if (client.append_float_in_category(*grid, "general", "Rate", "rate", 3.75) != property_operation_result::applied ||
        g_last_float != 3.75)
        return KUA_PROPERTIES_TEST_FAILURE(62);

    if (client.insert_string_before(*grid, "Name", "Before text", "before_text", "Text") !=
            property_operation_result::applied ||
        std::strcmp(g_last_before, "Name") != 0 || std::strcmp(g_last_label, "Before text") != 0 ||
        std::strcmp(g_last_name, "before_text") != 0 || std::strcmp(g_last_text, "Text") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(63);
    if (client.insert_bool_before(*grid, "enabled", "Before bool", "before_bool", true) !=
            property_operation_result::applied ||
        std::strcmp(g_last_before, "enabled") != 0 || g_last_bool != 1)
        return KUA_PROPERTIES_TEST_FAILURE(64);
    if (client.insert_bool_before(*grid, "disabled", "Before false", "before_false", false) !=
            property_operation_result::applied ||
        g_last_bool != 0)
        return KUA_PROPERTIES_TEST_FAILURE(65);
    if (client.insert_int_before(*grid, "count", "Before count", "before_count", INT64_C(77)) !=
            property_operation_result::applied ||
        g_last_int != INT64_C(77))
        return KUA_PROPERTIES_TEST_FAILURE(66);
    if (client.insert_float_before(*grid, "rate", "Before rate", "before_rate", 4.5) !=
            property_operation_result::applied ||
        g_last_float != 4.5)
        return KUA_PROPERTIES_TEST_FAILURE(67);

    if (client.append_category(property_grid_handle{}, "General", "general") != property_operation_result::error ||
        client.append_category(*grid, nullptr, "general") != property_operation_result::error ||
        client.append_string_in_category(*grid, nullptr, "Text", "Name", "Value") != property_operation_result::error ||
        client.append_string_in_category(*grid, "general", "Text", "Name", nullptr) !=
            property_operation_result::error ||
        client.append_bool_in_category(*grid, "general", nullptr, "Name", true) != property_operation_result::error ||
        client.append_int_in_category(*grid, "general", "Count", nullptr, 1) != property_operation_result::error ||
        client.append_float_in_category(*grid, nullptr, "Rate", "rate", 2.0) != property_operation_result::error ||
        client.insert_string_before(*grid, nullptr, "Label", "new", "Value") != property_operation_result::error ||
        client.insert_bool_before(*grid, "anchor", "Label", nullptr, true) != property_operation_result::error ||
        client.insert_int_before(*grid, "anchor", nullptr, "new", 1) != property_operation_result::error ||
        client.insert_float_before(*grid, nullptr, "Label", "new", 1.0) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(68);

    if (client.set_string(*grid, "Name", "Changed") != property_operation_result::applied ||
        std::strcmp(g_last_text, "Changed") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(14);
    if (client.set_read_only(*grid, "Name", true) != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_name, "Name") != 0 || g_last_read_only != 1 ||
        client.set_read_only(*grid, "Name", false) != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_name, "Name") != 0 || g_last_read_only != 0 ||
        client.set_read_only(*grid, nullptr, true) != property_operation_result::error ||
        client.set_read_only(*grid, "", true) != property_operation_result::error || g_read_only_calls != 2)
        return KUA_PROPERTIES_TEST_FAILURE(69);
    char text[7]{};
    if (client.get_string(*grid, "Name", text, sizeof(text)) != property_operation_result::applied ||
        std::strcmp(text, "native") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(15);
    if (client.get_string(*grid, "Name", nullptr, sizeof(text)) != property_operation_result::error ||
        client.get_string(*grid, "Name", text, 0) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(16);

    // These C ABI members document only success 1 and failure -1; zero is unexpected.
    g_result = 0;
    if (client.append_string(*grid, "Text", "Name", "Value") != property_operation_result::error ||
        client.append_bool(*grid, "Enabled", "enabled", true) != property_operation_result::error ||
        client.append_int(*grid, "Count", "count", 7) != property_operation_result::error ||
        client.append_float(*grid, "Rate", "rate", 2.5) != property_operation_result::error ||
        client.append_category(*grid, "General", "general") != property_operation_result::error ||
        client.append_string_in_category(*grid, "general", "Text", "Name", "Value") !=
            property_operation_result::error ||
        client.append_bool_in_category(*grid, "general", "Enabled", "enabled", false) !=
            property_operation_result::error ||
        client.append_int_in_category(*grid, "general", "Count", "count", 1) != property_operation_result::error ||
        client.append_float_in_category(*grid, "general", "Rate", "rate", 1.5) != property_operation_result::error ||
        client.insert_string_before(*grid, "Name", "Text", "new", "Value") != property_operation_result::error ||
        client.insert_bool_before(*grid, "Name", "Bool", "new_bool", true) != property_operation_result::error ||
        client.insert_int_before(*grid, "Name", "Int", "new_int", 2) != property_operation_result::error ||
        client.insert_float_before(*grid, "Name", "Float", "new_float", 2.5) != property_operation_result::error ||
        client.set_string(*grid, "Name", "Changed") != property_operation_result::error ||
        client.set_read_only(*grid, "Name", true) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(35);
    g_result = 1;
    g_string_result = 0;
    if (client.get_string(*grid, "Name", text, sizeof(text)) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(36);
    g_string_result = 1;

    // Label/help setters are strict 1/-1 calls; getters use caller-owned bounded buffers.
    if (client.set_label(property_grid_handle{}, "Name", "Label") != property_operation_result::error ||
        client.set_label(*grid, nullptr, "Label") != property_operation_result::error ||
        client.set_label(*grid, "Name", nullptr) != property_operation_result::error ||
        client.get_label(*grid, "Name", nullptr, 8) != property_operation_result::error ||
        client.get_label(*grid, "Name", text, 0) != property_operation_result::error ||
        client.get_help(*grid, "Name", nullptr, 8) != property_operation_result::error ||
        client.get_help(*grid, "Name", text, 0) != property_operation_result::error ||
        client.set_help(property_grid_handle{}, "Name", "Help") != property_operation_result::error ||
        client.set_help(*grid, nullptr, "Help") != property_operation_result::error ||
        client.set_help(*grid, "Name", nullptr) != property_operation_result::error || g_label_set_calls != 0 ||
        g_label_get_calls != 0 || g_help_set_calls != 0 || g_help_get_calls != 0)
        return KUA_PROPERTIES_TEST_FAILURE(40);

    properties.ui_property_grid_set_label = fake_set_label;
    properties.ui_property_grid_get_label = fake_get_label;
    properties.ui_property_grid_set_help = fake_set_help;
    properties.ui_property_grid_get_help = fake_get_help;

    const char* display_label = "Interface";
    g_label_set_result = 1;
    if (client.set_label(*grid, "Name", display_label) != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_name, "Name") != 0 || g_last_label_value != display_label)
        return KUA_PROPERTIES_TEST_FAILURE(41);
    g_label_set_result = 0;
    if (client.set_label(*grid, "Name", display_label) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(42);
    g_label_set_result = -1;
    if (client.set_label(*grid, "Name", display_label) != property_operation_result::error || g_label_set_calls != 3)
        return KUA_PROPERTIES_TEST_FAILURE(43);

    char label_buffer[32]{};
    g_label_get_result = 1;
    if (client.get_label(*grid, "Name", label_buffer, sizeof(label_buffer)) != property_operation_result::applied ||
        std::strcmp(label_buffer, "Label text") != 0 || g_last_handle != grid_value ||
        std::strcmp(g_last_name, "Name") != 0 || g_label_buffer != label_buffer ||
        g_label_capacity != sizeof(label_buffer))
        return KUA_PROPERTIES_TEST_FAILURE(44);
    char short_label[6]{};
    if (client.get_label(*grid, "Name", short_label, sizeof(short_label)) != property_operation_result::applied ||
        std::strcmp(short_label, "Label") != 0 || g_label_capacity != sizeof(short_label))
        return KUA_PROPERTIES_TEST_FAILURE(45);
    std::strcpy(label_buffer, "keep");
    g_label_get_result = 0;
    if (client.get_label(*grid, "Name", label_buffer, sizeof(label_buffer)) != property_operation_result::error ||
        std::strcmp(label_buffer, "keep") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(46);
    g_label_get_result = -1;
    if (client.get_label(*grid, "Name", label_buffer, sizeof(label_buffer)) != property_operation_result::error ||
        std::strcmp(label_buffer, "keep") != 0 || g_label_get_calls != 4)
        return KUA_PROPERTIES_TEST_FAILURE(47);

    const char* help_text = "Choose a network adapter";
    g_help_set_result = 1;
    if (client.set_help(*grid, "Name", help_text) != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_name, "Name") != 0 || g_last_help_value != help_text)
        return KUA_PROPERTIES_TEST_FAILURE(48);
    g_help_set_result = 0;
    if (client.set_help(*grid, "Name", help_text) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(49);
    g_help_set_result = -1;
    if (client.set_help(*grid, "Name", help_text) != property_operation_result::error || g_help_set_calls != 3)
        return KUA_PROPERTIES_TEST_FAILURE(50);

    char help_buffer[32]{};
    g_help_get_result = 1;
    if (client.get_help(*grid, "Name", help_buffer, sizeof(help_buffer)) != property_operation_result::applied ||
        std::strcmp(help_buffer, "Help text") != 0 || g_last_handle != grid_value ||
        std::strcmp(g_last_name, "Name") != 0 || g_help_buffer != help_buffer || g_help_capacity != sizeof(help_buffer))
        return KUA_PROPERTIES_TEST_FAILURE(51);
    char short_help[5]{};
    if (client.get_help(*grid, "Name", short_help, sizeof(short_help)) != property_operation_result::applied ||
        std::strcmp(short_help, "Help") != 0 || g_help_capacity != sizeof(short_help))
        return KUA_PROPERTIES_TEST_FAILURE(52);
    std::strcpy(help_buffer, "keep");
    g_help_get_result = 0;
    if (client.get_help(*grid, "Name", help_buffer, sizeof(help_buffer)) != property_operation_result::error ||
        std::strcmp(help_buffer, "keep") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(53);
    g_help_get_result = -1;
    if (client.get_help(*grid, "Name", help_buffer, sizeof(help_buffer)) != property_operation_result::error ||
        std::strcmp(help_buffer, "keep") != 0 || g_help_get_calls != 4)
        return KUA_PROPERTIES_TEST_FAILURE(54);

    // Attribute setters use strict 1/-1 mapping; typed reads preserve 1/0/-1 and expose values only on success.
    if (client.set_attribute_string(property_grid_handle{}, "Name", "unit", "mm") != property_operation_result::error ||
        client.set_attribute_string(*grid, nullptr, "unit", "mm") != property_operation_result::error ||
        client.set_attribute_string(*grid, "Name", nullptr, "mm") != property_operation_result::error ||
        client.set_attribute_string(*grid, "Name", "unit", nullptr) != property_operation_result::error ||
        client.set_attribute_bool(*grid, "Name", nullptr, true) != property_operation_result::error ||
        client.set_attribute_int(*grid, "Name", nullptr, 4) != property_operation_result::error ||
        client.set_attribute_float(*grid, nullptr, "scale", 2.0) != property_operation_result::error ||
        client.get_attribute_string(*grid, "Name", "unit", nullptr, 8) != property_operation_result::error ||
        client.get_attribute_string(*grid, "Name", "unit", text, 0) != property_operation_result::error ||
        client.get_attribute_bool(property_grid_handle{}, "Name", "enabled").status !=
            property_operation_result::error ||
        client.get_attribute_int(*grid, "Name", nullptr).status != property_operation_result::error ||
        client.get_attribute_float(*grid, nullptr, "rate").status != property_operation_result::error ||
        client.clear_attribute(*grid, "Name", nullptr) != property_operation_result::error ||
        g_attribute_set_calls != 0 || g_attribute_get_calls != 0 || g_attribute_clear_calls != 0)
        return KUA_PROPERTIES_TEST_FAILURE(57);

    g_attribute_set_result = 1;
    if (client.set_attribute_string(*grid, "Name", "unit", "mm") != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_name, "Name") != 0 ||
        std::strcmp(g_last_attribute, "unit") != 0 || std::strcmp(g_last_attribute_text, "mm") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(58);
    if (client.set_attribute_bool(*grid, "Name", "visible", true) != property_operation_result::applied ||
        g_attribute_bool_value != 1 || std::strcmp(g_last_attribute, "visible") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(59);
    if (client.set_attribute_int(*grid, "Name", "precision", INT64_C(0x1020304050607080)) !=
            property_operation_result::applied ||
        g_attribute_int_value != INT64_C(0x1020304050607080))
        return KUA_PROPERTIES_TEST_FAILURE(60);
    if (client.set_attribute_float(*grid, "Name", "scale", 2.75) != property_operation_result::applied ||
        g_attribute_float_value != 2.75 || g_attribute_set_calls != 4)
        return KUA_PROPERTIES_TEST_FAILURE(61);

    g_attribute_set_result = 0;
    if (client.set_attribute_string(*grid, "Name", "unit", "mm") != property_operation_result::error ||
        client.set_attribute_bool(*grid, "Name", "visible", false) != property_operation_result::error ||
        client.set_attribute_int(*grid, "Name", "precision", 2) != property_operation_result::error ||
        client.set_attribute_float(*grid, "Name", "scale", 1.0) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(62);
    g_attribute_set_result = -1;
    if (client.set_attribute_string(*grid, "Name", "unit", "mm") != property_operation_result::error ||
        client.set_attribute_bool(*grid, "Name", "visible", false) != property_operation_result::error ||
        client.set_attribute_int(*grid, "Name", "precision", 2) != property_operation_result::error ||
        client.set_attribute_float(*grid, "Name", "scale", 1.0) != property_operation_result::error ||
        g_attribute_set_calls != 12)
        return KUA_PROPERTIES_TEST_FAILURE(63);

    g_attribute_set_result = 1;
    if (client.clear_attribute(property_grid_handle{}, "Name", "unit") != property_operation_result::error ||
        g_attribute_clear_calls != 0 ||
        client.clear_attribute(*grid, "Name", "unit") != property_operation_result::applied ||
        g_last_handle != grid_value || std::strcmp(g_last_attribute, "unit") != 0 || g_attribute_clear_calls != 1)
        return KUA_PROPERTIES_TEST_FAILURE(64);
    g_attribute_set_result = 0;
    if (client.clear_attribute(*grid, "Name", "unit") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(65);
    g_attribute_set_result = -1;
    if (client.clear_attribute(*grid, "Name", "unit") != property_operation_result::error ||
        g_attribute_clear_calls != 3)
        return KUA_PROPERTIES_TEST_FAILURE(66);

    char attribute_buffer[32] = "unchanged";
    g_attribute_get_result = 1;
    if (client.get_attribute_string(*grid, "Name", "unit", attribute_buffer, sizeof(attribute_buffer)) !=
            property_operation_result::applied ||
        std::strcmp(attribute_buffer, "dark-mode") != 0 || g_last_handle != grid_value ||
        std::strcmp(g_last_attribute, "unit") != 0 || g_attribute_buffer != attribute_buffer ||
        g_attribute_capacity != sizeof(attribute_buffer))
        return KUA_PROPERTIES_TEST_FAILURE(67);
    char short_attribute[5]{};
    if (client.get_attribute_string(*grid, "Name", "unit", short_attribute, sizeof(short_attribute)) !=
            property_operation_result::applied ||
        std::strcmp(short_attribute, "dark") != 0 || g_attribute_capacity != sizeof(short_attribute))
        return KUA_PROPERTIES_TEST_FAILURE(68);
    std::strcpy(attribute_buffer, "keep");
    g_attribute_get_result = 0;
    if (client.get_attribute_string(*grid, "Name", "unit", attribute_buffer, sizeof(attribute_buffer)) !=
            property_operation_result::not_applied ||
        std::strcmp(attribute_buffer, "keep") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(69);
    g_attribute_get_result = -1;
    if (client.get_attribute_string(*grid, "Name", "unit", attribute_buffer, sizeof(attribute_buffer)) !=
            property_operation_result::error ||
        std::strcmp(attribute_buffer, "keep") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(70);

    g_attribute_get_result = 1;
    g_attribute_bool_value = 1;
    const auto attribute_bool = client.get_attribute_bool(*grid, "Name", "visible");
    if (attribute_bool.status != property_operation_result::applied || !attribute_bool.value || !*attribute_bool.value)
        return KUA_PROPERTIES_TEST_FAILURE(71);
    g_attribute_bool_value = 0;
    const auto false_attribute_bool = client.get_attribute_bool(*grid, "Name", "visible");
    if (false_attribute_bool.status != property_operation_result::applied || !false_attribute_bool.value ||
        *false_attribute_bool.value)
        return KUA_PROPERTIES_TEST_FAILURE(72);
    g_attribute_get_result = 0;
    const auto missing_attribute_bool = client.get_attribute_bool(*grid, "Name", "visible");
    if (missing_attribute_bool.status != property_operation_result::not_applied ||
        missing_attribute_bool.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(73);
    g_attribute_get_result = -1;
    const auto invalid_attribute_bool = client.get_attribute_bool(*grid, "Name", "visible");
    if (invalid_attribute_bool.status != property_operation_result::error || invalid_attribute_bool.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(74);

    g_attribute_get_result = 1;
    const auto attribute_int = client.get_attribute_int(*grid, "Name", "precision");
    if (attribute_int.status != property_operation_result::applied || !attribute_int.value ||
        *attribute_int.value != INT64_C(0x1020304050607080))
        return KUA_PROPERTIES_TEST_FAILURE(75);
    g_attribute_get_result = 0;
    const auto missing_attribute_int = client.get_attribute_int(*grid, "Name", "precision");
    if (missing_attribute_int.status != property_operation_result::not_applied ||
        missing_attribute_int.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(76);
    g_attribute_get_result = -1;
    const auto invalid_attribute_int = client.get_attribute_int(*grid, "Name", "precision");
    if (invalid_attribute_int.status != property_operation_result::error || invalid_attribute_int.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(77);

    g_attribute_get_result = 1;
    const auto attribute_float = client.get_attribute_float(*grid, "Name", "scale");
    if (attribute_float.status != property_operation_result::applied || !attribute_float.value ||
        *attribute_float.value != 2.75)
        return KUA_PROPERTIES_TEST_FAILURE(78);
    g_attribute_get_result = 0;
    const auto missing_attribute_float = client.get_attribute_float(*grid, "Name", "scale");
    if (missing_attribute_float.status != property_operation_result::not_applied ||
        missing_attribute_float.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(79);
    g_attribute_get_result = -1;
    const auto invalid_attribute_float = client.get_attribute_float(*grid, "Name", "scale");
    if (invalid_attribute_float.status != property_operation_result::error || invalid_attribute_float.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(80);
    if (g_attribute_get_calls != 14)
        return KUA_PROPERTIES_TEST_FAILURE(81);

    g_bool_result = 1;
    const auto bool_value = client.get_bool(*grid, "enabled");
    if (bool_value.status != property_operation_result::applied || !bool_value.value || !*bool_value.value)
        return KUA_PROPERTIES_TEST_FAILURE(17);
    g_bool_result = 1;
    if (client.set_bool(*grid, "enabled", false) != property_operation_result::applied || g_last_bool != 0)
        return KUA_PROPERTIES_TEST_FAILURE(18);
    g_bool_result = 0;
    const auto bool_mismatch = client.get_bool(*grid, "enabled");
    if (bool_mismatch.status != property_operation_result::not_applied || bool_mismatch.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(18);
    if (client.set_bool(*grid, "enabled", true) != property_operation_result::not_applied)
        return KUA_PROPERTIES_TEST_FAILURE(19);
    g_int_result = 1;
    const auto int_value = client.get_int(*grid, "count");
    if (int_value.status != property_operation_result::applied || !int_value.value ||
        *int_value.value != INT64_C(0x1020304050607080))
        return KUA_PROPERTIES_TEST_FAILURE(20);
    g_int_result = 0;
    const auto int_mismatch = client.get_int(*grid, "count");
    if (int_mismatch.status != property_operation_result::not_applied || int_mismatch.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(21);
    g_int_result = 1;
    if (client.set_int(*grid, "count", 42) != property_operation_result::applied || g_last_int != 42)
        return KUA_PROPERTIES_TEST_FAILURE(22);
    g_int_result = 0;
    if (client.set_int(*grid, "count", 42) != property_operation_result::not_applied)
        return KUA_PROPERTIES_TEST_FAILURE(23);
    g_float_result = 1;
    const auto float_value = client.get_float(*grid, "rate");
    if (float_value.status != property_operation_result::applied || !float_value.value || *float_value.value != 3.25)
        return KUA_PROPERTIES_TEST_FAILURE(22);
    g_float_result = 0;
    const auto float_mismatch = client.get_float(*grid, "rate");
    if (float_mismatch.status != property_operation_result::not_applied || float_mismatch.value.has_value())
        return KUA_PROPERTIES_TEST_FAILURE(24);
    g_float_result = 1;
    if (client.set_float(*grid, "rate", 4.5) != property_operation_result::applied || g_last_float != 4.5)
        return KUA_PROPERTIES_TEST_FAILURE(25);
    g_float_result = 0;
    if (client.set_float(*grid, "rate", 4.5) != property_operation_result::not_applied)
        return KUA_PROPERTIES_TEST_FAILURE(26);

    g_delete_result = 1;
    if (client.remove(*grid, "Name") != property_operation_result::applied)
        return KUA_PROPERTIES_TEST_FAILURE(24);
    g_delete_result = 0;
    if (client.remove(*grid, "missing") != property_operation_result::not_applied)
        return KUA_PROPERTIES_TEST_FAILURE(25);
    g_delete_result = -1;
    if (client.remove(*grid, "Name") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(26);

    g_index_result = 0;
    const auto zero_index = client.property_index(*grid, "Name");
    if (!zero_index || *zero_index != 0)
        return KUA_PROPERTIES_TEST_FAILURE(27);
    g_index_result = -1;
    if (client.property_index(*grid, "missing").has_value())
        return KUA_PROPERTIES_TEST_FAILURE(28);

    g_binding_token = 0;
    if (client.bind_event(*grid, KUA_UI_PROPERTY_GRID_CHANGED, &fake_event_callback, nullptr).has_value())
        return KUA_PROPERTIES_TEST_FAILURE(29);
    constexpr std::uint64_t binding_value = UINT64_C(0x1029384756ABCDEF);
    g_binding_token = binding_value;
    int user_data = 7;
    const auto event_binding = client.bind_event(*grid, KUA_UI_PROPERTY_GRID_CHANGED, &fake_event_callback, &user_data);
    if (!event_binding || event_binding->value() != binding_value ||
        g_last_event_kind != KUA_UI_PROPERTY_GRID_CHANGED || g_last_event_callback != &fake_event_callback ||
        g_last_user_data != &user_data)
        return KUA_PROPERTIES_TEST_FAILURE(30);
    const auto changing_binding = client.bind_changing_event(*grid, &fake_changing_callback, &user_data);
    if (!changing_binding || changing_binding->value() != binding_value ||
        g_last_changing_callback != &fake_changing_callback || g_last_user_data != &user_data)
        return KUA_PROPERTIES_TEST_FAILURE(31);
    if (client.unbind_event(property_grid_event_binding_token{}) != property_operation_result::error ||
        g_unbind_calls != 0)
        return KUA_PROPERTIES_TEST_FAILURE(32);
    g_unbind_result = 0;
    if (client.unbind_event(*event_binding) != property_operation_result::error || g_unbind_calls != 1)
        return KUA_PROPERTIES_TEST_FAILURE(37);
    g_unbind_result = 1;
    if (client.unbind_event(*event_binding) != property_operation_result::applied ||
        client.unbind_event(*changing_binding) != property_operation_result::applied || g_unbind_calls != 3)
        return KUA_PROPERTIES_TEST_FAILURE(33);

    // Each new wrapper rejects an unavailable callback before invoking native code.
    const auto append_category_callback = properties.ui_property_grid_append_category;
    properties.ui_property_grid_append_category = nullptr;
    if (client.append_category(*grid, "General", "general") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(69);
    properties.ui_property_grid_append_category = append_category_callback;

    const auto append_string_category_callback = properties.ui_property_grid_append_string_in_category;
    properties.ui_property_grid_append_string_in_category = nullptr;
    if (client.append_string_in_category(*grid, "general", "Text", "Name", "Value") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(70);
    properties.ui_property_grid_append_string_in_category = append_string_category_callback;

    const auto append_bool_category_callback = properties.ui_property_grid_append_bool_in_category;
    properties.ui_property_grid_append_bool_in_category = nullptr;
    if (client.append_bool_in_category(*grid, "general", "Enabled", "enabled", true) !=
        property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(71);
    properties.ui_property_grid_append_bool_in_category = append_bool_category_callback;

    const auto append_int_category_callback = properties.ui_property_grid_append_int_in_category;
    properties.ui_property_grid_append_int_in_category = nullptr;
    if (client.append_int_in_category(*grid, "general", "Count", "count", 1) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(72);
    properties.ui_property_grid_append_int_in_category = append_int_category_callback;

    const auto append_float_category_callback = properties.ui_property_grid_append_float_in_category;
    properties.ui_property_grid_append_float_in_category = nullptr;
    if (client.append_float_in_category(*grid, "general", "Rate", "rate", 1.0) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(73);
    properties.ui_property_grid_append_float_in_category = append_float_category_callback;

    const auto insert_string_callback = properties.ui_property_grid_insert_string_before;
    properties.ui_property_grid_insert_string_before = nullptr;
    if (client.insert_string_before(*grid, "Name", "Text", "new", "Value") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(74);
    properties.ui_property_grid_insert_string_before = insert_string_callback;

    const auto insert_bool_callback = properties.ui_property_grid_insert_bool_before;
    properties.ui_property_grid_insert_bool_before = nullptr;
    if (client.insert_bool_before(*grid, "Name", "Bool", "new", true) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(75);
    properties.ui_property_grid_insert_bool_before = insert_bool_callback;

    const auto insert_int_callback = properties.ui_property_grid_insert_int_before;
    properties.ui_property_grid_insert_int_before = nullptr;
    if (client.insert_int_before(*grid, "Name", "Int", "new", 1) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(76);
    properties.ui_property_grid_insert_int_before = insert_int_callback;

    const auto insert_float_callback = properties.ui_property_grid_insert_float_before;
    properties.ui_property_grid_insert_float_before = nullptr;
    if (client.insert_float_before(*grid, "Name", "Float", "new", 1.0) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(77);
    properties.ui_property_grid_insert_float_before = insert_float_callback;

    host.abi_version = 0;
    properties_client wrong_version(&host);
    char wrong_property_buffer[8]{};
    if (wrong_version.available() || wrong_version.panel_for(window_handle(7)).has_value() ||
        wrong_version.set_label(*grid, "Name", "Label") != property_operation_result::error ||
        wrong_version.get_label(*grid, "Name", wrong_property_buffer, sizeof(wrong_property_buffer)) !=
            property_operation_result::error ||
        wrong_version.set_help(*grid, "Name", "Help") != property_operation_result::error ||
        wrong_version.get_help(*grid, "Name", wrong_property_buffer, sizeof(wrong_property_buffer)) !=
            property_operation_result::error ||
        wrong_version.set_attribute_string(*grid, "Name", "unit", "mm") != property_operation_result::error ||
        wrong_version.get_attribute_string(*grid, "Name", "unit", wrong_property_buffer,
                                           sizeof(wrong_property_buffer)) != property_operation_result::error ||
        wrong_version.set_attribute_bool(*grid, "Name", "visible", true) != property_operation_result::error ||
        wrong_version.get_attribute_bool(*grid, "Name", "visible").status != property_operation_result::error ||
        wrong_version.set_attribute_int(*grid, "Name", "precision", 2) != property_operation_result::error ||
        wrong_version.get_attribute_int(*grid, "Name", "precision").status != property_operation_result::error ||
        wrong_version.set_attribute_float(*grid, "Name", "scale", 2.0) != property_operation_result::error ||
        wrong_version.get_attribute_float(*grid, "Name", "scale").status != property_operation_result::error ||
        wrong_version.clear_attribute(*grid, "Name", "unit") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(55);

    return 0;
}

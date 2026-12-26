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

std::int32_t fake_set_string(std::uint64_t grid, const char* name, const char* value)
{
    g_last_handle = grid;
    g_last_name = name;
    g_last_text = value;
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

#define KUA_PROPERTIES_TEST_FAILURE(code) (std::fprintf(stderr, "Properties client test failure: %d\\n", code), code)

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

    properties.ui_properties_get_panel = fake_panel;
    properties.ui_properties_get_grid = fake_grid;
    properties.ui_property_grid_append_string = fake_append_string;
    properties.ui_property_grid_append_bool = fake_append_bool;
    properties.ui_property_grid_append_int = fake_append_int;
    properties.ui_property_grid_append_float = fake_append_float;
    properties.ui_property_grid_set_string = fake_set_string;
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

    if (client.set_string(*grid, "Name", "Changed") != property_operation_result::applied ||
        std::strcmp(g_last_text, "Changed") != 0)
        return KUA_PROPERTIES_TEST_FAILURE(14);
    char text[6]{};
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
        client.set_string(*grid, "Name", "Changed") != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(35);
    g_result = 1;
    g_string_result = 0;
    if (client.get_string(*grid, "Name", text, sizeof(text)) != property_operation_result::error)
        return KUA_PROPERTIES_TEST_FAILURE(36);
    g_string_result = 1;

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

    host.abi_version = 0;
    properties_client wrong_version(&host);
    if (wrong_version.available() || wrong_version.panel_for(window_handle(7)).has_value())
        return KUA_PROPERTIES_TEST_FAILURE(34);

    return 0;
}

#include "real_smoke_test_support.h"

namespace kua::smoke
{
namespace
{
#if defined(KUA_SMOKE_WITH_WX)
wxPropertyGrid* find_native_property_grid(wxWindow* root)
{
    if (!root)
        return nullptr;
    if (auto* grid = dynamic_cast<wxPropertyGrid*>(root))
        return grid;
    for (wxWindowList::compatibility_iterator node = root->GetChildren().GetFirst(); node; node = node->GetNext()) {
        if (wxPropertyGrid* grid = find_native_property_grid(node->GetData()))
            return grid;
    }
    return nullptr;
}
#endif
} // namespace

PropertyGridSmokeResult run_property_grid_smoke(SmokeRuntime& state, const KUA_EditorContext* context,
                                                uint64_t frame_window)
{
    PropertyGridSmokeResult result{};
    const uint64_t properties_panel = frame_window ? state.host->properties->ui_properties_get_panel(frame_window) : 0;
    const uint64_t property_grid =
        properties_panel ? state.host->properties->ui_properties_get_grid(properties_panel) : 0;
    int32_t property_result = 0;
    int32_t property_typed_result = 0;
    int32_t property_attributes_result = 0;
    int32_t property_categories_result = 0;
    int32_t property_read_only_result = 0;
    int32_t property_grid_events_result = 0;
    int32_t property_grid_changing_result = 0;
    int32_t property_grid_event_bind_valid = 0;
    int32_t property_grid_native_grid_found = 0;
    int32_t property_grid_event_target_found = 0;
    int32_t property_grid_event_property_found = 0;
    int32_t property_grid_event_process_result = 0;
    int32_t property_grid_event_callback_count_delta = 0;
    int32_t property_grid_event_callback_grid_match = 0;
    int32_t property_grid_event_callback_kind_match = 0;
    int32_t property_grid_event_callback_property_match = 0;
    int32_t property_grid_event_unbound = 0;
    int32_t property_grid_event_callbacks_stopped = 0;
    int32_t property_grid_panel_observer = 0;
    int32_t property_grid_owner_binding = 0;
    if (property_grid) {
        constexpr const char* string_name = "KUA_UI_Binding_String";
        constexpr const char* bool_name = "KUA_UI_Binding_Bool";
        constexpr const char* int_name = "KUA_UI_Binding_Int";
        constexpr const char* float_name = "KUA_UI_Binding_Float";
        const int32_t append_string = state.host->properties->ui_property_grid_append_string(
            property_grid, "KUA UI binding smoke", string_name, "created");
        const int32_t append_bool =
            state.host->properties->ui_property_grid_append_bool(property_grid, "KUA UI binding bool", bool_name, 1);
        const int32_t append_int =
            state.host->properties->ui_property_grid_append_int(property_grid, "KUA UI binding integer", int_name, 41);
        const int32_t append_float = state.host->properties->ui_property_grid_append_float(
            property_grid, "KUA UI binding float", float_name, 1.25);

        char string_value[64]{};
        char property_label[96]{};
        char property_help[128]{};
        const int32_t string_set =
            state.host->properties->ui_property_grid_set_string(property_grid, string_name, "updated");
        const int32_t string_get = state.host->properties->ui_property_grid_get_string(
            property_grid, string_name, string_value, sizeof(string_value));
        const int32_t label_set =
            state.host->properties->ui_property_grid_set_label(property_grid, string_name, "KUA UI binding label");
        const int32_t label_get = state.host->properties->ui_property_grid_get_label(
            property_grid, string_name, property_label, sizeof(property_label));
        const int32_t help_set = state.host->properties->ui_property_grid_set_help(property_grid, string_name,
                                                                                   "Typed Properties-grid API smoke");
        const int32_t help_get = state.host->properties->ui_property_grid_get_help(
            property_grid, string_name, property_help, sizeof(property_help));

        int32_t bool_value = -1;
        const int32_t bool_get_initial =
            state.host->properties->ui_property_grid_get_bool(property_grid, bool_name, &bool_value);
        const int32_t initial_bool_value = bool_value;
        const int32_t bool_set = state.host->properties->ui_property_grid_set_bool(property_grid, bool_name, 0);
        const int32_t bool_get =
            state.host->properties->ui_property_grid_get_bool(property_grid, bool_name, &bool_value);

        int64_t int_value = 0;
        const int32_t int_set = state.host->properties->ui_property_grid_set_int(property_grid, int_name, 73);
        const int32_t int_get = state.host->properties->ui_property_grid_get_int(property_grid, int_name, &int_value);

        double float_value = 0.0;
        const int32_t float_set = state.host->properties->ui_property_grid_set_float(property_grid, float_name, 2.5);
        const int32_t float_get =
            state.host->properties->ui_property_grid_get_float(property_grid, float_name, &float_value);

        // A type mismatch is distinct from an invalid handle/name.
        const int32_t wrong_bool_type =
            state.host->properties->ui_property_grid_set_bool(property_grid, string_name, 1);
        const int32_t wrong_int_type =
            state.host->properties->ui_property_grid_get_int(property_grid, bool_name, &int_value);
        const int32_t missing_property =
            state.host->properties->ui_property_grid_get_bool(property_grid, "KUA_UI_Binding_Missing", &bool_value);
        const int32_t invalid_output =
            state.host->properties->ui_property_grid_get_float(property_grid, float_name, nullptr);

        const bool typed_values_ok =
            append_string > 0 && append_bool > 0 && append_int > 0 && append_float > 0 && string_set > 0 &&
            string_get > 0 && std::strcmp(string_value, "updated") == 0 && label_set > 0 && label_get > 0 &&
            std::strcmp(property_label, "KUA UI binding label") == 0 && help_set > 0 && help_get > 0 &&
            std::strcmp(property_help, "Typed Properties-grid API smoke") == 0 && bool_get_initial > 0 &&
            initial_bool_value == 1 && bool_value == 0 && bool_set > 0 && bool_get > 0 && int_set > 0 && int_get > 0 &&
            int_value == 73 && float_set > 0 && float_get > 0 && float_value == 2.5 && wrong_bool_type == 0 &&
            wrong_int_type == 0 && missing_property == -1 && invalid_output == -1;

        property_typed_result = typed_values_ok ? 1 : -1;

        constexpr const char* attr_string = "KUA.Custom.String";
        constexpr const char* attr_bool = "KUA.Custom.Bool";
        constexpr const char* attr_int = "KUA.Custom.Int";
        constexpr const char* attr_float = "KUA.Custom.Float";
        const int32_t set_attr_string = state.host->properties->ui_property_grid_set_attribute_string(
            property_grid, string_name, attr_string, "attribute-value");
        char attr_string_value[64]{};
        const int32_t get_attr_string = state.host->properties->ui_property_grid_get_attribute_string(
            property_grid, string_name, attr_string, attr_string_value, sizeof(attr_string_value));

        const int32_t set_attr_bool =
            state.host->properties->ui_property_grid_set_attribute_bool(property_grid, string_name, attr_bool, 1);
        int32_t attr_bool_value = 0;
        const int32_t get_attr_bool = state.host->properties->ui_property_grid_get_attribute_bool(
            property_grid, string_name, attr_bool, &attr_bool_value);

        const int32_t set_attr_int =
            state.host->properties->ui_property_grid_set_attribute_int(property_grid, string_name, attr_int, 29);
        int64_t attr_int_value = 0;
        const int32_t get_attr_int = state.host->properties->ui_property_grid_get_attribute_int(
            property_grid, string_name, attr_int, &attr_int_value);

        const int32_t set_attr_float =
            state.host->properties->ui_property_grid_set_attribute_float(property_grid, string_name, attr_float, 0.75);
        double attr_float_value = 0.0;
        const int32_t get_attr_float = state.host->properties->ui_property_grid_get_attribute_float(
            property_grid, string_name, attr_float, &attr_float_value);

        int32_t wrong_attr_type_value = 0;
        const int32_t wrong_attr_type = state.host->properties->ui_property_grid_get_attribute_bool(
            property_grid, string_name, attr_string, &wrong_attr_type_value);
        char missing_attr_value[32]{};
        const int32_t missing_attr = state.host->properties->ui_property_grid_get_attribute_string(
            property_grid, string_name, "KUA.Custom.Missing", missing_attr_value, sizeof(missing_attr_value));

        const int32_t clear_attr_string =
            state.host->properties->ui_property_grid_clear_attribute(property_grid, string_name, attr_string);
        const int32_t clear_attr_bool =
            state.host->properties->ui_property_grid_clear_attribute(property_grid, string_name, attr_bool);
        const int32_t clear_attr_int =
            state.host->properties->ui_property_grid_clear_attribute(property_grid, string_name, attr_int);
        const int32_t clear_attr_float =
            state.host->properties->ui_property_grid_clear_attribute(property_grid, string_name, attr_float);
        char cleared_attr_value[32]{};
        const int32_t get_cleared_attr = state.host->properties->ui_property_grid_get_attribute_string(
            property_grid, string_name, attr_string, cleared_attr_value, sizeof(cleared_attr_value));

        const bool attributes_ok =
            set_attr_string > 0 && get_attr_string > 0 && std::strcmp(attr_string_value, "attribute-value") == 0 &&
            set_attr_bool > 0 && get_attr_bool > 0 && attr_bool_value == 1 && set_attr_int > 0 && get_attr_int > 0 &&
            attr_int_value == 29 && set_attr_float > 0 && get_attr_float > 0 && attr_float_value == 0.75 &&
            wrong_attr_type == 0 && missing_attr == 0 && clear_attr_string > 0 && clear_attr_bool > 0 &&
            clear_attr_int > 0 && clear_attr_float > 0 && get_cleared_attr == 0;
        property_attributes_result = attributes_ok ? 1 : -1;

        constexpr const char* category_name = "KUA_UI_Binding_Category";
        const int32_t category_added = state.host->properties->ui_property_grid_append_category(
            property_grid, "KUA UI binding category", category_name);
        const int32_t category_duplicate = state.host->properties->ui_property_grid_append_category(
            property_grid, "KUA duplicate category", category_name);
        const int32_t category_string = state.host->properties->ui_property_grid_append_string_in_category(
            property_grid, category_name, "KUA category string", "KUA_Category_String", "nested");
        const int32_t category_bool = state.host->properties->ui_property_grid_append_bool_in_category(
            property_grid, category_name, "KUA category bool", "KUA_Category_Bool", 1);
        const int32_t category_int = state.host->properties->ui_property_grid_append_int_in_category(
            property_grid, category_name, "KUA category int", "KUA_Category_Int", 17);
        const int32_t category_float = state.host->properties->ui_property_grid_append_float_in_category(
            property_grid, category_name, "KUA category float", "KUA_Category_Float", 4.5);
        const int32_t insert_before = state.host->properties->ui_property_grid_insert_string_before(
            property_grid, "KUA_Category_Int", "KUA inserted string", "KUA_Category_Inserted", "inserted");
        const int32_t inserted_index =
            state.host->properties->ui_property_grid_get_property_index(property_grid, "KUA_Category_Inserted");
        const int32_t target_index_after_insert =
            state.host->properties->ui_property_grid_get_property_index(property_grid, "KUA_Category_Int");
        // A non-category property cannot be used as an AppendIn parent.
        const int32_t invalid_category = state.host->properties->ui_property_grid_append_string_in_category(
            property_grid, string_name, "Invalid child", "KUA_Invalid_Child", "invalid");
        char category_string_value[32]{};
        int32_t category_bool_value = 0;
        int64_t category_int_value = 0;
        double category_float_value = 0.0;
        const int32_t category_string_get = state.host->properties->ui_property_grid_get_string(
            property_grid, "KUA_Category_String", category_string_value, sizeof(category_string_value));
        const int32_t category_bool_get =
            state.host->properties->ui_property_grid_get_bool(property_grid, "KUA_Category_Bool", &category_bool_value);
        const int32_t category_int_get =
            state.host->properties->ui_property_grid_get_int(property_grid, "KUA_Category_Int", &category_int_value);
        const int32_t category_float_get = state.host->properties->ui_property_grid_get_float(
            property_grid, "KUA_Category_Float", &category_float_value);
        const int32_t category_inserted_removed =
            state.host->properties->ui_property_grid_delete(property_grid, "KUA_Category_Inserted");
        const int32_t category_inserted_stale =
            state.host->properties->ui_property_grid_get_property_index(property_grid, "KUA_Category_Inserted");
        const int32_t category_removed = state.host->properties->ui_property_grid_delete(property_grid, category_name);
        const int32_t category_child_stale = state.host->properties->ui_property_grid_get_string(
            property_grid, "KUA_Category_String", category_string_value, sizeof(category_string_value));
        const bool categories_ok =
            category_added > 0 && category_duplicate == -1 && category_string > 0 && category_bool > 0 &&
            category_int > 0 && category_float > 0 && invalid_category == -1 && insert_before > 0 &&
            inserted_index == 2 && target_index_after_insert == 3 && category_string_get > 0 &&
            std::strcmp(category_string_value, "nested") == 0 && category_bool_get > 0 && category_bool_value == 1 &&
            category_int_get > 0 && category_int_value == 17 && category_float_get > 0 && category_float_value == 4.5 &&
            category_inserted_removed > 0 && category_inserted_stale == -1 && category_removed > 0 &&
            category_child_stale == -1;
        property_categories_result = categories_ok ? 1 : -1;

        // Bind a public, notification-only wxEVT_PG_CHANGED callback and synthesize
        // the native event so the test is deterministic and does not need mouse input.
        const uint64_t changed_event_binding = state.host->properties->ui_property_grid_bind_event(
            property_grid, KUA_UI_PROPERTY_GRID_CHANGED, &on_native_property_grid_event, nullptr);
        const uint64_t changing_event_binding = state.host->properties->ui_property_grid_bind_changing_event(
            property_grid, &on_native_property_grid_changing_event, nullptr);
        const uint64_t invalid_event_binding = state.host->properties->ui_property_grid_bind_event(
            property_grid, UINT32_MAX, &on_native_property_grid_event, nullptr);
        property_grid_event_bind_valid = changed_event_binding != 0 ? 1 : 0;
        const int initial_event_calls = state.property_grid_event_calls;
        int32_t event_dispatch_ok = 0;
#if defined(KUA_SMOKE_WITH_WX)
        wxPropertyGrid* native_property_grid = find_native_property_grid(context_window(state.host, context));
        // KiCad's PROPERTIES_PANEL binds wxPropertyGrid notifications on the
        // grid's parent (wxPropertyGrid::m_eventObject), not on the grid child.
        wxWindow* native_property_grid_event_target =
            native_property_grid ? native_property_grid->GetParent() : nullptr;
        wxPGProperty* event_property = native_property_grid ? native_property_grid->GetProperty(string_name) : nullptr;
        property_grid_native_grid_found = native_property_grid ? 1 : 0;
        property_grid_event_target_found = native_property_grid_event_target ? 1 : 0;
        property_grid_event_property_found = event_property ? 1 : 0;

        wxPGProperty* read_only_property =
            native_property_grid ? native_property_grid->GetProperty(string_name) : nullptr;
        if (native_property_grid && read_only_property) {
            const int32_t make_read_only =
                state.host->properties->ui_property_grid_set_read_only(property_grid, string_name, 1);
            const bool read_only_flag_set = read_only_property->HasFlag(wxPG_PROP_READONLY);
            const int32_t make_editable =
                state.host->properties->ui_property_grid_set_read_only(property_grid, string_name, 0);
            const bool read_only_flag_cleared = !read_only_property->HasFlag(wxPG_PROP_READONLY);
            property_read_only_result =
                make_read_only == 1 && read_only_flag_set && make_editable == 1 && read_only_flag_cleared ? 1 : -1;
        } else {
            property_read_only_result = -1;
        }

        if (native_property_grid && native_property_grid_event_target && event_property && changed_event_binding) {
            // Mirror wxPropertyGrid::SendEvent() exactly: grid first, then target,
            // property snapshot, column/value, and native HandleWindowEvent delivery.
            wxPropertyGridEvent changed_event(wxEVT_PG_CHANGED, native_property_grid_event_target->GetId());
            changed_event.SetPropertyGrid(native_property_grid);
            changed_event.SetEventObject(native_property_grid_event_target);
            changed_event.SetProperty(event_property);
            changed_event.SetColumn(1);
            changed_event.SetPropertyValue(native_property_grid->GetPropertyValue(event_property));
            property_grid_event_process_result =
                native_property_grid_event_target->HandleWindowEvent(changed_event) ? 1 : 0;
            property_grid_event_callback_count_delta = state.property_grid_event_calls - initial_event_calls;
            property_grid_event_callback_grid_match = state.property_grid_event_grid == property_grid ? 1 : 0;
            property_grid_event_callback_kind_match =
                state.property_grid_event_kind == KUA_UI_PROPERTY_GRID_CHANGED ? 1 : 0;
            property_grid_event_callback_property_match =
                std::strcmp(state.property_grid_event_property, string_name) == 0 ? 1 : 0;
            event_dispatch_ok =
                property_grid_event_callback_count_delta == 1 && property_grid_event_callback_grid_match == 1 &&
                        property_grid_event_callback_kind_match == 1 && property_grid_event_callback_property_match == 1
                    ? 1
                    : 0;
        }
#endif
        const int32_t changed_event_unbound =
            changed_event_binding ? state.host->properties->ui_property_grid_unbind_event(changed_event_binding) : -1;
        property_grid_event_unbound = changed_event_unbound > 0 ? 1 : 0;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target && event_property && changed_event_unbound > 0) {
            wxPropertyGridEvent second_event(wxEVT_PG_CHANGED, native_property_grid_event_target->GetId());
            second_event.SetPropertyGrid(native_property_grid);
            second_event.SetEventObject(native_property_grid_event_target);
            second_event.SetProperty(event_property);
            second_event.SetColumn(1);
            second_event.SetPropertyValue(native_property_grid->GetPropertyValue(event_property));
            native_property_grid_event_target->HandleWindowEvent(second_event);
        }
#endif
        int32_t changing_dispatch_ok = 0;
        int32_t changing_unbound = -1;
        int32_t changing_callbacks_stopped = 0;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target && event_property && changing_event_binding) {
            const int initial_changing_calls = state.property_grid_changing_calls;
            state.property_grid_changing_decision = 0;
            wxPropertyGridEvent rejected_event(wxEVT_PG_CHANGING, native_property_grid_event_target->GetId());
            rejected_event.SetPropertyGrid(native_property_grid);
            rejected_event.SetEventObject(native_property_grid_event_target);
            rejected_event.SetProperty(event_property);
            rejected_event.SetColumn(1);
            rejected_event.SetPropertyValue(wxVariant(wxString::FromUTF8("rejected")));
            rejected_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(rejected_event);

            state.property_grid_changing_decision = 1;
            wxPropertyGridEvent accepted_event(wxEVT_PG_CHANGING, native_property_grid_event_target->GetId());
            accepted_event.SetPropertyGrid(native_property_grid);
            accepted_event.SetEventObject(native_property_grid_event_target);
            accepted_event.SetProperty(event_property);
            accepted_event.SetColumn(1);
            accepted_event.SetPropertyValue(wxVariant(wxString::FromUTF8("accepted")));
            accepted_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(accepted_event);

            changing_dispatch_ok = rejected_event.WasVetoed() && !accepted_event.WasVetoed() &&
                                           state.property_grid_changing_calls == initial_changing_calls + 2 &&
                                           state.property_grid_changing_grid == property_grid &&
                                           std::strcmp(state.property_grid_changing_property, string_name) == 0 &&
                                           std::strcmp(state.property_grid_changing_value, "accepted") == 0
                                       ? 1
                                       : 0;
        }
#endif
        changing_unbound =
            changing_event_binding ? state.host->properties->ui_property_grid_unbind_event(changing_event_binding) : -1;
#if defined(KUA_SMOKE_WITH_WX)
        if (native_property_grid && native_property_grid_event_target && event_property && changing_unbound > 0) {
            const int calls_before_stale_event = state.property_grid_changing_calls;
            wxPropertyGridEvent stale_event(wxEVT_PG_CHANGING, native_property_grid_event_target->GetId());
            stale_event.SetPropertyGrid(native_property_grid);
            stale_event.SetEventObject(native_property_grid_event_target);
            stale_event.SetProperty(event_property);
            stale_event.SetColumn(1);
            stale_event.SetPropertyValue(wxVariant(wxString::FromUTF8("stale")));
            stale_event.SetCanVeto(true);
            native_property_grid_event_target->HandleWindowEvent(stale_event);
            changing_callbacks_stopped = state.property_grid_changing_calls == calls_before_stale_event ? 1 : 0;
        }
#endif
        property_grid_changing_result =
            changing_dispatch_ok == 1 && changing_unbound > 0 && changing_callbacks_stopped == 1 ? 1 : -1;

        const int callbacks_stopped = state.property_grid_event_calls == initial_event_calls + 1 ? 1 : 0;
        property_grid_event_callbacks_stopped = callbacks_stopped;
        // Keep a second binding alive and observe the native Properties panel.
        // The proxy must revoke that binding before invoking the panel DESTROYING callback.
        const uint64_t properties_panel_observer =
            state.host->windows->ui_window_observe(properties_panel, &on_native_window_event, nullptr);
        state.property_grid_event_owner_cleanup_panel = properties_panel;
        state.property_grid_event_owner_cleanup_binding = state.host->properties->ui_property_grid_bind_event(
            property_grid, KUA_UI_PROPERTY_GRID_SELECTED, &on_native_property_grid_event, nullptr);
        property_grid_panel_observer = properties_panel_observer != 0 ? 1 : 0;
        property_grid_owner_binding = state.property_grid_event_owner_cleanup_binding != 0 ? 1 : 0;
        property_grid_events_result = event_dispatch_ok == 1 && changed_event_unbound > 0 &&
                                              invalid_event_binding == 0 && callbacks_stopped == 1 &&
                                              property_grid_changing_result == 1 && properties_panel_observer != 0 &&
                                              state.property_grid_event_owner_cleanup_binding != 0
                                          ? 1
                                          : -1;

        const int32_t remove_string = state.host->properties->ui_property_grid_delete(property_grid, string_name);
        const int32_t remove_bool = state.host->properties->ui_property_grid_delete(property_grid, bool_name);
        const int32_t remove_int = state.host->properties->ui_property_grid_delete(property_grid, int_name);
        const int32_t remove_float = state.host->properties->ui_property_grid_delete(property_grid, float_name);
        property_result = property_typed_result > 0 && property_attributes_result > 0 &&
                                  property_categories_result > 0 && property_read_only_result > 0 &&
                                  property_grid_events_result > 0 && remove_string > 0 && remove_bool > 0 &&
                                  remove_int > 0 && remove_float > 0
                              ? 1
                              : -1;
    }

    result.property_grid = property_grid;
    result.property_result = property_result;
    result.property_typed_result = property_typed_result;
    result.property_attributes_result = property_attributes_result;
    result.property_categories_result = property_categories_result;
    result.property_grid_events_result = property_grid_events_result;
    result.property_grid_changing_result = property_grid_changing_result;
    result.property_grid_event_bind_valid = property_grid_event_bind_valid;
    result.property_grid_native_grid_found = property_grid_native_grid_found;
    result.property_grid_event_target_found = property_grid_event_target_found;
    result.property_grid_event_property_found = property_grid_event_property_found;
    result.property_grid_event_process_result = property_grid_event_process_result;
    result.property_grid_event_callback_count_delta = property_grid_event_callback_count_delta;
    result.property_grid_event_callback_grid_match = property_grid_event_callback_grid_match;
    result.property_grid_event_callback_kind_match = property_grid_event_callback_kind_match;
    result.property_grid_event_callback_property_match = property_grid_event_callback_property_match;
    result.property_grid_event_unbound = property_grid_event_unbound;
    result.property_grid_event_callbacks_stopped = property_grid_event_callbacks_stopped;
    result.property_grid_panel_observer = property_grid_panel_observer;
    result.property_grid_owner_binding = property_grid_owner_binding;
    return result;
}

} // namespace kua::smoke

#include "real_smoke_test_support.h"

#include <cstdio>
#include <chrono>
#include <cstring>
#include <cstdlib>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/utils.h>
#endif

namespace kua::smoke
{

#if defined(KUA_SMOKE_WITH_WX)
bool selection_contains(const SELECTION& selection, const EDA_ITEM* item)
{
    if (!item)
        return false;

    for (const EDA_ITEM* selected_item : selection.Items()) {
        if (selected_item == item)
            return true;
    }

    return false;
}

bool wait_for_selection_observer_counts(const SelectionObserverStats& primary, const SelectionObserverStats& secondary,
                                        int expected_primary_changes, int expected_secondary_changes,
                                        int32_t expected_primary_count, int32_t expected_secondary_count)
{
    if (!wxTheApp)
        return false;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);

    while (std::chrono::steady_clock::now() < deadline) {
        wxTheApp->Yield(true);

        if (primary.changed >= expected_primary_changes && secondary.changed >= expected_secondary_changes &&
            primary.last_selection_count == expected_primary_count &&
            secondary.last_selection_count == expected_secondary_count)
            return true;

        wxMilliSleep(5);
    }

    return false;
}

void pump_selection_events_for(int milliseconds)
{
    if (!wxTheApp)
        return;

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);

    while (std::chrono::steady_clock::now() < deadline) {
        wxTheApp->Yield(true);
        wxMilliSleep(5);
    }
}
#endif

SmokeRuntime& runtime()
{
    static SmokeRuntime value;
    return value;
}

void record(const char* event, uint32_t editor_kind, const char* details)
{
    const char* path = std::getenv("KUA_SMOKE_LOG");
    if (!path || !*path)
        return;

    if (FILE* file = std::fopen(path, "a")) {
        std::fprintf(file, "%s|editor=%u|%s\n", event, editor_kind, details);
        std::fflush(file);
        std::fclose(file);
    }
}

void on_native_property_grid_event(uint64_t grid, uint32_t event_kind, const char* property_name, void*)
{
    auto& state = runtime();
    ++state.property_grid_event_calls;
    state.property_grid_event_grid = grid;
    state.property_grid_event_kind = event_kind;
    std::snprintf(state.property_grid_event_property, sizeof(state.property_grid_event_property), "%s",
                  property_name ? property_name : "");
}

int32_t on_native_property_grid_changing_event(uint64_t grid, const char* property_name, const char* proposed_value,
                                               void*)
{
    auto& state = runtime();
    ++state.property_grid_changing_calls;
    state.property_grid_changing_grid = grid;
    std::snprintf(state.property_grid_changing_property, sizeof(state.property_grid_changing_property), "%s",
                  property_name ? property_name : "");
    std::snprintf(state.property_grid_changing_value, sizeof(state.property_grid_changing_value), "%s",
                  proposed_value ? proposed_value : "");
    return state.property_grid_changing_decision;
}

void on_native_window_event(uint64_t window, uint32_t event_kind, void*)
{
    auto& state = runtime();
    if (!window)
        return;
    if (event_kind == KUA_UI_WINDOW_SHOWN)
        ++state.window_shown_events;
    else if (event_kind == KUA_UI_WINDOW_HIDDEN)
        ++state.window_hidden_events;
    else if (event_kind == KUA_UI_WINDOW_DESTROYING) {
        ++state.window_destroying_events;
        state.last_destroy_event_handle = window;
        char class_name[64]{};
        if (state.host && state.host->windows->ui_window_get_class_name &&
            state.host->windows->ui_window_get_class_name(window, class_name, sizeof(class_name)) > 0)
            ++state.destroy_event_handle_valid;

        if (state.expect_aui_manager_destroy && state.managed_aui_manager_handle && state.host &&
            state.host->docking->ui_aui_update) {
            // DESTROYING handles are callback-scoped tokens, not the earlier handle token.
            state.aui_manager_destroy_callback_result =
                state.host->docking->ui_aui_update(state.managed_aui_manager_handle) == -1 ? 1 : -1;
            state.expect_aui_manager_destroy = false;
        }

        // PropertyGrid bindings are revoked before DESTROYING reaches the owner observer.
        if (window == state.property_grid_event_owner_cleanup_panel &&
            state.property_grid_event_owner_cleanup_binding && state.host &&
            state.host->properties->ui_property_grid_unbind_event) {
            state.property_grid_event_owner_cleanup_result =
                state.host->properties->ui_property_grid_unbind_event(state.property_grid_event_owner_cleanup_binding);
        }
    }
}

void on_native_symbol_editor_window_event(uint64_t window, uint32_t event_kind, void*)
{
    auto& state = runtime();
    if (event_kind != KUA_UI_WINDOW_DESTROYING || !window || window != state.symbol_editor_root_handle)
        return;

    ++state.symbol_editor_destroying_events;
#if defined(KUA_SMOKE_WITH_WX)
    const uint64_t root = state.symbol_editor_root_handle;
    const uint64_t observer = state.symbol_editor_window_observer;
    if (wxTheApp) {
        // Check the old root and observer tokens after wxEVT_DESTROY has unwound,
        // when the proxy has invalidated the root and removed its frame observers.
        wxTheApp->CallAfter([root, observer]() {
            auto& current = runtime();
            char class_name[64]{};
            current.symbol_editor_root_stale =
                current.host && current.host->windows->ui_window_get_class_name
                    ? current.host->windows->ui_window_get_class_name(root, class_name, sizeof(class_name))
                    : -2;
            current.symbol_editor_observer_stale = current.host && current.host->windows->ui_window_unobserve
                                                       ? current.host->windows->ui_window_unobserve(observer)
                                                       : -2;

            char details[160]{};
            std::snprintf(details, sizeof(details), "destroy_events=%d|root_stale=%d|observer_stale=%d",
                          current.symbol_editor_destroying_events, current.symbol_editor_root_stale,
                          current.symbol_editor_observer_stale);
            record(current.symbol_editor_root_stale == -1 && current.symbol_editor_observer_stale == -1
                       ? "symbol-editor-destroyed"
                       : "symbol-editor-destroy-failed",
                   KUA_EDITOR_SYMBOL_EDITOR, details);
        });
    }
#endif
}

void on_native_selection_event(uint64_t editor_frame, uint32_t event_kind, int32_t selection_count, void* user_data)
{
    if (!user_data)
        return;

    auto& stats = *static_cast<SelectionObserverStats*>(user_data);
    stats.last_editor_frame = editor_frame;
    stats.last_selection_count = selection_count;

    if (event_kind == KUA_UI_SELECTION_CHANGED)
        ++stats.changed;

    // Exercise removal from inside the proxy's snapshot-based dispatch loop.
    if (stats.reentrant_unobserve_token && event_kind == KUA_UI_SELECTION_CHANGED) {
        const uint64_t token = stats.reentrant_unobserve_token;
        stats.reentrant_unobserve_token = 0;
        const auto& state = runtime();
        stats.reentrant_unobserve_result = state.host && state.host->editor->ui_selection_unobserve
                                               ? state.host->editor->ui_selection_unobserve(token)
                                               : -1;
    }
}

void on_menu_command(void* user_data)
{
    if (user_data)
        ++*static_cast<int*>(user_data);
    const auto& state = runtime();
    record("menu-command", state.host ? state.host->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN));
}

} // namespace kua::smoke

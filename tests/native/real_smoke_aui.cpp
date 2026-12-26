#include "real_smoke_test_support.h"
#include <cstddef>

namespace kua::smoke
{
namespace
{

#if defined(KUA_SMOKE_WITH_WX)
class KuaSmokeManagedAuiPanel final : public wxPanel
{
  public:
    explicit KuaSmokeManagedAuiPanel(wxWindow* parent) : wxPanel(parent, wxID_ANY), manager_(this) {}

  private:
    // Mirrors the common ownership pattern where a child window owns its manager.
    wxAuiManager manager_;
};
#endif

} // namespace

AuiSmokeResult run_aui_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t frame_window,
                             const WindowSmokeResult& windows)
{
    const uint64_t panel = windows.panel;
    const uint64_t window_observer = windows.window_observer;
    AuiSmokeResult result{};
    const uint64_t manager = frame_window ? state.host->docking->ui_aui_get_manager(frame_window) : 0;
    KUA_AuiPaneOptions pane{};

    pane.name = "KUA_UiBindingSmoke";
    pane.caption = "KUA UI binding smoke";
    pane.direction = KUA_AUI_RIGHT;
    pane.layer = 1;
    pane.best_width = 260;
    pane.best_height = 220;
    pane.min_width = 160;
    pane.min_height = 120;
    pane.flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_CAPTION_VISIBLE | KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE |
                 KUA_AUI_RESIZABLE | KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE;
    const int32_t pane_added = manager && panel ? state.host->docking->ui_aui_add_pane(manager, panel, &pane) : -1;
    const int32_t aui_updated = pane_added > 0 ? state.host->docking->ui_aui_update(manager) : -1;

    const int32_t pane_count = manager ? state.host->docking->ui_aui_get_pane_count(manager) : -1;
    int32_t enumerated_panes = 0;
    int32_t enumerated_pane_states = 0;
    int32_t enumerated_panel_found = 0;
    for (int32_t index = 0; pane_count > 0 && index < pane_count; ++index) {
        const uint64_t enumerated_window =
            state.host->docking->ui_aui_get_pane_window(manager, static_cast<uint32_t>(index));
        if (!enumerated_window)
            continue;

        ++enumerated_panes;
        if (enumerated_window == panel)
            enumerated_panel_found = 1;

        KUA_AuiPaneState enumerated_state{};

        if (state.host->docking->ui_aui_get_pane_state(manager, enumerated_window, &enumerated_state) > 0 &&
            enumerated_state.is_ok == 1)
            ++enumerated_pane_states;
    }
    const uint64_t pane_at_end =
        manager && pane_count >= 0
            ? state.host->docking->ui_aui_get_pane_window(manager, static_cast<uint32_t>(pane_count))
            : 1;
    const int32_t invalid_manager_pane_count = state.host->docking->ui_aui_get_pane_count(0);
    const uint64_t invalid_manager_pane_window = state.host->docking->ui_aui_get_pane_window(0, 0);
    const int aui_enumeration_ok = pane_count >= 1 && enumerated_panes == pane_count &&
                                   enumerated_pane_states == pane_count && enumerated_panel_found == 1 &&
                                   pane_at_end == 0 && invalid_manager_pane_count == -1 &&
                                   invalid_manager_pane_window == 0;

    // Floating panes are reparented by wxAuiManager into wxAuiFloatingFrame.
    // Enumeration and state lookup must remain valid even though the pane is
    // no longer a descendant of the manager's managed editor frame.
    const uint64_t floating_panel =
        frame_window ? state.host->windows->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1,
                                                             "KUA floating pane enumeration smoke", 0)
                     : 0;
    KUA_AuiPaneOptions floating_options{};

    floating_options.name = "KUA_UiBindingFloatingSmoke";
    floating_options.caption = "KUA floating pane smoke";
    floating_options.direction = KUA_AUI_FLOATING;
    floating_options.layer = 2;
    floating_options.best_width = 180;
    floating_options.best_height = 140;
    floating_options.min_width = 120;
    floating_options.min_height = 90;
    floating_options.flags = KUA_AUI_CLOSE_BUTTON | KUA_AUI_CAPTION_VISIBLE | KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE |
                             KUA_AUI_RESIZABLE | KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE;
    const int32_t floating_added =
        manager && floating_panel ? state.host->docking->ui_aui_add_pane(manager, floating_panel, &floating_options)
                                  : -1;
    const int32_t floating_updated = floating_added > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    const int32_t floating_count = floating_updated > 0 ? state.host->docking->ui_aui_get_pane_count(manager) : -1;
    int32_t floating_enumerated = 0;
    int32_t floating_window_found = 0;
    int32_t floating_state_ok = 0;
    for (int32_t index = 0; index < floating_count; ++index) {
        const uint64_t enumerated_window =
            state.host->docking->ui_aui_get_pane_window(manager, static_cast<uint32_t>(index));
        if (!enumerated_window)
            continue;
        ++floating_enumerated;
        if (enumerated_window == floating_panel) {
            floating_window_found = 1;
            KUA_AuiPaneState floating_state{};

            floating_state_ok =
                state.host->docking->ui_aui_get_pane_state(manager, enumerated_window, &floating_state) > 0 &&
                        floating_state.is_ok == 1 && floating_state.is_floating == 1 &&
                        floating_state.direction == KUA_AUI_FLOATING
                    ? 1
                    : 0;
        }
    }
    const int32_t floating_detached =
        floating_added > 0 ? state.host->docking->ui_aui_detach_pane(manager, floating_panel) : -1;
    const int32_t floating_detach_update = floating_detached > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    const int32_t floating_destroyed = floating_panel ? state.host->windows->ui_window_destroy(floating_panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (floating_destroyed > 0)
        wxYieldIfNeeded();
#endif
    char floating_panel_class[64]{};
    const int32_t floating_panel_stale =
        floating_panel ? state.host->windows->ui_window_get_class_name(floating_panel, floating_panel_class,
                                                                       sizeof(floating_panel_class))
                       : -1;
    const int aui_floating_ok = floating_added > 0 && floating_updated > 0 && floating_count == pane_count + 1 &&
                                floating_enumerated == floating_count && floating_window_found == 1 &&
                                floating_state_ok == 1 && floating_detached > 0 && floating_detach_update > 0 &&
                                floating_destroyed > 0 && floating_panel_stale == -1;

    KUA_AuiPaneState pane_state{};

    const int32_t pane_state_read =
        pane_added > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &pane_state) : -1;

    const int32_t pane_redock_set =
        pane_state_read > 0
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_BOTTOM, 2, 3, 0)
            : -1;
    const int32_t pane_redock_update = pane_redock_set > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState redocked_pane_state{};

    const int32_t redocked_pane_state_read =
        pane_redock_update > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &redocked_pane_state) : -1;
    const bool pane_redock_ok = redocked_pane_state_read > 0 && redocked_pane_state.is_ok == 1 &&
                                redocked_pane_state.direction == KUA_AUI_BOTTOM && redocked_pane_state.layer == 2 &&
                                redocked_pane_state.row == 3 && redocked_pane_state.position == 0;

    char pane_redock_diagnostics[320]{};
    std::snprintf(
        pane_redock_diagnostics, sizeof(pane_redock_diagnostics),
        "initial_read=%d|set=%d|update=%d|state_read=%d|actual_ok=%d|direction=%d|layer=%d|row=%d|position=%d",
        pane_state_read, pane_redock_set, pane_redock_update, redocked_pane_state_read, redocked_pane_state.is_ok,
        redocked_pane_state.direction, redocked_pane_state.layer, redocked_pane_state.row,
        redocked_pane_state.position);
    record("aui-pane-redock-diagnostics", context->editor_kind, pane_redock_diagnostics);

    const bool pane_redock_invalid_calls_ok =
        pane_redock_ok && state.host->docking->ui_aui_pane_set_dock_location(manager, panel, 99u, 2, 3, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_BOTTOM, -1, 3, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_BOTTOM, 2, -1, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_BOTTOM, 2, 3, -1) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_CENTER, 1, 0, 0) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(0, panel, KUA_AUI_RIGHT, 1, 0, 0) == -1 &&
        state.host->docking->ui_aui_pane_set_dock_location(manager, 0, KUA_AUI_RIGHT, 1, 0, 0) == -1;
    KUA_AuiPaneState after_invalid_redock_state{};

    const int32_t after_invalid_redock_read =
        pane_redock_invalid_calls_ok
            ? state.host->docking->ui_aui_get_pane_state(manager, panel, &after_invalid_redock_state)
            : -1;
    const bool pane_redock_invalids_ok = pane_redock_invalid_calls_ok && after_invalid_redock_read > 0 &&
                                         after_invalid_redock_state.direction == KUA_AUI_BOTTOM &&
                                         after_invalid_redock_state.layer == 2 && after_invalid_redock_state.row == 3 &&
                                         after_invalid_redock_state.position == 0;

    const int32_t pane_redock_restore =
        pane_redock_invalids_ok
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_RIGHT, 1, 0, 0)
            : -1;
    const int32_t pane_redock_restore_update =
        pane_redock_restore > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState restored_pane_state{};

    const int32_t restored_pane_state_read =
        pane_redock_restore_update > 0
            ? state.host->docking->ui_aui_get_pane_state(manager, panel, &restored_pane_state)
            : -1;
    const bool pane_redock_restored_ok =
        restored_pane_state_read > 0 && restored_pane_state.direction == KUA_AUI_RIGHT &&
        restored_pane_state.layer == 1 && restored_pane_state.row == 0 && restored_pane_state.position == 0;

    const int32_t pane_center_set =
        pane_redock_restored_ok
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_CENTER, 0, 0, 0)
            : -1;
    const int32_t pane_center_update = pane_center_set > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState centered_pane_state{};

    const int32_t centered_pane_state_read =
        pane_center_update > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &centered_pane_state) : -1;
    char pane_center_diagnostics[512]{};
    std::snprintf(pane_center_diagnostics, sizeof(pane_center_diagnostics),
                  "set=%d|update=%d|read=%d|ok=%d|direction=%d|layer=%d|row=%d|position=%d|docked=%d|floating=%d|"
                  "movable=%d|resizable=%d|floatable=%d|dockable=%d",
                  pane_center_set, pane_center_update, centered_pane_state_read, centered_pane_state.is_ok,
                  centered_pane_state.direction, centered_pane_state.layer, centered_pane_state.row,
                  centered_pane_state.position, centered_pane_state.is_docked, centered_pane_state.is_floating,
                  centered_pane_state.is_movable, centered_pane_state.is_resizable, centered_pane_state.is_floatable,
                  centered_pane_state.is_dockable);
    record("aui-pane-center-diagnostics", context->editor_kind, pane_center_diagnostics);
    const bool pane_redock_center_ok =
        centered_pane_state_read > 0 && centered_pane_state.direction == KUA_AUI_CENTER &&
        centered_pane_state.layer == 0 && centered_pane_state.row == 0 && centered_pane_state.position >= 0 &&
        centered_pane_state.is_docked == 1 && centered_pane_state.is_floating == 0 &&
        centered_pane_state.is_movable == 1 && centered_pane_state.is_resizable == 1 &&
        centered_pane_state.is_floatable == 1 && centered_pane_state.is_dockable == 1;

    char pane_redock_center_diagnostics[320]{};
    std::snprintf(pane_redock_center_diagnostics, sizeof(pane_redock_center_diagnostics),
                  "set=%d|update=%d|read=%d|is_ok=%d|direction=%d|layer=%d|row=%d|position=%d|"
                  "docked=%d|floating=%d|movable=%d|resizable=%d|floatable=%d|dockable=%d",
                  pane_center_set, pane_center_update, centered_pane_state_read, centered_pane_state.is_ok,
                  centered_pane_state.direction, centered_pane_state.layer, centered_pane_state.row,
                  centered_pane_state.position, centered_pane_state.is_docked, centered_pane_state.is_floating,
                  centered_pane_state.is_movable, centered_pane_state.is_resizable, centered_pane_state.is_floatable,
                  centered_pane_state.is_dockable);
    record("aui-pane-redock-center-diagnostics", context->editor_kind, pane_redock_center_diagnostics);

    const int32_t pane_center_restore =
        pane_center_update > 0
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_RIGHT, 1, 0, 0)
            : -1;
    const int32_t pane_center_restore_update =
        pane_center_restore > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    const int32_t pane_float_set =
        pane_center_restore_update > 0
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_FLOATING, 1, 0, 0)
            : -1;
    const int32_t pane_float_update = pane_float_set > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState floating_pane_state{};

    const int32_t floating_pane_state_read =
        pane_float_update > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &floating_pane_state) : -1;
    char pane_float_diagnostics[512]{};
    std::snprintf(pane_float_diagnostics, sizeof(pane_float_diagnostics),
                  "set=%d|update=%d|read=%d|ok=%d|direction=%d|layer=%d|row=%d|position=%d|docked=%d|floating=%d|"
                  "movable=%d|resizable=%d|floatable=%d|dockable=%d",
                  pane_float_set, pane_float_update, floating_pane_state_read, floating_pane_state.is_ok,
                  floating_pane_state.direction, floating_pane_state.layer, floating_pane_state.row,
                  floating_pane_state.position, floating_pane_state.is_docked, floating_pane_state.is_floating,
                  floating_pane_state.is_movable, floating_pane_state.is_resizable, floating_pane_state.is_floatable,
                  floating_pane_state.is_dockable);
    record("aui-pane-float-diagnostics", context->editor_kind, pane_float_diagnostics);
    const bool pane_redock_float_ok = floating_pane_state_read > 0 && floating_pane_state.is_floating == 1 &&
                                      floating_pane_state.is_docked == 0 &&
                                      floating_pane_state.direction == KUA_AUI_FLOATING &&
                                      floating_pane_state.is_movable == 1 && floating_pane_state.is_resizable == 1 &&
                                      floating_pane_state.is_floatable == 1 && floating_pane_state.is_dockable == 1;

    char pane_redock_float_diagnostics[320]{};
    std::snprintf(pane_redock_float_diagnostics, sizeof(pane_redock_float_diagnostics),
                  "set=%d|update=%d|read=%d|is_ok=%d|direction=%d|layer=%d|row=%d|position=%d|"
                  "docked=%d|floating=%d|movable=%d|resizable=%d|floatable=%d|dockable=%d",
                  pane_float_set, pane_float_update, floating_pane_state_read, floating_pane_state.is_ok,
                  floating_pane_state.direction, floating_pane_state.layer, floating_pane_state.row,
                  floating_pane_state.position, floating_pane_state.is_docked, floating_pane_state.is_floating,
                  floating_pane_state.is_movable, floating_pane_state.is_resizable, floating_pane_state.is_floatable,
                  floating_pane_state.is_dockable);
    record("aui-pane-redock-float-diagnostics", context->editor_kind, pane_redock_float_diagnostics);

    const int32_t pane_float_restore =
        pane_float_update > 0
            ? state.host->docking->ui_aui_pane_set_dock_location(manager, panel, KUA_AUI_RIGHT, 1, 0, 0)
            : -1;
    const int32_t pane_float_restore_update = pane_float_restore > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState float_restored_pane_state{};

    const int32_t float_restored_pane_state_read =
        pane_float_restore_update > 0
            ? state.host->docking->ui_aui_get_pane_state(manager, panel, &float_restored_pane_state)
            : -1;
    char pane_float_restore_diagnostics[512]{};
    std::snprintf(pane_float_restore_diagnostics, sizeof(pane_float_restore_diagnostics),
                  "set=%d|update=%d|read=%d|ok=%d|direction=%d|layer=%d|row=%d|position=%d|docked=%d|floating=%d|"
                  "movable=%d|resizable=%d|floatable=%d|dockable=%d",
                  pane_float_restore, pane_float_restore_update, float_restored_pane_state_read,
                  float_restored_pane_state.is_ok, float_restored_pane_state.direction, float_restored_pane_state.layer,
                  float_restored_pane_state.row, float_restored_pane_state.position,
                  float_restored_pane_state.is_docked, float_restored_pane_state.is_floating,
                  float_restored_pane_state.is_movable, float_restored_pane_state.is_resizable,
                  float_restored_pane_state.is_floatable, float_restored_pane_state.is_dockable);
    record("aui-pane-float-restore-diagnostics", context->editor_kind, pane_float_restore_diagnostics);
    const bool pane_redock_float_restored_ok =
        float_restored_pane_state_read > 0 && float_restored_pane_state.is_floating == 0 &&
        float_restored_pane_state.is_docked == 1 && float_restored_pane_state.direction == KUA_AUI_RIGHT &&
        float_restored_pane_state.is_movable == 1 && float_restored_pane_state.is_resizable == 1 &&
        float_restored_pane_state.is_floatable == 1 && float_restored_pane_state.is_dockable == 1;

    const int32_t pane_hidden = pane_added > 0 ? state.host->docking->ui_aui_pane_show(manager, panel, 0) : -1;
    const int32_t pane_hide_update = pane_hidden > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState hidden_pane_state{};

    const int32_t hidden_pane_state_read =
        pane_hidden > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &hidden_pane_state) : -1;
    const int32_t pane_shown = pane_hidden > 0 ? state.host->docking->ui_aui_pane_show(manager, panel, 1) : -1;
    const int32_t pane_show_update = pane_shown > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState shown_pane_state{};

    const int32_t shown_pane_state_read =
        pane_shown > 0 ? state.host->docking->ui_aui_get_pane_state(manager, panel, &shown_pane_state) : -1;

    const int32_t perspective_size = manager ? state.host->docking->ui_aui_save_perspective(manager, nullptr, 0) : -1;
    char saved_perspective[8192];
    std::memset(saved_perspective, 'X', sizeof(saved_perspective));
    const int32_t perspective_written =
        perspective_size > 0 && perspective_size < static_cast<int32_t>(sizeof(saved_perspective))
            ? state.host->docking->ui_aui_save_perspective(manager, saved_perspective, sizeof(saved_perspective))
            : -1;
    const int32_t perspective_nul_terminated =
        perspective_written == perspective_size && perspective_written >= 0 &&
                perspective_written < static_cast<int32_t>(sizeof(saved_perspective)) &&
                saved_perspective[perspective_written] == '\0'
            ? 1
            : 0;
    const int32_t perspective_loaded = perspective_nul_terminated > 0
                                           ? state.host->docking->ui_aui_load_perspective(manager, saved_perspective, 1)
                                           : -1;

    const uint64_t insert_panel =
        frame_window
            ? state.host->windows->ui_window_create(frame_window, KUA_UI_WINDOW_PANEL, -1, "KUA AUI insert smoke", 0)
            : 0;
    // InsertPane must support both adding a window not already managed and
    // repositioning a pane already managed by this wxAuiManager.
    const int32_t pane_inserted =
        manager && insert_panel
            ? state.host->docking->ui_aui_insert_pane(manager, insert_panel, panel, KUA_AUI_INSERT_PANE)
            : -1;
    const int32_t insert_update = pane_inserted > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState inserted_pane_state{};

    const int32_t inserted_pane_state_read =
        pane_inserted > 0 ? state.host->docking->ui_aui_get_pane_state(manager, insert_panel, &inserted_pane_state)
                          : -1;
    const int32_t pane_repositioned =
        pane_inserted > 0 ? state.host->docking->ui_aui_insert_pane(manager, insert_panel, panel, KUA_AUI_INSERT_ROW)
                          : -1;
    const int32_t reposition_update = pane_repositioned > 0 ? state.host->docking->ui_aui_update(manager) : -1;

    const char* configured_pane_caption = "KUA AUI configured caption";
    const int32_t caption_set =
        pane_repositioned > 0
            ? state.host->docking->ui_aui_pane_set_caption(manager, insert_panel, configured_pane_caption)
            : -1;
    const int32_t caption_required =
        caption_set > 0 ? state.host->docking->ui_aui_pane_get_caption(manager, insert_panel, nullptr, 0) : -1;
    char configured_caption[128]{};
    const int32_t caption_written =
        caption_required >= 0 ? state.host->docking->ui_aui_pane_get_caption(manager, insert_panel, configured_caption,
                                                                             sizeof(configured_caption))
                              : -1;
    const bool pane_caption_ok =
        caption_set > 0 && caption_required == static_cast<int32_t>(std::strlen(configured_pane_caption)) &&
        caption_written == caption_required && std::strcmp(configured_caption, configured_pane_caption) == 0;

    const int32_t pane_sizes_set =
        pane_repositioned > 0
            ? state.host->docking->ui_aui_pane_set_sizes(manager, insert_panel, 230, 180, 110, 90, 510, 420)
            : -1;
    const int32_t pane_floating_geometry_set =
        pane_repositioned > 0
            ? state.host->docking->ui_aui_pane_set_floating_geometry(manager, insert_panel, 35, 45, 700, 500)
            : -1;
    const uint32_t pane_config_flag_mask = KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_MINIMIZE_BUTTON | KUA_AUI_GRIPPER |
                                           KUA_AUI_GRIPPER_TOP | KUA_AUI_DESTROY_ON_CLOSE | KUA_AUI_DOCK_FIXED |
                                           KUA_AUI_TOP_DOCKABLE | KUA_AUI_BOTTOM_DOCKABLE | KUA_AUI_LEFT_DOCKABLE |
                                           KUA_AUI_RIGHT_DOCKABLE;
    const uint32_t pane_config_flags = KUA_AUI_MAXIMIZE_BUTTON | KUA_AUI_GRIPPER | KUA_AUI_DESTROY_ON_CLOSE |
                                       KUA_AUI_DOCK_FIXED | KUA_AUI_TOP_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;
    const int32_t pane_flags_set =
        pane_repositioned > 0 ? state.host->docking->ui_aui_pane_set_flags(manager, insert_panel, pane_config_flag_mask,
                                                                           pane_config_flags)
                              : -1;
    const int32_t pane_config_update = pane_flags_set > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails pane_details{};

    const int32_t pane_details_read =
        pane_config_update > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &pane_details)
                               : -1;
    const bool pane_details_ok =
        pane_details_read > 0 && pane_details.best_width == 230 && pane_details.best_height == 180 &&
        pane_details.min_width == 110 && pane_details.min_height == 90 && pane_details.max_width == 510 &&
        pane_details.max_height == 420 && pane_details.floating_x == 35 && pane_details.floating_y == 45 &&
        pane_details.floating_width == 700 && pane_details.floating_height == 500 && pane_details.is_maximized == 0 &&
        pane_details.maximize_button == 1 && pane_details.minimize_button == 0 && pane_details.has_gripper == 1 &&
        pane_details.gripper_top == 0 && pane_details.destroy_on_close == 1 && pane_details.dock_fixed == 1 &&
        pane_details.top_dockable == 1 && pane_details.bottom_dockable == 0 && pane_details.left_dockable == 0 &&
        pane_details.right_dockable == 1;

    // Older extensions may provide only the original pane-details prefix.
    // The getter must accept that size and leave appended fields untouched.
    KUA_AuiPaneDetails fixed_v1_details{};
    const int32_t fixed_v1_details_read =
        state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &fixed_v1_details);
    const bool fixed_v1_details_ok = fixed_v1_details_read > 0 &&
                                     (fixed_v1_details.is_toolbar == 0 || fixed_v1_details.is_toolbar == 1) &&
                                     (fixed_v1_details.has_icon == 0 || fixed_v1_details.has_icon == 1);

    const bool pane_config_ok = pane_caption_ok && pane_sizes_set > 0 && pane_floating_geometry_set > 0 &&
                                pane_flags_set > 0 && pane_config_update > 0 && pane_details_ok && pane_redock_ok &&
                                pane_redock_restored_ok && pane_redock_center_ok && pane_redock_float_ok &&
                                pane_redock_float_restored_ok;

    // Save and restore native pane state without replacing the editor-owned window.
    const int32_t pane_info_required =
        pane_config_ok ? state.host->docking->ui_aui_save_pane_info(manager, insert_panel, nullptr, 0) : -1;
    char saved_pane_info[4096]{};
    const int32_t pane_info_written =
        pane_info_required > 0 && pane_info_required < static_cast<int32_t>(sizeof(saved_pane_info))
            ? state.host->docking->ui_aui_save_pane_info(manager, insert_panel, saved_pane_info,
                                                         sizeof(saved_pane_info))
            : -1;
    const bool pane_info_saved = pane_info_written == pane_info_required && pane_info_written > 0 &&
                                 pane_info_written < static_cast<int32_t>(sizeof(saved_pane_info)) &&
                                 std::strlen(saved_pane_info) == static_cast<size_t>(pane_info_written);
    const int32_t pane_caption_overwritten =
        pane_info_saved
            ? state.host->docking->ui_aui_pane_set_caption(manager, insert_panel, "KUA temporary pane caption")
            : -1;
    const int32_t pane_caption_overwrite_update =
        pane_caption_overwritten > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    const int32_t pane_info_loaded =
        pane_caption_overwrite_update > 0
            ? state.host->docking->ui_aui_load_pane_info(manager, insert_panel, saved_pane_info)
            : -1;
    char restored_pane_caption[128]{};
    const int32_t restored_pane_caption_read =
        pane_info_loaded > 0 ? state.host->docking->ui_aui_pane_get_caption(
                                   manager, insert_panel, restored_pane_caption, sizeof(restored_pane_caption))
                             : -1;
    KUA_AuiPaneDetails restored_pane_details{};

    const int32_t restored_pane_details_read =
        pane_info_loaded > 0
            ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &restored_pane_details)
            : -1;
    const bool pane_serialization_ok =
        pane_info_saved && pane_caption_overwritten > 0 && pane_caption_overwrite_update > 0 && pane_info_loaded > 0 &&
        restored_pane_caption_read == static_cast<int32_t>(std::strlen(configured_pane_caption)) &&
        std::strcmp(restored_pane_caption, configured_pane_caption) == 0 && restored_pane_details_read > 0 &&
        restored_pane_details.best_width == 230 && restored_pane_details.best_height == 180 &&
        restored_pane_details.min_width == 110 && restored_pane_details.min_height == 90 &&
        restored_pane_details.max_width == 510 && restored_pane_details.max_height == 420 &&
        restored_pane_details.floating_x == 35 && restored_pane_details.floating_y == 45 &&
        restored_pane_details.floating_width == 700 && restored_pane_details.floating_height == 500 &&
        restored_pane_details.maximize_button == 1 && restored_pane_details.has_gripper == 1;

    const int32_t pane_maximized =
        pane_serialization_ok ? state.host->docking->ui_aui_maximize_pane(manager, insert_panel) : -1;
    KUA_AuiPaneDetails maximized_pane_details{};

    const int32_t maximized_pane_details_read =
        pane_maximized > 0
            ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &maximized_pane_details)
            : -1;
    const int32_t pane_restored =
        maximized_pane_details_read > 0 ? state.host->docking->ui_aui_restore_pane(manager, insert_panel) : -1;
    KUA_AuiPaneDetails restored_maximize_details{};

    const int32_t restored_maximize_details_read =
        pane_restored > 0
            ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &restored_maximize_details)
            : -1;
    const int32_t pane_maximized_again =
        restored_maximize_details_read > 0 ? state.host->docking->ui_aui_maximize_pane(manager, insert_panel) : -1;
    const int32_t pane_restore_maximized =
        pane_maximized_again > 0 ? state.host->docking->ui_aui_restore_maximized_pane(manager) : -1;
    KUA_AuiPaneDetails restore_maximized_details{};

    const int32_t restore_maximized_details_read =
        pane_restore_maximized > 0
            ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &restore_maximized_details)
            : -1;
    const bool pane_maximize_ok = pane_maximized > 0 && maximized_pane_details_read > 0 &&
                                  maximized_pane_details.is_maximized == 1 && pane_restored > 0 &&
                                  restored_maximize_details_read > 0 && restored_maximize_details.is_maximized == 0 &&
                                  pane_maximized_again > 0 && pane_restore_maximized > 0 &&
                                  restore_maximized_details_read > 0 && restore_maximized_details.is_maximized == 0;

    // Exercise native wxAuiPaneInfo presets, maximize/restore and a caller-owned
    // RGBA icon. Each mutation is committed through wxAuiManager::Update.
    const int32_t toolbar_preset =
        pane_details_read > 0
            ? state.host->docking->ui_aui_pane_apply_preset(manager, insert_panel, KUA_AUI_PANE_PRESET_TOOLBAR)
            : -1;
    const int32_t toolbar_update = toolbar_preset > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails toolbar_details{};

    const int32_t toolbar_read =
        toolbar_update > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &toolbar_details) : -1;
    const bool toolbar_preset_ok = toolbar_read > 0 && toolbar_details.is_toolbar == 1;

    // wxAuiPaneInfo::DefaultPane() is additive: it preserves the toolbar
    // option when called after ToolbarPane(). Verify that native behavior.
    const int32_t default_after_toolbar =
        toolbar_read > 0
            ? state.host->docking->ui_aui_pane_apply_preset(manager, insert_panel, KUA_AUI_PANE_PRESET_DEFAULT)
            : -1;
    const int32_t default_toolbar_update = default_after_toolbar > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails default_toolbar_details{};

    const int32_t default_toolbar_read =
        default_toolbar_update > 0
            ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &default_toolbar_details)
            : -1;
    const bool default_preserves_toolbar_ok = default_toolbar_read > 0 && default_toolbar_details.is_toolbar == 1;

    const int32_t center_preset =
        default_toolbar_read > 0
            ? state.host->docking->ui_aui_pane_apply_preset(manager, insert_panel, KUA_AUI_PANE_PRESET_CENTER)
            : -1;
    const int32_t center_update = center_preset > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneState center_state{};

    const int32_t center_read =
        center_update > 0 ? state.host->docking->ui_aui_get_pane_state(manager, insert_panel, &center_state) : -1;
    KUA_AuiPaneDetails center_details{};

    const int32_t center_details_read =
        center_read > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &center_details) : -1;
    const bool center_preset_ok = center_read > 0 && center_details_read > 0 &&
                                  center_state.direction == KUA_AUI_CENTER && center_details.is_toolbar == 0;

    const int32_t default_preset =
        center_details_read > 0
            ? state.host->docking->ui_aui_pane_apply_preset(manager, insert_panel, KUA_AUI_PANE_PRESET_DEFAULT)
            : -1;
    const int32_t default_update = default_preset > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails default_details{};

    const int32_t default_read =
        default_update > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &default_details) : -1;
    KUA_AuiPaneState default_state{};
    const int32_t default_state_read =
        default_read > 0 ? state.host->docking->ui_aui_get_pane_state(manager, insert_panel, &default_state) : -1;
    const bool default_preset_ok =
        default_preset > 0 && default_update > 0 && default_read > 0 && default_state_read > 0 &&
        default_details.is_toolbar == 0 && default_details.caption_visible == 1 && default_details.pane_border == 1 &&
        default_details.close_button == 1 && default_state.direction == center_state.direction &&
        default_state.layer == center_state.layer && default_state.row == center_state.row &&
        default_state.position == center_state.position;

    const bool maximize_ok = pane_maximize_ok;
    const bool restore_ok = pane_maximize_ok;

    const uint8_t pane_icon_rgba[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 128};
    const int32_t icon_set = default_read > 0 ? state.host->docking->ui_aui_pane_set_icon(
                                                    manager, insert_panel, pane_icon_rgba, 2, 2, sizeof(pane_icon_rgba))
                                              : -1;
    const int32_t icon_update = icon_set > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails icon_details{};

    const int32_t icon_read =
        icon_update > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &icon_details) : -1;
    const bool icon_set_ok = icon_read > 0 && icon_details.has_icon == 1;

    const int32_t icon_clear = icon_read > 0 ? state.host->docking->ui_aui_pane_clear_icon(manager, insert_panel) : -1;
    const int32_t icon_clear_update = icon_clear > 0 ? state.host->docking->ui_aui_update(manager) : -1;
    KUA_AuiPaneDetails no_icon_details{};

    const int32_t no_icon_read =
        icon_clear_update > 0 ? state.host->docking->ui_aui_pane_get_details(manager, insert_panel, &no_icon_details)
                              : -1;
    const bool icon_clear_ok = no_icon_read > 0 && no_icon_details.has_icon == 0;

    const bool pane_advanced_ok = toolbar_preset_ok && default_preserves_toolbar_ok && center_preset_ok &&
                                  default_preset_ok && maximize_ok && restore_ok && icon_set_ok && icon_clear_ok &&
                                  fixed_v1_details_ok;

    const uint8_t invalid_icon_rgba[4] = {0, 0, 0, 255};
    const bool pane_presets_icons_invalids_ok =
        state.host->docking->ui_aui_pane_apply_preset(0, insert_panel, KUA_AUI_PANE_PRESET_DEFAULT) == -1 &&
        state.host->docking->ui_aui_pane_apply_preset(manager, insert_panel, 99u) == -1 &&
        state.host->docking->ui_aui_pane_set_icon(0, insert_panel, invalid_icon_rgba, 1, 1, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_icon(manager, insert_panel, nullptr, 1, 1, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 1, 1, 3) == -1 &&
        state.host->docking->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 0, 1, 4) == -1 &&
        state.host->docking->ui_aui_pane_set_icon(manager, insert_panel, invalid_icon_rgba, 257, 1, 1028) == -1 &&
        state.host->docking->ui_aui_pane_clear_icon(0, insert_panel) == -1;

    const bool pane_advanced_invalids_ok =
        state.host->docking->ui_aui_save_pane_info(0, insert_panel, nullptr, 0) == -1 &&
        state.host->docking->ui_aui_save_pane_info(manager, insert_panel, nullptr, 1) == -1 &&
        state.host->docking->ui_aui_load_pane_info(0, insert_panel, saved_pane_info) == -1 &&
        state.host->docking->ui_aui_load_pane_info(manager, insert_panel, nullptr) == -1 &&
        state.host->docking->ui_aui_load_pane_info(manager, insert_panel, "not-pane-info") == -1 &&
        state.host->docking->ui_aui_maximize_pane(0, insert_panel) == -1 &&
        state.host->docking->ui_aui_restore_pane(0, insert_panel) == -1 &&
        state.host->docking->ui_aui_restore_maximized_pane(0) == -1;
    const bool pane_config_invalids_ok =
        state.host->docking->ui_aui_pane_get_details(0, insert_panel, &pane_details) == -1 &&
        state.host->docking->ui_aui_pane_get_caption(0, insert_panel, nullptr, 0) == -1 &&
        state.host->docking->ui_aui_pane_set_caption(0, insert_panel, "invalid") == -1 &&
        state.host->docking->ui_aui_pane_set_sizes(manager, insert_panel, -2, -2, -1, -1, -1, -1) == -1 &&
        state.host->docking->ui_aui_pane_set_floating_geometry(manager, insert_panel, 0, 0, -2, -2) == -1 &&
        state.host->docking->ui_aui_pane_set_flags(manager, insert_panel, 0x80000000u, 0) == -1 &&
        state.host->docking->ui_aui_pane_set_flags(manager, insert_panel, KUA_AUI_CLOSE_BUTTON, KUA_AUI_PIN_BUTTON) ==
            -1 &&
        pane_presets_icons_invalids_ok;
    char pane_config_details[2048]{};
    std::snprintf(pane_config_details, sizeof(pane_config_details),
                  "caption=%d|sizes=%d|floating=%d|flags=%d|snapshot=%d|compat=%d|toolbar=%d|"
                  "redock=%d|redock_invalids=%d|redock_restore=%d|redock_center=%d|"
                  "redock_float=%d|redock_float_restore=%d|"
                  "default_preserves_toolbar=%d|center=%d|default=%d|maximize=%d|restore=%d|"
                  "aui_center_rc=%d,%d,%d,%d|aui_default_rc=%d,%d,%d,%d|"
                  "aui_center_before=%d,%d,%d,%d,%d,%d,%d,%d|"
                  "aui_default_after=%d,%d,%d,%d,%d,%d,%d,%d|"
                  "icon_set=%d|icon_clear=%d|advanced=%d|advanced_invalids=%d|"
                  "serialization_invalids=%d|invalids=%d",
                  pane_caption_ok ? 1 : 0, pane_sizes_set > 0 ? 1 : 0, pane_floating_geometry_set > 0 ? 1 : 0,
                  pane_flags_set > 0 ? 1 : 0, pane_details_ok ? 1 : 0, fixed_v1_details_ok ? 1 : 0,
                  toolbar_preset_ok ? 1 : 0, pane_redock_ok ? 1 : 0, pane_redock_invalids_ok ? 1 : 0,
                  pane_redock_restored_ok ? 1 : 0, pane_redock_center_ok ? 1 : 0, pane_redock_float_ok ? 1 : 0,
                  pane_redock_float_restored_ok ? 1 : 0, default_preserves_toolbar_ok ? 1 : 0, center_preset_ok ? 1 : 0,
                  default_preset_ok ? 1 : 0, pane_maximize_ok ? 1 : 0, pane_maximize_ok ? 1 : 0, center_preset,
                  center_update, center_read, center_details_read, default_preset, default_update, default_read,
                  default_state_read, center_details.is_toolbar, center_details.caption_visible,
                  center_details.pane_border, center_details.close_button, center_state.direction, center_state.layer,
                  center_state.row, center_state.position, default_details.is_toolbar, default_details.caption_visible,
                  default_details.pane_border, default_details.close_button, default_state.direction,
                  default_state.layer, default_state.row, default_state.position, icon_set_ok ? 1 : 0,
                  icon_clear_ok ? 1 : 0, pane_advanced_ok ? 1 : 0, pane_presets_icons_invalids_ok ? 1 : 0,
                  pane_advanced_invalids_ok ? 1 : 0, pane_config_invalids_ok ? 1 : 0);
    record(pane_config_ok && pane_config_invalids_ok && pane_redock_invalids_ok && pane_redock_center_ok &&
                   pane_redock_float_ok && pane_redock_float_restored_ok && pane_advanced_ok &&
                   pane_presets_icons_invalids_ok && pane_advanced_invalids_ok
               ? "aui-config-ready"
               : "aui-config-failed",
           context->editor_kind, pane_config_details);

    const int32_t invalid_insert_level =
        pane_repositioned > 0 ? state.host->docking->ui_aui_insert_pane(manager, insert_panel, panel, 99u) : 0;
    const int32_t insert_panel_detached =
        pane_inserted > 0 ? state.host->docking->ui_aui_detach_pane(manager, insert_panel) : -1;
    if (insert_panel_detached > 0)
        state.host->docking->ui_aui_update(manager);
    const int32_t insert_panel_destroyed = insert_panel ? state.host->windows->ui_window_destroy(insert_panel) : -1;
#if defined(KUA_SMOKE_WITH_WX)
    if (insert_panel_destroyed > 0)
        wxYieldIfNeeded();
#endif
    char inserted_panel_class[64]{};
    const int32_t insert_panel_stale =
        insert_panel ? state.host->windows->ui_window_get_class_name(insert_panel, inserted_panel_class,
                                                                     sizeof(inserted_panel_class))
                     : -1;

    const int32_t pane_detached = pane_added > 0 ? state.host->docking->ui_aui_detach_pane(manager, panel) : -1;
    if (pane_detached > 0)
        state.host->docking->ui_aui_update(manager);

    const int aui_ops_ok =
        aui_enumeration_ok && aui_floating_ok && pane_serialization_ok && pane_maximize_ok &&
        pane_advanced_invalids_ok && pane_state_read > 0 && pane_state.is_ok == 1 && pane_state.is_shown == 1 &&
        pane_state.direction == KUA_AUI_RIGHT && pane_state.layer == 1 && pane_state.is_movable == 1 &&
        pane_state.is_resizable == 1 && pane_hidden > 0 && pane_hide_update > 0 && hidden_pane_state_read > 0 &&
        hidden_pane_state.is_shown == 0 && pane_shown > 0 && pane_show_update > 0 && shown_pane_state_read > 0 &&
        shown_pane_state.is_shown == 1 && perspective_size > 0 && perspective_written == perspective_size &&
        perspective_nul_terminated > 0 && perspective_loaded > 0 && pane_inserted > 0 && insert_update > 0 &&
        inserted_pane_state_read > 0 && inserted_pane_state.is_ok == 1 &&
        inserted_pane_state.direction == KUA_AUI_RIGHT && pane_repositioned > 0 && reposition_update > 0 &&
        pane_config_ok && pane_config_invalids_ok && pane_advanced_ok && pane_presets_icons_invalids_ok &&
        invalid_insert_level == -1 && insert_panel_detached > 0 && insert_panel_destroyed > 0 &&
        insert_panel_stale == -1;

    int aui_owner_lifetime_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
    auto* managed_editor_frame = dynamic_cast<wxFrame*>(context_window(state.host, context));
    auto* managed_panel = managed_editor_frame ? new KuaSmokeManagedAuiPanel(managed_editor_frame) : nullptr;
    const uint64_t managed_panel_handle = managed_panel ? state.host->windows->ui_window_get_handle(managed_panel) : 0;
    const uint64_t managed_manager =
        managed_panel_handle ? state.host->docking->ui_aui_get_manager(managed_panel_handle) : 0;
    const int32_t managed_manager_before_destroy =
        managed_manager ? state.host->docking->ui_aui_update(managed_manager) : -1;
    state.managed_aui_manager_handle = managed_manager;
    state.aui_manager_destroy_callback_result = 0;
    state.expect_aui_manager_destroy = true;
    const bool managed_panel_destroyed = managed_panel && managed_panel->Destroy();
    state.expect_aui_manager_destroy = false;
    const int32_t managed_manager_after_destroy =
        managed_manager ? state.host->docking->ui_aui_update(managed_manager) : -2;
    aui_owner_lifetime_ok = managed_panel_handle && managed_manager && managed_manager_before_destroy > 0 &&
                            managed_panel_destroyed && state.aui_manager_destroy_callback_result == 1 &&
                            managed_manager_after_destroy == -1;
    state.managed_aui_manager_handle = 0;
#endif

    const int32_t window_observer_removed =
        window_observer ? state.host->windows->ui_window_unobserve(window_observer) : -1;

    result.manager = manager;
    result.pane_added = pane_added;
    result.aui_updated = aui_updated;
    result.aui_enumeration_ok = aui_enumeration_ok;
    result.pane_count = pane_count;
    result.enumerated_panes = enumerated_panes;
    result.aui_floating_ok = aui_floating_ok;
    result.pane_serialization_ok = pane_serialization_ok;
    result.pane_maximize_ok = pane_maximize_ok;
    result.pane_advanced_invalids_ok = pane_advanced_invalids_ok;
    result.pane_detached = pane_detached;
    result.aui_ops_ok = aui_ops_ok;
    result.aui_owner_lifetime_ok = aui_owner_lifetime_ok;
    result.window_observer_removed = window_observer_removed;
    return result;
}

} // namespace kua::smoke

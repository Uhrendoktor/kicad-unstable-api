#include "real_smoke_test_support.h"

namespace kua::smoke
{

MenuSmokeResult run_menu_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t frame_window)
{
    MenuSmokeResult result{};
    const uint64_t menu_bar = frame_window ? state.host->ui_menu_bar_get(frame_window) : 0;
    const int32_t menu_bar_count_before = menu_bar ? state.host->ui_menu_bar_get_menu_count(menu_bar) : -1;

    const uint64_t disposable_menu = menu_bar ? state.host->ui_menu_create(frame_window) : 0;
    const int32_t disposable_menu_item =
        disposable_menu ? state.host->ui_menu_append(disposable_menu, 61010, "Disposable", "", KUA_UI_MENU_NORMAL) : -1;
    const int32_t disposable_menu_destroy =
        disposable_menu_item > 0 ? state.host->ui_menu_destroy(disposable_menu) : -1;
    const int32_t disposable_menu_stale = disposable_menu ? state.host->ui_menu_get_item_count(disposable_menu) : -1;

#if defined(KUA_SMOKE_WITH_WX)
    auto* menu_owner_probe_frame =
        dynamic_cast<wxFrame*>(static_cast<wxWindow*>(context->frame))
            ? new wxFrame(static_cast<wxWindow*>(context->frame), wxID_ANY, "KUA menu ownership probe")
            : nullptr;
    if (menu_owner_probe_frame)
        menu_owner_probe_frame->SetMenuBar(new wxMenuBar());
    const uint64_t menu_owner_probe_handle =
        menu_owner_probe_frame ? state.host->ui_window_get_handle(menu_owner_probe_frame) : 0;
    const uint64_t menu_owner_probe_bar =
        menu_owner_probe_handle ? state.host->ui_menu_bar_get(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_detached = menu_owner_probe_bar ? state.host->ui_menu_create(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_attached = menu_owner_probe_bar ? state.host->ui_menu_create(menu_owner_probe_handle) : 0;
    const uint64_t menu_owner_submenu = menu_owner_probe_bar ? state.host->ui_menu_create(menu_owner_probe_handle) : 0;
    const int32_t menu_owner_submenu_item =
        menu_owner_submenu
            ? state.host->ui_menu_append(menu_owner_submenu, 61040, "Probe submenu item", "", KUA_UI_MENU_NORMAL)
            : -1;
    const int32_t menu_owner_submenu_attach =
        menu_owner_attached && menu_owner_submenu_item > 0
            ? state.host->ui_menu_append_submenu(menu_owner_attached, menu_owner_submenu, 61041, "Probe submenu", "")
            : -1;
    const int32_t menu_owner_attached_result =
        menu_owner_attached
            ? state.host->ui_menu_bar_append(menu_owner_probe_bar, menu_owner_attached, "Owned by probe bar")
            : -1;
    const int32_t menu_owner_submenu_destroy_rejected =
        menu_owner_submenu_attach > 0 ? state.host->ui_menu_destroy(menu_owner_submenu) : -2;
    const bool menu_owner_probe_destroyed = menu_owner_probe_frame && menu_owner_detached && menu_owner_attached &&
                                            menu_owner_submenu_attach > 0 &&
                                            menu_owner_submenu_destroy_rejected == -1 &&
                                            menu_owner_attached_result > 0 && menu_owner_probe_frame->Destroy();
    if (menu_owner_probe_destroyed)
        wxYieldIfNeeded();
    const int32_t menu_owner_detached_stale =
        menu_owner_detached ? state.host->ui_menu_get_item_count(menu_owner_detached) : -1;
    const int32_t menu_owner_attached_stale =
        menu_owner_attached ? state.host->ui_menu_get_item_count(menu_owner_attached) : -1;
    const int32_t menu_owner_submenu_stale =
        menu_owner_submenu ? state.host->ui_menu_get_item_count(menu_owner_submenu) : -1;
    const bool menu_owner_destroy_ok = menu_owner_probe_destroyed && menu_owner_detached_stale == -1 &&
                                       menu_owner_attached_stale == -1 && menu_owner_submenu_stale == -1;
#else
    const bool menu_owner_destroy_ok = true;
#endif

#if defined(KUA_SMOKE_WITH_WX)
    auto* menu_replace_probe_frame =
        new wxFrame(static_cast<wxWindow*>(context->frame), wxID_ANY, "KUA menu replace probe");
    if (menu_replace_probe_frame)
        menu_replace_probe_frame->SetMenuBar(new wxMenuBar());
    const uint64_t menu_replace_probe_frame_handle =
        menu_replace_probe_frame ? state.host->ui_window_get_handle(menu_replace_probe_frame) : 0;
    const uint64_t menu_replace_probe_bar =
        menu_replace_probe_frame_handle ? state.host->ui_menu_bar_get(menu_replace_probe_frame_handle) : 0;
    const uint64_t menu_replace_old =
        menu_replace_probe_bar ? state.host->ui_menu_create(menu_replace_probe_frame_handle) : 0;
    const uint64_t menu_replace_new =
        menu_replace_probe_bar ? state.host->ui_menu_create(menu_replace_probe_frame_handle) : 0;
    const int32_t menu_replace_old_item =
        menu_replace_old ? state.host->ui_menu_append(menu_replace_old, 61070, "Old menu item", "", KUA_UI_MENU_NORMAL)
                         : -1;
    const int32_t menu_replace_new_item =
        menu_replace_new ? state.host->ui_menu_append(menu_replace_new, 61071, "New menu item", "", KUA_UI_MENU_NORMAL)
                         : -1;
    const int32_t menu_replace_old_attached =
        menu_replace_old_item > 0
            ? state.host->ui_menu_bar_append(menu_replace_probe_bar, menu_replace_old, "Old title")
            : -1;

    constexpr uint64_t kMenuReplaceSentinel = UINT64_C(0x9a78b6c4d2e0f135);
    uint64_t menu_replace_untouched = kMenuReplaceSentinel;
    const bool menu_replace_invalids_ok =
        state.host->ui_menu_bar_replace(0, 0, menu_replace_new, "Invalid", &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        state.host->ui_menu_bar_replace(menu_replace_probe_bar, 1, menu_replace_new, "Invalid index",
                                        &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        state.host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_old, "Already attached",
                                        &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        state.host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new, nullptr,
                                        &menu_replace_untouched) == -1 &&
        menu_replace_untouched == kMenuReplaceSentinel &&
        state.host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new, "Missing output", nullptr) == -1;

    uint64_t menu_replace_displaced = 0;
    const int32_t menu_replace_result =
        menu_replace_old_attached > 0 && menu_replace_new_item > 0
            ? state.host->ui_menu_bar_replace(menu_replace_probe_bar, 0, menu_replace_new, "Replaced title",
                                              &menu_replace_displaced)
            : -1;
    const int32_t menu_replace_count =
        menu_replace_result > 0 ? state.host->ui_menu_bar_get_menu_count(menu_replace_probe_bar) : -1;
    const uint64_t menu_replace_current =
        menu_replace_result > 0 ? state.host->ui_menu_bar_get_menu(menu_replace_probe_bar, 0) : 0;
    char menu_replace_title[96]{};
    const int32_t menu_replace_title_read =
        menu_replace_result > 0 ? state.host->ui_menu_bar_get_label(menu_replace_probe_bar, 0, menu_replace_title,
                                                                    sizeof(menu_replace_title))
                                : -1;
    const int32_t menu_replace_displaced_count =
        menu_replace_displaced ? state.host->ui_menu_get_item_count(menu_replace_displaced) : -1;
    const int32_t menu_replace_displaced_append =
        menu_replace_displaced_count > 0
            ? state.host->ui_menu_append(menu_replace_displaced, 61072, "Returned menu remains usable", "",
                                         KUA_UI_MENU_NORMAL)
            : -1;
    const int32_t menu_replace_displaced_destroy =
        menu_replace_displaced_append > 0 ? state.host->ui_menu_destroy(menu_replace_displaced) : -1;
    const int32_t menu_replace_displaced_stale =
        menu_replace_displaced ? state.host->ui_menu_get_item_count(menu_replace_displaced) : 0;
    const int32_t menu_replace_removed =
        menu_replace_result > 0 ? state.host->ui_menu_bar_remove(menu_replace_probe_bar, 0) : -1;
    const int32_t menu_replace_after_remove =
        menu_replace_removed > 0 ? state.host->ui_menu_bar_get_menu_count(menu_replace_probe_bar) : -1;
    const int32_t menu_replace_new_destroy =
        menu_replace_removed > 0 ? state.host->ui_menu_destroy(menu_replace_new) : -1;
    const int32_t menu_replace_new_stale = state.host->ui_menu_get_item_count(menu_replace_new);
    const bool menu_replace_probe_destroyed = menu_replace_probe_frame && menu_replace_probe_frame->Destroy();
    if (menu_replace_probe_destroyed)
        wxYieldIfNeeded();
    const bool menu_replace_ops_ok =
        menu_replace_old_attached > 0 && menu_replace_result > 0 && menu_replace_displaced == menu_replace_old &&
        menu_replace_count == 1 && menu_replace_current == menu_replace_new && menu_replace_title_read > 0 &&
        std::strcmp(menu_replace_title, "Replaced title") == 0 && menu_replace_displaced_count == 1 &&
        menu_replace_displaced_append > 0 && menu_replace_displaced_destroy > 0 && menu_replace_displaced_stale == -1 &&
        menu_replace_removed > 0 && menu_replace_after_remove == 0 && menu_replace_new_destroy > 0 &&
        menu_replace_new_stale == -1 && menu_replace_probe_destroyed;
    const bool menu_replace_cleanup_ok = menu_replace_probe_destroyed &&
                                         state.host->ui_menu_get_item_count(menu_replace_displaced) == -1 &&
                                         state.host->ui_menu_get_item_count(menu_replace_new) == -1;
#else
    const bool menu_replace_ops_ok = true;
    const bool menu_replace_invalids_ok = true;
    const bool menu_replace_cleanup_ok = true;
#endif

    const uint64_t menu = menu_bar ? state.host->ui_menu_create(frame_window) : 0;
    constexpr int32_t smoke_menu_id = 61000;
    const int32_t menu_item = menu ? state.host->ui_menu_append(menu, smoke_menu_id, "KUA UI binding smoke",
                                                                "KUA menu metadata help", KUA_UI_MENU_NORMAL)
                                   : -1;
    const int32_t menu_attached = menu_item > 0 ? state.host->ui_menu_bar_append(menu_bar, menu, "KUA Smoke") : -1;
    const uint64_t shutdown_detached_menu = menu_bar ? state.host->ui_menu_create(frame_window) : 0;
    const int32_t shutdown_detached_item =
        shutdown_detached_menu ? state.host->ui_menu_append(shutdown_detached_menu, 61020, "Shutdown cleanup probe", "",
                                                            KUA_UI_MENU_NORMAL)
                               : -1;
    state.shutdown_detached_menu = shutdown_detached_item > 0 ? shutdown_detached_menu : 0;
    // Append/insert a KUA submenu, then delete the parent item. wxMenu::Delete
    // detaches (rather than destroys) a submenu, so the child handle returns to
    // KUA ownership and can be explicitly destroyed.
    const uint64_t append_submenu = menu ? state.host->ui_menu_create(frame_window) : 0;
    const int32_t append_submenu_item =
        append_submenu
            ? state.host->ui_menu_append(append_submenu, 61051, "Append submenu command",
                                         "Append submenu help", KUA_UI_MENU_NORMAL)
            : -1;
              const int32_t append_submenu_result =
                  append_submenu_item > 0 ? state.host->ui_menu_append_submenu(menu, append_submenu, 61050,
                                                                               "KUA appended submenu", "append")
                                          : -1;
              int32_t append_submenu_snapshot_id = -1; uint32_t append_submenu_snapshot_kind = UINT32_MAX;
              int32_t append_submenu_snapshot_enabled = -1; int32_t append_submenu_snapshot_checked = -1;
              int32_t append_submenu_snapshot_has_submenu = -1; char append_submenu_snapshot_label[96]{};
              char append_submenu_snapshot_help[96]{};
              const int32_t append_submenu_snapshot_result =
                  append_submenu_result > 0 ? state.host->ui_menu_get_item_details(
                                                  menu, 1, &append_submenu_snapshot_id, &append_submenu_snapshot_kind,
                                                  &append_submenu_snapshot_enabled, &append_submenu_snapshot_checked,
                                                  &append_submenu_snapshot_has_submenu, append_submenu_snapshot_label,
                                                  sizeof(append_submenu_snapshot_label), append_submenu_snapshot_help,
                                                  sizeof(append_submenu_snapshot_help))
                                            : -1;
              const bool append_submenu_snapshot_ok =
                  append_submenu_snapshot_result == 1 && append_submenu_snapshot_id == 61050 &&
                  append_submenu_snapshot_kind == KUA_UI_MENU_NORMAL && append_submenu_snapshot_enabled == 1 &&
                  append_submenu_snapshot_checked == 0 && append_submenu_snapshot_has_submenu == 1 &&
                  std::strcmp(append_submenu_snapshot_label, "KUA appended submenu") == 0 &&
                  std::strcmp(append_submenu_snapshot_help, "append") == 0;

              const int32_t append_submenu_destroy_rejected =
                  append_submenu_result > 0 ? state.host->ui_menu_destroy(append_submenu) : -2;
              const int32_t append_submenu_parent_delete =
                  append_submenu_result > 0 ? state.host->ui_menu_delete(menu, 61050) : -1;
              const int32_t append_submenu_child_count =
                  append_submenu_parent_delete > 0 ? state.host->ui_menu_get_item_count(append_submenu) : -1;
              const int32_t append_submenu_destroy =
                  append_submenu_parent_delete > 0 ? state.host->ui_menu_destroy(append_submenu) : -1;
              const int32_t append_submenu_stale = state.host->ui_menu_get_item_count(append_submenu);

              const uint64_t insert_submenu = menu ? state.host->ui_menu_create(frame_window) : 0;
              const int32_t insert_submenu_item =
                  insert_submenu ? state.host->ui_menu_append(insert_submenu, 61053, "Insert submenu command", "",
                                                              KUA_UI_MENU_NORMAL)
                                 : -1;
              const int32_t insert_submenu_result =
                  insert_submenu_item > 0 ? state.host->ui_menu_insert_submenu(menu, 0, insert_submenu, 61052,
                                                                               "KUA inserted submenu", "insert")
                                          : -1;
              const int32_t insert_submenu_delete =
                  insert_submenu_result > 0 ? state.host->ui_menu_delete(menu, 61052) : -1;
              const int32_t insert_submenu_destroy =
                  insert_submenu_delete > 0 ? state.host->ui_menu_destroy(insert_submenu) : -1;
              const int32_t insert_submenu_stale = state.host->ui_menu_get_item_count(insert_submenu);

              const uint64_t submenu_parent_destroy = menu ? state.host->ui_menu_create(frame_window) : 0;
              const uint64_t submenu_child_destroy = menu ? state.host->ui_menu_create(frame_window) : 0;
              const int32_t submenu_child_destroy_item =
                  submenu_child_destroy ? state.host->ui_menu_append(submenu_child_destroy, 61055, "Nested command", "",
                                                                     KUA_UI_MENU_NORMAL)
                                        : -1;
              const int32_t submenu_parent_attach =
                  submenu_child_destroy_item > 0
                      ? state.host->ui_menu_append_submenu(submenu_parent_destroy, submenu_child_destroy, 61054,
                                                           "Nested parent", "")
                      : -1;
              const int32_t submenu_cycle_rejected =
                  submenu_parent_attach > 0 ? state.host->ui_menu_append_submenu(
                                                  submenu_child_destroy, submenu_parent_destroy, 61056, "cycle", "")
                                            : -2;
              const int32_t submenu_parent_destroy_result =
                  submenu_parent_attach > 0 ? state.host->ui_menu_destroy(submenu_parent_destroy) : -1;
              const int32_t submenu_parent_child_stale = state.host->ui_menu_get_item_count(submenu_child_destroy);

              const uint64_t submenu_invalid_candidate = state.host->ui_menu_create(frame_window);
              const bool submenu_invalids_ok =
                  submenu_invalid_candidate != 0 &&
                  state.host->ui_menu_append_submenu(0, submenu_invalid_candidate, 61057, "bad parent", "") == -1 &&
                  state.host->ui_menu_insert_submenu(menu, 9999, submenu_invalid_candidate, 61058, "bad index", "") ==
                      -1 &&
                  state.host->ui_menu_append_submenu(menu, menu, 61059, "self", "") == -1 &&
                  state.host->ui_menu_append_submenu(menu, submenu_invalid_candidate, -1, "bad id", "") == -1 &&
                  submenu_cycle_rejected == -1;
              const int32_t submenu_invalid_candidate_destroy =
                  submenu_invalid_candidate ? state.host->ui_menu_destroy(submenu_invalid_candidate) : -1;

              const bool submenu_ops_ok =
                  append_submenu_result > 0 && append_submenu_destroy_rejected == -1 &&
                  append_submenu_parent_delete > 0 && append_submenu_child_count == 1 && append_submenu_destroy > 0 &&
                  append_submenu_stale == -1 && insert_submenu_result > 0 && insert_submenu_delete > 0 &&
                  insert_submenu_destroy > 0 && insert_submenu_stale == -1 && submenu_parent_attach > 0 &&
                  submenu_parent_destroy_result > 0 && submenu_parent_child_stale == -1 && submenu_invalids_ok &&
                  submenu_invalid_candidate_destroy > 0;
              char submenu_details[384]{};
              std::snprintf(submenu_details, sizeof(submenu_details),
                            "append=%d|insert=%d|delete=%d|parent_destroy=%d|owner_destroy=%d|invalids=%d",
                            append_submenu_result > 0 && append_submenu_destroy_rejected == -1 ? 1 : 0,
                            insert_submenu_result > 0 ? 1 : 0,
                            append_submenu_parent_delete > 0 && append_submenu_destroy > 0 &&
                                    insert_submenu_delete > 0 && insert_submenu_destroy > 0
                                ? 1
                                : 0,
                            submenu_parent_destroy_result > 0 && submenu_parent_child_stale == -1 ? 1 : 0,
                            menu_owner_destroy_ok ? 1 : 0, submenu_invalids_ok ? 1 : 0);
              record(submenu_ops_ok ? "submenu-ready" : "submenu-failed", context->editor_kind, submenu_details);

              const int32_t attached_menu_destroy_rejected = menu_attached > 0 ? state.host->ui_menu_destroy(menu) : -2;
              const int32_t duplicate_menu_append =
                  menu_attached > 0 ? state.host->ui_menu_bar_append(menu_bar, menu, "KUA Duplicate") : 0;
              const int32_t duplicate_menu_insert =
                  menu_attached > 0 ? state.host->ui_menu_bar_insert(menu_bar, 0, menu, "KUA Duplicate") : 0;
              const int32_t menu_bar_count_after_append =
                  menu_attached > 0 ? state.host->ui_menu_bar_get_menu_count(menu_bar) : -1;
              const uint64_t attached_menu = menu_bar_count_after_append > 0
                                                 ? state.host->ui_menu_bar_get_menu(
                                                       menu_bar, static_cast<uint32_t>(menu_bar_count_after_append - 1))
                                                 : 0;
              const int32_t attached_menu_item_count =
                  attached_menu ? state.host->ui_menu_get_item_count(attached_menu) : -1;
              char menu_bar_label[96]{}; const int32_t menu_bar_label_read =
                                             menu_bar_count_after_append > 0
                                                 ? state.host->ui_menu_bar_get_label(
                                                       menu_bar, static_cast<uint32_t>(menu_bar_count_after_append - 1),
                                                       menu_bar_label, sizeof(menu_bar_label))
                                                 : -1;
              const int32_t menu_bar_label_set =
                  menu_bar_count_after_append > 0
                      ? state.host->ui_menu_bar_set_label(
                            menu_bar, static_cast<uint32_t>(menu_bar_count_after_append - 1), "KUA Smoke Renamed")
                      : -1;
              char renamed_menu_bar_label[96]{};
              const int32_t renamed_menu_bar_label_read =
                  menu_bar_count_after_append > 0
                      ? state.host->ui_menu_bar_get_label(menu_bar,
                                                          static_cast<uint32_t>(menu_bar_count_after_append - 1),
                                                          renamed_menu_bar_label, sizeof(renamed_menu_bar_label))
                      : -1;
              const int32_t menu_bar_label_restore =
                  menu_bar_count_after_append > 0
                      ? state.host->ui_menu_bar_set_label(
                            menu_bar, static_cast<uint32_t>(menu_bar_count_after_append - 1), "KUA Smoke")
                      : -1;

              constexpr int32_t smoke_toggle_id = 61001; constexpr int32_t smoke_radio_id = 61002;
              const int32_t menu_radio_insert =
                  menu ? state.host->ui_menu_insert(menu, 0, smoke_radio_id, "KUA radio", "", KUA_UI_MENU_RADIO) : -1;
              const int32_t menu_toggle_append =
                  menu ? state.host->ui_menu_append(menu, smoke_toggle_id, "KUA toggle", "", KUA_UI_MENU_CHECK) : -1;
              const int32_t menu_separator_append = menu ? state.host->ui_menu_append_separator(menu) : -1;
              const int32_t menu_separator_insert = menu ? state.host->ui_menu_insert_separator(menu, 2) : -1;
              const int32_t menu_item_count_built = menu ? state.host->ui_menu_get_item_count(menu) : -1;

              auto menu_item_matches =
                  [&](uint32_t index, int32_t expected_id, uint32_t expected_kind, const char* expected_label,
                      const char* expected_help, int32_t expected_enabled, int32_t expected_checked,
                      int32_t expected_has_submenu) {
                      int32_t actual_id = -1;
                      uint32_t actual_kind = UINT32_MAX;
                      int32_t actual_enabled = -1;
                      int32_t actual_checked = -1;
                      int32_t actual_has_submenu = -1;
                      char actual_label[128]{};
                      char actual_help[128]{};
                      const int32_t result = menu ? state.host->ui_menu_get_item_details(
                                                        menu, index, &actual_id, &actual_kind, &actual_enabled,
                                                        &actual_checked, &actual_has_submenu, actual_label,
                                                        sizeof(actual_label), actual_help, sizeof(actual_help))
                                                  : -1;
                      return result == 1 && actual_id == expected_id && actual_kind == expected_kind &&
                             actual_enabled == expected_enabled && actual_checked == expected_checked &&
                             actual_has_submenu == expected_has_submenu &&
                             std::strcmp(actual_label, expected_label) == 0 &&
                             std::strcmp(actual_help, expected_help) == 0;
                  };

              const bool radio_snapshot_ok =
                  menu_item_matches(0, smoke_radio_id, KUA_UI_MENU_RADIO, "KUA radio", "", 1, 0, 0);
              const bool normal_snapshot_ok = menu_item_matches(
                  1, smoke_menu_id, KUA_UI_MENU_NORMAL, "KUA UI binding smoke", "KUA menu metadata help", 1, 0, 0);

              int32_t separator_snapshot_id = -1; uint32_t separator_snapshot_kind = UINT32_MAX;
              int32_t separator_snapshot_enabled = -1; int32_t separator_snapshot_checked = -1;
              int32_t separator_snapshot_submenu = -1; char separator_snapshot_label[32]{};
              char separator_snapshot_help[32]{};
              const int32_t separator_snapshot_result =
                  menu ? state.host->ui_menu_get_item_details(menu, 2, &separator_snapshot_id, &separator_snapshot_kind,
                                                              &separator_snapshot_enabled, &separator_snapshot_checked,
                                                              &separator_snapshot_submenu, separator_snapshot_label,
                                                              sizeof(separator_snapshot_label), separator_snapshot_help,
                                                              sizeof(separator_snapshot_help))
                       : -1;
              const bool separator_snapshot_ok =
                  separator_snapshot_result == 1 && separator_snapshot_kind == KUA_UI_MENU_SEPARATOR &&
                  separator_snapshot_checked == 0 && separator_snapshot_submenu == 0 &&
                  separator_snapshot_label[0] == '\0' && separator_snapshot_help[0] == '\0';

              int32_t short_buffer_id = 1234; uint32_t short_buffer_kind = 5678; int32_t short_buffer_enabled = 1234;
              int32_t short_buffer_checked = 1234; int32_t short_buffer_submenu = 1234; char short_label[1] = {'L'};
              char short_help[64] = "unchanged help";
              const int32_t short_buffer_result =
                  menu ? state.host->ui_menu_get_item_details(menu, 1, &short_buffer_id, &short_buffer_kind,
                                                              &short_buffer_enabled, &short_buffer_checked,
                                                              &short_buffer_submenu, short_label, sizeof(short_label),
                                                              short_help, sizeof(short_help))
                       : -1;
              const bool short_buffer_unchanged = short_buffer_result == -1 && short_buffer_id == 1234 &&
                                                  short_buffer_kind == 5678 && short_buffer_enabled == 1234 &&
                                                  short_buffer_checked == 1234 && short_buffer_submenu == 1234 &&
                                                  short_label[0] == 'L' &&
                                                  std::strcmp(short_help, "unchanged help") == 0;

              int32_t invalid_index_id = 4321; uint32_t invalid_index_kind = 5432; int32_t invalid_index_enabled = 4321;
              int32_t invalid_index_checked = 4321; int32_t invalid_index_submenu = 4321;
              char invalid_index_label[64] = "unchanged label"; char invalid_index_help[64] = "unchanged help";
              const int32_t invalid_index_result =
                  menu ? state.host->ui_menu_get_item_details(
                             menu, 999, &invalid_index_id, &invalid_index_kind, &invalid_index_enabled,
                             &invalid_index_checked, &invalid_index_submenu, invalid_index_label,
                             sizeof(invalid_index_label), invalid_index_help, sizeof(invalid_index_help))
                       : -1;
              const bool invalid_index_unchanged = invalid_index_result == -1 && invalid_index_id == 4321 &&
                                                   invalid_index_kind == 5432 && invalid_index_enabled == 4321 &&
                                                   invalid_index_checked == 4321 && invalid_index_submenu == 4321 &&
                                                   std::strcmp(invalid_index_label, "unchanged label") == 0 &&
                                                   std::strcmp(invalid_index_help, "unchanged help") == 0;

              const int32_t menu_toggle_disable = menu ? state.host->ui_menu_enable(menu, smoke_toggle_id, 0) : -1;
              const int32_t menu_toggle_disabled = menu ? state.host->ui_menu_is_enabled(menu, smoke_toggle_id) : -1;
              const int32_t menu_toggle_enable = menu ? state.host->ui_menu_enable(menu, smoke_toggle_id, 1) : -1;
              const int32_t menu_toggle_enabled = menu ? state.host->ui_menu_is_enabled(menu, smoke_toggle_id) : -1;
              const int32_t menu_toggle_check = menu ? state.host->ui_menu_check(menu, smoke_toggle_id, 1) : -1;
              const int32_t menu_toggle_checked = menu ? state.host->ui_menu_is_checked(menu, smoke_toggle_id) : -1;
              const int32_t menu_toggle_uncheck = menu ? state.host->ui_menu_check(menu, smoke_toggle_id, 0) : -1;
              const int32_t menu_toggle_unchecked = menu ? state.host->ui_menu_is_checked(menu, smoke_toggle_id) : -1;
              const int32_t menu_toggle_set_label =
                  menu ? state.host->ui_menu_set_label(menu, smoke_toggle_id, "KUA toggle revised") : -1;
              char menu_toggle_label[96]{};
              const int32_t menu_toggle_get_label =
                  menu ? state.host->ui_menu_get_label(menu, smoke_toggle_id, menu_toggle_label,
                                                       sizeof(menu_toggle_label))
                       : -1;
              const bool check_snapshot_ok =
                  menu_item_matches(3, smoke_toggle_id, KUA_UI_MENU_CHECK, "KUA toggle revised", "", 1, 0, 0);
              const int32_t menu_toggle_delete = menu ? state.host->ui_menu_delete(menu, smoke_toggle_id) : -1;
              const int32_t menu_item_count_after_delete = menu ? state.host->ui_menu_get_item_count(menu) : -1;

              const uint64_t inserted_bar_menu = menu_bar ? state.host->ui_menu_create(frame_window) : 0;
              const uint64_t shutdown_attached_submenu =
                  inserted_bar_menu ? state.host->ui_menu_create(frame_window) : 0;
              const int32_t shutdown_attached_submenu_item =
                  shutdown_attached_submenu
                      ? state.host->ui_menu_append(shutdown_attached_submenu, 61061, "Shutdown submenu item", "",
                                                   KUA_UI_MENU_NORMAL)
                      : -1;
              const int32_t shutdown_attached_submenu_result =
                  shutdown_attached_submenu_item > 0
                      ? state.host->ui_menu_append_submenu(inserted_bar_menu, shutdown_attached_submenu, 61060,
                                                           "Shutdown submenu", "")
                      : -1;
              const int32_t menu_bar_insert =
                  inserted_bar_menu && shutdown_attached_submenu_result > 0
                      ? state.host->ui_menu_bar_insert(menu_bar, 0, inserted_bar_menu, "KUA First")
                      : -1;
              // This root menu and its nested submenu remain attached until KIFACE shutdown.
              state.shutdown_attached_menu = menu_bar_insert > 0 ? inserted_bar_menu : 0;
              state.shutdown_attached_submenu = menu_bar_insert > 0 ? shutdown_attached_submenu : 0;
              const int32_t menu_bar_count_after_insert =
                  menu_bar_insert > 0 ? state.host->ui_menu_bar_get_menu_count(menu_bar) : -1;
              const uint64_t first_bar_menu =
                  menu_bar_count_after_insert > 0 ? state.host->ui_menu_bar_get_menu(menu_bar, 0) : 0;
              const int32_t first_bar_menu_item_count =
                  first_bar_menu ? state.host->ui_menu_get_item_count(first_bar_menu) : -1;
              const int32_t first_bar_menu_label_set =
                  menu_bar_insert > 0 ? state.host->ui_menu_bar_set_label(menu_bar, 0, "KUA First Renamed") : -1;
              char first_bar_menu_label[96]{};
              const int32_t first_bar_menu_label_get =
                  menu_bar_insert > 0 ? state.host->ui_menu_bar_get_label(menu_bar, 0, first_bar_menu_label,
                                                                          sizeof(first_bar_menu_label))
                                      : -1;

              const int menu_ops_ok =
                  menu_bar_count_before >= 0 && menu_item > 0 && menu_attached > 0 && duplicate_menu_append == -1 &&
                  duplicate_menu_insert == -1 && menu_bar_count_after_append == menu_bar_count_before + 1 &&
                  attached_menu && attached_menu_item_count == 1 && menu_bar_label_read > 0 &&
                  std::strcmp(menu_bar_label, "KUA Smoke") == 0 && append_submenu_snapshot_ok && radio_snapshot_ok &&
                  normal_snapshot_ok && separator_snapshot_ok && check_snapshot_ok && short_buffer_unchanged &&
                  invalid_index_unchanged && menu_bar_label_set > 0 && renamed_menu_bar_label_read > 0 &&
                  std::strcmp(renamed_menu_bar_label, "KUA Smoke Renamed") == 0 && menu_bar_label_restore > 0 &&
                  menu_radio_insert > 0 && menu_toggle_append > 0 && menu_separator_append > 0 &&
                  menu_separator_insert > 0 && menu_item_count_built == 5 && menu_toggle_disable > 0 &&
                  menu_toggle_disabled == 0 && menu_toggle_enable > 0 && menu_toggle_enabled == 1 &&
                  menu_toggle_check > 0 && menu_toggle_checked == 1 && menu_toggle_uncheck > 0 &&
                  menu_toggle_unchecked == 0 && menu_toggle_set_label > 0 && menu_toggle_get_label > 0 &&
                  std::strcmp(menu_toggle_label, "KUA toggle revised") == 0 && menu_toggle_delete > 0 &&
                  menu_item_count_after_delete == 4 && submenu_ops_ok && menu_replace_ops_ok &&
                  menu_replace_invalids_ok && menu_replace_cleanup_ok && menu_bar_insert > 0 &&
                  menu_bar_count_after_insert == menu_bar_count_after_append + 1 && first_bar_menu &&
                  first_bar_menu_item_count == 1 && first_bar_menu_label_set > 0 && first_bar_menu_label_get > 0 &&
                  std::strcmp(first_bar_menu_label, "KUA First Renamed") == 0;

              int menu_callback_count = 0;
              const uint64_t menu_binding =
                  menu_attached > 0
                      ? state.host->ui_menu_bind(frame_window, smoke_menu_id, &on_menu_command, &menu_callback_count)
                      : 0;
              int menu_dispatch_ok = 1;
#if defined(KUA_SMOKE_WITH_WX)
              auto* editor_frame = dynamic_cast<wxFrame*>(static_cast<wxWindow*>(context->frame));
              wxMenuBar* native_menu_bar = editor_frame ? editor_frame->GetMenuBar() : nullptr;
              const int native_menu_count = native_menu_bar ? native_menu_bar->GetMenuCount() : 0;
              wxMenu* source_menu = native_menu_count > 0 ? native_menu_bar->GetMenu(native_menu_count - 1) : nullptr;
              bool menu_event_processed = false; if (editor_frame && source_menu && menu_binding) {
                  wxCommandEvent menu_event(wxEVT_MENU, smoke_menu_id);
                  menu_event.SetEventObject(source_menu);
                  menu_event_processed = editor_frame->GetEventHandler()->ProcessEvent(menu_event);
              } menu_dispatch_ok = menu_event_processed && menu_callback_count == 1 ? 1 : 0;
#endif
              const int32_t menu_unbound = menu_binding ? state.host->ui_menu_unbind(menu_binding) : -1;
              const int32_t menu_bar_remove =
                  menu_bar_count_after_insert > 0
                      ? state.host->ui_menu_bar_remove(menu_bar, static_cast<uint32_t>(menu_bar_count_after_insert - 1))
                      : -1;
              const int32_t menu_bar_count_after_remove =
                  menu_bar_remove > 0 ? state.host->ui_menu_bar_get_menu_count(menu_bar) : -1;
              const int32_t removed_menu_destroy = menu_bar_remove > 0 ? state.host->ui_menu_destroy(menu) : -1;
              const int32_t removed_menu_stale = state.host->ui_menu_get_item_count(menu);
              const int32_t attached_inserted_menu_destroy_rejected =
                  first_bar_menu ? state.host->ui_menu_destroy(first_bar_menu) : -2;
              const bool menu_lifetime_ok =
                  disposable_menu_destroy > 0 && disposable_menu_stale == -1 && menu_owner_destroy_ok &&
                  attached_menu_destroy_rejected == -1 && menu_bar_remove > 0 &&
                  menu_bar_count_after_remove == menu_bar_count_after_insert - 1 && removed_menu_destroy > 0 &&
                  removed_menu_stale == -1 && attached_inserted_menu_destroy_rejected == -1;

              result.menu = menu; result.menu_attached = menu_attached;
              result.shutdown_detached_item = shutdown_detached_item; result.menu_ops_ok = menu_ops_ok;
              result.menu_replace_ops_ok = menu_replace_ops_ok;
              result.menu_replace_invalids_ok = menu_replace_invalids_ok;
              result.menu_replace_cleanup_ok = menu_replace_cleanup_ok;
              result.menu_owner_destroy_ok = menu_owner_destroy_ok; result.menu_lifetime_ok = menu_lifetime_ok;
              result.menu_binding = menu_binding; result.menu_callback_count = menu_callback_count;
              result.menu_dispatch_ok = menu_dispatch_ok; result.menu_unbound = menu_unbound; return result;
}

} // namespace kua::smoke

    char menu_snapshot_diagnostics[512]{};
    std::snprintf(menu_snapshot_diagnostics, sizeof(menu_snapshot_diagnostics),
                  "submenu=%d|radio=%d|normal=%d|separator=%d|check=%d|short=%d|invalid=%d|"
                  "sub_result=%d|sub_id=%d|sub_kind=%u|sub_enabled=%d|sub_checked=%d|sub_has_submenu=%d|"
                  "sub_label=%s|sub_help=%s|sep_result=%d|sep_kind=%u|sep_checked=%d|sep_submenu=%d|"
                  "sep_label=%s|sep_help=%s",
                  append_submenu_snapshot_ok ? 1 : 0, radio_snapshot_ok ? 1 : 0, normal_snapshot_ok ? 1 : 0,
                  separator_snapshot_ok ? 1 : 0, check_snapshot_ok ? 1 : 0, short_buffer_unchanged ? 1 : 0,
                  invalid_index_unchanged ? 1 : 0, append_submenu_snapshot_result, append_submenu_snapshot_id,
                  append_submenu_snapshot_kind, append_submenu_snapshot_enabled, append_submenu_snapshot_checked,
                  append_submenu_snapshot_has_submenu, append_submenu_snapshot_label, append_submenu_snapshot_help,
                  separator_snapshot_result, separator_snapshot_kind, separator_snapshot_checked,
                  separator_snapshot_submenu, separator_snapshot_label, separator_snapshot_help);
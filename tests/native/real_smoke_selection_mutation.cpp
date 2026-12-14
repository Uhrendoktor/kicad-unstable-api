#include "real_smoke_test_support.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/string.h>
#include <eda_draw_frame.h>
#include <eda_item.h>
#include <pcb_base_frame.h>
#include <board.h>
#include <board_item.h>
#include <footprint.h>
#include <pcb_group.h>
#include <pcb_track.h>
#include <zone.h>
#include <schematic.h>
#include <sch_item.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#endif

namespace kua::smoke
{

bool run_selection_mutation_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t editor_frame,
                                  const char* document_uuid, const char* expected_document_uuid_value,
                                  const char* expected_sheet_path_value, bool prerequisites_ok, bool* document_focus_ok)
{
    const std::string expected_document_uuid = expected_document_uuid_value ? expected_document_uuid_value : "";
    const std::string expected_sheet_path = expected_sheet_path_value ? expected_sheet_path_value : "";
    bool fixture_ready = prerequisites_ok && state.host && context && context->frame && editor_frame && document_uuid &&
                         expected_document_uuid.size() == 36 && state.host->ui_selection_get_count(editor_frame) == 0;
    const int32_t document_modified_before =
        state.host && editor_frame ? state.host->ui_document_is_modified(editor_frame) : -1;
    std::string item_uuid;
    bool native_item_found = false;

#if defined(KUA_SMOKE_WITH_WX)
    EDA_ITEM* native_probe_item = nullptr;
    auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(context->frame);
    BOARD* native_board = nullptr;

    if (context->editor_kind == KUA_EDITOR_PCB) {
        auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
        native_board = pcb_frame->GetBoard();
        if (native_board) {
            // Use an item already owned by the live board. Constructing a
            // PCB_SHAPE here would import a hidden KIFACE constructor.
            const auto select_first = [&native_probe_item, &native_item_found, &item_uuid](const auto& items) {
                for (auto* candidate : items) {
                    if (candidate) {
                        native_probe_item = candidate;
                        native_item_found = true;
                        item_uuid = candidate->m_Uuid.AsStdString();
                        return true;
                    }
                }
                return false;
            };

            const bool board_has_child_item =
                select_first(native_board->Drawings()) || select_first(native_board->Footprints()) ||
                select_first(native_board->Tracks()) || select_first(native_board->Zones()) ||
                select_first(native_board->Groups());

            if (!board_has_child_item && fixture_ready) {
                // In an empty PCB project the board root is itself an EDA_ITEM
                // (class BOARD), and the earlier selection snapshot smoke uses
                // the same root object as its native probe.
                native_probe_item = native_board;
                native_item_found = true;
                item_uuid = native_board->m_Uuid.AsStdString();
            }

            fixture_ready = fixture_ready && native_item_found;
        } else {
            fixture_ready = false;
        }
    } else {
        auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
        if (schematic_screen) {
            for (SCH_ITEM* candidate : schematic_screen->Items().OfType(SCH_LOCATE_ANY_T)) {
                if (candidate) {
                    native_probe_item = candidate;
                    native_item_found = true;
                    item_uuid = native_probe_item->m_Uuid.AsStdString();
                    break;
                }
            }
        }

        // A newly-created root schematic may have no child SCH_ITEM yet.
        // Its current page is still a valid, document-scoped native item and
        // is handled by the production API's matching root-page fallback.
        if (!native_probe_item) {
            if (schematic) {
                const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
                if (!current_path.empty()) {
                    SCH_SHEET* current_sheet = current_path.at(current_path.size() - 1);
                    if (current_sheet) {
                        native_probe_item = current_sheet;
                        native_item_found = true;
                        item_uuid = current_sheet->m_Uuid.AsStdString();
                    }
                }
            }
        }

        if (!native_probe_item)
            fixture_ready = false;
    }
#else
    fixture_ready = false;
#endif

    const char* sheet_path = context && context->editor_kind == KUA_EDITOR_PCB ? "" : expected_sheet_path.c_str();
    const int32_t add_result =
        fixture_ready
            ? state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 1)
            : -1;
    const int32_t count_after_add = add_result > 0 ? state.host->ui_selection_get_count(editor_frame) : -1;
    bool native_flag_after_add = false;
#if defined(KUA_SMOKE_WITH_WX)
    native_flag_after_add = native_probe_item && native_probe_item->IsSelected();
#endif
    char selected_uuid[64]{};
    char selected_class[128]{};
    char selected_document[64]{};
    char selected_sheet[4096]{};
    const int32_t identity_result =
        add_result > 0
            ? state.host->ui_selection_get_item_identity(
                  editor_frame, 0, selected_uuid, sizeof(selected_uuid), selected_class, sizeof(selected_class),
                  selected_document, sizeof(selected_document), selected_sheet, sizeof(selected_sheet))
            : -1;
    const int32_t repeat_result =
        add_result > 0
            ? state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 1)
            : -1;
    const int32_t count_after_repeat = repeat_result > 0 ? state.host->ui_selection_get_count(editor_frame) : -1;
    const int32_t remove_result =
        repeat_result > 0
            ? state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 0)
            : -1;
    const int32_t count_after_remove = remove_result > 0 ? state.host->ui_selection_get_count(editor_frame) : -1;
    bool native_flag_after_remove = false;
#if defined(KUA_SMOKE_WITH_WX)
    native_flag_after_remove = native_probe_item && !native_probe_item->IsSelected();
#endif
    const int32_t readd_result =
        remove_result > 0
            ? state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 1)
            : -1;
    const int32_t clear_result =
        readd_result > 0 ? state.host->ui_selection_clear(editor_frame, document_uuid, sheet_path) : -1;
    const int32_t count_after_clear = clear_result > 0 ? state.host->ui_selection_get_count(editor_frame) : -1;
    const int32_t clear_empty_result =
        clear_result > 0 ? state.host->ui_selection_clear(editor_frame, document_uuid, sheet_path) : -1;
    const int32_t count_after_clear_empty =
        clear_empty_result > 0 ? state.host->ui_selection_get_count(editor_frame) : -1;
    bool native_flag_after_clear = false;
#if defined(KUA_SMOKE_WITH_WX)
    native_flag_after_clear = native_probe_item && !native_probe_item->IsSelected();
    const BOX2I native_focus_bounds = native_probe_item ? native_probe_item->GetBoundingBox() : BOX2I();
    const bool focus_bounds_usable = native_focus_bounds.IsValid() &&
                                     native_focus_bounds.GetLeft() < native_focus_bounds.GetRight() &&
                                     native_focus_bounds.GetTop() < native_focus_bounds.GetBottom();
#else
    const bool focus_bounds_usable = false;
#endif

    double focus_scale_before = 0.0;
    double focus_center_x_before = 0.0;
    double focus_center_y_before = 0.0;
    const int32_t focus_scale_read =
        state.host && editor_frame ? state.host->ui_view_get_scale(editor_frame, &focus_scale_before) : -1;
    const int32_t focus_center_read =
        state.host && editor_frame
            ? state.host->ui_view_get_center(editor_frame, &focus_center_x_before, &focus_center_y_before)
            : -1;
    const int32_t focus_result =
        fixture_ready && focus_bounds_usable && focus_scale_read > 0 && focus_center_read > 0
            ? state.host->ui_document_focus_item(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 0.12)
            : -1;

    double focus_viewport_left = 0.0;
    double focus_viewport_top = 0.0;
    double focus_viewport_right = 0.0;
    double focus_viewport_bottom = 0.0;
    const int32_t focus_viewport_read =
        focus_result > 0 ? state.host->ui_view_get_viewport(editor_frame, &focus_viewport_left, &focus_viewport_top,
                                                            &focus_viewport_right, &focus_viewport_bottom)
                         : -1;
    bool focus_viewport_contains_item = false;
#if defined(KUA_SMOKE_WITH_WX)
    if (native_probe_item && focus_viewport_read > 0) {
        const BOX2I bounds = native_probe_item->GetBoundingBox();
        focus_viewport_contains_item = bounds.IsValid() &&
                                       focus_viewport_left <= static_cast<double>(bounds.GetLeft()) + 1.0 &&
                                       focus_viewport_top <= static_cast<double>(bounds.GetTop()) + 1.0 &&
                                       focus_viewport_right >= static_cast<double>(bounds.GetRight()) - 1.0 &&
                                       focus_viewport_bottom >= static_cast<double>(bounds.GetBottom()) - 1.0;
    }
#endif
    const int32_t focus_selection_after =
        state.host && editor_frame ? state.host->ui_selection_get_count(editor_frame) : -1;

    const int32_t focus_restore_scale =
        focus_result > 0 ? state.host->ui_view_set_scale(editor_frame, focus_scale_before) : -1;
    const int32_t focus_restore_center =
        focus_result > 0 ? state.host->ui_view_set_center(editor_frame, focus_center_x_before, focus_center_y_before)
                         : -1;
    const int32_t focus_restore_refresh =
        focus_restore_scale > 0 && focus_restore_center > 0 ? state.host->ui_view_refresh(editor_frame) : -1;
    double focus_scale_restored = 0.0;
    double focus_center_x_restored = 0.0;
    double focus_center_y_restored = 0.0;
    const int32_t focus_scale_restored_read =
        focus_restore_refresh > 0 ? state.host->ui_view_get_scale(editor_frame, &focus_scale_restored) : -1;
    const int32_t focus_center_restored_read =
        focus_restore_refresh > 0
            ? state.host->ui_view_get_center(editor_frame, &focus_center_x_restored, &focus_center_y_restored)
            : -1;
    const bool focus_view_restored = focus_scale_restored_read > 0 && focus_center_restored_read > 0 &&
                                     std::abs(focus_scale_restored - focus_scale_before) <=
                                         std::max(1.0e-9, std::abs(focus_scale_before) * 1.0e-9) &&
                                     std::abs(focus_center_x_restored - focus_center_x_before) <= 1.0 &&
                                     std::abs(focus_center_y_restored - focus_center_y_before) <= 1.0;

    const char* wrong_document_uuid = "00000000-0000-0000-0000-000000000000";
    const std::string wrong_sheet_path = expected_sheet_path + "/00000000-0000-0000-0000-000000000000";
    const int32_t focus_invalid_document =
        state.host->ui_document_focus_item(editor_frame, wrong_document_uuid, sheet_path, item_uuid.c_str(), 0.12);
    const int32_t focus_invalid_handle =
        state.host->ui_document_focus_item(0, document_uuid, sheet_path, item_uuid.c_str(), 0.12);
    const int32_t focus_invalid_uuid =
        state.host->ui_document_focus_item(editor_frame, document_uuid, sheet_path, "not-a-uuid", 0.12);
    const int32_t focus_invalid_margin =
        state.host->ui_document_focus_item(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 0.5);
    const int32_t focus_invalid_non_finite = state.host->ui_document_focus_item(
        editor_frame, document_uuid, sheet_path, item_uuid.c_str(), std::numeric_limits<double>::quiet_NaN());
    const int32_t focus_missing_item =
        state.host->ui_document_focus_item(editor_frame, document_uuid, sheet_path, wrong_document_uuid, 0.12);
    int32_t focus_invalid_sheet = -1;
    if (context && context->editor_kind == KUA_EDITOR_PCB) {
        focus_invalid_sheet =
            state.host->ui_document_focus_item(editor_frame, document_uuid, "not-empty", item_uuid.c_str(), 0.12);
    } else {
        focus_invalid_sheet = state.host->ui_document_focus_item(editor_frame, document_uuid, wrong_sheet_path.c_str(),
                                                                 item_uuid.c_str(), 0.12);
    }
    const bool focus_invalids_ok = focus_invalid_document == -1 && focus_invalid_handle == -1 &&
                                   focus_invalid_uuid == -1 && focus_invalid_margin == -1 &&
                                   focus_invalid_non_finite == -1 && focus_invalid_sheet == -1 &&
                                   focus_missing_item == 0;
    double focus_center_x_after_invalid = 0.0;
    double focus_center_y_after_invalid = 0.0;
    double focus_scale_after_invalid = 0.0;
    const int32_t focus_center_after_invalid_read =
        state.host->ui_view_get_center(editor_frame, &focus_center_x_after_invalid, &focus_center_y_after_invalid);
    const int32_t focus_scale_after_invalid_read =
        state.host->ui_view_get_scale(editor_frame, &focus_scale_after_invalid);
    const bool focus_invalid_view_unchanged = focus_center_after_invalid_read > 0 &&
                                              focus_scale_after_invalid_read > 0 &&
                                              std::abs(focus_center_x_after_invalid - focus_center_x_restored) <= 1.0 &&
                                              std::abs(focus_center_y_after_invalid - focus_center_y_restored) <= 1.0 &&
                                              std::abs(focus_scale_after_invalid - focus_scale_restored) <=
                                                  std::max(1.0e-9, std::abs(focus_scale_restored) * 1.0e-9);
    const int32_t focus_selection_after_invalid = state.host->ui_selection_get_count(editor_frame);
    const int32_t document_modified_after =
        state.host && editor_frame ? state.host->ui_document_is_modified(editor_frame) : -1;
    const bool document_modified_unchanged =
        document_modified_before >= 0 && document_modified_after == document_modified_before;
    const bool focus_ok = focus_result == 1 && focus_bounds_usable && focus_viewport_read > 0 &&
                          focus_viewport_contains_item && focus_selection_after == 0 && focus_view_restored &&
                          focus_invalids_ok && focus_invalid_view_unchanged && focus_selection_after_invalid == 0 &&
                          document_modified_unchanged;
    if (document_focus_ok)
        *document_focus_ok = focus_ok;
    const int32_t invalid_document =
        state.host->ui_selection_set_item_selected(editor_frame, wrong_document_uuid, sheet_path, item_uuid.c_str(), 1);
    const int32_t invalid_handle =
        state.host->ui_selection_set_item_selected(0, document_uuid, sheet_path, item_uuid.c_str(), 1);
    const int32_t invalid_value =
        state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, item_uuid.c_str(), 2);
    const int32_t missing_item =
        state.host->ui_selection_set_item_selected(editor_frame, document_uuid, sheet_path, wrong_document_uuid, 1);
    const int32_t invalid_clear_document =
        state.host->ui_selection_clear(editor_frame, wrong_document_uuid, sheet_path);
    const int32_t invalid_clear_handle = state.host->ui_selection_clear(0, document_uuid, sheet_path);
    int32_t invalid_sheet = -1;
    int32_t invalid_clear_sheet = -1;
    if (context && context->editor_kind == KUA_EDITOR_PCB) {
        invalid_sheet =
            state.host->ui_selection_set_item_selected(editor_frame, document_uuid, "not-empty", item_uuid.c_str(), 1);
        invalid_clear_sheet = state.host->ui_selection_clear(editor_frame, document_uuid, "not-empty");
    } else {
        invalid_sheet = state.host->ui_selection_set_item_selected(editor_frame, document_uuid,
                                                                   wrong_sheet_path.c_str(), item_uuid.c_str(), 1);
        invalid_clear_sheet = state.host->ui_selection_clear(editor_frame, document_uuid, wrong_sheet_path.c_str());
    }

    const bool invalids_ok = invalid_document == -1 && invalid_handle == -1 && invalid_value == -1 &&
                             invalid_sheet == -1 && missing_item == 0 && invalid_clear_document == -1 &&
                             invalid_clear_handle == -1 && invalid_clear_sheet == -1;
    const bool result =
        fixture_ready && add_result == 1 && count_after_add == 1 && identity_result == 1 &&
        std::string(selected_uuid) == item_uuid && std::string(selected_document) == expected_document_uuid &&
        std::string(selected_sheet) == expected_sheet_path && native_flag_after_add && repeat_result == 1 &&
        count_after_repeat == 1 && remove_result == 1 && count_after_remove == 0 && native_flag_after_remove &&
        readd_result == 1 && clear_result == 1 && count_after_clear == 0 && native_flag_after_clear &&
        clear_empty_result == 1 && count_after_clear_empty == 0 && document_modified_unchanged && invalids_ok &&
        state.host->ui_selection_get_count(editor_frame) == 0;

    const int32_t initial_selection_count =
        state.host && editor_frame ? state.host->ui_selection_get_count(editor_frame) : -1;
    char details[1400]{};
    std::snprintf(details, sizeof(details),
                  "fixture=%d|item_found=%d|initial_count=%d|add=%d|count_add=%d|flag_add=%d|identity=%d|"
                  "repeat=%d|count_repeat=%d|remove=%d|count_remove=%d|flag_remove=%d|readd=%d|clear=%d|"
                  "count_clear=%d|flag_clear=%d|clear_empty=%d|count_clear_empty=%d|"
                  "focus=%d|focus_bounds=%d|focus_viewport=%d|focus_contains=%d|focus_selection=%d|"
                  "focus_restore=%d|focus_invalids=%d|focus_invalid_view_unchanged=%d|"
                  "focus_modified_unchanged=%d|document_modified_before=%d|document_modified_after=%d|"
                  "modified_unchanged=%d|invalids=%d",
                  fixture_ready ? 1 : 0, native_item_found ? 1 : 0, initial_selection_count, add_result,
                  count_after_add, native_flag_after_add ? 1 : 0, identity_result, repeat_result, count_after_repeat,
                  remove_result, count_after_remove, native_flag_after_remove ? 1 : 0, readd_result, clear_result,
                  count_after_clear, native_flag_after_clear ? 1 : 0, clear_empty_result, count_after_clear_empty,
                  focus_result, focus_bounds_usable ? 1 : 0, focus_viewport_read, focus_viewport_contains_item ? 1 : 0,
                  focus_selection_after, focus_view_restored ? 1 : 0, focus_invalids_ok ? 1 : 0,
                  focus_invalid_view_unchanged ? 1 : 0, focus_ok ? 1 : 0, document_modified_before,
                  document_modified_after, document_modified_unchanged ? 1 : 0, invalids_ok ? 1 : 0);
    record(result ? "selection-mutation-ready" : "selection-mutation-failed",
           context ? context->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN), details);
    return result;
}

} // namespace kua::smoke

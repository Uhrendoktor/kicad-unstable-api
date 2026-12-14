#include "real_smoke_test_support.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <vector>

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
#include <view/view.h>
#include <view/view_item.h>
#endif

namespace kua::smoke
{

bool run_selection_mutation_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t editor_frame,
                                  const char* document_uuid, const char* expected_document_uuid_value,
                                  const char* expected_sheet_path_value, bool prerequisites_ok, bool* document_focus_ok,
                                  bool* document_focus_items_ok, bool* canvas_item_candidate_ok)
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
    std::vector<EDA_ITEM*> native_focus_items;
    EDA_ITEM* native_probe_item = nullptr;
    auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(context->frame);
    BOARD* native_board = nullptr;
    const auto has_usable_focus_bounds = [](const EDA_ITEM* item) {
        if (!item)
            return false;
        const BOX2I bounds = item->GetBoundingBox();
        return bounds.IsValid() && bounds.GetLeft() < bounds.GetRight() && bounds.GetTop() < bounds.GetBottom();
    };
    const auto add_focus_item = [&native_focus_items, &native_probe_item, &native_item_found, &item_uuid,
                                 &has_usable_focus_bounds](EDA_ITEM* candidate) {
        if (!candidate || !has_usable_focus_bounds(candidate))
            return;
        if (std::find(native_focus_items.begin(), native_focus_items.end(), candidate) == native_focus_items.end())
            native_focus_items.push_back(candidate);
        if (!native_probe_item) {
            native_probe_item = candidate;
            native_item_found = true;
            item_uuid = candidate->m_Uuid.AsStdString();
        }
    };

    if (context->editor_kind == KUA_EDITOR_PCB) {
        auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
        native_board = pcb_frame->GetBoard();
        if (native_board) {
            // Use existing fixture items with native geometric bounds. Constructing
            // a PCB_SHAPE here would import a hidden KIFACE constructor.
            const auto collect_items = [&add_focus_item](const auto& items) {
                for (auto* candidate : items)
                    add_focus_item(candidate);
                return true;
            };

            const bool board_has_child_item =
                collect_items(native_board->Drawings()) && collect_items(native_board->Footprints()) &&
                collect_items(native_board->Tracks()) && collect_items(native_board->Zones()) &&
                collect_items(native_board->Groups());

            if (native_focus_items.empty() && fixture_ready) {
                // An empty board is still a document item for single-focus
                // compatibility, but it does not satisfy multi-item focus.
                native_probe_item = native_board;
                native_item_found = true;
                item_uuid = native_board->m_Uuid.AsStdString();
            }

            (void)board_has_child_item;
            fixture_ready = fixture_ready && native_item_found;
        } else {
            fixture_ready = false;
        }
    } else {
        auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
        if (schematic_screen) {
            for (SCH_ITEM* candidate : schematic_screen->Items().OfType(SCH_LOCATE_ANY_T))
                add_focus_item(candidate);
        }

        // A newly-created root schematic may have no child SCH_ITEM yet.
        // Its current page is still a valid, document-scoped native item and
        // is handled by the production API's matching root-page fallback.
        if (!native_probe_item && schematic) {
            const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
            if (!current_path.empty()) {
                SCH_SHEET* current_sheet = current_path.at(current_path.size() - 1);
                add_focus_item(current_sheet);
                if (!native_probe_item && current_sheet) {
                    native_probe_item = current_sheet;
                    native_item_found = true;
                    item_uuid = current_sheet->m_Uuid.AsStdString();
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

    std::vector<std::string> focus_item_uuids;
    bool focus_items_bounds_usable = false;
    double focus_items_left = std::numeric_limits<double>::max();
    double focus_items_top = std::numeric_limits<double>::max();
    double focus_items_right = std::numeric_limits<double>::lowest();
    double focus_items_bottom = std::numeric_limits<double>::lowest();
#if defined(KUA_SMOKE_WITH_WX)
    std::vector<EDA_ITEM*> focus_items_for_bounds;
    for (EDA_ITEM* candidate : native_focus_items) {
        if (!candidate)
            continue;
        const std::string candidate_uuid = candidate->m_Uuid.AsStdString();
        if (candidate_uuid.empty() ||
            std::find(focus_item_uuids.begin(), focus_item_uuids.end(), candidate_uuid) != focus_item_uuids.end())
            continue;
        focus_item_uuids.push_back(candidate_uuid);
        focus_items_for_bounds.push_back(candidate);
        if (focus_item_uuids.size() == 2)
            break;
    }

    focus_items_bounds_usable = focus_items_for_bounds.size() == 2;
    for (const EDA_ITEM* candidate : focus_items_for_bounds) {
        const BOX2I bounds = candidate ? candidate->GetBoundingBox() : BOX2I();
        if (!bounds.IsValid() || bounds.GetLeft() >= bounds.GetRight() || bounds.GetTop() >= bounds.GetBottom()) {
            focus_items_bounds_usable = false;
            break;
        }
        focus_items_left = std::min(focus_items_left, static_cast<double>(bounds.GetLeft()));
        focus_items_top = std::min(focus_items_top, static_cast<double>(bounds.GetTop()));
        focus_items_right = std::max(focus_items_right, static_cast<double>(bounds.GetRight()));
        focus_items_bottom = std::max(focus_items_bottom, static_cast<double>(bounds.GetBottom()));
    }
#endif

    const char* focus_items_values[2] = {
        focus_item_uuids.size() > 0 ? focus_item_uuids[0].c_str() : nullptr,
        focus_item_uuids.size() > 1 ? focus_item_uuids[1].c_str() : nullptr,
    };
    double focus_items_scale_before = 0.0;
    double focus_items_center_x_before = 0.0;
    double focus_items_center_y_before = 0.0;
    const int32_t focus_items_scale_read = state.host->ui_view_get_scale(editor_frame, &focus_items_scale_before);
    const int32_t focus_items_center_read =
        state.host->ui_view_get_center(editor_frame, &focus_items_center_x_before, &focus_items_center_y_before);
    const int32_t focus_items_result =
        focus_items_bounds_usable && focus_items_scale_read > 0 && focus_items_center_read > 0 &&
                state.host->ui_document_focus_items
            ? state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, focus_items_values, 2, 0.12)
            : -1;

    double focus_items_viewport_left = 0.0;
    double focus_items_viewport_top = 0.0;
    double focus_items_viewport_right = 0.0;
    double focus_items_viewport_bottom = 0.0;
    const int32_t focus_items_viewport_read =
        focus_items_result > 0
            ? state.host->ui_view_get_viewport(editor_frame, &focus_items_viewport_left, &focus_items_viewport_top,
                                               &focus_items_viewport_right, &focus_items_viewport_bottom)
            : -1;
    const bool focus_items_viewport_contains_union =
        focus_items_viewport_read > 0 && focus_items_viewport_left <= focus_items_left + 1.0 &&
        focus_items_viewport_top <= focus_items_top + 1.0 && focus_items_viewport_right >= focus_items_right - 1.0 &&
        focus_items_viewport_bottom >= focus_items_bottom - 1.0;
    const char* duplicate_focus_items[2] = {focus_items_values[0], focus_items_values[0]};
    const int32_t focus_items_duplicate_result =
        focus_items_result > 0 ? state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path,
                                                                     duplicate_focus_items, 2, 0.12)
                               : -1;
    const int32_t focus_items_restore_scale =
        focus_items_result > 0 ? state.host->ui_view_set_scale(editor_frame, focus_items_scale_before) : -1;
    const int32_t focus_items_restore_center =
        focus_items_result > 0
            ? state.host->ui_view_set_center(editor_frame, focus_items_center_x_before, focus_items_center_y_before)
            : -1;
    const int32_t focus_items_restore_refresh = focus_items_restore_scale > 0 && focus_items_restore_center > 0
                                                    ? state.host->ui_view_refresh(editor_frame)
                                                    : -1;

    const char* missing_focus_item = "00000000-0000-0000-0000-000000000000";
    const char* missing_focus_items[2] = {focus_items_values[0], missing_focus_item};
    const char* null_focus_item[2] = {focus_items_values[0], nullptr};
    const char* malformed_focus_items[2] = {"not-a-uuid", focus_items_values[1]};
    const int32_t focus_items_missing_single =
        focus_items_values[0]
            ? state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, &missing_focus_item, 1, 0.12)
            : -1;
    const int32_t focus_items_missing_mixed =
        focus_items_values[0]
            ? state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, missing_focus_items, 2, 0.12)
            : -1;
    const int32_t focus_items_invalid_handle =
        state.host->ui_document_focus_items(0, document_uuid, sheet_path, focus_items_values, 2, 0.12);
    const int32_t focus_items_invalid_document =
        state.host->ui_document_focus_items(editor_frame, wrong_document_uuid, sheet_path, focus_items_values, 2, 0.12);
    const int32_t focus_items_invalid_uuid =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, malformed_focus_items, 2, 0.12);
    const int32_t focus_items_invalid_null_entry =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, null_focus_item, 2, 0.12);
    const int32_t focus_items_invalid_null_array =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, nullptr, 2, 0.12);
    const int32_t focus_items_invalid_empty =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, focus_items_values, 0, 0.12);
    const int32_t focus_items_invalid_too_many =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, focus_items_values, 257, 0.12);
    const int32_t focus_items_invalid_margin =
        state.host->ui_document_focus_items(editor_frame, document_uuid, sheet_path, focus_items_values, 2, 0.5);
    const int32_t focus_items_invalid_non_finite = state.host->ui_document_focus_items(
        editor_frame, document_uuid, sheet_path, focus_items_values, 2, std::numeric_limits<double>::quiet_NaN());
    int32_t focus_items_invalid_sheet = -1;
    if (context && context->editor_kind == KUA_EDITOR_PCB) {
        focus_items_invalid_sheet =
            state.host->ui_document_focus_items(editor_frame, document_uuid, "not-empty", focus_items_values, 2, 0.12);
    } else {
        focus_items_invalid_sheet = state.host->ui_document_focus_items(
            editor_frame, document_uuid, wrong_sheet_path.c_str(), focus_items_values, 2, 0.12);
    }
    const bool focus_items_invalids_ok =
        focus_items_missing_single == 0 && focus_items_missing_mixed == 0 && focus_items_invalid_handle == -1 &&
        focus_items_invalid_document == -1 && focus_items_invalid_uuid == -1 && focus_items_invalid_null_entry == -1 &&
        focus_items_invalid_null_array == -1 && focus_items_invalid_empty == -1 && focus_items_invalid_too_many == -1 &&
        focus_items_invalid_margin == -1 && focus_items_invalid_non_finite == -1 && focus_items_invalid_sheet == -1;
    double focus_items_scale_after_invalid = 0.0;
    double focus_items_center_x_after_invalid = 0.0;
    double focus_items_center_y_after_invalid = 0.0;
    const int32_t focus_items_scale_after_invalid_read =
        state.host->ui_view_get_scale(editor_frame, &focus_items_scale_after_invalid);
    const int32_t focus_items_center_after_invalid_read = state.host->ui_view_get_center(
        editor_frame, &focus_items_center_x_after_invalid, &focus_items_center_y_after_invalid);
    const bool focus_items_view_restored =
        focus_items_restore_refresh > 0 && focus_items_scale_after_invalid_read > 0 &&
        focus_items_center_after_invalid_read > 0 &&
        std::abs(focus_items_scale_after_invalid - focus_items_scale_before) <=
            std::max(1.0e-9, std::abs(focus_items_scale_before) * 1.0e-9) &&
        std::abs(focus_items_center_x_after_invalid - focus_items_center_x_before) <= 1.0 &&
        std::abs(focus_items_center_y_after_invalid - focus_items_center_y_before) <= 1.0;
    const int32_t focus_items_selection_after = state.host->ui_selection_get_count(editor_frame);
    const int32_t focus_items_modified_after = state.host->ui_document_is_modified(editor_frame);
    const bool focus_items_state_unchanged = focus_items_selection_after == 0 && document_modified_before >= 0 &&
                                             focus_items_modified_after == document_modified_before;
    const bool focus_items_ok = focus_items_result == 1 && focus_items_bounds_usable &&
                                focus_items_viewport_contains_union && focus_items_duplicate_result == 1 &&
                                focus_items_invalids_ok && focus_items_view_restored && focus_items_state_unchanged;

    if (document_focus_items_ok)
        *document_focus_items_ok = focus_items_ok;

    bool candidate_query_ok = false;
    bool candidate_positive = false;
    bool candidate_no_hit = false;
    bool candidate_invalids = false;
    uint32_t candidate_view_items = 0;
    uint32_t candidate_model_items = 0;
    uint32_t candidate_geometry_hits = 0;
    uint32_t candidate_match_count = 0;
    int32_t candidate_last_result = -99;
    int32_t candidate_sample_x = 0;
    int32_t candidate_sample_y = 0;
    // Exercise native HitTest() with a practical IU tolerance: exact points on every
    // model item's narrow geometry are not guaranteed to lie on a coarse bbox sample.
    constexpr int32_t kCandidateProbeAccuracyIu = 10000;
#if defined(KUA_SMOKE_WITH_WX)
    if (context && context->view && state.host && state.host->ui_canvas_query_unique_item_candidate) {
        auto* native_view = static_cast<KIGFX::VIEW*>(context->view);
        const auto collect_native_hits = [native_view, &candidate_view_items, &candidate_model_items,
                                          &candidate_geometry_hits](const VECTOR2I& point, int32_t accuracy,
                                                                    std::vector<const EDA_ITEM*>* hit_items,
                                                                    std::vector<int32_t>* hit_layers) {
            if (!native_view || !hit_items || !hit_layers || accuracy < 0)
                return false;

            const int64_t x = point.x;
            const int64_t y = point.y;
            const int64_t radius = accuracy;
            const int64_t minimum = std::numeric_limits<int32_t>::min();
            const int64_t maximum = std::numeric_limits<int32_t>::max();
            if (x - radius < minimum || x + radius > maximum || y - radius < minimum || y + radius > maximum)
                return false;

            const BOX2I query_bounds =
                BOX2I::ByCorners(VECTOR2I(static_cast<int32_t>(x - radius), static_cast<int32_t>(y - radius)),
                                 VECTOR2I(static_cast<int32_t>(x + radius), static_cast<int32_t>(y + radius)));
            std::vector<KIGFX::VIEW::LAYER_ITEM_PAIR> native_candidates;
            native_view->Query(query_bounds, native_candidates);
            for (const KIGFX::VIEW::LAYER_ITEM_PAIR& native_candidate : native_candidates) {
                ++candidate_view_items;
                const KIGFX::VIEW_ITEM* view_item = native_candidate.first;
                if (!view_item || (!view_item->IsSCH_ITEM() && !view_item->IsBOARD_ITEM()))
                    continue;

                ++candidate_model_items;
                const EDA_ITEM* item = static_cast<const EDA_ITEM*>(view_item);
                if (std::find(hit_items->begin(), hit_items->end(), item) != hit_items->end())
                    continue;

                if (item->HitTest(point, accuracy)) {
                    ++candidate_geometry_hits;
                    hit_items->push_back(item);
                    hit_layers->push_back(native_candidate.second);
                }
            }

            return true;
        };

        bool positive_query_ok = false;
        int32_t positive_point_x = 0;
        int32_t positive_point_y = 0;
        uint32_t expected_candidate_count = 0;
        const EDA_ITEM* expected_unique_item = nullptr;
        int32_t expected_unique_layer = -1;

        for (const EDA_ITEM* source_item : native_focus_items) {
            if (!source_item)
                continue;

            const BOX2I bounds = source_item->GetBoundingBox();
            if (!bounds.IsValid() || bounds.GetLeft() >= bounds.GetRight() || bounds.GetTop() >= bounds.GetBottom())
                continue;

            const int64_t left_edge = bounds.GetLeft();
            const int64_t top_edge = bounds.GetTop();
            const int64_t width = static_cast<int64_t>(bounds.GetRight()) - left_edge;
            const int64_t height = static_cast<int64_t>(bounds.GetBottom()) - top_edge;
            for (int32_t x_step = 1; x_step <= 5 && !positive_query_ok; ++x_step) {
                for (int32_t y_step = 1; y_step <= 5 && !positive_query_ok; ++y_step) {
                    const int64_t sample_x = left_edge + width * x_step / 6;
                    const int64_t sample_y = top_edge + height * y_step / 6;
                    if (sample_x < std::numeric_limits<int32_t>::min() + 2LL ||
                        sample_x > std::numeric_limits<int32_t>::max() - 2LL ||
                        sample_y < std::numeric_limits<int32_t>::min() + 2LL ||
                        sample_y > std::numeric_limits<int32_t>::max() - 2LL)
                        continue;

                    const VECTOR2I point(static_cast<int32_t>(sample_x), static_cast<int32_t>(sample_y));
                    std::vector<const EDA_ITEM*> expected_hits;
                    std::vector<int32_t> expected_layers;
                    if (!collect_native_hits(point, kCandidateProbeAccuracyIu, &expected_hits, &expected_layers) ||
                        expected_hits.empty())
                        continue;

                    char output_uuid[128] = "uuid-sentinel";
                    char output_class[128] = "class-sentinel";
                    char output_document[128] = "document-sentinel";
                    char output_sheet[256] = "sheet-sentinel";
                    int32_t output_layer = -71;
                    int32_t output_has_bounds = -72;
                    double output_left = -73.0;
                    double output_top = -74.0;
                    double output_right = -75.0;
                    double output_bottom = -76.0;
                    uint32_t output_count = 0xabcdefu;
                    const int32_t query_result = state.host->ui_canvas_query_unique_item_candidate(
                        editor_frame, static_cast<double>(point.x), static_cast<double>(point.y),
                        kCandidateProbeAccuracyIu, output_uuid,
                        sizeof(output_uuid), output_class, sizeof(output_class), output_document,
                        sizeof(output_document), output_sheet, sizeof(output_sheet), &output_layer, &output_has_bounds,
                        &output_left, &output_top, &output_right, &output_bottom, &output_count);

                    candidate_last_result = query_result;
                    candidate_match_count = output_count;
                    bool query_matches_native = false;
                    if (expected_hits.size() == 1) {
                        const EDA_ITEM* expected_item = expected_hits.front();
                        const wxScopedCharBuffer expected_class_utf8 = expected_item->GetClass().utf8_str();
                        const std::string expected_class = expected_class_utf8.data() ? expected_class_utf8.data() : "";
                        const BOX2I expected_bounds = expected_item->GetBoundingBox();
                        const int32_t expected_has_bounds = expected_bounds.IsValid() ? 1 : 0;
                        const double expected_left =
                            expected_has_bounds ? static_cast<double>(expected_bounds.GetLeft()) : 0.0;
                        const double expected_top =
                            expected_has_bounds ? static_cast<double>(expected_bounds.GetTop()) : 0.0;
                        const double expected_right =
                            expected_has_bounds ? static_cast<double>(expected_bounds.GetRight()) : 0.0;
                        const double expected_bottom =
                            expected_has_bounds ? static_cast<double>(expected_bounds.GetBottom()) : 0.0;
                        query_matches_native =
                            query_result == 1 && output_count == 1 &&
                            output_uuid == expected_item->m_Uuid.AsStdString() && output_class == expected_class &&
                            output_document == expected_document_uuid && output_sheet == expected_sheet_path &&
                            output_layer == expected_layers.front() && output_has_bounds == expected_has_bounds &&
                            std::abs(output_left - expected_left) <= 1.0 &&
                            std::abs(output_top - expected_top) <= 1.0 &&
                            std::abs(output_right - expected_right) <= 1.0 &&
                            std::abs(output_bottom - expected_bottom) <= 1.0;
                        if (query_matches_native) {
                            expected_unique_item = expected_item;
                            expected_unique_layer = expected_layers.front();
                        }
                    } else {
                        query_matches_native = query_result == 2 && output_count == expected_hits.size() &&
                                               std::string(output_uuid) == "uuid-sentinel" &&
                                               std::string(output_class) == "class-sentinel" &&
                                               std::string(output_document) == "document-sentinel" &&
                                               std::string(output_sheet) == "sheet-sentinel" && output_layer == -71 &&
                                               output_has_bounds == -72 && output_left == -73.0 &&
                                               output_top == -74.0 && output_right == -75.0 && output_bottom == -76.0;
                    }

                    if (query_matches_native) {
                        positive_query_ok = true;
                        positive_point_x = point.x;
                        positive_point_y = point.y;
                        candidate_sample_x = point.x;
                        candidate_sample_y = point.y;
                        expected_candidate_count = static_cast<uint32_t>(expected_hits.size());
                    }
                }
            }

            if (positive_query_ok)
                break;
        }

        bool no_hit_ok = false;
        const int32_t edge = std::numeric_limits<int32_t>::max() - 10000;
        const int32_t low_edge = std::numeric_limits<int32_t>::min() + 10000;
        const VECTOR2I far_points[] = {VECTOR2I(edge, edge), VECTOR2I(edge, low_edge), VECTOR2I(low_edge, edge),
                                       VECTOR2I(low_edge, low_edge)};
        for (const VECTOR2I& far_point : far_points) {
            std::vector<const EDA_ITEM*> expected_far_hits;
            std::vector<int32_t> expected_far_layers;
            if (!collect_native_hits(far_point, 0, &expected_far_hits, &expected_far_layers) ||
                !expected_far_hits.empty())
                continue;

            char output_uuid[128] = "uuid-sentinel";
            char output_class[128] = "class-sentinel";
            char output_document[128] = "document-sentinel";
            char output_sheet[256] = "sheet-sentinel";
            int32_t output_layer = -71;
            int32_t output_has_bounds = -72;
            double output_left = -73.0;
            double output_top = -74.0;
            double output_right = -75.0;
            double output_bottom = -76.0;
            uint32_t output_count = 0xabcdefu;
            const int32_t no_hit_result = state.host->ui_canvas_query_unique_item_candidate(
                editor_frame, static_cast<double>(far_point.x), static_cast<double>(far_point.y), 0, output_uuid,
                sizeof(output_uuid), output_class, sizeof(output_class), output_document, sizeof(output_document),
                output_sheet, sizeof(output_sheet), &output_layer, &output_has_bounds, &output_left, &output_top,
                &output_right, &output_bottom, &output_count);
            no_hit_ok =
                no_hit_result == 0 && output_count == 0 && std::string(output_uuid) == "uuid-sentinel" &&
                std::string(output_class) == "class-sentinel" && std::string(output_document) == "document-sentinel" &&
                std::string(output_sheet) == "sheet-sentinel" && output_layer == -71 && output_has_bounds == -72 &&
                output_left == -73.0 && output_top == -74.0 && output_right == -75.0 && output_bottom == -76.0;
            if (no_hit_ok) {
                candidate_no_hit = true;
                break;
            }
        }

        bool invalid_inputs_ok = false;
        if (positive_query_ok) {
            char output_uuid[128] = "uuid-sentinel";
            char output_class[128] = "class-sentinel";
            char output_document[128] = "document-sentinel";
            char output_sheet[256] = "sheet-sentinel";
            int32_t output_layer = -71;
            int32_t output_has_bounds = -72;
            double output_left = -73.0;
            double output_top = -74.0;
            double output_right = -75.0;
            double output_bottom = -76.0;
            uint32_t output_count = 0xabcdefu;
            const int32_t nan_result = state.host->ui_canvas_query_unique_item_candidate(
                editor_frame, std::numeric_limits<double>::quiet_NaN(), static_cast<double>(positive_point_y), 2,
                output_uuid, sizeof(output_uuid), output_class, sizeof(output_class), output_document,
                sizeof(output_document), output_sheet, sizeof(output_sheet), &output_layer, &output_has_bounds,
                &output_left, &output_top, &output_right, &output_bottom, &output_count);
            const bool nan_no_write = nan_result == -1 && std::string(output_uuid) == "uuid-sentinel" &&
                                      std::string(output_class) == "class-sentinel" &&
                                      std::string(output_document) == "document-sentinel" &&
                                      std::string(output_sheet) == "sheet-sentinel" && output_layer == -71 &&
                                      output_has_bounds == -72 && output_left == -73.0 && output_top == -74.0 &&
                                      output_right == -75.0 && output_bottom == -76.0 && output_count == 0xabcdefu;

            char overlapping_output[128] = "overlap-sentinel";
            const int32_t overlap_result = state.host->ui_canvas_query_unique_item_candidate(
                editor_frame, static_cast<double>(positive_point_x), static_cast<double>(positive_point_y), 2,
                overlapping_output, sizeof(overlapping_output), overlapping_output, sizeof(overlapping_output),
                output_document, sizeof(output_document), output_sheet, sizeof(output_sheet), &output_layer,
                &output_has_bounds, &output_left, &output_top, &output_right, &output_bottom, &output_count);
            const bool overlap_no_write = overlap_result == -1 &&
                                          std::string(overlapping_output) == "overlap-sentinel" &&
                                          output_count == 0xabcdefu;
            const int32_t invalid_handle_result = state.host->ui_canvas_query_unique_item_candidate(
                0, static_cast<double>(positive_point_x), static_cast<double>(positive_point_y), 2, output_uuid,
                sizeof(output_uuid), output_class, sizeof(output_class), output_document, sizeof(output_document),
                output_sheet, sizeof(output_sheet), &output_layer, &output_has_bounds, &output_left, &output_top,
                &output_right, &output_bottom, &output_count);
            const bool invalid_handle_no_write = invalid_handle_result == -1 && output_count == 0xabcdefu;
            invalid_inputs_ok = nan_no_write && overlap_no_write && invalid_handle_no_write;
            candidate_invalids = invalid_inputs_ok;
        }

        const int32_t candidate_selection_after = state.host->ui_selection_get_count(editor_frame);
        const int32_t candidate_modified_after = state.host->ui_document_is_modified(editor_frame);
        candidate_query_ok =
            positive_query_ok && no_hit_ok && invalid_inputs_ok && candidate_selection_after == 0 &&
            document_modified_before >= 0 && candidate_modified_after == document_modified_before &&
            (expected_candidate_count == 1 || expected_candidate_count > 1) &&
            (expected_candidate_count == 1 ? expected_unique_item != nullptr && expected_unique_layer >= 0
                                           : expected_unique_item == nullptr);
    }
#endif
    candidate_positive = positive_query_ok;
    if (canvas_item_candidate_ok)
        *canvas_item_candidate_ok = candidate_query_ok;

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
    char details[1800]{};
    std::snprintf(
        details, sizeof(details),
        "fixture=%d|item_found=%d|initial_count=%d|add=%d|count_add=%d|flag_add=%d|identity=%d|"
        "repeat=%d|count_repeat=%d|remove=%d|count_remove=%d|flag_remove=%d|readd=%d|clear=%d|"
        "count_clear=%d|flag_clear=%d|clear_empty=%d|count_clear_empty=%d|"
        "focus=%d|focus_bounds=%d|focus_viewport=%d|focus_contains=%d|focus_selection=%d|"
        "focus_restore=%d|focus_invalids=%d|focus_invalid_view_unchanged=%d|"
        "focus_modified_unchanged=%d|focus_items=%d|focus_items_bounds=%d|focus_items_viewport=%d|"
        "focus_items_contains_union=%d|focus_items_duplicate=%d|focus_items_invalids=%d|"
        "focus_items_view_restored=%d|focus_items_state_unchanged=%d|"
        "candidate=%d|candidate_positive=%d|candidate_no_hit=%d|candidate_invalids=%d|"
        "candidate_accuracy=%d|candidate_view_items=%u|candidate_model_items=%u|candidate_geometry_hits=%u|"
        "candidate_query_result=%d|candidate_match_count=%u|candidate_sample_x=%d|candidate_sample_y=%d|"
        "document_modified_before=%d|document_modified_after=%d|modified_unchanged=%d|invalids=%d",
        fixture_ready ? 1 : 0, native_item_found ? 1 : 0, initial_selection_count, add_result, count_after_add,
        native_flag_after_add ? 1 : 0, identity_result, repeat_result, count_after_repeat, remove_result,
        count_after_remove, native_flag_after_remove ? 1 : 0, readd_result, clear_result, count_after_clear,
        native_flag_after_clear ? 1 : 0, clear_empty_result, count_after_clear_empty, focus_result,
        focus_bounds_usable ? 1 : 0, focus_viewport_read, focus_viewport_contains_item ? 1 : 0, focus_selection_after,
        focus_view_restored ? 1 : 0, focus_invalids_ok ? 1 : 0, focus_invalid_view_unchanged ? 1 : 0, focus_ok ? 1 : 0,
        focus_items_result, focus_items_bounds_usable ? 1 : 0, focus_items_viewport_read,
        focus_items_viewport_contains_union ? 1 : 0, focus_items_duplicate_result, focus_items_invalids_ok ? 1 : 0,
        focus_items_view_restored ? 1 : 0, focus_items_state_unchanged ? 1 : 0, candidate_query_ok ? 1 : 0,
        candidate_positive ? 1 : 0, candidate_no_hit ? 1 : 0, candidate_invalids ? 1 : 0,
        kCandidateProbeAccuracyIu, candidate_view_items, candidate_model_items, candidate_geometry_hits,
        candidate_last_result, candidate_match_count, candidate_sample_x, candidate_sample_y,
        document_modified_before, document_modified_after, document_modified_unchanged ? 1 : 0, invalids_ok ? 1 : 0);
    record(result ? "selection-mutation-ready" : "selection-mutation-failed",
           context ? context->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN), details);
    return result;
}

} // namespace kua::smoke

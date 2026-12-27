#include "real_smoke_test_support.h"

#include <kicad_unstable_api/canvas_client.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/string.h>

#include <board.h>
#include <board_item.h>
#include <eda_draw_frame.h>
#include <eda_item.h>
#include <footprint.h>
#include <pcb_base_frame.h>
#include <pcb_group.h>
#include <pcb_track.h>
#include <sch_item.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <schematic.h>
#include <view/view.h>
#include <view/view_item.h>
#include <zone.h>
#endif

namespace kua::smoke
{
namespace
{

// Match the production proxy's RTTI-free guard for KiCad model items.
const EDA_ITEM* as_native_eda_item(const KIGFX::VIEW_ITEM* item)
{
    if (!item || (!item->IsSCH_ITEM() && !item->IsBOARD_ITEM()))
        return nullptr;

    return static_cast<const EDA_ITEM*>(item);
}

} // namespace

// Live-editor cross-check of the copied C ABI result against native GAL/model candidates.
bool run_canvas_item_candidate_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t editor_frame,
                                     const char* document_uuid, const char* expected_sheet_path, bool prerequisites_ok)
{
    bool result = false;
    bool positive_query_ok = false;
    bool no_hit_ok = false;
    bool ambiguous_no_write_ok = true;
    bool invalid_inputs_ok = false;
    uint32_t expected_candidates = 0;
    uint32_t model_item_count = 0;
    uint32_t attempted_points = 0;
    uint32_t last_expected_count = 0;
    int32_t last_query_result = -99;
    uint32_t last_api_count = 0;
    bool last_uuid_match = false;
    bool last_class_match = false;
    bool last_document_match = false;
    bool last_sheet_match = false;
    bool last_layer_match = false;
    bool last_bounds_match = false;
    bool fresh_identity_ok = false;
    bool prior_document_matches_fresh = false;
    bool prior_sheet_matches_fresh = false;
    std::string expected_document_snapshot;
    std::string expected_sheet_snapshot;
    std::string last_actual_document;
    std::string last_actual_sheet;
#if defined(KUA_SMOKE_WITH_WX)
    const kua::canvas_client candidate_client(state.host);
    // Pass the frame per call so the invalid-handle probe can supply zero rather than reuse a captured frame.
    const auto query_candidate =
        [&candidate_client](std::uint64_t query_frame, double world_x, double world_y, std::int32_t accuracy_iu,
                            char* item_uuid, std::uint32_t item_uuid_capacity, char* item_class,
                            std::uint32_t item_class_capacity, char* document_uuid,
                            std::uint32_t document_uuid_capacity, char* sheet_path, std::uint32_t sheet_path_capacity,
                            std::int32_t* view_layer, std::int32_t* has_bounds, double* left, double* top,
                            double* right, double* bottom, std::uint32_t* candidate_count) {
            return static_cast<std::int32_t>(candidate_client.query_unique_item_candidate(
                kua::editor_frame_handle(query_frame), world_x, world_y, accuracy_iu, item_uuid, item_uuid_capacity,
                item_class, item_class_capacity, document_uuid, document_uuid_capacity, sheet_path, sheet_path_capacity,
                view_layer, has_bounds, left, top, right, bottom, candidate_count));
        };
    std::vector<const EDA_ITEM*> model_items;
    KIGFX::VIEW* native_view = context_view(state.host, context);
    auto add_item = [&model_items](const EDA_ITEM* item) {
        if (!item)
            return;
        const BOX2I bounds = item->GetBoundingBox();
        if (!bounds.IsValid() || bounds.GetLeft() >= bounds.GetRight() || bounds.GetTop() >= bounds.GetBottom())
            return;
        if (std::find(model_items.begin(), model_items.end(), item) == model_items.end())
            model_items.push_back(item);
    };

    if (prerequisites_ok && context && context_draw_frame(state.host, context) && native_view && document_uuid &&
        expected_sheet_path && state.host && state.host->graphics && state.host->editor &&
        candidate_client.available()) {
        // Snapshot the owning frame's active document and sheet at query time;
        // SCH_SCREEN sheet-instance enumeration may be ordered independently.
        char fresh_document_uuid[128]{};
        char fresh_sheet_path[512]{};
        const int32_t fresh_document_read = state.host->editor->ui_document_get_identity(
            editor_frame, fresh_document_uuid, sizeof(fresh_document_uuid));
        const int32_t fresh_sheet_read = context->editor_kind == KUA_EDITOR_SCHEMATIC
                                             ? state.host->editor->ui_schematic_get_current_sheet_path(
                                                   editor_frame, fresh_sheet_path, sizeof(fresh_sheet_path))
                                             : -1;
        expected_document_snapshot = fresh_document_read > 0 ? fresh_document_uuid : "";
        expected_sheet_snapshot =
            context->editor_kind == KUA_EDITOR_SCHEMATIC && fresh_sheet_read >= 0 ? fresh_sheet_path : "";
        fresh_identity_ok =
            fresh_document_read > 0 &&
            (context->editor_kind == KUA_EDITOR_SCHEMATIC ? fresh_sheet_read >= 0 : fresh_sheet_read == -1);
        prior_document_matches_fresh = document_uuid && expected_document_snapshot == document_uuid;
        prior_sheet_matches_fresh = expected_sheet_path && expected_sheet_snapshot == expected_sheet_path;
        const int32_t selection_before = state.host->editor->ui_selection_get_count(editor_frame);
        int32_t modified_before = -1;
        const KUA_Status modified_before_status =
            state.host->editor->ui_document_is_modified(editor_frame, &modified_before);
        double scale_before = 0.0, center_x_before = 0.0, center_y_before = 0.0;
        const int32_t scale_before_read = state.host->graphics->ui_view_get_scale(editor_frame, &scale_before);
        const int32_t center_before_read =
            state.host->graphics->ui_view_get_center(editor_frame, &center_x_before, &center_y_before);
        auto* draw_frame = context_draw_frame(state.host, context);
        if (context->editor_kind == KUA_EDITOR_PCB) {
            BOARD* board = static_cast<PCB_BASE_FRAME*>(draw_frame)->GetBoard();
            if (board) {
                for (BOARD_ITEM* item : board->Drawings())
                    add_item(item);
                for (BOARD_ITEM* item : board->Footprints())
                    add_item(item);
                for (BOARD_ITEM* item : board->Tracks())
                    add_item(item);
                for (BOARD_ITEM* item : board->Zones())
                    add_item(item);
                for (BOARD_ITEM* item : board->Groups())
                    add_item(item);
            }
        } else {
            auto* screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
            auto* schematic = screen ? static_cast<SCHEMATIC*>(screen->GetParent()) : nullptr;
            if (screen) {
                for (SCH_ITEM* item : screen->Items().OfType(SCH_LOCATE_ANY_T)) {
                    add_item(item);
                    if (item) {
                        item->RunOnChildren([&add_item](SCH_ITEM* child) { add_item(child); }, RECURSE_MODE::RECURSE);
                    }
                }
            }
            if (model_items.empty() && schematic) {
                const SCH_SHEET_PATH& path = schematic->CurrentSheet();
                if (!path.empty())
                    add_item(path.at(path.size() - 1));
            }
        }

        const auto collect_hits = [native_view](const VECTOR2I& point, int32_t accuracy,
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

            const BOX2I query =
                BOX2I::ByCorners(VECTOR2I(static_cast<int32_t>(x - radius), static_cast<int32_t>(y - radius)),
                                 VECTOR2I(static_cast<int32_t>(x + radius), static_cast<int32_t>(y + radius)));
            std::vector<KIGFX::VIEW::LAYER_ITEM_PAIR> candidates;
            native_view->Query(query, candidates);
            for (const auto& candidate : candidates) {
                const EDA_ITEM* item = as_native_eda_item(candidate.first);
                if (!item || std::find(hit_items->begin(), hit_items->end(), item) != hit_items->end())
                    continue;
                if (item->HitTest(point, accuracy)) {
                    hit_items->push_back(item);
                    hit_layers->push_back(candidate.second);
                }
            }
            return true;
        };

        model_item_count = static_cast<uint32_t>(model_items.size());

        // Search deterministic interior points of the real native model bounds.
        // The expected set is independently reconstructed from KiCad's public
        // VIEW query and EDA_ITEM hit-test calls, including multi-layer dedup.
        for (const EDA_ITEM* source_item : model_items) {
            if (!source_item || positive_query_ok)
                continue;
            const BOX2I bounds = source_item->GetBoundingBox();
            const int64_t left = bounds.GetLeft();
            const int64_t top = bounds.GetTop();
            const int64_t width = static_cast<int64_t>(bounds.GetRight()) - left;
            const int64_t height = static_cast<int64_t>(bounds.GetBottom()) - top;
            if (width <= 0 || height <= 0)
                continue;

            for (int32_t x_step = 1; x_step <= 5 && !positive_query_ok; ++x_step) {
                for (int32_t y_step = 1; y_step <= 5 && !positive_query_ok; ++y_step) {
                    const int64_t sample_x = left + width * x_step / 6;
                    const int64_t sample_y = top + height * y_step / 6;
                    if (sample_x < std::numeric_limits<int32_t>::min() + 2LL ||
                        sample_x > std::numeric_limits<int32_t>::max() - 2LL ||
                        sample_y < std::numeric_limits<int32_t>::min() + 2LL ||
                        sample_y > std::numeric_limits<int32_t>::max() - 2LL)
                        continue;

                    const VECTOR2I point(static_cast<int32_t>(sample_x), static_cast<int32_t>(sample_y));
                    std::vector<const EDA_ITEM*> expected_hits;
                    std::vector<int32_t> expected_layers;
                    if (!collect_hits(point, 2, &expected_hits, &expected_layers) || expected_hits.empty())
                        continue;

                    char uuid[128] = "uuid-sentinel";
                    char class_name[128] = "class-sentinel";
                    char root_uuid[128] = "document-sentinel";
                    char sheet[256] = "sheet-sentinel";
                    int32_t layer = -71;
                    int32_t has_bounds = -72;
                    double box_left = -73.0, box_top = -74.0, box_right = -75.0, box_bottom = -76.0;
                    uint32_t count = 0xabcdefu;
                    const int32_t query_result =
                        query_candidate(editor_frame, point.x, point.y, 2, uuid, sizeof(uuid), class_name,
                                        sizeof(class_name), root_uuid, sizeof(root_uuid), sheet, sizeof(sheet), &layer,
                                        &has_bounds, &box_left, &box_top, &box_right, &box_bottom, &count);
                    ++attempted_points;
                    last_expected_count = static_cast<uint32_t>(expected_hits.size());
                    last_query_result = query_result;
                    last_api_count = count;

                    bool matches = false;
                    if (expected_hits.size() == 1) {
                        const EDA_ITEM* expected = expected_hits.front();
                        const wxString expected_class_text = expected->GetClass();
                        const wxScopedCharBuffer class_utf8 = expected_class_text.utf8_str();
                        const std::string expected_class = class_utf8.data() ? class_utf8.data() : "";
                        const BOX2I expected_box = expected->GetBoundingBox();
                        const int32_t expected_has_bounds = expected_box.IsValid() ? 1 : 0;
                        last_uuid_match = uuid == expected->m_Uuid.AsStdString();
                        last_class_match = class_name == expected_class;
                        last_actual_document = root_uuid;
                        last_actual_sheet = sheet;
                        last_document_match = root_uuid == expected_document_snapshot;
                        last_sheet_match = sheet == expected_sheet_snapshot;
                        last_layer_match = layer == expected_layers.front();
                        last_bounds_match =
                            has_bounds == expected_has_bounds &&
                            std::abs(box_left - (expected_has_bounds ? expected_box.GetLeft() : 0.0)) <= 1.0 &&
                            std::abs(box_top - (expected_has_bounds ? expected_box.GetTop() : 0.0)) <= 1.0 &&
                            std::abs(box_right - (expected_has_bounds ? expected_box.GetRight() : 0.0)) <= 1.0 &&
                            std::abs(box_bottom - (expected_has_bounds ? expected_box.GetBottom() : 0.0)) <= 1.0;
                        matches = query_result == 1 && count == 1 && last_uuid_match && last_class_match &&
                                  last_document_match && last_sheet_match && last_layer_match && last_bounds_match;
                        ambiguous_no_write_ok = matches;
                    } else {
                        matches = query_result == 2 && count == expected_hits.size() &&
                                  std::string(uuid) == "uuid-sentinel" && std::string(class_name) == "class-sentinel" &&
                                  std::string(root_uuid) == "document-sentinel" &&
                                  std::string(sheet) == "sheet-sentinel" && layer == -71 && has_bounds == -72 &&
                                  box_left == -73.0 && box_top == -74.0 && box_right == -75.0 && box_bottom == -76.0;
                        ambiguous_no_write_ok = matches;
                    }
                    if (matches) {
                        positive_query_ok = true;
                        expected_candidates = static_cast<uint32_t>(expected_hits.size());
                    }
                }
            }
        }

        // A far corner of signed IU space cannot contain any normal editor model
        // object; accept only a point independently confirmed to have no hit.
        const int32_t edge = std::numeric_limits<int32_t>::max() - 10000;
        const int32_t low_edge = std::numeric_limits<int32_t>::min() + 10000;
        const VECTOR2I far_points[] = {VECTOR2I(edge, edge), VECTOR2I(edge, low_edge), VECTOR2I(low_edge, edge),
                                       VECTOR2I(low_edge, low_edge)};
        for (const VECTOR2I& point : far_points) {
            std::vector<const EDA_ITEM*> hits;
            std::vector<int32_t> layers;
            if (!collect_hits(point, 0, &hits, &layers) || !hits.empty())
                continue;
            char uuid[128] = "uuid-sentinel";
            char class_name[128] = "class-sentinel";
            char root_uuid[128] = "document-sentinel";
            char sheet[256] = "sheet-sentinel";
            int32_t layer = -71, has_bounds = -72;
            double box_left = -73.0, box_top = -74.0, box_right = -75.0, box_bottom = -76.0;
            uint32_t count = 0xabcdefu;
            const int32_t no_hit =
                query_candidate(editor_frame, point.x, point.y, 0, uuid, sizeof(uuid), class_name, sizeof(class_name),
                                root_uuid, sizeof(root_uuid), sheet, sizeof(sheet), &layer, &has_bounds, &box_left,
                                &box_top, &box_right, &box_bottom, &count);
            no_hit_ok = no_hit == 0 && count == 0 && std::string(uuid) == "uuid-sentinel" &&
                        std::string(class_name) == "class-sentinel" && std::string(root_uuid) == "document-sentinel" &&
                        std::string(sheet) == "sheet-sentinel" && layer == -71 && has_bounds == -72 &&
                        box_left == -73.0 && box_top == -74.0 && box_right == -75.0 && box_bottom == -76.0;
            if (no_hit_ok)
                break;
        }

        if (positive_query_ok) {
            char uuid[128] = "uuid-sentinel";
            char class_name[128] = "class-sentinel";
            char root_uuid[128] = "document-sentinel";
            char sheet[256] = "sheet-sentinel";
            int32_t layer = -71, has_bounds = -72;
            double box_left = -73.0, box_top = -74.0, box_right = -75.0, box_bottom = -76.0;
            uint32_t count = 0xabcdefu;
            const int32_t nan_result =
                query_candidate(editor_frame, std::numeric_limits<double>::quiet_NaN(), 0.0, 2, uuid, sizeof(uuid),
                                class_name, sizeof(class_name), root_uuid, sizeof(root_uuid), sheet, sizeof(sheet),
                                &layer, &has_bounds, &box_left, &box_top, &box_right, &box_bottom, &count);
            const bool nan_no_write =
                nan_result == -1 && std::string(uuid) == "uuid-sentinel" &&
                std::string(class_name) == "class-sentinel" && std::string(root_uuid) == "document-sentinel" &&
                std::string(sheet) == "sheet-sentinel" && layer == -71 && has_bounds == -72 && box_left == -73.0 &&
                box_top == -74.0 && box_right == -75.0 && box_bottom == -76.0 && count == 0xabcdefu;

            char overlap[128] = "overlap-sentinel";
            const int32_t overlap_result =
                query_candidate(editor_frame, 0.0, 0.0, 0, overlap, sizeof(overlap), overlap, sizeof(overlap),
                                root_uuid, sizeof(root_uuid), sheet, sizeof(sheet), &layer, &has_bounds, &box_left,
                                &box_top, &box_right, &box_bottom, &count);
            const bool overlap_no_write =
                overlap_result == -1 && std::string(overlap) == "overlap-sentinel" && count == 0xabcdefu;
            const int32_t invalid_handle = query_candidate(
                0, 0.0, 0.0, 0, uuid, sizeof(uuid), class_name, sizeof(class_name), root_uuid, sizeof(root_uuid), sheet,
                sizeof(sheet), &layer, &has_bounds, &box_left, &box_top, &box_right, &box_bottom, &count);
            const bool invalid_handle_no_write = invalid_handle == -1 && count == 0xabcdefu;
            const int32_t invalid_accuracy =
                query_candidate(editor_frame, 0.0, 0.0, -1, uuid, sizeof(uuid), class_name, sizeof(class_name),
                                root_uuid, sizeof(root_uuid), sheet, sizeof(sheet), &layer, &has_bounds, &box_left,
                                &box_top, &box_right, &box_bottom, &count);
            const bool invalid_accuracy_no_write = invalid_accuracy == -1 && count == 0xabcdefu;
            invalid_inputs_ok =
                nan_no_write && overlap_no_write && invalid_handle_no_write && invalid_accuracy_no_write;
        }

        const int32_t selection_after = state.host->editor->ui_selection_get_count(editor_frame);
        int32_t modified_after = -1;
        const KUA_Status modified_after_status =
            state.host->editor->ui_document_is_modified(editor_frame, &modified_after);
        double scale_after = 0.0, center_x_after = 0.0, center_y_after = 0.0;
        const int32_t scale_after_read = state.host->graphics->ui_view_get_scale(editor_frame, &scale_after);
        const int32_t center_after_read =
            state.host->graphics->ui_view_get_center(editor_frame, &center_x_after, &center_y_after);
        const bool view_unchanged =
            scale_before_read > 0 && center_before_read > 0 && scale_after_read > 0 && center_after_read > 0 &&
            std::abs(scale_after - scale_before) <= std::max(1.0e-9, std::abs(scale_before) * 1.0e-9) &&
            std::abs(center_x_after - center_x_before) <= 1.0 && std::abs(center_y_after - center_y_before) <= 1.0;
        result = positive_query_ok && no_hit_ok && invalid_inputs_ok && ambiguous_no_write_ok &&
                 selection_before >= 0 && selection_after == selection_before &&
                 modified_before_status == KUA_STATUS_OK && modified_after_status == KUA_STATUS_OK &&
                 (modified_before == 0 || modified_before == 1) && modified_after == modified_before && view_unchanged;
    }
#endif

    char diagnostic[1024]{};
    std::snprintf(
        diagnostic, sizeof(diagnostic),
        "positive=%d|no_hit=%d|ambiguous_no_write=%d|invalids=%d|candidate_count=%u|model_items=%u|attempted=%u|"
        "expected_hits=%u|query_result=%d|api_count=%u|uuid_match=%d|class_match=%d|document_match=%d|"
        "sheet_match=%d|layer_match=%d|bounds_match=%d|fresh_identity=%d|prior_doc_matches=%d|"
        "prior_sheet_matches=%d|expected_doc=%s|actual_doc=%s|expected_sheet=%s|actual_sheet=%s",
        positive_query_ok ? 1 : 0, no_hit_ok ? 1 : 0, ambiguous_no_write_ok ? 1 : 0, invalid_inputs_ok ? 1 : 0,
        expected_candidates, model_item_count, attempted_points, last_expected_count, last_query_result, last_api_count,
        last_uuid_match ? 1 : 0, last_class_match ? 1 : 0, last_document_match ? 1 : 0, last_sheet_match ? 1 : 0,
        last_layer_match ? 1 : 0, last_bounds_match ? 1 : 0, fresh_identity_ok ? 1 : 0,
        prior_document_matches_fresh ? 1 : 0, prior_sheet_matches_fresh ? 1 : 0, expected_document_snapshot.c_str(),
        last_actual_document.c_str(), expected_sheet_snapshot.c_str(), last_actual_sheet.c_str());
    record(result ? "canvas-item-candidate-ready" : "canvas-item-candidate-failed",
           context ? context->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN), diagnostic);
    return result;
}

} // namespace kua::smoke

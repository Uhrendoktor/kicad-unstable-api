#include "real_smoke_test_support.h"
#include <kicad_unstable_api/editor_client.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <iterator>
#include <memory>
#include <string>
#include <string_utils.h>
#include <unordered_set>
#include <vector>

#if defined(KUA_SMOKE_WITH_WX)
#include <footprint.h>
#include <pcb_field.h>
#include <template_fieldnames.h>
#include <board.h>
#include <pcb_base_frame.h>
#include <pcb_shape.h>
#include <sch_edit_frame.h>
#include <sch_field.h>
#include <sch_symbol.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <schematic.h>
#endif

namespace kua::smoke
{

bool run_builtin_field_value_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t frame,
                                   const char* document_uuid, const char* sheet_path, char* diagnostic,
                                   size_t diagnostic_capacity)
{
    bool native_item_found = false;
    bool native_reference_found = false;
    bool native_datasheet_found = false;
    bool native_footprint_field_found = false;
    bool native_description_found = false;
    std::string item_uuid;
    std::string expected_reference;
    std::string expected_value;
    std::string expected_datasheet;
    std::string expected_footprint_field;
    std::string expected_description;

#if defined(KUA_SMOKE_WITH_WX)
    if (context && context->editor_kind == KUA_EDITOR_PCB) {
        auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(context_draw_frame(state.host, context));
        BOARD* board = pcb_frame ? pcb_frame->GetBoard() : nullptr;

        if (board) {
            for (FOOTPRINT* footprint : board->Footprints()) {
                if (!footprint)
                    continue;

                for (PCB_FIELD* field : footprint->GetFields()) {
                    if (!field)
                        continue;

                    if (field->GetId() == FIELD_T::VALUE) {
                        const wxScopedCharBuffer utf8 = field->EDA_TEXT::GetText().utf8_str();
                        expected_value = utf8.data() ? utf8.data() : "";
                        item_uuid = footprint->m_Uuid.AsStdString();
                        native_item_found = true;
                    } else if (field->GetId() == FIELD_T::REFERENCE) {
                        const wxScopedCharBuffer utf8 = field->EDA_TEXT::GetText().utf8_str();
                        expected_reference = utf8.data() ? utf8.data() : "";
                        native_reference_found = true;
                    } else if (field->GetId() == FIELD_T::DATASHEET) {
                        const wxScopedCharBuffer utf8 = field->EDA_TEXT::GetText().utf8_str();
                        expected_datasheet = utf8.data() ? utf8.data() : "";
                        native_datasheet_found = true;
                    } else if (field->GetId() == FIELD_T::DESCRIPTION) {
                        const wxScopedCharBuffer utf8 = field->EDA_TEXT::GetText().utf8_str();
                        expected_description = utf8.data() ? utf8.data() : "";
                        native_description_found = true;
                    }
                }

                if (native_item_found && native_reference_found && native_datasheet_found && native_description_found)
                    break;
            }
        }
    } else if (context && context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        auto* draw_frame = context_draw_frame(state.host, context);
        auto* screen = draw_frame ? static_cast<SCH_SCREEN*>(draw_frame->GetScreen()) : nullptr;

        if (screen) {
            for (SCH_ITEM* item : screen->Items().OfType(SCH_SYMBOL_T)) {
                if (!item || item->Type() != SCH_SYMBOL_T)
                    continue;

                const auto* symbol = static_cast<const SCH_SYMBOL*>(item);
                for (const SCH_FIELD& field : symbol->GetFields()) {
                    if (field.GetId() == FIELD_T::VALUE) {
                        const wxScopedCharBuffer utf8 = field.EDA_TEXT::GetText().utf8_str();
                        expected_value = utf8.data() ? utf8.data() : "";
                        item_uuid = symbol->m_Uuid.AsStdString();
                        native_item_found = true;
                    } else if (field.GetId() == FIELD_T::REFERENCE) {
                        const wxScopedCharBuffer utf8 = field.EDA_TEXT::GetText().utf8_str();
                        expected_reference = utf8.data() ? utf8.data() : "";
                        native_reference_found = true;
                    } else if (field.GetId() == FIELD_T::DATASHEET) {
                        const wxScopedCharBuffer utf8 = field.EDA_TEXT::GetText().utf8_str();
                        expected_datasheet = utf8.data() ? utf8.data() : "";
                        native_datasheet_found = true;
                    } else if (field.GetId() == FIELD_T::FOOTPRINT) {
                        const wxScopedCharBuffer utf8 = field.EDA_TEXT::GetText().utf8_str();
                        expected_footprint_field = utf8.data() ? utf8.data() : "";
                        native_footprint_field_found = true;
                    } else if (field.GetId() == FIELD_T::DESCRIPTION) {
                        const wxScopedCharBuffer utf8 = field.EDA_TEXT::GetText().utf8_str();
                        expected_description = utf8.data() ? utf8.data() : "";
                        native_description_found = true;
                    }
                }

                if (native_item_found && native_reference_found && native_datasheet_found &&
                    native_footprint_field_found && native_description_found)
                    break;
            }
        }
    }
#endif

    bool symbol_ok = true;
    bool root_path_symbol_ok = true;
    if (context && context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        const editor_client client(state.host, editor_frame_handle(frame));
        const auto symbol = client.symbol({{document_uuid, sheet_path}, item_uuid});
        symbol_ok = symbol && !symbol->name.empty() && !symbol->library.empty() && !symbol->reference.empty() &&
                    !symbol->root_file.empty();
        if (symbol_ok && symbol->root_file.find("modal_properties_flat_smoke") != std::string::npos) {
            symbol_ok = std::any_of(symbol->fields.begin(), symbol->fields.end(), [](const auto& pair) {
                return pair.first == "Fixture parameter" && pair.second == "3V3";
            });
        }

        // Root-sheet selection snapshots carry an empty item path even though
        // the live Eeschema editor reports "/root". Exercise the exact KUA
        // client behavior used by Blocks, and require it to match the explicit
        // active-path snapshot without changing selection or view state.
        if (symbol && std::string(sheet_path) == "/root") {
            const auto root_path_symbol = client.symbol({{document_uuid, ""}, item_uuid});
            root_path_symbol_ok =
                root_path_symbol && root_path_symbol->root_file == symbol->root_file &&
                root_path_symbol->library == symbol->library && root_path_symbol->name == symbol->name &&
                root_path_symbol->reference == symbol->reference && root_path_symbol->fields == symbol->fields;
        } else if (std::string(sheet_path) == "/root") {
            root_path_symbol_ok = false;
        }
    }

    const int32_t selection_before = state.host->editor->ui_selection_get_count(frame);
    const int32_t modified_before = read_document_modified_state(state.host->editor, frame);
    double scale_before = 0.0, center_x_before = 0.0, center_y_before = 0.0;
    const int32_t scale_before_read = state.host->graphics->ui_view_get_scale(frame, &scale_before);
    const int32_t center_before_read =
        state.host->graphics->ui_view_get_center(frame, &center_x_before, &center_y_before);

    int32_t field_found = -1;
    char output[4096]{};
    const int32_t length_query = native_item_found ? state.host->editor->ui_document_get_builtin_field_value(
                                                         frame, document_uuid, sheet_path, item_uuid.c_str(),
                                                         KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, nullptr, 0)
                                                   : -1;
    field_found = -1;
    const int32_t read_length = native_item_found
                                    ? state.host->editor->ui_document_get_builtin_field_value(
                                          frame, document_uuid, sheet_path, item_uuid.c_str(),
                                          KUA_UI_DOCUMENT_FIELD_VALUE, &field_found, output, sizeof(output))
                                    : -1;
    const bool native_match = native_item_found && field_found == 1 &&
                              length_query == static_cast<int32_t>(expected_value.size()) &&
                              read_length == length_query && std::string(output) == expected_value;

    auto matches_raw_field = [&](uint32_t kind, bool expected_found, const std::string& expected) {
        int32_t found = -1;
        char value[4096]{};
        const int32_t length = native_item_found ? state.host->editor->ui_document_get_builtin_field_value(
                                                       frame, document_uuid, sheet_path, item_uuid.c_str(), kind,
                                                       &found, value, sizeof(value))
                                                 : -1;
        return expected_found && found == 1 && length == static_cast<int32_t>(expected.size()) &&
               std::string(value) == expected;
    };
    const bool reference_match =
        matches_raw_field(KUA_UI_DOCUMENT_FIELD_REFERENCE, native_reference_found, expected_reference);
    const bool description_match =
        matches_raw_field(KUA_UI_DOCUMENT_FIELD_DESCRIPTION, native_description_found, expected_description);

    char short_output[2] = {'x', 'x'};
    int32_t short_found = -1;
    const int32_t short_length =
        native_item_found
            ? state.host->editor->ui_document_get_builtin_field_value(frame, document_uuid, sheet_path,
                                                                      item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_VALUE,
                                                                      &short_found, short_output, sizeof(short_output))
            : -1;
    const bool truncation_ok =
        native_match && short_found == 1 && short_length == length_query && short_output[1] == '\0' &&
        (expected_value.empty() ? short_output[0] == '\0' : short_output[0] == expected_value[0]);

    int32_t datasheet_found = -1;
    char datasheet_output[4096]{};
    const int32_t datasheet_length =
        native_item_found ? state.host->editor->ui_document_get_builtin_field_value(
                                frame, document_uuid, sheet_path, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_DATASHEET,
                                &datasheet_found, datasheet_output, sizeof(datasheet_output))
                          : -1;
    const bool datasheet_match = native_datasheet_found && datasheet_found == 1 &&
                                 datasheet_length == static_cast<int32_t>(expected_datasheet.size()) &&
                                 std::string(datasheet_output) == expected_datasheet;

    // The SCH_SYMBOL stores a raw FOOTPRINT field. PCB FOOTPRINT stores its library ID
    // separately as metadata, so its FIELD_T::FOOTPRINT query must report absent without writes.
    int32_t footprint_field_found = 77;
    char footprint_field_output[4096] = "footprint-field-sentinel";
    const int32_t footprint_field_length = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, sheet_path, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_FOOTPRINT, &footprint_field_found,
        footprint_field_output, sizeof(footprint_field_output));
    const bool footprint_field_scope_ok =
        context && context->editor_kind == KUA_EDITOR_SCHEMATIC
            ? (native_footprint_field_found && footprint_field_found == 1 &&
               footprint_field_length == static_cast<int32_t>(expected_footprint_field.size()) &&
               std::string(footprint_field_output) == expected_footprint_field)
            : (context && context->editor_kind == KUA_EDITOR_PCB && !native_footprint_field_found &&
               footprint_field_length == 0 && footprint_field_found == 0 &&
               std::string(footprint_field_output) == "footprint-field-sentinel");

    const char* missing_uuid = "00000000-0000-0000-0000-000000000001";
    int32_t missing_found = 77;
    char missing_buffer[8] = {'m', 'i', 's', 's', 'i', 'n', 'g', '\0'};
    const int32_t missing_result = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, sheet_path, missing_uuid, KUA_UI_DOCUMENT_FIELD_VALUE, &missing_found, missing_buffer,
        sizeof(missing_buffer));
    const bool missing_item_ok = missing_result == 0 && missing_found == 0 && missing_buffer[0] == 'm';

    int32_t invalid_found = 77;
    char invalid_buffer[8] = {'i', 'n', 'v', 'a', 'l', 'i', 'd', '\0'};
    const int32_t invalid_kind = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, sheet_path, item_uuid.c_str(), UINT32_MAX, &invalid_found, invalid_buffer,
        sizeof(invalid_buffer));
    const bool invalid_kind_ok = invalid_kind == -1 && invalid_found == 77 && invalid_buffer[0] == 'i';

    int32_t wrong_scope_found = 77;
    char wrong_scope_buffer[8] = {'s', 'c', 'o', 'p', 'e', '\0', '\0', '\0'};
    const char* wrong_sheet = context && context->editor_kind == KUA_EDITOR_PCB ? "not-empty" : "wrong-sheet-path";
    const int32_t wrong_scope = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, wrong_sheet, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_VALUE, &wrong_scope_found,
        wrong_scope_buffer, sizeof(wrong_scope_buffer));
    const bool wrong_scope_ok = wrong_scope == -1 && wrong_scope_found == 77 && wrong_scope_buffer[0] == 's';

    int32_t wrong_document_found = 77;
    char wrong_document_buffer[8] = {'d', 'o', 'c', 'u', 'm', 'e', 'n', '\0'};
    const int32_t wrong_document = state.host->editor->ui_document_get_builtin_field_value(
        frame, "ffffffff-ffff-ffff-ffff-ffffffffffff", sheet_path, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_VALUE,
        &wrong_document_found, wrong_document_buffer, sizeof(wrong_document_buffer));
    const bool wrong_document_ok =
        wrong_document == -1 && wrong_document_found == 77 && wrong_document_buffer[0] == 'd';

    int32_t null_buffer_found = 77;
    const int32_t null_buffer = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, sheet_path, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_VALUE, &null_buffer_found, nullptr,
        1);
    const bool null_buffer_ok = null_buffer == -1 && null_buffer_found == 77;

    alignas(int32_t) char overlap[16] = {'o', 'v', 'e', 'r', 'l', 'a', 'p', '\0'};
    const int32_t overlap_sentinel = 0x12345678;
    std::memcpy(overlap, &overlap_sentinel, sizeof(overlap_sentinel));
    const int32_t overlap_result = state.host->editor->ui_document_get_builtin_field_value(
        frame, document_uuid, sheet_path, item_uuid.c_str(), KUA_UI_DOCUMENT_FIELD_VALUE,
        reinterpret_cast<int32_t*>(overlap), overlap, sizeof(overlap));
    int32_t overlap_after = 0;
    std::memcpy(&overlap_after, overlap, sizeof(overlap_after));
    const bool overlap_ok = overlap_result == -1 && overlap_after == overlap_sentinel;

    const int32_t invalids_ok = invalid_kind_ok && wrong_scope_ok && wrong_document_ok && null_buffer_ok && overlap_ok;

    int32_t final_found = -1;
    char final_output[4096]{};
    const int32_t final_read = native_item_found
                                   ? state.host->editor->ui_document_get_builtin_field_value(
                                         frame, document_uuid, sheet_path, item_uuid.c_str(),
                                         KUA_UI_DOCUMENT_FIELD_VALUE, &final_found, final_output, sizeof(final_output))
                                   : -1;

    const int32_t selection_after = state.host->editor->ui_selection_get_count(frame);
    const int32_t modified_after = read_document_modified_state(state.host->editor, frame);
    double scale_after = 0.0, center_x_after = 0.0, center_y_after = 0.0;
    const int32_t scale_after_read = state.host->graphics->ui_view_get_scale(frame, &scale_after);
    const int32_t center_after_read = state.host->graphics->ui_view_get_center(frame, &center_x_after, &center_y_after);
    const bool no_side_effects =
        selection_before >= 0 && selection_before == selection_after && modified_before >= 0 &&
        modified_before == modified_after && scale_before_read > 0 && center_before_read > 0 && scale_after_read > 0 &&
        center_after_read > 0 &&
        std::abs(scale_before - scale_after) <= std::max(1.0e-9, std::abs(scale_before) * 1.0e-9) &&
        std::abs(center_x_before - center_x_after) <= 1.0 && std::abs(center_y_before - center_y_after) <= 1.0;

    const bool result = symbol_ok && root_path_symbol_ok && native_match && truncation_ok && reference_match &&
                        datasheet_match && description_match && footprint_field_scope_ok && missing_item_ok &&
                        invalids_ok && no_side_effects && final_read == length_query && final_found == 1 &&
                        std::string(final_output) == expected_value;

    if (diagnostic && diagnostic_capacity > 0) {
        std::snprintf(diagnostic, diagnostic_capacity,
                      "symbol=%d|root_path_symbol=%d|native_match=%d|truncation=%d|reference=%d|datasheet=%d|"
                      "description=%d|footprint_scope=%d|missing_item=%d|invalids=%d|"
                      "wrong_scope=%d|wrong_document=%d|overlap=%d|no_side_effects=%d",
                      symbol_ok ? 1 : 0, root_path_symbol_ok ? 1 : 0, native_match ? 1 : 0, truncation_ok ? 1 : 0,
                      reference_match ? 1 : 0, datasheet_match ? 1 : 0, description_match ? 1 : 0,
                      footprint_field_scope_ok ? 1 : 0, missing_item_ok ? 1 : 0, invalids_ok ? 1 : 0,
                      wrong_scope_ok ? 1 : 0, wrong_document_ok ? 1 : 0, overlap_ok ? 1 : 0, no_side_effects ? 1 : 0);
    }

    record(result ? "document-builtin-field-ready" : "document-builtin-field-failed",
           context ? context->editor_kind : static_cast<uint32_t>(KUA_EDITOR_UNKNOWN), diagnostic ? diagnostic : "");
    return result;
}

#if defined(KUA_SMOKE_WITH_WX)
namespace
{
struct NativeSchematicPathEntry
{
    KIID_PATH path;
    wxString page_number;
    size_t traversal_order{};
    SCH_SCREEN* screen{};
};

int compare_native_schematic_page_numbers(const wxString& left, const wxString& right)
{
    if (left == right)
        return 0;

    long left_numeric = 0;
    long right_numeric = 0;
    const bool left_is_numeric = left.ToLong(&left_numeric);
    const bool right_is_numeric = right.ToLong(&right_numeric);

    if (left_is_numeric && right_is_numeric)
        return left_numeric < right_numeric ? -1 : 1;

    if (left_is_numeric)
        return -1;

    if (right_is_numeric)
        return 1;

    const int natural_order = StrNumCmp(left, right);
    return natural_order < 0 ? -1 : (natural_order > 0 ? 1 : 0);
}

bool native_schematic_path_belongs_to_document(const KIID_PATH& path, const std::string& document_uuid)
{
    return !path.empty() && path.front().AsStdString() == document_uuid;
}

wxString get_native_schematic_sheet_page_number(const SCH_SHEET* sheet, const KIID_PATH& parent_path)
{
    if (!sheet)
        return wxString();

    for (const SCH_SHEET_INSTANCE& instance : sheet->GetInstances()) {
        if (instance.m_Path == parent_path)
            return instance.m_PageNumber;
    }

    return wxString();
}

bool collect_native_schematic_paths(SCH_SHEET* parent_sheet, SCH_SCREEN* parent_screen, const KIID_PATH& parent_path,
                                    const std::string& document_uuid, std::vector<NativeSchematicPathEntry>* entries,
                                    std::unordered_set<SCH_SCREEN*>* active_screens,
                                    std::unordered_set<std::string>* emitted_paths, size_t* traversal_order)
{
    if (!parent_sheet || !entries || !active_screens || !emitted_paths || !traversal_order)
        return false;

    if (!parent_screen)
        return true;

    if (!active_screens->insert(parent_screen).second)
        return false;

    // Independently mirror SCH_SCREEN::GetSheets(): order sheet symbols
    // left-to-right, top-to-bottom, with UUID as the deterministic tie-breaker.
    std::vector<SCH_SHEET*> child_sheets;
    for (SCH_ITEM* item : parent_screen->Items().OfType(SCH_SHEET_T)) {
        if (item)
            child_sheets.push_back(static_cast<SCH_SHEET*>(item));
    }

    std::sort(child_sheets.begin(), child_sheets.end(), [](const SCH_SHEET* left, const SCH_SHEET* right) {
        const VECTOR2I left_position = left->GetPosition();
        const VECTOR2I right_position = right->GetPosition();

        if (left_position.x != right_position.x)
            return left_position.x < right_position.x;

        if (left_position.y != right_position.y)
            return left_position.y < right_position.y;

        return left->m_Uuid < right->m_Uuid;
    });

    for (SCH_SHEET* child_sheet : child_sheets) {

        const SCH_FIELD* child_file_field = FindField(child_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        const SCH_FIELD* parent_file_field = FindField(parent_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        if (child_file_field && parent_file_field && child_file_field->GetText() == parent_file_field->GetText())
            continue;

        KIID_PATH full_path = parent_path;
        full_path.push_back(child_sheet->m_Uuid);

        if (!native_schematic_path_belongs_to_document(full_path, document_uuid))
            continue;

        const std::string path_key = full_path.AsString().ToStdString();
        if (!emitted_paths->insert(path_key).second)
            continue;

        const wxString page_number = get_native_schematic_sheet_page_number(child_sheet, parent_path);
        entries->push_back({full_path, page_number, (*traversal_order)++, child_sheet->GetScreen()});

        if (!collect_native_schematic_paths(child_sheet, child_sheet->GetScreen(), full_path, document_uuid, entries,
                                            active_screens, emitted_paths, traversal_order)) {
            active_screens->erase(parent_screen);
            return false;
        }
    }

    active_screens->erase(parent_screen);
    return true;
}

bool build_native_schematic_paths(SCHEMATIC* schematic, const std::string& document_uuid,
                                  std::vector<NativeSchematicPathEntry>* entries)
{
    if (!schematic || document_uuid.empty() || !entries)
        return false;

    const SCH_SHEET_PATH& current_sheet = schematic->CurrentSheet();
    if (current_sheet.empty())
        return false;

    SCH_SHEET* root_sheet = current_sheet.at(0);
    if (!root_sheet)
        return false;

    KIID_PATH root_path;
    root_path.push_back(root_sheet->m_Uuid);

    if (!native_schematic_path_belongs_to_document(root_path, document_uuid))
        return false;

    entries->clear();
    std::unordered_set<SCH_SCREEN*> active_screens;
    std::unordered_set<std::string> emitted_paths;
    size_t traversal_order = 0;

    const KIID_PATH empty_parent_path;
    wxString root_page_number = get_native_schematic_sheet_page_number(root_sheet, empty_parent_path);

    // KiCad's parser may leave the root sheet_instances record on the root screen
    // instead of copying it into the root sheet's per-instance map.
    if (root_page_number.empty()) {
        if (SCH_SCREEN* root_screen = root_sheet->GetScreen()) {
            for (const SCH_SHEET_INSTANCE& instance : root_screen->GetSheetInstances()) {
                if (instance.m_Path.empty() || instance.m_Path == root_path) {
                    root_page_number = instance.m_PageNumber;
                    break;
                }
            }
        }
    }

    emitted_paths.insert(root_path.AsString().ToStdString());
    entries->push_back({root_path, root_page_number, traversal_order++, root_sheet->GetScreen()});

    if (!collect_native_schematic_paths(root_sheet, root_sheet->GetScreen(), root_path, document_uuid, entries,
                                        &active_screens, &emitted_paths, &traversal_order))
        return false;

    std::sort(entries->begin(), entries->end(),
              [](const NativeSchematicPathEntry& left, const NativeSchematicPathEntry& right) {
                  const int page_order = compare_native_schematic_page_numbers(left.page_number, right.page_number);

                  if (page_order != 0)
                      return page_order < 0;

                  return left.traversal_order < right.traversal_order;
              });

    return !entries->empty();
}
} // namespace
#endif

bool run_project_netclass_smoke(SmokeRuntime& state, const KUA_EditorContext* context, uint64_t editor_frame)
{
    if (!state.host || !state.host->editor || !context || !editor_frame)
        return false;

    const KUA_EditorApi* editor = state.host->editor;
    if (!editor->ui_project_get_net_class_count || !editor->ui_project_get_net_class_name ||
        !editor->ui_project_get_net_class_properties)
        return false;

    const int32_t modified_before = read_document_modified_state(editor, editor_frame);
    const int32_t count = editor->ui_project_get_net_class_count(editor_frame);

    char default_name[32]{};
    char named_name[32]{};
    char short_name[2] = {'X', 'X'};
    const int32_t default_name_length = editor->ui_project_get_net_class_name(editor_frame, 0, nullptr, 0);
    const int32_t default_name_read =
        editor->ui_project_get_net_class_name(editor_frame, 0, default_name, sizeof(default_name));
    const int32_t named_name_length = editor->ui_project_get_net_class_name(editor_frame, 1, nullptr, 0);
    const int32_t named_name_read =
        editor->ui_project_get_net_class_name(editor_frame, 1, named_name, sizeof(named_name));
    const int32_t short_name_length =
        editor->ui_project_get_net_class_name(editor_frame, 1, short_name, sizeof(short_name));
    char short_name_before_out_of_range[sizeof(short_name)]{};
    std::memcpy(short_name_before_out_of_range, short_name, sizeof(short_name));

    KUA_NetClassProperties default_properties{};
    KUA_NetClassProperties named_properties{};
    const int32_t default_properties_result =
        editor->ui_project_get_net_class_properties(editor_frame, 0, &default_properties);
    const int32_t named_properties_result =
        editor->ui_project_get_net_class_properties(editor_frame, 1, &named_properties);

    KUA_NetClassProperties out_of_range_properties{};
    std::memset(&out_of_range_properties, 0x5A, sizeof(out_of_range_properties));
    const KUA_NetClassProperties out_of_range_before = out_of_range_properties;
    const int32_t out_of_range_name =
        editor->ui_project_get_net_class_name(editor_frame, 2, short_name, sizeof(short_name));
    const int32_t out_of_range_result =
        editor->ui_project_get_net_class_properties(editor_frame, 2, &out_of_range_properties);

    KUA_NetClassProperties invalid_properties{};
    std::memset(&invalid_properties, 0x3C, sizeof(invalid_properties));
    const KUA_NetClassProperties invalid_before = invalid_properties;
    const int32_t invalid_count = editor->ui_project_get_net_class_count(0);
    const int32_t invalid_name = editor->ui_project_get_net_class_name(0, 0, nullptr, 0);
    const int32_t invalid_properties_result = editor->ui_project_get_net_class_properties(0, 0, &invalid_properties);
    const int32_t null_properties_result = editor->ui_project_get_net_class_properties(editor_frame, 0, nullptr);

    const int32_t modified_after = read_document_modified_state(editor, editor_frame);
    const bool output_guards_ok =
        out_of_range_name == 0 && out_of_range_result == 0 &&
        std::memcmp(short_name, short_name_before_out_of_range, sizeof(short_name)) == 0 &&
        std::memcmp(&out_of_range_properties, &out_of_range_before, sizeof(out_of_range_properties)) == 0 &&
        invalid_count == -1 && invalid_name == -1 && invalid_properties_result == -1 &&
        std::memcmp(&invalid_properties, &invalid_before, sizeof(invalid_properties)) == 0 &&
        null_properties_result == -1;
    const bool names_ok = default_name_length == 7 && default_name_read == default_name_length &&
                          std::strcmp(default_name, "Default") == 0 && named_name_length == 8 &&
                          named_name_read == named_name_length && std::strcmp(named_name, "KUA_Test") == 0 &&
                          short_name_length == named_name_length && short_name[0] == 'K' && short_name[1] == '\0';
    const bool default_values_ok =
        default_properties.is_default == 1 && default_properties.clearance_iu == 200000 &&
        default_properties.track_width_iu == 200000 && default_properties.via_diameter_iu == 600000 &&
        default_properties.via_drill_iu == 300000 && default_properties.microvia_diameter_iu == 300000 &&
        default_properties.microvia_drill_iu == 100000 && default_properties.diff_pair_width_iu == 200000 &&
        default_properties.diff_pair_gap_iu == 250000 && default_properties.diff_pair_via_gap_iu == 250000;
    const bool named_values_ok =
        named_properties.is_default == 0 && named_properties.clearance_iu == 350000 &&
        named_properties.track_width_iu == 400000 && named_properties.via_diameter_iu == 800000 &&
        named_properties.via_drill_iu == 400000 && named_properties.microvia_diameter_iu == 350000 &&
        named_properties.microvia_drill_iu == -1 && named_properties.diff_pair_width_iu == 300000 &&
        named_properties.diff_pair_gap_iu == 280000 && named_properties.diff_pair_via_gap_iu == 320000;
    const bool result = count == 2 && default_properties_result == 1 && named_properties_result == 1 && names_ok &&
                        default_values_ok && named_values_ok && output_guards_ok && modified_before >= 0 &&
                        modified_after == modified_before;

    char details[768]{};
    std::snprintf(details, sizeof(details),
                  "count=%d|default_name=%d|default_name_length=%d|default_name_read=%d|default_name_text=%s|"
                  "named_name=%d|default_values=%d|named_values=%d|output_guards=%d|"
                  "modified_before=%d|modified_after=%d",
                  count, names_ok ? 1 : 0, default_name_length, default_name_read, default_name, named_name_read,
                  default_values_ok ? 1 : 0, named_values_ok ? 1 : 0, output_guards_ok ? 1 : 0, modified_before,
                  modified_after);
    record(result ? "project-netclass-ready" : "project-netclass-failed", context->editor_kind, details);
    return result;
}

DocumentViewResult run_document_view_smoke(SmokeRuntime& state, const KUA_EditorContext* context)
{
    bool selection_probe_present = false;
    DocumentViewResult result{};
    wxWindow* frame_window_native = context_window(state.host, context);
    EDA_DRAW_FRAME* draw_frame = context_draw_frame(state.host, context);
    EDA_DRAW_PANEL_GAL* native_canvas = context_canvas(state.host, context);
    auto* native_view = context_view(state.host, context);
    char details[768]{};
    std::snprintf(details, sizeof(details), "frame=%d|canvas=%d|view=%d", frame_window_native != nullptr,
                  native_canvas != nullptr, native_view != nullptr);
    record("window", context->editor_kind, details);

    if (!state.host || !context->editor_window || !frame_window_native || !native_canvas || !native_view) {
        record("overlay-failed", context->editor_kind, "missing-frame-canvas-or-view");
        return result;
    }

    const uint64_t overlay = state.host->graphics->overlay_create(context->editor_window);
    if (!overlay) {
        record("overlay-failed", context->editor_kind, "overlay_create-returned-zero");
        return result;
    }

    const int32_t styled =
        state.host->graphics->overlay_set_style(overlay, 0.10, 0.85, 0.20, 1.0, 0.10, 0.85, 0.20, 0.15, 1.0, 1, 0);
    const int32_t line = state.host->graphics->overlay_line(overlay, -200000.0, 0.0, 200000.0, 0.0);
    const int32_t circle = state.host->graphics->overlay_circle(overlay, 0.0, 0.0, 50000.0);
    const int32_t rectangle =
        state.host->graphics->overlay_rectangle(overlay, -100000.0, -100000.0, 100000.0, 100000.0);
    const int32_t segment =
        state.host->graphics->overlay_segment(overlay, -150000.0, -80000.0, 150000.0, -80000.0, 2500.0);
    const int32_t arc = state.host->graphics->overlay_arc(overlay, 0.0, 0.0, 40000.0, 0.0, 180.0);
    constexpr double polygon_points[] = {-70000.0, -50000.0, -30000.0, -50000.0,
                                         -30000.0, -10000.0, -70000.0, -10000.0};
    constexpr double polyline_points[] = {30000.0, -50000.0, 70000.0, -30000.0, 110000.0, -50000.0, 150000.0, -30000.0};
    const int32_t polygon = state.host->graphics->overlay_polygon(overlay, polygon_points, 4);
    const int32_t polyline = state.host->graphics->overlay_polyline(overlay, polyline_points, 4);
    const int32_t bitmap_text =
        state.host->graphics->overlay_bitmap_text(overlay, "KUA", -50000, 30000, 0.0, 20000, 30000);
    const bool overlay_invalids_ok =
        state.host->graphics->overlay_segment(0, 0.0, 0.0, 1.0, 1.0, 1.0) == -1 &&
        state.host->graphics->overlay_arc(0, 0.0, 0.0, 1.0, 0.0, 90.0) == -1 &&
        state.host->graphics->overlay_polygon(overlay, nullptr, 4) == -1 &&
        state.host->graphics->overlay_polyline(overlay, polyline_points, 1) == -1 &&
        state.host->graphics->overlay_bitmap_text(overlay, nullptr, 0, 0, 0.0, 10, 10) == -1;

    std::snprintf(details, sizeof(details),
                  "handle=%llu|style=%d|line=%d|circle=%d|rectangle=%d|segment=%d|arc=%d|"
                  "polygon=%d|polyline=%d|bitmap_text=%d|overlay_invalids=%d",
                  static_cast<unsigned long long>(overlay), styled, line, circle, rectangle, segment, arc, polygon,
                  polyline, bitmap_text, overlay_invalids_ok ? 1 : 0);
    record((styled > 0 && line > 0 && circle > 0 && rectangle > 0 && segment > 0 && arc > 0 && polygon > 0 &&
            polyline > 0 && bitmap_text > 0 && overlay_invalids_ok)
               ? "overlay-ready"
               : "overlay-failed",
           context->editor_kind, details);

    // Exercise native wxWidgets UI bindings through KUA: child windows,
    // wxNotebook pages, the editor's existing AUI manager and menu bar.
    const uint64_t frame_window = context->editor_window;
    const bool project_netclasses_ok = run_project_netclass_smoke(state, context, frame_window);
    int32_t expected_selection_has_bounds = -1;
    double expected_selection_left = 0.0;
    double expected_selection_top = 0.0;
    double expected_selection_right = 0.0;
    double expected_selection_bottom = 0.0;

    // The extension API reports native selection identity and geometry through
    // copied snapshots; the observer reports coalesced selection changes.
#if defined(KUA_SMOKE_WITH_WX)
    SELECTION& native_selection = draw_frame->GetCurrentSelection();
    EDA_ITEM* selection_probe = nullptr;

    if (context->editor_kind == KUA_EDITOR_PCB)
        selection_probe = static_cast<PCB_BASE_FRAME*>(draw_frame)->GetBoard();
    else
        selection_probe = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());

    if (selection_probe) {
        const BOX2I native_bounds = selection_probe->GetBoundingBox();
        if (native_bounds.IsValid()) {
            expected_selection_has_bounds = 1;
            expected_selection_left = static_cast<double>(native_bounds.GetLeft());
            expected_selection_top = static_cast<double>(native_bounds.GetTop());
            expected_selection_right = static_cast<double>(native_bounds.GetRight());
            expected_selection_bottom = static_cast<double>(native_bounds.GetBottom());
        } else {
            expected_selection_has_bounds = 0;
        }
    }

    const int32_t selection_before = static_cast<int32_t>(native_selection.GetSize());
    const bool selection_probe_was_selected = selection_contains(native_selection, selection_probe);
    EDA_ITEM* original_primary_item = native_selection.GetLastAddedItem();

    if (!selection_contains(native_selection, original_primary_item))
        original_primary_item = nullptr;

    // Start from a known baseline so adding the probe always changes membership.
    if (selection_probe_was_selected)
        native_selection.Remove(selection_probe);
#else
    const int32_t selection_before = 0;
    const bool selection_probe_was_selected = false;
#endif

    const uint64_t selection_observer =
        frame_window ? state.host->editor->ui_selection_observe(frame_window, &on_native_selection_event,
                                                                &state.selection_observer_primary)
                     : 0;
    const uint64_t cleanup_observer =
        frame_window ? state.host->editor->ui_selection_observe(frame_window, &on_native_selection_event,
                                                                &state.selection_observer_cleanup)
                     : 0;
    state.selection_observer_cleanup_token = cleanup_observer;
    state.selection_observer_primary.reentrant_unobserve_token = selection_observer;
    const bool selection_observer_invalids_ok =
        state.host->editor->ui_selection_observe(0, &on_native_selection_event, &state.selection_observer_primary) ==
            0 &&
        state.host->editor->ui_selection_observe(frame_window, nullptr, nullptr) == 0 &&
        state.host->editor->ui_selection_unobserve(0) == -1;

#if defined(KUA_SMOKE_WITH_WX)
    if (selection_probe) {
        native_selection.Add(selection_probe);
        selection_probe_present = true;
    }

    const int32_t selection_after_add = static_cast<int32_t>(native_selection.GetSize());
    int32_t selection_probe_index = -1;

    for (uint32_t i = 0; i < native_selection.GetSize(); ++i) {
        if (native_selection[i] == selection_probe) {
            selection_probe_index = static_cast<int32_t>(i);
            break;
        }
    }

    const bool selection_add_notified =
        wait_for_selection_observer_counts(state.selection_observer_primary, state.selection_observer_cleanup, 1, 1,
                                           selection_after_add, selection_after_add);
#else
    const int32_t selection_after_add = -1;
    const int32_t selection_probe_index = -1;
    const bool selection_add_notified = false;
#endif

    std::string expected_item_uuid;
    std::string expected_document_uuid;
    std::string expected_sheet_path;
#if defined(KUA_SMOKE_WITH_WX)
    if (selection_probe)
        expected_item_uuid = selection_probe->m_Uuid.AsStdString();

    if (context->editor_kind == KUA_EDITOR_PCB) {
        auto* board = static_cast<PCB_BASE_FRAME*>(draw_frame)->GetBoard();
        if (board)
            expected_document_uuid = board->m_Uuid.AsStdString();
    } else {
        auto* screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        auto* schematic = screen ? static_cast<SCHEMATIC*>(screen->GetParent()) : nullptr;
        if (schematic && !schematic->CurrentSheet().empty()) {
            const SCH_SHEET_PATH& active = schematic->CurrentSheet();
            if (active.at(0)) {
                expected_document_uuid = active.at(0)->m_Uuid.AsStdString();
                const wxString path = active.PathRef().AsString();
                const auto utf8 = path.utf8_str();
                expected_sheet_path = utf8.data() ? utf8.data() : "";
            }
        }
    }
#endif
    char selected_item_uuid[64]{};
    char selected_item_class[128]{};
    char selected_document_uuid[64]{};
    char selected_sheet_path[4096]{};
    const int32_t selection_count = frame_window ? state.host->editor->ui_selection_get_count(frame_window) : -1;
    const int32_t selection_identity_result =
        selection_probe_index >= 0
            ? state.host->editor->ui_selection_get_item_identity(
                  frame_window, static_cast<uint32_t>(selection_probe_index), selected_item_uuid,
                  sizeof(selected_item_uuid), selected_item_class, sizeof(selected_item_class), selected_document_uuid,
                  sizeof(selected_document_uuid), selected_sheet_path, sizeof(selected_sheet_path))
            : -1;
    int32_t selection_has_bounds = -1;
    double selection_bounds_left = -1.0;
    double selection_bounds_top = -1.0;
    double selection_bounds_right = -1.0;
    double selection_bounds_bottom = -1.0;
    const int32_t selection_bounds_result =
        selection_probe_index >= 0
            ? state.host->editor->ui_selection_get_item_bounds(
                  frame_window, static_cast<uint32_t>(selection_probe_index), &selection_has_bounds,
                  &selection_bounds_left, &selection_bounds_top, &selection_bounds_right, &selection_bounds_bottom)
            : -1;
    const bool selection_bounds_match =
        selection_bounds_result == 1 && selection_has_bounds == expected_selection_has_bounds &&
        selection_bounds_left == expected_selection_left && selection_bounds_top == expected_selection_top &&
        selection_bounds_right == expected_selection_right && selection_bounds_bottom == expected_selection_bottom;
    const char* expected_selection_class = context->editor_kind == KUA_EDITOR_PCB ? "BOARD" : "SCH_SCREEN";
    const bool item_uuid_matches =
        expected_item_uuid.size() == 36 && std::string(selected_item_uuid) == expected_item_uuid;
    const bool document_uuid_matches =
        expected_document_uuid.size() == 36 && std::string(selected_document_uuid) == expected_document_uuid;
    const bool sheet_path_matches = std::string(selected_sheet_path) == expected_sheet_path;
    const bool identity_ok = selection_identity_result > 0 && item_uuid_matches &&
                             std::string(selected_item_class) == expected_selection_class && document_uuid_matches &&
                             sheet_path_matches;
    char untouched_uuid[64] = "uuid-sentinel";
    char untouched_class[128] = "class-sentinel";
    char untouched_document[64] = "document-sentinel";
    char untouched_sheet[4096] = "sheet-sentinel";
    const bool short_buffer_rejected =
        state.host->editor->ui_selection_get_item_identity(
            frame_window, selection_probe_index < 0 ? 0u : static_cast<uint32_t>(selection_probe_index), untouched_uuid,
            1, untouched_class, sizeof(untouched_class), untouched_document, sizeof(untouched_document),
            untouched_sheet, sizeof(untouched_sheet)) == -1 &&
        std::strcmp(untouched_uuid, "uuid-sentinel") == 0 && std::strcmp(untouched_class, "class-sentinel") == 0 &&
        std::strcmp(untouched_document, "document-sentinel") == 0 &&
        std::strcmp(untouched_sheet, "sheet-sentinel") == 0;
    const bool selection_index_invalid =
        selection_count > 0 &&
        state.host->editor->ui_selection_get_item_identity(
            frame_window, static_cast<uint32_t>(selection_count), selected_item_uuid, sizeof(selected_item_uuid),
            selected_item_class, sizeof(selected_item_class), selected_document_uuid, sizeof(selected_document_uuid),
            selected_sheet_path, sizeof(selected_sheet_path)) == -1;

    char identity_alias[8192];
    char identity_alias_before[sizeof(identity_alias)];
    std::memset(identity_alias, 'A', sizeof(identity_alias));
    std::memcpy(identity_alias_before, identity_alias, sizeof(identity_alias));
    const bool selection_identity_exact_alias_rejected =
        selection_probe_index >= 0 &&
        state.host->editor->ui_selection_get_item_identity(
            frame_window, static_cast<uint32_t>(selection_probe_index), identity_alias, 128, identity_alias, 128,
            identity_alias + 512, 64, identity_alias + 1024, 4096) == -1 &&
        std::memcmp(identity_alias, identity_alias_before, sizeof(identity_alias)) == 0;

    char identity_partial_overlap[8192];
    char identity_partial_overlap_before[sizeof(identity_partial_overlap)];
    std::memset(identity_partial_overlap, 'P', sizeof(identity_partial_overlap));
    std::memcpy(identity_partial_overlap_before, identity_partial_overlap, sizeof(identity_partial_overlap));
    const bool selection_identity_partial_overlap_rejected =
        selection_probe_index >= 0 &&
        state.host->editor->ui_selection_get_item_identity(frame_window, static_cast<uint32_t>(selection_probe_index),
                                                           identity_partial_overlap, 128, identity_partial_overlap + 64,
                                                           128, identity_partial_overlap + 512, 64,
                                                           identity_partial_overlap + 1024, 4096) == -1 &&
        std::memcmp(identity_partial_overlap, identity_partial_overlap_before, sizeof(identity_partial_overlap)) == 0;
    const bool selection_identity_aliases_rejected =
        selection_identity_exact_alias_rejected && selection_identity_partial_overlap_rejected;

    int32_t untouched_bounds_flag = 41;
    double untouched_bounds_left = 42.0;
    double untouched_bounds_top = 43.0;
    double untouched_bounds_right = 44.0;
    double untouched_bounds_bottom = 45.0;
    const bool selection_bounds_invalid_index =
        selection_count > 0 &&
        state.host->editor->ui_selection_get_item_bounds(
            frame_window, static_cast<uint32_t>(selection_count), &untouched_bounds_flag, &untouched_bounds_left,
            &untouched_bounds_top, &untouched_bounds_right, &untouched_bounds_bottom) == -1 &&
        untouched_bounds_flag == 41 && untouched_bounds_left == 42.0 && untouched_bounds_top == 43.0 &&
        untouched_bounds_right == 44.0 && untouched_bounds_bottom == 45.0;

    int32_t aliased_bounds_flag = 51;
    double aliased_bounds_value = 52.0;
    double aliased_bounds_right = 53.0;
    double aliased_bounds_bottom = 54.0;
    const bool selection_bounds_overlap_rejected =
        selection_probe_index >= 0 &&
        state.host->editor->ui_selection_get_item_bounds(
            frame_window, static_cast<uint32_t>(selection_probe_index), &aliased_bounds_flag, &aliased_bounds_value,
            &aliased_bounds_value, &aliased_bounds_right, &aliased_bounds_bottom) == -1 &&
        aliased_bounds_flag == 51 && aliased_bounds_value == 52.0 && aliased_bounds_right == 53.0 &&
        aliased_bounds_bottom == 54.0;

    int32_t invalid_bounds_flag = 61;
    double invalid_bounds_left = 62.0;
    double invalid_bounds_top = 63.0;
    double invalid_bounds_right = 64.0;
    double invalid_bounds_bottom = 65.0;
    const bool selection_bounds_invalid_handles =
        state.host->editor->ui_selection_get_item_bounds(0, 0, &invalid_bounds_flag, &invalid_bounds_left,
                                                         &invalid_bounds_top, &invalid_bounds_right,
                                                         &invalid_bounds_bottom) == -1 &&
        state.host->editor->ui_selection_get_item_bounds(frame_window, 0, nullptr, &invalid_bounds_left,
                                                         &invalid_bounds_top, &invalid_bounds_right,
                                                         &invalid_bounds_bottom) == -1 &&
        invalid_bounds_flag == 61 && invalid_bounds_left == 62.0 && invalid_bounds_top == 63.0 &&
        invalid_bounds_right == 64.0 && invalid_bounds_bottom == 65.0;

    const bool selection_bounds_invalids_ok =
        selection_bounds_invalid_index && selection_bounds_overlap_rejected && selection_bounds_invalid_handles;
    const bool selection_invalids_ok = state.host->editor->ui_selection_get_count(0) == -1 &&
                                       state.host->editor->ui_selection_get_item_identity(
                                           0, 0, nullptr, 0, nullptr, 0, nullptr, 0, nullptr, 0) == -1 &&
                                       short_buffer_rejected && selection_index_invalid &&
                                       selection_identity_aliases_rejected && selection_bounds_invalids_ok;
#if defined(KUA_SMOKE_WITH_WX)
    if (selection_probe)
        native_selection.Remove(selection_probe);

    const int32_t selection_after_remove = static_cast<int32_t>(native_selection.GetSize());
    const bool selection_remove_notified =
        wait_for_selection_observer_counts(state.selection_observer_primary, state.selection_observer_cleanup, 1, 2,
                                           selection_after_add, selection_after_remove);
#else
    const int32_t selection_after_remove = -1;
    const bool selection_remove_notified = false;
#endif

    const auto& observer_stats = state.selection_observer_primary;
    const auto& cleanup_stats = state.selection_observer_cleanup;
    const bool primary_callback_count_ok = observer_stats.last_selection_count == selection_after_add;
    const bool observer_events_ok =
        selection_observer != 0 && cleanup_observer != 0 && selection_add_notified && selection_remove_notified &&
        observer_stats.changed == 1 && cleanup_stats.changed == 2 && observer_stats.reentrant_unobserve_result == 1 &&
        primary_callback_count_ok && observer_stats.last_editor_frame == frame_window &&
        cleanup_stats.last_editor_frame == frame_window &&
        cleanup_stats.last_selection_count == selection_after_remove && selection_observer_invalids_ok;

    // The primary token was removed reentrantly by the first change callback. Its
    // next unobserve must be stale; removing the second token must stop the timer.
    const int primary_changes_before_stale_unobserve = observer_stats.changed;
    const int secondary_changes_before_last_unobserve = cleanup_stats.changed;
    const int32_t primary_stale_unobserve_result = state.host->editor->ui_selection_unobserve(selection_observer);
    const int32_t final_unobserve_result = state.host->editor->ui_selection_unobserve(cleanup_observer);
    state.selection_observer_cleanup_token = 0;
#if defined(KUA_SMOKE_WITH_WX)
    // Restore the probe's original presence, then restore KiCad's original primary item.
    if (selection_probe_was_selected && selection_probe)
        native_selection.Add(selection_probe);

    if (original_primary_item && selection_contains(native_selection, original_primary_item)) {
        native_selection.Remove(original_primary_item);
        native_selection.Add(original_primary_item);
    }

    pump_selection_events_for(150);

    const bool original_primary_restored =
        !original_primary_item || native_selection.GetLastAddedItem() == original_primary_item;
    const bool selection_restored =
        static_cast<int32_t>(native_selection.GetSize()) == selection_before &&
        selection_contains(native_selection, selection_probe) == selection_probe_was_selected &&
        original_primary_restored;
#else
    const bool selection_restored = false;
#endif
    const bool unobserve_stops_callbacks = observer_stats.reentrant_unobserve_result == 1 &&
                                           primary_stale_unobserve_result == -1 && final_unobserve_result == 1 &&
                                           observer_stats.changed == primary_changes_before_stale_unobserve &&
                                           cleanup_stats.changed == secondary_changes_before_last_unobserve &&
                                           observer_stats.last_selection_count == selection_after_add &&
                                           cleanup_stats.last_selection_count == selection_after_remove;

    // Re-arm a dedicated observer for the editor-close boundary test.
    // The close hook must stop and revoke this timer before KiCad tears down the document.
    const uint64_t shutdown_cleanup_observer = state.host->editor->ui_selection_observe(
        frame_window, &on_native_selection_event, &state.selection_observer_cleanup);
    state.selection_observer_cleanup_token = shutdown_cleanup_observer;
    const bool shutdown_observer_armed = shutdown_cleanup_observer != 0;
    const bool selection_ok =
        frame_window && selection_before >= 0 &&
        selection_after_add == selection_before + (selection_probe_present && !selection_probe_was_selected ? 1 : 0) &&
        selection_after_remove == selection_before - (selection_probe_was_selected ? 1 : 0) &&
        selection_count == selection_after_add && identity_ok && selection_bounds_match && selection_invalids_ok &&
        selection_restored && observer_events_ok && unobserve_stops_callbacks && shutdown_observer_armed;
    char selection_details[9216]{};
    size_t expected_sheet_instances = 0;
#if defined(KUA_SMOKE_WITH_WX)
    if (context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        auto* screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
        if (screen)
            expected_sheet_instances = screen->GetSheetInstances().size();
    }
#endif
    std::snprintf(selection_details, sizeof(selection_details),
                  "count=%d|count_nonnegative=%d|items=%d|identity=%d|class_match=%d|"
                  "uuid_match=%d|document_uuid=%d|sheet_path=%d|bounds=%d|bounds_available=%d|"
                  "bounds_invalids=%d|invalids=%d|restore=%d|observer=%d|primary_changed=%d|"
                  "primary_reentrant_unbind=%d|primary_stale=%d|primary_count=%d|"
                  "secondary_changed_after_unbind=%d|secondary_count_after_remove=%d|sheet_instances=%zu|"
                  "expected_sheet_path=%s|actual_sheet_path=%s",
                  selection_count, selection_count >= 0 ? 1 : 0, selection_count, identity_ok ? 1 : 0,
                  std::strcmp(selected_item_class, expected_selection_class) == 0 ? 1 : 0, item_uuid_matches ? 1 : 0,
                  document_uuid_matches ? 1 : 0, sheet_path_matches ? 1 : 0, selection_bounds_match ? 1 : 0,
                  selection_has_bounds, selection_bounds_invalids_ok ? 1 : 0, selection_invalids_ok ? 1 : 0,
                  selection_restored ? 1 : 0, observer_events_ok ? 1 : 0, observer_stats.changed,
                  observer_stats.reentrant_unobserve_result == 1 ? 1 : 0, primary_stale_unobserve_result == -1 ? 1 : 0,
                  primary_callback_count_ok ? 1 : 0, cleanup_stats.changed == 2 ? 1 : 0,
                  cleanup_stats.last_selection_count == selection_after_remove ? 1 : 0, expected_sheet_instances,
                  expected_sheet_path.c_str(), selected_sheet_path);
    record(selection_ok ? "selection-ready" : "selection-failed", context->editor_kind, selection_details);

    char document_path[1024]{};
    const int32_t document_path_length =
        frame_window ? state.host->editor->ui_document_get_path(frame_window, nullptr, 0) : -1;
    const int32_t document_path_read =
        frame_window ? state.host->editor->ui_document_get_path(frame_window, document_path, sizeof(document_path))
                     : -1;
    char short_document_path[2] = {'x', 'x'};
    const int32_t document_path_truncated =
        frame_window
            ? state.host->editor->ui_document_get_path(frame_window, short_document_path, sizeof(short_document_path))
            : -1;
    const int32_t document_modified =
        frame_window ? read_document_modified_state(state.host->editor, frame_window) : -1;

    char document_uuid[64]{};
    const int32_t document_identity_length =
        frame_window ? state.host->editor->ui_document_get_identity(frame_window, nullptr, 0) : -1;
    const int32_t document_identity_read =
        frame_window ? state.host->editor->ui_document_get_identity(frame_window, document_uuid, sizeof(document_uuid))
                     : -1;
    char short_document_uuid[2] = {'x', 'x'};
    const int32_t document_identity_truncated =
        frame_window ? state.host->editor->ui_document_get_identity(frame_window, short_document_uuid,
                                                                    sizeof(short_document_uuid))
                     : -1;
    const bool document_identity_ok =
        frame_window && selection_after_remove == 0 && state.host->editor->ui_selection_get_count(frame_window) == 0 &&
        expected_document_uuid.size() == 36 &&
        document_identity_length == static_cast<int32_t>(expected_document_uuid.size()) &&
        document_identity_read == document_identity_length && std::string(document_uuid) == expected_document_uuid &&
        document_identity_truncated == document_identity_length && short_document_uuid[0] == document_uuid[0] &&
        short_document_uuid[1] == '\0' && state.host->editor->ui_document_get_identity(0, nullptr, 0) == -1 &&
        state.host->editor->ui_document_get_identity(frame_window, nullptr, 1) == -1;

    bool document_focus_ok = false;
    bool document_focus_items_ok = false;
    std::string document_item_uuid;
    std::string document_item_class;
    const bool selection_mutation_ok = run_selection_mutation_smoke(
        state, context, frame_window, document_uuid, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
        document_identity_ok, &document_focus_ok, &document_focus_items_ok, &document_item_uuid, &document_item_class);
    char builtin_field_diagnostic[512]{};
    const bool document_builtin_field_value_ok = run_builtin_field_value_smoke(
        state, context, frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
        builtin_field_diagnostic, sizeof(builtin_field_diagnostic));

    const size_t expected_document_bytes = document_path_length < 0
                                               ? 0
                                               : (document_path_length >= static_cast<int32_t>(sizeof(document_path))
                                                      ? sizeof(document_path) - 1
                                                      : static_cast<size_t>(document_path_length));
    std::int32_t invalid_modified_sentinel = 0x12345678;
    const KUA_Status invalid_modified_status =
        state.host->editor->ui_document_is_modified(0, &invalid_modified_sentinel);
    const bool document_ops_ok =
        frame_window && document_path_length >= 0 && document_path_read == document_path_length &&
        std::strlen(document_path) == expected_document_bytes && document_path_truncated == document_path_length &&
        short_document_path[document_path_length > 0 ? 1 : 0] == '\0' &&
        (document_modified == 0 || document_modified == 1) &&
        state.host->editor->ui_document_get_path(0, nullptr, 0) == -1 &&
        state.host->editor->ui_document_get_path(frame_window, nullptr, 1) == -1 &&
        invalid_modified_status == KUA_STATUS_INVALID_HANDLE && invalid_modified_sentinel == 0x12345678;

    char current_sheet_path[4096]{};
    const int32_t sheet_path_length =
        frame_window ? state.host->editor->ui_schematic_get_current_sheet_path(frame_window, nullptr, 0) : -1;
    const int32_t sheet_path_read = frame_window ? state.host->editor->ui_schematic_get_current_sheet_path(
                                                       frame_window, current_sheet_path, sizeof(current_sheet_path))
                                                 : -1;
    char short_sheet_path[2] = {'x', 'x'};
    const int32_t sheet_path_truncated = frame_window ? state.host->editor->ui_schematic_get_current_sheet_path(
                                                            frame_window, short_sheet_path, sizeof(short_sheet_path))
                                                      : -1;
    const bool sheet_path_ok =
        state.editor_kind == KUA_EDITOR_SCHEMATIC
            ? (sheet_path_length > 0 && sheet_path_read == sheet_path_length &&
               expected_sheet_path == current_sheet_path && expected_sheet_path == selected_sheet_path &&
               std::strlen(current_sheet_path) == static_cast<size_t>(sheet_path_length) &&
               sheet_path_truncated == sheet_path_length && short_sheet_path[sheet_path_length > 0 ? 1 : 0] == '\0')
            : (sheet_path_length == -1 && sheet_path_read == -1 && sheet_path_truncated == -1);

    uint32_t sheet_path_count = std::numeric_limits<uint32_t>::max();
    const int32_t sheet_path_count_result = frame_window
                                                ? state.host->editor->ui_schematic_get_sheet_path_count(
                                                      frame_window, expected_document_uuid.c_str(), &sheet_path_count)
                                                : -1;
    char first_sheet_path[4096]{};
    const int32_t first_sheet_path_length = frame_window && sheet_path_count_result == 1 && sheet_path_count > 0
                                                ? state.host->editor->ui_schematic_get_sheet_path_at(
                                                      frame_window, expected_document_uuid.c_str(), 0, nullptr, 0)
                                                : -1;
    const int32_t first_sheet_path_read =
        frame_window && sheet_path_count_result == 1 && sheet_path_count > 0
            ? state.host->editor->ui_schematic_get_sheet_path_at(frame_window, expected_document_uuid.c_str(), 0,
                                                                 first_sheet_path, sizeof(first_sheet_path))
            : -1;
    char short_first_sheet_path[2] = {'x', 'x'};
    const int32_t first_sheet_path_truncated =
        frame_window && sheet_path_count_result == 1 && sheet_path_count > 0
            ? state.host->editor->ui_schematic_get_sheet_path_at(frame_window, expected_document_uuid.c_str(), 0,
                                                                 short_first_sheet_path, sizeof(short_first_sheet_path))
            : -1;
    constexpr uint32_t kSheetPathCountSentinel = 0xA1B2C3D4;
    uint32_t untouched_sheet_path_count = kSheetPathCountSentinel;
    const int32_t sheet_path_wrong_document =
        frame_window ? state.host->editor->ui_schematic_get_sheet_path_count(frame_window, "wrong-document",
                                                                             &untouched_sheet_path_count)
                     : -1;
    const int32_t sheet_path_bad_handle = state.host->editor->ui_schematic_get_sheet_path_count(
        0, expected_document_uuid.c_str(), &untouched_sheet_path_count);
    const int32_t sheet_path_bad_count_output =
        frame_window ? state.host->editor->ui_schematic_get_sheet_path_count(frame_window,
                                                                             expected_document_uuid.c_str(), nullptr)
                     : -1;
    char untouched_sheet_path[64] = "sheet-path-sentinel";
    const int32_t sheet_path_out_of_range = frame_window && sheet_path_count_result == 1
                                                ? state.host->editor->ui_schematic_get_sheet_path_at(
                                                      frame_window, expected_document_uuid.c_str(), sheet_path_count,
                                                      untouched_sheet_path, sizeof(untouched_sheet_path))
                                                : -1;
    const int32_t sheet_path_bad_buffer =
        frame_window ? state.host->editor->ui_schematic_get_sheet_path_at(frame_window, expected_document_uuid.c_str(),
                                                                          0, nullptr, 1)
                     : -1;
    bool native_sheet_paths_match = false;
    bool native_sheet_scope_fixture_ok = false;
    size_t native_sheet_path_count = 0;
    char native_first_sheet_path[4096]{};
#if defined(KUA_SMOKE_WITH_WX)
    std::vector<NativeSchematicPathEntry> native_sheet_paths;
    auto* native_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    auto* native_schematic = native_screen ? static_cast<SCHEMATIC*>(native_screen->GetParent()) : nullptr;
    if (native_schematic &&
        build_native_schematic_paths(native_schematic, expected_document_uuid, &native_sheet_paths)) {
        const size_t root_path_count = static_cast<size_t>(
            std::count_if(native_sheet_paths.begin(), native_sheet_paths.end(),
                          [](const NativeSchematicPathEntry& entry) { return entry.path.size() == 1; }));

        // The general document/view smoke uses the flat modal-properties root.
        // Shared/nested hierarchy enumeration is exercised by the separate pinned
        // KiCad upstream issue10926 control process.
        native_sheet_path_count = native_sheet_paths.size();
        native_sheet_scope_fixture_ok = native_sheet_paths.size() == 1 && root_path_count == 1;
        native_sheet_paths_match = sheet_path_count == native_sheet_paths.size() && native_sheet_scope_fixture_ok;

        for (size_t i = 0; native_sheet_paths_match && i < native_sheet_paths.size(); ++i) {
            char native_path[4096]{};
            const int32_t native_path_length = state.host->editor->ui_schematic_get_sheet_path_at(
                frame_window, expected_document_uuid.c_str(), static_cast<uint32_t>(i), native_path,
                sizeof(native_path));
            const wxString expected_wx_path = native_sheet_paths[i].path.AsString();
            const wxScopedCharBuffer expected_utf8 = expected_wx_path.utf8_str();
            const std::string expected_path = expected_utf8.data() ? expected_utf8.data() : "";
            if (i == 0)
                std::snprintf(native_first_sheet_path, sizeof(native_first_sheet_path), "%s", expected_path.c_str());
            native_sheet_paths_match = native_path_length == static_cast<int32_t>(expected_path.size()) &&
                                       std::string(native_path) == expected_path;
        }
    }
#endif
    const bool sheet_path_invalids_ok =
        sheet_path_wrong_document == -1 && sheet_path_bad_handle == -1 && sheet_path_bad_count_output == -1 &&
        untouched_sheet_path_count == kSheetPathCountSentinel && sheet_path_out_of_range == 0 &&
        std::string(untouched_sheet_path) == "sheet-path-sentinel" && sheet_path_bad_buffer == -1;

    const bool sheet_paths_ok =
        state.editor_kind == KUA_EDITOR_SCHEMATIC
            ? (sheet_path_count_result == 1 && sheet_path_count > 0 && first_sheet_path_length > 0 &&
               first_sheet_path_read == first_sheet_path_length &&
               std::strlen(first_sheet_path) == static_cast<size_t>(first_sheet_path_length) &&
               first_sheet_path_truncated == first_sheet_path_length &&
               short_first_sheet_path[0] == first_sheet_path[0] && short_first_sheet_path[1] == '\0' &&
               sheet_path_invalids_ok && native_sheet_paths_match)
            : (sheet_path_count_result == -1 && sheet_path_count == std::numeric_limits<uint32_t>::max() &&
               sheet_path_out_of_range == -1 && sheet_path_bad_buffer == -1);

    constexpr uint64_t kCountSentinel = std::numeric_limits<uint64_t>::max();
    uint64_t footprint_count = kCountSentinel;
    uint64_t track_item_count = kCountSentinel;
    uint64_t drawing_count = kCountSentinel;
    uint64_t zone_count = kCountSentinel;
    const int32_t board_counts_result =
        frame_window ? state.host->editor->ui_board_get_item_counts(frame_window, &footprint_count, &track_item_count,
                                                                    &drawing_count, &zone_count)
                     : -1;
    const bool board_values_written = footprint_count != kCountSentinel && track_item_count != kCountSentinel &&
                                      drawing_count != kCountSentinel && zone_count != kCountSentinel;
    const bool board_values_untouched = footprint_count == kCountSentinel && track_item_count == kCountSentinel &&
                                        drawing_count == kCountSentinel && zone_count == kCountSentinel;
    const bool board_counts_ok = state.editor_kind == KUA_EDITOR_PCB
                                     ? (board_counts_result == 1 && board_values_written)
                                     : (board_counts_result == -1 && board_values_untouched);

    uint64_t invalid_board_counts[4]{};
    const bool document_summary_invalids_ok =
        state.host->editor->ui_schematic_get_current_sheet_path(0, nullptr, 0) == -1 &&
        state.host->editor->ui_schematic_get_current_sheet_path(frame_window, nullptr, 1) == -1 &&
        state.host->editor->ui_board_get_item_counts(0, &invalid_board_counts[0], &invalid_board_counts[1],
                                                     &invalid_board_counts[2], &invalid_board_counts[3]) == -1 &&
        state.host->editor->ui_board_get_item_counts(frame_window, nullptr, &invalid_board_counts[1],
                                                     &invalid_board_counts[2], &invalid_board_counts[3]) == -1 &&
        state.host->editor->ui_board_get_item_counts(frame_window, &invalid_board_counts[0], &invalid_board_counts[0],
                                                     &invalid_board_counts[2], &invalid_board_counts[3]) == -1;

    bool item_class_lookup_ok = true;
    int32_t item_class_length = -1;
    int32_t item_class_read = -1;
    int32_t item_class_truncated = -1;
    int32_t missing_item_class = -1;
    int32_t malformed_item_uuid = -1;
    int32_t wrong_document = -1;
    int32_t wrong_sheet = -1;
    int32_t invalid_handle = -1;
    int32_t invalid_buffer = -1;
    bool item_class_invalids_ok = false;
    char native_item_class[128]{};
    bool item_bounds_lookup_ok = true;
    int32_t item_bounds_result = -1;
    int32_t item_bounds_has = -1;
    double item_bounds_left = -1.0;
    double item_bounds_top = -1.0;
    double item_bounds_right = -1.0;
    double item_bounds_bottom = -1.0;
    int32_t item_bounds_missing = -1;
    int32_t item_bounds_malformed = -1;
    int32_t item_bounds_wrong_document = -1;
    int32_t item_bounds_wrong_sheet = -1;
    int32_t item_bounds_invalid_handle = -1;
    int32_t item_bounds_invalid_output = -1;
    int32_t item_bounds_overlap = -1;
    bool item_bounds_invalids_ok = false;
#if defined(KUA_SMOKE_WITH_WX)
    item_class_length = frame_window && document_item_uuid.size() == 36 && !document_item_class.empty()
                            ? state.host->editor->ui_document_get_item_class(
                                  frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                  document_item_uuid.c_str(), nullptr, 0)
                            : -1;
    item_class_read = frame_window && document_item_uuid.size() == 36 && !document_item_class.empty()
                          ? state.host->editor->ui_document_get_item_class(
                                frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                document_item_uuid.c_str(), native_item_class, sizeof(native_item_class))
                          : -1;
    char short_item_class[1] = {'x'};
    item_class_truncated = frame_window && document_item_uuid.size() == 36 && !document_item_class.empty()
                               ? state.host->editor->ui_document_get_item_class(
                                     frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                     document_item_uuid.c_str(), short_item_class, sizeof(short_item_class))
                               : -1;

    const std::string missing_item_uuid = "00000000-0000-0000-0000-000000000000";
    char untouched_item_class[128] = "item-class-sentinel";
    missing_item_class = frame_window
                             ? state.host->editor->ui_document_get_item_class(
                                   frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                   missing_item_uuid.c_str(), untouched_item_class, sizeof(untouched_item_class))
                             : -1;
    char invalid_item_class[128] = "invalid-item-sentinel";
    malformed_item_uuid = frame_window ? state.host->editor->ui_document_get_item_class(
                                             frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                             "not-a-uuid", invalid_item_class, sizeof(invalid_item_class))
                                       : -1;
    wrong_document = frame_window ? state.host->editor->ui_document_get_item_class(
                                        frame_window, "wrong-document", expected_sheet_path.c_str(),
                                        document_item_uuid.c_str(), invalid_item_class, sizeof(invalid_item_class))
                                  : -1;
    wrong_sheet = frame_window
                      ? state.host->editor->ui_document_get_item_class(frame_window, expected_document_uuid.c_str(),
                                                                       "wrong-sheet-path", document_item_uuid.c_str(),
                                                                       invalid_item_class, sizeof(invalid_item_class))
                      : -1;
    invalid_handle = state.host->editor->ui_document_get_item_class(
        0, expected_document_uuid.c_str(), expected_sheet_path.c_str(), document_item_uuid.c_str(), invalid_item_class,
        sizeof(invalid_item_class));
    invalid_buffer = frame_window
                         ? state.host->editor->ui_document_get_item_class(frame_window, expected_document_uuid.c_str(),
                                                                          expected_sheet_path.c_str(),
                                                                          document_item_uuid.c_str(), nullptr, 1)
                         : -1;
    item_class_invalids_ok = missing_item_class == 0 && std::string(untouched_item_class) == "item-class-sentinel" &&
                             malformed_item_uuid == -1 && wrong_document == -1 && wrong_sheet == -1 &&
                             invalid_handle == -1 && invalid_buffer == -1 &&
                             std::string(invalid_item_class) == "invalid-item-sentinel";
    item_class_lookup_ok =
        document_item_uuid.size() == 36 && !document_item_class.empty() && item_class_length > 0 &&
        item_class_read == item_class_length && std::string(native_item_class) == document_item_class &&
        item_class_truncated == item_class_length && short_item_class[0] == '\0' && item_class_invalids_ok;

    int32_t bounds_sentinel_flag = 41;
    double bounds_sentinel_left = 42.0;
    double bounds_sentinel_top = 43.0;
    double bounds_sentinel_right = 44.0;
    double bounds_sentinel_bottom = 45.0;
    const int32_t selection_count_before_bounds =
        frame_window ? state.host->editor->ui_selection_get_count(frame_window) : -1;
    const int32_t modified_before_bounds =
        frame_window ? read_document_modified_state(state.host->editor, frame_window) : -1;
    item_bounds_result =
        frame_window && document_item_uuid.size() == 36
            ? state.host->editor->ui_document_get_item_bounds(
                  frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(), document_item_uuid.c_str(),
                  &item_bounds_has, &item_bounds_left, &item_bounds_top, &item_bounds_right, &item_bounds_bottom)
            : -1;
    const int32_t selection_count_after_bounds =
        frame_window ? state.host->editor->ui_selection_get_count(frame_window) : -1;
    const int32_t modified_after_bounds =
        frame_window ? read_document_modified_state(state.host->editor, frame_window) : -1;
    const bool bounds_values_ok =
        item_bounds_result == 1 &&
        ((item_bounds_has == 0 && item_bounds_left == 0.0 && item_bounds_top == 0.0 && item_bounds_right == 0.0 &&
          item_bounds_bottom == 0.0) ||
         (item_bounds_has == 1 && item_bounds_left <= item_bounds_right && item_bounds_top <= item_bounds_bottom));

    item_bounds_missing =
        frame_window ? state.host->editor->ui_document_get_item_bounds(
                           frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                           "00000000-0000-0000-0000-000000000000", &bounds_sentinel_flag, &bounds_sentinel_left,
                           &bounds_sentinel_top, &bounds_sentinel_right, &bounds_sentinel_bottom)
                     : -1;
    item_bounds_malformed = frame_window
                                ? state.host->editor->ui_document_get_item_bounds(
                                      frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                      "not-a-uuid", &bounds_sentinel_flag, &bounds_sentinel_left, &bounds_sentinel_top,
                                      &bounds_sentinel_right, &bounds_sentinel_bottom)
                                : -1;
    item_bounds_wrong_document = frame_window
                                     ? state.host->editor->ui_document_get_item_bounds(
                                           frame_window, "wrong-document", expected_sheet_path.c_str(),
                                           document_item_uuid.c_str(), &bounds_sentinel_flag, &bounds_sentinel_left,
                                           &bounds_sentinel_top, &bounds_sentinel_right, &bounds_sentinel_bottom)
                                     : -1;
    item_bounds_wrong_sheet = frame_window
                                  ? state.host->editor->ui_document_get_item_bounds(
                                        frame_window, expected_document_uuid.c_str(), "wrong-sheet-path",
                                        document_item_uuid.c_str(), &bounds_sentinel_flag, &bounds_sentinel_left,
                                        &bounds_sentinel_top, &bounds_sentinel_right, &bounds_sentinel_bottom)
                                  : -1;
    item_bounds_invalid_handle = state.host->editor->ui_document_get_item_bounds(
        0, expected_document_uuid.c_str(), expected_sheet_path.c_str(), document_item_uuid.c_str(),
        &bounds_sentinel_flag, &bounds_sentinel_left, &bounds_sentinel_top, &bounds_sentinel_right,
        &bounds_sentinel_bottom);
    item_bounds_invalid_output =
        frame_window
            ? state.host->editor->ui_document_get_item_bounds(
                  frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(), document_item_uuid.c_str(),
                  &bounds_sentinel_flag, nullptr, &bounds_sentinel_top, &bounds_sentinel_right, &bounds_sentinel_bottom)
            : -1;
    double bounds_overlap_sentinel = 46.0;
    item_bounds_overlap = frame_window
                              ? state.host->editor->ui_document_get_item_bounds(
                                    frame_window, expected_document_uuid.c_str(), expected_sheet_path.c_str(),
                                    document_item_uuid.c_str(), &bounds_sentinel_flag, &bounds_overlap_sentinel,
                                    &bounds_overlap_sentinel, &bounds_sentinel_right, &bounds_sentinel_bottom)
                              : -1;
    item_bounds_invalids_ok = item_bounds_missing == 0 && item_bounds_malformed == -1 &&
                              item_bounds_wrong_document == -1 && item_bounds_wrong_sheet == -1 &&
                              item_bounds_invalid_handle == -1 && item_bounds_invalid_output == -1 &&
                              item_bounds_overlap == -1 && bounds_sentinel_flag == 41 && bounds_sentinel_left == 42.0 &&
                              bounds_sentinel_top == 43.0 && bounds_sentinel_right == 44.0 &&
                              bounds_sentinel_bottom == 45.0 && bounds_overlap_sentinel == 46.0;
    item_bounds_lookup_ok = bounds_values_ok && item_bounds_invalids_ok && selection_count_before_bounds == 0 &&
                            selection_count_after_bounds == selection_count_before_bounds &&
                            modified_before_bounds >= 0 && modified_after_bounds == modified_before_bounds;
#endif

    const bool document_summary_ok = frame_window && sheet_path_ok && sheet_paths_ok && board_counts_ok &&
                                     document_summary_invalids_ok && item_class_lookup_ok && item_bounds_lookup_ok;
    char document_summary_details[3072]{};
    std::snprintf(
        document_summary_details, sizeof(document_summary_details),
        "sheet_path=%d|sheet_paths=%d|sheet_path_fixture=%d|sheet_path_count_result=%d|sheet_path_count=%u|"
        "first_length=%d|first_read=%d|first_truncated=%d|first_path=%s|first_path_bytes=%zu|"
        "first_short=%02x,%02x|native_path_count=%zu|native_first_path=%s|native_paths_match=%d|"
        "sheet_paths_invalids=%d|board_counts=%d|item_class=%d|item_uuid=%s|expected_class=%s|actual_class=%s|"
        "length=%d|read=%d|truncated=%d|missing=%d|malformed=%d|wrong_document=%d|wrong_sheet=%d|"
        "invalid_handle=%d|invalid_buffer=%d|invalids=%d|item_bounds=%d|bounds_has=%d|bounds_left=%.0f|"
        "bounds_top=%.0f|bounds_right=%.0f|bounds_bottom=%.0f|bounds_missing=%d|bounds_malformed=%d|"
        "bounds_wrong_document=%d|bounds_wrong_sheet=%d|bounds_bad_handle=%d|bounds_bad_output=%d|"
        "bounds_overlap=%d|bounds_invalids=%d",
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? (sheet_path_ok ? 1 : 0) : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? (sheet_paths_ok ? 1 : 0) : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? (native_sheet_scope_fixture_ok ? 1 : 0) : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? sheet_path_count_result : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? sheet_path_count : 0,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? first_sheet_path_length : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? first_sheet_path_read : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? first_sheet_path_truncated : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? first_sheet_path : "",
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? std::strlen(first_sheet_path) : 0,
        static_cast<unsigned int>(static_cast<unsigned char>(short_first_sheet_path[0])),
        static_cast<unsigned int>(static_cast<unsigned char>(short_first_sheet_path[1])),
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? native_sheet_path_count : 0,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? native_first_sheet_path : "",
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? (native_sheet_paths_match ? 1 : 0) : -1,
        state.editor_kind == KUA_EDITOR_SCHEMATIC ? (sheet_path_invalids_ok ? 1 : 0) : -1,
        state.editor_kind == KUA_EDITOR_PCB ? (board_counts_ok ? 1 : 0) : -1, item_class_lookup_ok ? 1 : 0,
        document_item_uuid.c_str(), document_item_class.c_str(), native_item_class, item_class_length, item_class_read,
        item_class_truncated, missing_item_class, malformed_item_uuid, wrong_document, wrong_sheet, invalid_handle,
        invalid_buffer, document_summary_invalids_ok ? 1 : 0, item_bounds_lookup_ok ? 1 : 0, item_bounds_has,
        item_bounds_left, item_bounds_top, item_bounds_right, item_bounds_bottom, item_bounds_missing,
        item_bounds_malformed, item_bounds_wrong_document, item_bounds_wrong_sheet, item_bounds_invalid_handle,
        item_bounds_invalid_output, item_bounds_overlap, item_bounds_invalids_ok ? 1 : 0);
    record(document_summary_ok ? "document-summary-ready" : "document-summary-failed", context->editor_kind,
           document_summary_details);

    // KiCad VIEW transforms screen pixels to internal world units and back.
    // Test both absolute points (translation included) and relative vectors.
    constexpr double test_screen_x = 123.25;
    constexpr double test_screen_y = 87.5;
    double point_world_x = 0.0;
    double point_world_y = 0.0;
    double point_screen_x = 0.0;
    double point_screen_y = 0.0;
    const int32_t point_to_world =
        frame_window ? state.host->graphics->ui_view_to_world(frame_window, 1, test_screen_x, test_screen_y,
                                                              &point_world_x, &point_world_y)
                     : -1;
    const int32_t point_to_screen =
        point_to_world > 0 ? state.host->graphics->ui_view_to_screen(frame_window, 1, point_world_x, point_world_y,
                                                                     &point_screen_x, &point_screen_y)
                           : -1;

    constexpr double test_vector_x = 12.5;
    constexpr double test_vector_y = -7.75;
    double vector_world_x = 0.0;
    double vector_world_y = 0.0;
    double vector_screen_x = 0.0;
    double vector_screen_y = 0.0;
    const int32_t vector_to_world =
        frame_window ? state.host->graphics->ui_view_to_world(frame_window, 0, test_vector_x, test_vector_y,
                                                              &vector_world_x, &vector_world_y)
                     : -1;
    const int32_t vector_to_screen =
        vector_to_world > 0 ? state.host->graphics->ui_view_to_screen(frame_window, 0, vector_world_x, vector_world_y,
                                                                      &vector_screen_x, &vector_screen_y)
                            : -1;
    const int32_t invalid_view_handle =
        state.host->graphics->ui_view_to_world(0, 1, test_screen_x, test_screen_y, &point_world_x, &point_world_y);
    const int32_t invalid_absolute = state.host->graphics->ui_view_to_world(
        frame_window, 2, test_screen_x, test_screen_y, &point_world_x, &point_world_y);
    const int32_t invalid_non_finite = state.host->graphics->ui_view_to_world(
        frame_window, 1, std::numeric_limits<double>::quiet_NaN(), test_screen_y, &point_world_x, &point_world_y);
    const int32_t invalid_output = state.host->graphics->ui_view_to_screen(frame_window, 1, point_world_x,
                                                                           point_world_y, nullptr, &point_screen_y);
    double aliased_view_output = 731.25;
    const int32_t aliased_world_outputs = state.host->graphics->ui_view_to_world(
        frame_window, 1, test_screen_x, test_screen_y, &aliased_view_output, &aliased_view_output);
    const int32_t aliased_screen_outputs = state.host->graphics->ui_view_to_screen(
        frame_window, 1, point_world_x, point_world_y, &aliased_view_output, &aliased_view_output);
    const bool view_output_aliases_rejected =
        aliased_world_outputs == -1 && aliased_screen_outputs == -1 && aliased_view_output == 731.25;
    const bool view_coordinates_ok =
        point_to_world > 0 && point_to_screen > 0 && std::fabs(point_screen_x - test_screen_x) <= 1e-6 &&
        std::fabs(point_screen_y - test_screen_y) <= 1e-6 && vector_to_world > 0 && vector_to_screen > 0 &&
        std::fabs(vector_screen_x - test_vector_x) <= 1e-6 && std::fabs(vector_screen_y - test_vector_y) <= 1e-6;
    const bool view_invalids_ok = invalid_view_handle == -1 && invalid_absolute == -1 && invalid_non_finite == -1 &&
                                  invalid_output == -1 && view_output_aliases_rejected;

    double view_scale = 0.0;
    double view_center_x = 0.0;
    double view_center_y = 0.0;
    double viewport_left = 0.0;
    double viewport_top = 0.0;
    double viewport_right = 0.0;
    double viewport_bottom = 0.0;
    int32_t view_pixel_width = -1;
    int32_t view_pixel_height = -1;
    const int32_t view_scale_result =
        frame_window ? state.host->graphics->ui_view_get_scale(frame_window, &view_scale) : -1;
    const int32_t view_center_result =
        frame_window ? state.host->graphics->ui_view_get_center(frame_window, &view_center_x, &view_center_y) : -1;
    const int32_t view_pixel_size_result =
        frame_window
            ? state.host->graphics->ui_view_get_screen_pixel_size(frame_window, &view_pixel_width, &view_pixel_height)
            : -1;
    const int32_t view_viewport_result =
        frame_window ? state.host->graphics->ui_view_get_viewport(frame_window, &viewport_left, &viewport_top,
                                                                  &viewport_right, &viewport_bottom)
                     : -1;
    const int32_t view_refresh_result = frame_window ? state.host->graphics->ui_view_refresh(frame_window) : -1;
    const int32_t layer_visible_on =
        frame_window ? state.host->graphics->ui_view_set_layer_visible(frame_window, 0, 1) : -1;
    const int32_t layer_visible_off =
        frame_window ? state.host->graphics->ui_view_set_layer_visible(frame_window, 0, 0) : -1;
    const int32_t layer_display_only_on =
        frame_window ? state.host->graphics->ui_view_set_layer_display_only(frame_window, 0, 1) : -1;
    const int32_t layer_display_only_off =
        frame_window ? state.host->graphics->ui_view_set_layer_display_only(frame_window, 0, 0) : -1;
    const bool view_layer_ops_ok =
        layer_visible_on > 0 && layer_visible_off > 0 && layer_display_only_on > 0 && layer_display_only_off > 0;
    const bool view_layer_invalids_ok = state.host->graphics->ui_view_set_layer_visible(0, 0, 1) == -1 &&
                                        state.host->graphics->ui_view_set_layer_display_only(0, 0, 1) == -1 &&
                                        state.host->graphics->ui_view_set_layer_visible(frame_window, 0, 2) == -1 &&
                                        state.host->graphics->ui_view_set_layer_display_only(frame_window, 0, 2) == -1;
    const bool view_state_ok =
        view_scale_result > 0 && std::isfinite(view_scale) && view_scale > 0.0 && view_center_result > 0 &&
        std::isfinite(view_center_x) && std::isfinite(view_center_y) && view_pixel_size_result > 0 &&
        view_pixel_width > 0 && view_pixel_height > 0 && view_viewport_result > 0 && std::isfinite(viewport_left) &&
        std::isfinite(viewport_top) && std::isfinite(viewport_right) && std::isfinite(viewport_bottom) &&
        viewport_right >= viewport_left && viewport_bottom >= viewport_top && view_refresh_result > 0;

    // Exercise native zoom and pan setters, then restore the original state so
    // the smoke leaves the user's editor view unchanged.
    const double requested_view_scale = view_scale * 0.95;
    const int32_t view_set_scale_result =
        frame_window ? state.host->graphics->ui_view_set_scale(frame_window, requested_view_scale) : -1;
    double view_scale_after_set = 0.0;
    const int32_t view_scale_after_set_result =
        frame_window ? state.host->graphics->ui_view_get_scale(frame_window, &view_scale_after_set) : -1;
    const double requested_center_x = view_center_x + 1000.0;
    const double requested_center_y = view_center_y - 1000.0;
    const int32_t view_set_center_result =
        frame_window ? state.host->graphics->ui_view_set_center(frame_window, requested_center_x, requested_center_y)
                     : -1;
    double view_center_x_after_set = 0.0;
    double view_center_y_after_set = 0.0;
    const int32_t view_center_after_set_result =
        frame_window
            ? state.host->graphics->ui_view_get_center(frame_window, &view_center_x_after_set, &view_center_y_after_set)
            : -1;
    const int32_t view_restore_center_result =
        frame_window ? state.host->graphics->ui_view_set_center(frame_window, view_center_x, view_center_y) : -1;
    const int32_t view_restore_scale_result =
        frame_window ? state.host->graphics->ui_view_set_scale(frame_window, view_scale) : -1;
    const int32_t view_restore_refresh_result = frame_window ? state.host->graphics->ui_view_refresh(frame_window) : -1;
    double restored_view_scale = 0.0;
    double restored_view_center_x = 0.0;
    double restored_view_center_y = 0.0;
    const int32_t restored_view_scale_result =
        frame_window ? state.host->graphics->ui_view_get_scale(frame_window, &restored_view_scale) : -1;
    const int32_t restored_view_center_result =
        frame_window
            ? state.host->graphics->ui_view_get_center(frame_window, &restored_view_center_x, &restored_view_center_y)
            : -1;
    const bool view_restore_matches =
        restored_view_scale_result > 0 && restored_view_center_result > 0 &&
        std::fabs(restored_view_scale - view_scale) <= (std::fabs(view_scale) + 1.0) * 1e-9 &&
        std::fabs(restored_view_center_x - view_center_x) <= (std::fabs(view_center_x) + 1.0) * 1e-9 &&
        std::fabs(restored_view_center_y - view_center_y) <= (std::fabs(view_center_y) + 1.0) * 1e-9;

    // Fit a rectangle occupying one quarter of the original viewport. The
    // helper should zoom to it with 10% canvas padding, then restore the user's
    // original view state even when native VIEW clamps the requested scale.
    const double initial_view_width = viewport_right - viewport_left;
    const double initial_view_height = viewport_bottom - viewport_top;
    const double fit_bounds_left = view_center_x - initial_view_width * 0.125;
    const double fit_bounds_top = view_center_y - initial_view_height * 0.125;
    const double fit_bounds_right = view_center_x + initial_view_width * 0.125;
    const double fit_bounds_bottom = view_center_y + initial_view_height * 0.125;
    const int32_t fit_bounds_set =
        frame_window && view_state_ok && std::isfinite(initial_view_width) && std::isfinite(initial_view_height) &&
                initial_view_width > 0.0 && initial_view_height > 0.0
            ? state.host->graphics->ui_view_fit_bounds(frame_window, fit_bounds_left, fit_bounds_top, fit_bounds_right,
                                                       fit_bounds_bottom, 0.10)
            : -1;
    double fit_viewport_left = 0.0;
    double fit_viewport_top = 0.0;
    double fit_viewport_right = 0.0;
    double fit_viewport_bottom = 0.0;
    const int32_t fit_viewport_read =
        fit_bounds_set > 0
            ? state.host->graphics->ui_view_get_viewport(frame_window, &fit_viewport_left, &fit_viewport_top,
                                                         &fit_viewport_right, &fit_viewport_bottom)
            : -1;
    const double fit_tolerance_x = std::max(1.0, initial_view_width * 1e-9);
    const double fit_tolerance_y = std::max(1.0, initial_view_height * 1e-9);
    const bool fit_bounds_contained = fit_viewport_read > 0 && fit_viewport_left <= fit_bounds_left + fit_tolerance_x &&
                                      fit_viewport_top <= fit_bounds_top + fit_tolerance_y &&
                                      fit_viewport_right >= fit_bounds_right - fit_tolerance_x &&
                                      fit_viewport_bottom >= fit_bounds_bottom - fit_tolerance_y;
    const int32_t fit_restore_center =
        frame_window ? state.host->graphics->ui_view_set_center(frame_window, view_center_x, view_center_y) : -1;
    const int32_t fit_restore_scale =
        frame_window ? state.host->graphics->ui_view_set_scale(frame_window, view_scale) : -1;
    const int32_t fit_restore_refresh = frame_window ? state.host->graphics->ui_view_refresh(frame_window) : -1;
    double fit_restored_scale = 0.0;
    double fit_restored_center_x = 0.0;
    double fit_restored_center_y = 0.0;
    const int32_t fit_restore_scale_read =
        frame_window ? state.host->graphics->ui_view_get_scale(frame_window, &fit_restored_scale) : -1;
    const int32_t fit_restore_center_read =
        frame_window
            ? state.host->graphics->ui_view_get_center(frame_window, &fit_restored_center_x, &fit_restored_center_y)
            : -1;
    const bool fit_restore_matches =
        fit_restore_scale_read > 0 && fit_restore_center_read > 0 &&
        std::fabs(fit_restored_scale - view_scale) <= (std::fabs(view_scale) + 1.0) * 1e-9 &&
        std::fabs(fit_restored_center_x - view_center_x) <= (std::fabs(view_center_x) + 1.0) * 1e-9 &&
        std::fabs(fit_restored_center_y - view_center_y) <= (std::fabs(view_center_y) + 1.0) * 1e-9;
    const bool view_fit_bounds_ok = fit_bounds_set > 0 && fit_bounds_contained && fit_restore_center > 0 &&
                                    fit_restore_scale > 0 && fit_restore_refresh > 0 && fit_restore_matches;
    char fit_bounds_diagnostics[384]{};
    std::snprintf(fit_bounds_diagnostics, sizeof(fit_bounds_diagnostics),
                  "set=%d|viewport_read=%d|contained=%d|restore_center=%d|restore_scale=%d|"
                  "restore_refresh=%d|restore_matches=%d|margin=0.1",
                  fit_bounds_set, fit_viewport_read, fit_bounds_contained ? 1 : 0, fit_restore_center,
                  fit_restore_scale, fit_restore_refresh, fit_restore_matches ? 1 : 0);
    record(view_fit_bounds_ok ? "view-fit-bounds-ready" : "view-fit-bounds-failed", context->editor_kind,
           fit_bounds_diagnostics);
    const bool view_navigation_ok = view_set_scale_result > 0 && view_scale_after_set_result > 0 &&
                                    std::isfinite(view_scale_after_set) && view_scale_after_set > 0.0 &&
                                    view_set_center_result > 0 && view_center_after_set_result > 0 &&
                                    std::isfinite(view_center_x_after_set) && std::isfinite(view_center_y_after_set) &&
                                    view_restore_center_result > 0 && view_restore_scale_result > 0 &&
                                    view_restore_refresh_result > 0 && view_restore_matches && view_fit_bounds_ok;

    const int32_t invalid_view_set_scale_handle = state.host->graphics->ui_view_set_scale(0, 1.0);
    const int32_t invalid_view_set_scale_zero = state.host->graphics->ui_view_set_scale(frame_window, 0.0);
    const int32_t invalid_view_set_scale_non_finite =
        state.host->graphics->ui_view_set_scale(frame_window, std::numeric_limits<double>::quiet_NaN());
    const int32_t invalid_view_set_center_handle = state.host->graphics->ui_view_set_center(0, 0.0, 0.0);
    const int32_t invalid_view_set_center_non_finite =
        state.host->graphics->ui_view_set_center(frame_window, std::numeric_limits<double>::infinity(), 0.0);
    const int32_t invalid_view_scale_handle = state.host->graphics->ui_view_get_scale(0, &view_scale);
    const int32_t invalid_view_center_output =
        state.host->graphics->ui_view_get_center(frame_window, nullptr, &view_center_y);
    const int32_t invalid_view_pixel_output =
        state.host->graphics->ui_view_get_screen_pixel_size(frame_window, &view_pixel_width, nullptr);
    const int32_t invalid_viewport_output = state.host->graphics->ui_view_get_viewport(
        frame_window, &viewport_left, nullptr, &viewport_right, &viewport_bottom);
    const int32_t invalid_view_refresh_handle = state.host->graphics->ui_view_refresh(0);
    const bool view_state_invalids_ok = invalid_view_scale_handle == -1 && invalid_view_center_output == -1 &&
                                        invalid_view_pixel_output == -1 && invalid_viewport_output == -1 &&
                                        invalid_view_refresh_handle == -1;
    const int32_t invalid_fit_bounds_handle = state.host->graphics->ui_view_fit_bounds(
        0, fit_bounds_left, fit_bounds_top, fit_bounds_right, fit_bounds_bottom, 0.1);
    const int32_t invalid_fit_bounds_inverted = state.host->graphics->ui_view_fit_bounds(
        frame_window, fit_bounds_right, fit_bounds_top, fit_bounds_left, fit_bounds_bottom, 0.1);
    const int32_t invalid_fit_bounds_degenerate = state.host->graphics->ui_view_fit_bounds(
        frame_window, fit_bounds_left, fit_bounds_top, fit_bounds_left, fit_bounds_bottom, 0.1);
    const int32_t invalid_fit_bounds_margin = state.host->graphics->ui_view_fit_bounds(
        frame_window, fit_bounds_left, fit_bounds_top, fit_bounds_right, fit_bounds_bottom, 0.5);
    const int32_t invalid_fit_bounds_non_finite =
        state.host->graphics->ui_view_fit_bounds(frame_window, std::numeric_limits<double>::quiet_NaN(), fit_bounds_top,
                                                 fit_bounds_right, fit_bounds_bottom, 0.1);
    double view_after_invalid_fit_scale = 0.0;
    double view_after_invalid_fit_center_x = 0.0;
    double view_after_invalid_fit_center_y = 0.0;
    const int32_t view_after_invalid_fit_scale_read =
        state.host->graphics->ui_view_get_scale(frame_window, &view_after_invalid_fit_scale);
    const int32_t view_after_invalid_fit_center_read = state.host->graphics->ui_view_get_center(
        frame_window, &view_after_invalid_fit_center_x, &view_after_invalid_fit_center_y);
    const bool view_after_invalid_fit_unchanged =
        view_after_invalid_fit_scale_read > 0 && view_after_invalid_fit_center_read > 0 &&
        std::fabs(view_after_invalid_fit_scale - view_scale) <= (std::fabs(view_scale) + 1.0) * 1e-9 &&
        std::fabs(view_after_invalid_fit_center_x - view_center_x) <= (std::fabs(view_center_x) + 1.0) * 1e-9 &&
        std::fabs(view_after_invalid_fit_center_y - view_center_y) <= (std::fabs(view_center_y) + 1.0) * 1e-9;
    const bool view_fit_bounds_invalids_ok = invalid_fit_bounds_handle == -1 && invalid_fit_bounds_inverted == -1 &&
                                             invalid_fit_bounds_degenerate == -1 && invalid_fit_bounds_margin == -1 &&
                                             invalid_fit_bounds_non_finite == -1 && view_after_invalid_fit_unchanged;
    const bool view_navigation_invalids_ok = invalid_view_set_scale_handle == -1 && invalid_view_set_scale_zero == -1 &&
                                             invalid_view_set_scale_non_finite == -1 &&
                                             invalid_view_set_center_handle == -1 &&
                                             invalid_view_set_center_non_finite == -1 && view_fit_bounds_invalids_ok;

    result.frame_window = frame_window;
    result.selection_probe_document_uuid = document_uuid;
    result.selection_probe_sheet_path =
        context->editor_kind == KUA_EDITOR_PCB ? std::string{} : std::string(current_sheet_path);
    result.selection_probe_item_uuid = document_item_uuid;
    result.selection_probe_identity_ready = document_identity_ok && !result.selection_probe_document_uuid.empty() &&
                                            !result.selection_probe_item_uuid.empty() &&
                                            (context->editor_kind == KUA_EDITOR_PCB || sheet_path_ok);
    result.document_path_length = document_path_length;
    result.document_modified = document_modified;
    result.document_identity_ok = document_identity_ok;
    result.selection_mutation_ok = selection_mutation_ok;
    result.document_focus_ok = document_focus_ok;
    result.document_focus_items_ok = document_focus_items_ok;
    result.selection_ok = selection_ok;
    result.document_ops_ok = document_ops_ok;
    result.document_summary_ok = document_summary_ok;
    result.document_builtin_field_value_ok = document_builtin_field_value_ok;
    result.project_netclasses_ok = project_netclasses_ok;
    result.view_coordinates_ok = view_coordinates_ok;
    result.view_invalids_ok = view_invalids_ok;
    result.view_state_ok = view_state_ok;
    result.view_state_invalids_ok = view_state_invalids_ok;
    result.view_navigation_ok = view_navigation_ok;
    result.view_navigation_invalids_ok = view_navigation_invalids_ok;
    result.view_layer_ops_ok = view_layer_ops_ok;
    result.view_layer_invalids_ok = view_layer_invalids_ok;
    std::snprintf(result.selection_details, sizeof(result.selection_details), "%s", selection_details);
    std::snprintf(result.document_summary_details, sizeof(result.document_summary_details),
                  "%s|document_builtin_field_value=%d|%s", document_summary_details,
                  document_builtin_field_value_ok ? 1 : 0, builtin_field_diagnostic);
    return result;
}

ActionDescriptorSmokeResult run_action_descriptor_smoke(SmokeRuntime& state, uint64_t editor_frame)
{
    ActionDescriptorSmokeResult result{};
    if (!state.host || !state.host->editor->ui_action_get_count || !state.host->editor->ui_action_get_descriptor)
        return result;

    result.count = state.host->editor->ui_action_get_count(editor_frame);
    KUA_UiActionDescriptor descriptor{};

    char action_name[512]{};
    char action_group[256]{};
    result.descriptor_result =
        result.count > 0
            ? state.host->editor->ui_action_get_descriptor(editor_frame, 0, &descriptor, action_name,
                                                           sizeof(action_name), action_group, sizeof(action_group))
            : -1;

    const bool reserved_zero = std::all_of(std::begin(descriptor.reserved), std::end(descriptor.reserved),
                                           [](uint32_t value) { return value == 0; });
    const bool descriptor_valid =
        result.descriptor_result == 1 && action_name[0] != '\0' &&
        std::memchr(action_name, '\0', sizeof(action_name)) != nullptr &&
        std::memchr(action_group, '\0', sizeof(action_group)) != nullptr &&
        descriptor.scope >= KUA_UI_ACTION_SCOPE_CONTEXT && descriptor.scope <= KUA_UI_ACTION_SCOPE_GLOBAL &&
        (descriptor.flags & ~(KUA_UI_ACTION_FLAG_ACTIVATION | KUA_UI_ACTION_FLAG_NOTIFICATION)) == 0 &&
        (descriptor.toolbar_state &
         ~(KUA_UI_ACTION_TOOLBAR_HIDDEN | KUA_UI_ACTION_TOOLBAR_TOGGLE | KUA_UI_ACTION_TOOLBAR_CANCEL)) == 0 &&
        reserved_zero;

    KUA_UiActionDescriptor unchanged_descriptor{};

    unchanged_descriptor.action_id = 777;
    char unchanged_name[32] = "unchanged-name";
    char unchanged_group[32] = "unchanged-group";
    const int32_t out_of_range =
        result.count >= 0 ? state.host->editor->ui_action_get_descriptor(
                                editor_frame, static_cast<uint32_t>(result.count), &unchanged_descriptor,
                                unchanged_name, sizeof(unchanged_name), unchanged_group, sizeof(unchanged_group))
                          : -2;

    KUA_UiActionDescriptor small_buffer_descriptor{};

    small_buffer_descriptor.action_id = 888;
    char small_name[1] = {'x'};
    char small_group[32] = "unchanged-group";
    const int32_t small_buffer = state.host->editor->ui_action_get_descriptor(
        editor_frame, 0, &small_buffer_descriptor, small_name, sizeof(small_name), small_group, sizeof(small_group));

    char null_descriptor_name[32] = "unchanged-name";
    char null_descriptor_group[32] = "unchanged-group";
    const int32_t null_descriptor = state.host->editor->ui_action_get_descriptor(
        editor_frame, 0, nullptr, null_descriptor_name, sizeof(null_descriptor_name), null_descriptor_group,
        sizeof(null_descriptor_group));

    KUA_UiActionDescriptor overlap_descriptor{};
    char overlapping_buffers[512] = "unchanged";
    const int32_t overlapping_outputs = state.host->editor->ui_action_get_descriptor(
        editor_frame, 0, &overlap_descriptor, overlapping_buffers, sizeof(overlapping_buffers), overlapping_buffers,
        sizeof(overlapping_buffers));

    const int32_t invalid_count_handle = state.host->editor->ui_action_get_count(0);
    KUA_UiActionDescriptor invalid_handle_descriptor{};
    char invalid_name[32] = "unchanged-name";
    char invalid_group[32] = "unchanged-group";
    const int32_t invalid_descriptor_handle = state.host->editor->ui_action_get_descriptor(
        0, 0, &invalid_handle_descriptor, invalid_name, sizeof(invalid_name), invalid_group, sizeof(invalid_group));

    result.invalids_ok =
        out_of_range == 0 && unchanged_descriptor.action_id == 777 && std::string(unchanged_name) == "unchanged-name" &&
        std::string(unchanged_group) == "unchanged-group" && small_buffer == -1 && small_name[0] == 'x' &&
        small_buffer_descriptor.action_id == 888 && std::string(small_group) == "unchanged-group" &&
        null_descriptor == -1 && std::string(null_descriptor_name) == "unchanged-name" &&
        std::string(null_descriptor_group) == "unchanged-group" && overlapping_outputs == -1 &&
        std::string(overlapping_buffers) == "unchanged" && invalid_count_handle == -1 &&
        invalid_descriptor_handle == -1 && std::string(invalid_name) == "unchanged-name" &&
        std::string(invalid_group) == "unchanged-group";

    result.ok = result.count > 0 && descriptor_valid && result.invalids_ok;

    char details[512]{};
    std::snprintf(
        details, sizeof(details),
        "count_nonzero=%d|count=%d|descriptor=%d|name=%d|group=%d|scope=%d|flags=%d|toolbar=%d|reserved=%d|invalids=%d",
        result.count > 0 ? 1 : 0, result.count, result.descriptor_result, action_name[0] != '\0' ? 1 : 0,
        std::memchr(action_group, '\0', sizeof(action_group)) ? 1 : 0,
        descriptor.scope >= KUA_UI_ACTION_SCOPE_CONTEXT && descriptor.scope <= KUA_UI_ACTION_SCOPE_GLOBAL ? 1 : 0,
        (descriptor.flags & ~(KUA_UI_ACTION_FLAG_ACTIVATION | KUA_UI_ACTION_FLAG_NOTIFICATION)) == 0 ? 1 : 0,
        (descriptor.toolbar_state &
         ~(KUA_UI_ACTION_TOOLBAR_HIDDEN | KUA_UI_ACTION_TOOLBAR_TOGGLE | KUA_UI_ACTION_TOOLBAR_CANCEL)) == 0
            ? 1
            : 0,
        reserved_zero ? 1 : 0, result.invalids_ok ? 1 : 0);
    record(result.ok ? "action-descriptors-ready" : "action-descriptors-failed", state.editor_kind, details);
    return result;
}

} // namespace kua::smoke

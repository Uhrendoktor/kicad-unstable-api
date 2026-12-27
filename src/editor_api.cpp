#include "editor_api.h"
#include "editor_build_config.h"
#include "utf8_buffer.h"

#include "kicad_unstable_api/extension_api.h"

#include <kiway.h>
#include <project.h>
#include <project/project_file.h>
#include <project/net_settings.h>
#include <netclass.h>
#include <eda_draw_frame.h>
#include <base_screen.h>
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
#include <board.h>
#include <board_item.h>
#include <footprint.h>
#include <pcb_field.h>
#include <pcb_group.h>
#include <pcb_track.h>
#include <pcb_base_frame.h>
#include <zone.h>
#else
#include <schematic.h>
#include <sch_item.h>
#include <sch_field.h>
#include <google/protobuf/any.pb.h>
#include <google/protobuf/message.h>
#include <sch_symbol.h>
#include <sch_line.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <kiid.h>
#endif
#include <view/view.h>
#include <view/view_item.h>
#include <tool/selection.h>
#include <eda_item.h>
#include <eda_item_flags.h>
#include <template_fieldnames.h>
#include <string_utils.h>
#include <api/api_utils.h>
#include <api/internal/cross_probe_commands.pb.h>
#include <api/cross_probe_client.h>
#include <frame_type.h>
#include <mail_type.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace kua::proxy_internal
{
namespace
{

// EDA_ITEM is KiCad's public VIEW_ITEM subclass for schematic/board models.
// Avoid cross-KIFACE RTTI: the packaged kicommon library hides EDA_ITEM typeinfo.
// Use the public model-kind flags to guard a static downcast; dynamic_cast
// imports hidden EDA_ITEM RTTI across the KIFACE boundary on packaged builds.
const EDA_ITEM* as_native_eda_item(const KIGFX::VIEW_ITEM* item)
{
    if (!item || (!item->IsSCH_ITEM() && !item->IsBOARD_ITEM()))
        return nullptr;

    return static_cast<const EDA_ITEM*>(item);
}

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
template <typename ItemRange> BOARD_ITEM* find_board_item_in_range(const ItemRange& items, const KIID& item_id)
{
    for (BOARD_ITEM* candidate : items) {
        if (!candidate)
            continue;

        if (candidate->m_Uuid == item_id)
            return candidate;

        BOARD_ITEM* nested_match = nullptr;
        candidate->RunOnChildren(
            [&nested_match, &item_id](BOARD_ITEM* child) {
                if (!nested_match && child && child->m_Uuid == item_id)
                    nested_match = child;
            },
            RECURSE_MODE::RECURSE);

        if (nested_match)
            return nested_match;
    }

    return nullptr;
}

BOARD_ITEM* find_board_item_by_uuid(BOARD* board, const KIID& item_id)
{
    if (!board)
        return nullptr;

    if (BOARD_ITEM* item = find_board_item_in_range(board->Drawings(), item_id))
        return item;
    if (BOARD_ITEM* item = find_board_item_in_range(board->Footprints(), item_id))
        return item;
    if (BOARD_ITEM* item = find_board_item_in_range(board->Tracks(), item_id))
        return item;
    if (BOARD_ITEM* item = find_board_item_in_range(board->Zones(), item_id))
        return item;
    if (BOARD_ITEM* item = find_board_item_in_range(board->Groups(), item_id))
        return item;

    // BOARD is itself a native BOARD_ITEM_CONTAINER. Permit its document UUID
    // as the selection target when the board has no child items (the empty-board
    // case); on populated boards, child-item matches above take precedence.
    return board->m_Uuid == item_id ? board : nullptr;
}

void set_pcb_item_selection(BOARD_ITEM* item, SELECTION& selection, KIGFX::VIEW* view, bool selected)
{
    if (!item || !view)
        return;

    if (selected) {
        selection.Add(item);
        item->SetSelected();
        view->Hide(item, true);
        item->RunOnChildren(
            [view](BOARD_ITEM* child) {
                child->SetSelected();
                view->Hide(child, true);
            },
            RECURSE_MODE::RECURSE);
    } else {
        selection.Remove(item);
        item->ClearSelected();
        view->Hide(item, false);
        view->Update(item);
        item->RunOnChildren(
            [view](BOARD_ITEM* child) {
                child->ClearSelected();
                view->Hide(child, false);
                view->Update(child);
            },
            RECURSE_MODE::RECURSE);
    }

    view->Update(item, KIGFX::REPAINT);
}

#else
void set_schematic_item_selection(SCH_ITEM* item, SELECTION& selection, KIGFX::VIEW* view, bool selected)
{
    if (!item || !view)
        return;

    if (selected) {
        item->SetSelected();
        selection.Add(item);

        // Match KiCad's selection presentation for schematic child objects:
        // the parent and its immediate children are drawn in the selection overlay.
        if (item->Type() != SCH_GROUP_T) {
            item->RunOnChildren(
                [view](SCH_ITEM* child) {
                    child->SetSelected();
                    view->Hide(child, true);
                },
                RECURSE_MODE::NO_RECURSE);
        }

        view->Hide(item, true);
    } else {
        item->ClearSelected();
        if (item->Type() == SCH_LINE_T)
            item->ClearFlags(STARTPOINT | ENDPOINT);

        view->Hide(item, false);
        selection.Remove(item);
        item->RunOnChildren(
            [&selection, view](SCH_ITEM* child) {
                child->ClearSelected();
                view->Hide(child, false);
                selection.Remove(child);
            },
            RECURSE_MODE::NO_RECURSE);
    }

    if (item->GetParent() && item->GetParent()->Type() != SCHEMATIC_T)
        view->Update(item->GetParent(), KIGFX::REPAINT);

    view->Update(item, KIGFX::REPAINT);
}

#endif

bool selection_contains_item(const SELECTION& selection, const EDA_ITEM* item)
{
    if (!item)
        return false;

    for (const EDA_ITEM* selected_item : selection.Items()) {
        if (selected_item == item)
            return true;
    }

    return false;
}

bool find_editor_view(uint64_t editor_frame_handle, KIGFX::VIEW** view, EDA_DRAW_PANEL_GAL** canvas = nullptr)
{
    if (!view)
        return false;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) || !access.view || !access.canvas)
        return false;

    auto* native_view = static_cast<KIGFX::VIEW*>(access.view);
    auto* native_canvas = static_cast<EDA_DRAW_PANEL_GAL*>(access.canvas);
    if (native_canvas->GetView() != native_view)
        return false;

    *view = native_view;
    if (canvas)
        *canvas = native_canvas;
    return true;
}

bool find_editor_screen(uint64_t editor_frame_handle, EDA_DRAW_FRAME** draw_frame, BASE_SCREEN** screen)
{
    if (!draw_frame || !screen)
        return false;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return false;

    auto* native_frame = static_cast<EDA_DRAW_FRAME*>(access.frame);
    BASE_SCREEN* native_screen = native_frame->GetScreen();
    if (!native_screen)
        return false;

    *draw_frame = native_frame;
    *screen = native_screen;
    return true;
}

std::string wx_string_to_utf8(const wxString& value)
{
    const wxScopedCharBuffer utf8 = value.utf8_str();
    return utf8.data() ? std::string(utf8.data()) : std::string();
}

bool resolve_selection_editor_frame(uint64_t editor_frame_handle, EDA_DRAW_FRAME** frame_out)
{
    if (!gui_thread_callbacks_enabled() || !frame_out)
        return false;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return false;

    *frame_out = static_cast<EDA_DRAW_FRAME*>(access.frame);
    return *frame_out != nullptr;
}

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
SCH_ITEM* find_schematic_item_by_uuid(SCH_SCREEN* screen, const KIID& item_id)
{
    if (!screen)
        return nullptr;

    for (SCH_ITEM* candidate : screen->Items().OfType(SCH_LOCATE_ANY_T)) {
        if (!candidate)
            continue;

        if (candidate->m_Uuid == item_id)
            return candidate;

        SCH_ITEM* nested_match = nullptr;
        candidate->RunOnChildren(
            [&nested_match, &item_id](SCH_ITEM* child) {
                if (!nested_match && child && child->m_Uuid == item_id)
                    nested_match = child;
            },
            RECURSE_MODE::RECURSE);

        if (nested_match)
            return nested_match;
    }

    return nullptr;
}
#endif

bool get_selection_document_identity(EDA_DRAW_FRAME* draw_frame, std::string* document_uuid, std::string* sheet_path)
{
    if (!draw_frame || !document_uuid || !sheet_path)
        return false;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    auto* editor_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = editor_frame->GetBoard();
    if (!board)
        return false;
    *document_uuid = board->m_Uuid.AsStdString();
    sheet_path->clear();
#else
    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
    if (!schematic)
        return false;

    const SCH_SHEET_PATH& current_sheet = schematic->CurrentSheet();
    if (current_sheet.empty())
        return false;

    const SCH_SHEET* root_sheet = current_sheet.at(0);
    if (!root_sheet)
        return false;

    // Resolve the root document UUID and the exact currently displayed sheet
    // instance from the editor's active path, including shared-screen cases.
    *document_uuid = wx_string_to_utf8(root_sheet->m_Uuid.AsString());
    *sheet_path = wx_string_to_utf8(current_sheet.PathRef().AsString());
#endif

    return !document_uuid->empty();
}

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
struct SchematicSheetPathEntry
{
    KIID_PATH path;
    wxString page_number;
    size_t traversal_order{};
};

int compare_schematic_page_numbers(const wxString& left, const wxString& right)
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

bool schematic_path_belongs_to_document(const KIID_PATH& path, const std::string& document_uuid)
{
    return !path.empty() && path.front().AsStdString() == document_uuid;
}

wxString get_schematic_sheet_page_number(const SCH_SHEET* sheet, const KIID_PATH& parent_path)
{
    if (!sheet)
        return wxString();

    // SCH_SHEET_PATH::GetPageNumber() asks the last sheet for the instance
    // whose parent path is exactly this path. Missing instance metadata yields
    // an empty page number; the path itself remains part of the native hierarchy.
    for (const SCH_SHEET_INSTANCE& instance : sheet->GetInstances()) {
        if (instance.m_Path == parent_path)
            return instance.m_PageNumber;
    }

    return wxString();
}

bool collect_schematic_sheet_path_entries(SCH_SHEET* parent_sheet, SCH_SCREEN* parent_screen,
                                          const KIID_PATH& parent_path, const std::string& document_uuid,
                                          std::vector<SchematicSheetPathEntry>* entries,
                                          std::unordered_set<SCH_SCREEN*>* active_screens,
                                          std::unordered_set<std::string>* emitted_paths, size_t* traversal_order)
{
    if (!parent_sheet || !entries || !active_screens || !emitted_paths || !traversal_order)
        return false;

    if (!parent_screen)
        return true;

    // The active set prevents malformed cyclic screen graphs, while removing
    // the screen on unwind allows one shared screen to be visited per instance.
    if (!active_screens->insert(parent_screen).second)
        return false;

    // Match SCH_SCREEN::GetSheets(): collect sheet symbols, then order them
    // left-to-right, top-to-bottom, with UUID as the deterministic tie-breaker.
    // SCH_SHEET_LIST::BuildSheetList() uses this order for virtual page numbers.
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

        // Match SCH_SHEET_LIST::BuildSheetList()'s direct self-recursion guard.
        // SCH_SHEET::GetFileName() calls its non-exported GetField(FIELD_T);
        // read the same mandatory field through the inline field-vector API.
        const SCH_FIELD* child_file_field = FindField(child_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        const SCH_FIELD* parent_file_field = FindField(parent_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        if (child_file_field && parent_file_field && child_file_field->GetText() == parent_file_field->GetText())
            continue;

        KIID_PATH full_path = parent_path;
        full_path.push_back(child_sheet->m_Uuid);

        if (!schematic_path_belongs_to_document(full_path, document_uuid))
            continue;

        const std::string path_key = full_path.AsString().ToStdString();
        if (!emitted_paths->insert(path_key).second)
            continue;

        const wxString page_number = get_schematic_sheet_page_number(child_sheet, parent_path);
        entries->push_back({full_path, page_number, (*traversal_order)++});

        if (!collect_schematic_sheet_path_entries(child_sheet, child_sheet->GetScreen(), full_path, document_uuid,
                                                  entries, active_screens, emitted_paths, traversal_order)) {
            active_screens->erase(parent_screen);
            return false;
        }
    }

    active_screens->erase(parent_screen);
    return true;
}

bool build_schematic_sheet_path_snapshot(SCH_SHEET* root_sheet, const std::string& document_uuid,
                                         std::vector<KIID_PATH>* sheet_paths)
{
    if (!root_sheet || document_uuid.empty() || !sheet_paths)
        return false;

    KIID_PATH root_path;
    root_path.push_back(root_sheet->m_Uuid);

    if (!schematic_path_belongs_to_document(root_path, document_uuid))
        return false;

    std::vector<SchematicSheetPathEntry> entries;
    std::unordered_set<SCH_SCREEN*> active_screens;
    std::unordered_set<std::string> emitted_paths;
    size_t traversal_order = 0;

    // The active sheet is the entry in SCHEMATIC::m_topLevelSheets that owns the
    // current sheet path. SCHEMATIC::Hierarchy() aggregates all top-level roots;
    // this API intentionally returns only the active root document's subtree.
    // For a real top-level sheet, SCH_SHEET_PATH::Path() contains the root
    // UUID. SetPageNumber() removes that final component and stores the root
    // page against an empty parent path (not a virtual nil-UUID component).
    KIID_PATH root_parent_path;
    wxString root_page_number = get_schematic_sheet_page_number(root_sheet, root_parent_path);

    // Depending on parser load/append state, the root sheet_instances record
    // can remain on the SCH_SCREEN instead of being copied to the root sheet.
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
    entries.push_back({root_path, root_page_number, traversal_order++});

    if (!collect_schematic_sheet_path_entries(root_sheet, root_sheet->GetScreen(), root_path, document_uuid, &entries,
                                              &active_screens, &emitted_paths, &traversal_order))
        return false;

    // SCHEMATIC::BuildSheetListSortedByPageNumbers() builds depth-first paths,
    // assigns virtual page numbers in traversal order, then SortByPageNumbers():
    // user page number first, virtual page number second, path hash last.
    std::sort(entries.begin(), entries.end(),
              [](const SchematicSheetPathEntry& left, const SchematicSheetPathEntry& right) {
                  const int page_order = compare_schematic_page_numbers(left.page_number, right.page_number);

                  if (page_order != 0)
                      return page_order < 0;

                  return left.traversal_order < right.traversal_order;
              });

    sheet_paths->clear();
    sheet_paths->reserve(entries.size());
    for (SchematicSheetPathEntry& entry : entries)
        sheet_paths->push_back(std::move(entry.path));

    return !sheet_paths->empty();
}

#endif

bool get_schematic_sheet_paths(uint64_t editor_frame_handle, const char* document_uuid,
                               std::vector<KIID_PATH>* sheet_paths)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_paths)
        return false;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    (void)editor_frame_handle;
    return false;
#else
    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return false;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return false;

    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
    if (!schematic)
        return false;

    // Use inline model accessors and the per-sheet instance records. SCHEMATIC's
    // hierarchy methods and SCH_SHEET_LIST methods are not exported across KIFACE.
    const SCH_SHEET_PATH& current_sheet = schematic->CurrentSheet();
    if (current_sheet.empty())
        return false;

    return build_schematic_sheet_path_snapshot(current_sheet.at(0), actual_document_uuid, sheet_paths);
#endif
}

const EDA_ITEM* find_focus_item_by_uuid(EDA_DRAW_FRAME* draw_frame, const KIID& item_id)
{
    if (!draw_frame)
        return nullptr;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    return find_board_item_by_uuid(pcb_frame->GetBoard(), item_id);
#else
    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    SCH_ITEM* item = find_schematic_item_by_uuid(schematic_screen, item_id);
    if (item)
        return item;

    // The top-level page object shares the root screen UUID but is not stored
    // in the screen's item R-tree. Resolve that native SCH_ITEM as a fallback.
    auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
    if (!schematic)
        return nullptr;

    const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
    if (current_path.empty())
        return nullptr;

    const SCH_SHEET* current_sheet = current_path.at(current_path.size() - 1);
    return current_sheet && current_sheet->m_Uuid == item_id ? current_sheet : nullptr;
#endif
}

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_SCHEMATIC
bool resolve_document_sheet_context(EDA_DRAW_FRAME* draw_frame, const std::string& document_uuid,
                                    const char* sheet_path, SCH_SCREEN** screen_out, SCH_SHEET** sheet_out)
{
    if (!draw_frame || document_uuid.empty() || !sheet_path || sheet_path[0] == '\0' || !screen_out || !sheet_out)
        return false;

    auto* active_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    auto* schematic = active_screen ? static_cast<SCHEMATIC*>(active_screen->GetParent()) : nullptr;
    if (!schematic)
        return false;

    const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
    if (current_path.empty())
        return false;

    SCH_SHEET* root_sheet = current_path.at(0);
    if (!root_sheet || root_sheet->m_Uuid.AsStdString() != document_uuid)
        return false;

    const wxString requested_text = wxString::FromUTF8(sheet_path);
    const KIID_PATH requested_path(requested_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path ||
        !schematic_path_belongs_to_document(requested_path, document_uuid))
        return false;

    SCH_SCREEN* resolved_screen = root_sheet->GetScreen();
    SCH_SHEET* resolved_sheet = root_sheet;
    if (!resolved_screen)
        return false;

    // Follow the exact UUID components through the native sheet-symbol graph.
    // Reject the same direct-file recursion and active-screen cycles as the
    // document path enumerator, while allowing different paths to share screens.
    std::unordered_set<SCH_SCREEN*> active_screens;
    active_screens.insert(resolved_screen);

    for (size_t component = 1; component < requested_path.size(); ++component) {
        SCH_SHEET* child_sheet = nullptr;
        for (SCH_ITEM* item : resolved_screen->Items().OfType(SCH_SHEET_T)) {
            auto* candidate = item ? static_cast<SCH_SHEET*>(item) : nullptr;
            if (candidate && candidate->m_Uuid == requested_path[component]) {
                child_sheet = candidate;
                break;
            }
        }

        if (!child_sheet)
            return false;

        const SCH_FIELD* child_file_field = FindField(child_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        const SCH_FIELD* parent_file_field = FindField(resolved_sheet->GetFields(), FIELD_T::SHEET_FILENAME);
        if (child_file_field && parent_file_field && child_file_field->GetText() == parent_file_field->GetText())
            return false;

        SCH_SCREEN* child_screen = child_sheet->GetScreen();
        if (!child_screen || !active_screens.insert(child_screen).second)
            return false;

        resolved_sheet = child_sheet;
        resolved_screen = child_screen;
    }

    *screen_out = resolved_screen;
    *sheet_out = resolved_sheet;
    return true;
}
#endif

const EDA_ITEM* find_document_item_by_uuid(EDA_DRAW_FRAME* draw_frame, const std::string& document_uuid,
                                           const char* sheet_path, const KIID& item_id, bool* scope_valid)
{
    if (!scope_valid)
        return nullptr;

    *scope_valid = false;
    if (!draw_frame || !sheet_path)
        return nullptr;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return nullptr;

    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = pcb_frame->GetBoard();
    if (!board || board->m_Uuid.AsStdString() != document_uuid)
        return nullptr;

    *scope_valid = true;
    return find_board_item_by_uuid(board, item_id);
#else
    SCH_SCREEN* target_screen = nullptr;
    SCH_SHEET* target_sheet = nullptr;
    if (!resolve_document_sheet_context(draw_frame, document_uuid, sheet_path, &target_screen, &target_sheet))
        return nullptr;

    *scope_valid = true;
    if (SCH_ITEM* item = find_schematic_item_by_uuid(target_screen, item_id))
        return item;

    // A sheet object identifies the page represented by this exact path; it
    // is not stored in that page's screen item collection.
    return target_sheet && target_sheet->m_Uuid == item_id ? target_sheet : nullptr;
#endif
}

} // namespace

int32_t ui_document_get_path(uint64_t editor_frame_handle, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

    wxString path;
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    // The primary PCB frame is validated by the runtime's editor-frame registry.
    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(frame);
    BOARD* board = pcb_frame->GetBoard();
    if (board)
        path = board->GetFileName();
#else
    auto* schematic_screen = static_cast<SCH_SCREEN*>(screen);
    path = schematic_screen->GetFileName();
#endif
    return detail::write_utf8_with_length(path, buffer, capacity);
}

namespace
{
// Keep the two identity getters in the same scope as selection, focus and mutation.
// A screen may represent several instances. Only the editor knows which one is active.
int32_t read_document_identity(uint64_t editor_frame_handle, bool read_path, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &frame))
        return -1;

    std::string document_uuid;
    std::string sheet_path;
    if (!get_selection_document_identity(frame, &document_uuid, &sheet_path))
        return -1;

    const auto& value = read_path ? sheet_path : document_uuid;
    if (value.empty() || value.size() > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0) {
        const size_t copied = std::min(value.size(), static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, value.data(), copied);
        buffer[copied] = '\0';
    }

    return static_cast<int32_t>(value.size());
}
} // namespace

int32_t ui_document_get_identity(uint64_t editor_frame_handle, char* buffer, uint32_t capacity)
{
    return read_document_identity(editor_frame_handle, false, buffer, capacity);
}

int32_t ui_schematic_get_current_sheet_path(uint64_t editor_frame_handle, char* buffer, uint32_t capacity)
{
    // A board has no sheet path, so the empty-value check rejects it without writing.
    return read_document_identity(editor_frame_handle, true, buffer, capacity);
}

int32_t ui_document_is_modified(uint64_t editor_frame_handle)
{
    if (!gui_thread_callbacks_enabled())
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

    (void)frame;
    return screen->IsContentModified() ? 1 : 0;
}

int32_t ui_document_get_item_class(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                   const char* item_uuid, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid || (!buffer && capacity != 0))
        return -1;

    const wxString item_uuid_text = wxString::FromUTF8(item_uuid);
    if (!KIID::SniffTest(item_uuid_text))
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

    bool scope_valid = false;
    const EDA_ITEM* item =
        find_document_item_by_uuid(draw_frame, actual_document_uuid, sheet_path, KIID(item_uuid_text), &scope_valid);
    if (!scope_valid)
        return -1;
    if (!item)
        return 0;

    const wxString item_class = item->GetClass();
    if (item_class.empty())
        return -1;

    return detail::write_utf8_with_length(item_class, buffer, capacity);
}

int32_t ui_document_get_item_bounds(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                    const char* item_uuid, int32_t* has_bounds, double* left, double* top,
                                    double* right, double* bottom)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid || !has_bounds || !left ||
        !top || !right || !bottom)
        return -1;

    const void* outputs[] = {has_bounds, left, top, right, bottom};
    const size_t output_sizes[] = {sizeof(*has_bounds), sizeof(*left), sizeof(*top), sizeof(*right), sizeof(*bottom)};

    for (size_t i = 0; i < 5; ++i) {
        for (size_t j = i + 1; j < 5; ++j) {
            if (detail::output_ranges_overlap(outputs[i], output_sizes[i], outputs[j], output_sizes[j]))
                return -1;
        }
    }

    const wxString item_uuid_text = wxString::FromUTF8(item_uuid);
    if (!KIID::SniffTest(item_uuid_text))
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

    bool scope_valid = false;
    const EDA_ITEM* item =
        find_document_item_by_uuid(draw_frame, actual_document_uuid, sheet_path, KIID(item_uuid_text), &scope_valid);
    if (!scope_valid)
        return -1;
    if (!item)
        return 0;

    const BOX2I native_bounds = item->GetBoundingBox();
    const int32_t available = native_bounds.IsValid() ? 1 : 0;
    const double native_left = available ? static_cast<double>(native_bounds.GetLeft()) : 0.0;
    const double native_top = available ? static_cast<double>(native_bounds.GetTop()) : 0.0;
    const double native_right = available ? static_cast<double>(native_bounds.GetRight()) : 0.0;
    const double native_bottom = available ? static_cast<double>(native_bounds.GetBottom()) : 0.0;

    *has_bounds = available;
    *left = native_left;
    *top = native_top;
    *right = native_right;
    *bottom = native_bottom;
    return 1;
}

int32_t ui_schematic_get_sheet_path_count(uint64_t editor_frame_handle, const char* document_uuid, uint32_t* count)
{
    if (!count)
        return -1;

    std::vector<KIID_PATH> sheet_paths;
    if (!get_schematic_sheet_paths(editor_frame_handle, document_uuid, &sheet_paths) ||
        sheet_paths.size() > static_cast<size_t>(std::numeric_limits<uint32_t>::max()))
        return -1;

    *count = static_cast<uint32_t>(sheet_paths.size());
    return 1;
}

int32_t ui_schematic_get_sheet_path_at(uint64_t editor_frame_handle, const char* document_uuid, uint32_t index,
                                       char* buffer, uint32_t capacity)
{
    if (!buffer && capacity != 0)
        return -1;

    std::vector<KIID_PATH> sheet_paths;
    if (!get_schematic_sheet_paths(editor_frame_handle, document_uuid, &sheet_paths))
        return -1;

    if (index >= sheet_paths.size())
        return 0;

    const wxString path = sheet_paths[index].AsString();
    if (path.empty())
        return -1;

    return detail::write_utf8_with_length(path, buffer, capacity);
}

int32_t ui_board_get_item_counts(uint64_t editor_frame_handle, uint64_t* footprint_count, uint64_t* track_item_count,
                                 uint64_t* drawing_count, uint64_t* zone_count)
{
    if (!gui_thread_callbacks_enabled() || !footprint_count || !track_item_count || !drawing_count || !zone_count ||
        footprint_count == track_item_count || footprint_count == drawing_count || footprint_count == zone_count ||
        track_item_count == drawing_count || track_item_count == zone_count || drawing_count == zone_count)
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    (void)screen;
    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(frame);
    BOARD* board = pcb_frame->GetBoard();
    if (!board)
        return -1;

    const uint64_t footprints = static_cast<uint64_t>(board->Footprints().size());
    const uint64_t tracks = static_cast<uint64_t>(board->Tracks().size());
    const uint64_t drawings = static_cast<uint64_t>(board->Drawings().size());
    const uint64_t zones = static_cast<uint64_t>(board->Zones().size());

    *footprint_count = footprints;
    *track_item_count = tracks;
    *drawing_count = drawings;
    *zone_count = zones;
    return 1;
#else
    (void)frame;
    (void)screen;
    return -1;
#endif
}

int32_t ui_selection_get_count(uint64_t editor_frame_handle)
{
    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string document_uuid;
    std::string sheet_path;
    if (!get_selection_document_identity(draw_frame, &document_uuid, &sheet_path))
        return -1;

    const size_t count = draw_frame->GetCurrentSelection().GetSize();
    if (count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    return static_cast<int32_t>(count);
}

int32_t ui_selection_get_item_identity(uint64_t editor_frame_handle, uint32_t index, char* item_uuid,
                                       uint32_t item_uuid_capacity, char* item_class, uint32_t item_class_capacity,
                                       char* document_uuid, uint32_t document_uuid_capacity, char* sheet_path,
                                       uint32_t sheet_path_capacity)
{
    if (!gui_thread_callbacks_enabled() || !item_uuid || item_uuid_capacity == 0 || !item_class ||
        item_class_capacity == 0 || !document_uuid || document_uuid_capacity == 0 || !sheet_path ||
        sheet_path_capacity == 0)
        return -1;

    // Reject exact and partial output-range aliases before resolving the native selection.
    const void* output_buffers[] = {item_uuid, item_class, document_uuid, sheet_path};
    const size_t output_sizes[] = {item_uuid_capacity, item_class_capacity, document_uuid_capacity,
                                   sheet_path_capacity};
    for (size_t i = 0; i < 4; ++i) {
        for (size_t j = i + 1; j < 4; ++j) {
            if (detail::output_ranges_overlap(output_buffers[i], output_sizes[i], output_buffers[j], output_sizes[j]))
                return -1;
        }
    }

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    SELECTION& selection = draw_frame->GetCurrentSelection();
    if (index >= selection.GetSize())
        return -1;
    EDA_ITEM* item = selection[index];
    if (!item)
        return -1;

    std::string document_uuid_value;
    std::string sheet_path_value;
    if (!get_selection_document_identity(draw_frame, &document_uuid_value, &sheet_path_value))
        return -1;

    const std::string item_uuid_value = item->m_Uuid.AsStdString();
    const std::string item_class_value = wx_string_to_utf8(item->GetClass());
    if (item_uuid_value.empty() || item_class_value.empty() || item_uuid_value.size() >= item_uuid_capacity ||
        item_class_value.size() >= item_class_capacity || document_uuid_value.size() >= document_uuid_capacity ||
        sheet_path_value.size() >= sheet_path_capacity)
        return -1;

    if (!detail::write_string_exact(item_uuid_value, item_uuid, item_uuid_capacity) ||
        !detail::write_string_exact(item_class_value, item_class, item_class_capacity) ||
        !detail::write_string_exact(document_uuid_value, document_uuid, document_uuid_capacity) ||
        !detail::write_string_exact(sheet_path_value, sheet_path, sheet_path_capacity))
        return -1;
    return 1;
}

int32_t ui_selection_get_item_bounds(uint64_t editor_frame_handle, uint32_t index, int32_t* has_bounds, double* left,
                                     double* top, double* right, double* bottom)
{
    if (!gui_thread_callbacks_enabled() || !has_bounds || !left || !top || !right || !bottom)
        return -1;

    const void* outputs[] = {has_bounds, left, top, right, bottom};
    const size_t output_sizes[] = {sizeof(*has_bounds), sizeof(*left), sizeof(*top), sizeof(*right), sizeof(*bottom)};

    for (size_t i = 0; i < 5; ++i) {
        for (size_t j = i + 1; j < 5; ++j) {
            if (detail::output_ranges_overlap(outputs[i], output_sizes[i], outputs[j], output_sizes[j]))
                return -1;
        }
    }

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    const SELECTION& selection = draw_frame->GetCurrentSelection();
    if (index >= selection.GetSize())
        return -1;

    const EDA_ITEM* item = selection[index];
    if (!item)
        return -1;

    // GetBoundingBox() returns an uninitialized BOX2I for item types without
    // geometric bounds. Report that case explicitly instead of inventing a
    // zero-area rectangle at the world origin.
    const BOX2I native_bounds = item->GetBoundingBox();
    const int32_t available = native_bounds.IsValid() ? 1 : 0;
    const double native_left = available ? static_cast<double>(native_bounds.GetLeft()) : 0.0;
    const double native_top = available ? static_cast<double>(native_bounds.GetTop()) : 0.0;
    const double native_right = available ? static_cast<double>(native_bounds.GetRight()) : 0.0;
    const double native_bottom = available ? static_cast<double>(native_bounds.GetBottom()) : 0.0;

    *has_bounds = available;
    *left = native_left;
    *top = native_top;
    *right = native_right;
    *bottom = native_bottom;
    return 1;
}

int32_t ui_selection_set_item_selected(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                       const char* item_uuid, int32_t selected)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid ||
        (selected != 0 && selected != 1))
        return -1;

    const wxString item_uuid_text = wxString::FromUTF8(item_uuid);
    if (!KIID::SniffTest(item_uuid_text))
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    SELECTION& selection = draw_frame->GetCurrentSelection();
    const KIID item_id(item_uuid_text);

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return -1;

    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = pcb_frame->GetBoard();
    BOARD_ITEM* item = find_board_item_by_uuid(board, item_id);
    if (!item)
        return 0;

    const bool currently_selected = selection_contains_item(selection, item);
    if (selected && !currently_selected)
        set_pcb_item_selection(item, selection, view, true);
    else if (!selected && (currently_selected || item->IsSelected()))
        set_pcb_item_selection(item, selection, view, false);

    const bool selection_matches =
        selection_contains_item(selection, item) == (selected != 0) && item->IsSelected() == (selected != 0);
#else
    if (sheet_path[0] == '\0')
        return -1;

    const wxString sheet_path_text = wxString::FromUTF8(sheet_path);
    KIID_PATH requested_path(sheet_path_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path || actual_sheet_path != sheet_path)
        return -1;

    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    SCH_ITEM* item = find_schematic_item_by_uuid(schematic_screen, item_id);

    // The top-level page object shares the root screen UUID but is not stored
    // in the screen's item R-tree. Resolve that native SCH_ITEM as a fallback.
    if (!item) {
        auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
        if (schematic) {
            const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
            if (!current_path.empty()) {
                SCH_SHEET* current_sheet = current_path.at(current_path.size() - 1);
                if (current_sheet && current_sheet->m_Uuid == item_id)
                    item = current_sheet;
            }
        }
    }

    if (!item)
        return 0;

    const bool currently_selected = selection_contains_item(selection, item);
    if (selected && !currently_selected)
        set_schematic_item_selection(item, selection, view, true);
    else if (!selected && (currently_selected || item->IsSelected()))
        set_schematic_item_selection(item, selection, view, false);

    const bool selection_matches =
        selection_contains_item(selection, item) == (selected != 0) && item->IsSelected() == (selected != 0);
#endif

    selection.SetIsHover(false);
    draw_frame->Refresh();
    return selection_matches ? 1 : 0;
}

int32_t ui_selection_clear(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path)
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return -1;
#else
    if (sheet_path[0] == '\0')
        return -1;

    const wxString sheet_path_text = wxString::FromUTF8(sheet_path);
    KIID_PATH requested_path(sheet_path_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path || actual_sheet_path != sheet_path)
        return -1;
#endif

    SELECTION& selection = draw_frame->GetCurrentSelection();
    // Work on a snapshot because each unselect operation removes entries from
    // the live selection. Child flags/visibility use the editor's native rules.
    const std::vector<EDA_ITEM*> selected_items(selection.Items().begin(), selection.Items().end());
    for (EDA_ITEM* item : selected_items) {
        if (!selection_contains_item(selection, item))
            continue;
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
        set_pcb_item_selection(static_cast<BOARD_ITEM*>(item), selection, view, false);
#else
        set_schematic_item_selection(static_cast<SCH_ITEM*>(item), selection, view, false);
#endif
    }

    selection.SetIsHover(false);
    view->Update(&selection);
    if (!selection.Empty())
        return -1;

    draw_frame->Refresh();
    return 1;
}

int32_t ui_view_to_world(uint64_t editor_frame_handle, int32_t absolute, double screen_x, double screen_y,
                         double* world_x, double* world_y)
{
    if (!gui_thread_callbacks_enabled() || !world_x || !world_y || world_x == world_y ||
        (absolute != 0 && absolute != 1) || !std::isfinite(screen_x) || !std::isfinite(screen_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D world = view->ToWorld(VECTOR2D(screen_x, screen_y), absolute != 0);
    if (!std::isfinite(world.x) || !std::isfinite(world.y))
        return -1;

    *world_x = world.x;
    *world_y = world.y;
    return 1;
}

int32_t ui_view_to_screen(uint64_t editor_frame_handle, int32_t absolute, double world_x, double world_y,
                          double* screen_x, double* screen_y)
{
    if (!gui_thread_callbacks_enabled() || !screen_x || !screen_y || screen_x == screen_y ||
        (absolute != 0 && absolute != 1) || !std::isfinite(world_x) || !std::isfinite(world_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D screen = view->ToScreen(VECTOR2D(world_x, world_y), absolute != 0);
    if (!std::isfinite(screen.x) || !std::isfinite(screen.y))
        return -1;

    *screen_x = screen.x;
    *screen_y = screen.y;
    return 1;
}

int32_t ui_view_get_scale(uint64_t editor_frame_handle, double* scale)
{
    if (!gui_thread_callbacks_enabled() || !scale)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const double value = view->GetScale();
    if (!std::isfinite(value) || value <= 0.0)
        return -1;

    *scale = value;
    return 1;
}

int32_t ui_view_get_center(uint64_t editor_frame_handle, double* center_x, double* center_y)
{
    if (!gui_thread_callbacks_enabled() || !center_x || !center_y || center_x == center_y)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2D center = view->GetCenter();
    if (!std::isfinite(center.x) || !std::isfinite(center.y))
        return -1;

    *center_x = center.x;
    *center_y = center.y;
    return 1;
}

int32_t ui_view_get_screen_pixel_size(uint64_t editor_frame_handle, int32_t* width, int32_t* height)
{
    if (!gui_thread_callbacks_enabled() || !width || !height || width == height)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const VECTOR2I size = view->GetScreenPixelSize();
    if (size.x < 0 || size.y < 0)
        return -1;

    *width = size.x;
    *height = size.y;
    return 1;
}

int32_t ui_view_get_viewport(uint64_t editor_frame_handle, double* left, double* top, double* right, double* bottom)
{
    if (!gui_thread_callbacks_enabled() || !left || !top || !right || !bottom || left == top || left == right ||
        left == bottom || top == right || top == bottom || right == bottom)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const BOX2D viewport = view->GetViewport();
    const double l = viewport.GetLeft();
    const double t = viewport.GetTop();
    const double r = viewport.GetRight();
    const double b = viewport.GetBottom();
    if (!std::isfinite(l) || !std::isfinite(t) || !std::isfinite(r) || !std::isfinite(b) || r < l || b < t)
        return -1;

    *left = l;
    *top = t;
    *right = r;
    *bottom = b;
    return 1;
}

int32_t ui_view_refresh(uint64_t editor_frame_handle)
{
    if (!gui_thread_callbacks_enabled())
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_scale(uint64_t editor_frame_handle, double scale)
{
    if (!gui_thread_callbacks_enabled() || !std::isfinite(scale) || scale <= 0.0)
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // Preserve native VIEW min/max scale clamping and anchor-at-center behavior.
    view->SetScale(scale);
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_center(uint64_t editor_frame_handle, double center_x, double center_y)
{
    if (!gui_thread_callbacks_enabled() || !std::isfinite(center_x) || !std::isfinite(center_y))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // VIEW applies its native drawing-boundary clamping.
    view->SetCenter(VECTOR2D(center_x, center_y));
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_layer_visible(uint64_t editor_frame_handle, int32_t layer, int32_t visible)
{
    if (!gui_thread_callbacks_enabled() || (visible != 0 && visible != 1))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // KiCad intentionally ignores unknown layer IDs in this void setter.
    view->SetLayerVisible(layer, visible != 0);
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_set_layer_display_only(uint64_t editor_frame_handle, int32_t layer, int32_t display_only)
{
    if (!gui_thread_callbacks_enabled() || (display_only != 0 && display_only != 1))
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    // KiCad intentionally ignores unknown layer IDs in this void setter.
    view->SetLayerDisplayOnly(layer, display_only != 0);
    canvas->Refresh(false);
    return 1;
}

int32_t ui_view_fit_bounds(uint64_t editor_frame_handle, double left, double top, double right, double bottom,
                           double margin_fraction)
{
    if (!gui_thread_callbacks_enabled() || !std::isfinite(left) || !std::isfinite(top) || !std::isfinite(right) ||
        !std::isfinite(bottom) || !(left < right) || !(top < bottom) || !std::isfinite(margin_fraction) ||
        margin_fraction < 0.0 || margin_fraction >= 0.5)
        return -1;

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;

    const VECTOR2I screen_size = view->GetScreenPixelSize();
    if (screen_size.x <= 0 || screen_size.y <= 0)
        return -1;

    const double world_width = right - left;
    const double world_height = bottom - top;
    const double usable_fraction = 1.0 - 2.0 * margin_fraction;
    const double scale_x = static_cast<double>(screen_size.x) * usable_fraction / world_width;
    const double scale_y = static_cast<double>(screen_size.y) * usable_fraction / world_height;
    const double requested_scale = std::min(scale_x, scale_y);
    const double center_x = left + world_width * 0.5;
    const double center_y = top + world_height * 0.5;

    if (!std::isfinite(world_width) || !std::isfinite(world_height) || !std::isfinite(requested_scale) ||
        requested_scale <= 0.0 || !std::isfinite(center_x) || !std::isfinite(center_y))
        return -1;

    // Preserve native VIEW minimum/maximum zoom and drawing-boundary clamping.
    view->SetScale(requested_scale);
    view->SetCenter(VECTOR2D(center_x, center_y));
    canvas->Refresh(false);
    return 1;
}

int32_t ui_document_focus_item(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                               const char* item_uuid, double margin_fraction)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid ||
        !std::isfinite(margin_fraction) || margin_fraction < 0.0 || margin_fraction >= 0.5)
        return -1;

    const wxString item_uuid_text = wxString::FromUTF8(item_uuid);
    if (!KIID::SniffTest(item_uuid_text))
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

    const KIID item_id(item_uuid_text);
    const EDA_ITEM* item = nullptr;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return -1;

    auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = pcb_frame->GetBoard();
    item = find_board_item_by_uuid(board, item_id);
#else
    if (sheet_path[0] == '\0')
        return -1;

    const wxString sheet_path_text = wxString::FromUTF8(sheet_path);
    const KIID_PATH requested_path(sheet_path_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path || actual_sheet_path != sheet_path)
        return -1;

    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    item = find_schematic_item_by_uuid(schematic_screen, item_id);

    // The top-level page object shares the root screen UUID but is not stored
    // in the screen's item R-tree. Resolve that native SCH_ITEM as a fallback.
    if (!item) {
        auto* schematic = schematic_screen ? static_cast<SCHEMATIC*>(schematic_screen->GetParent()) : nullptr;
        if (schematic) {
            const SCH_SHEET_PATH& current_path = schematic->CurrentSheet();
            if (!current_path.empty()) {
                const SCH_SHEET* current_sheet = current_path.at(current_path.size() - 1);
                if (current_sheet && current_sheet->m_Uuid == item_id)
                    item = current_sheet;
            }
        }
    }
#endif

    if (!item)
        return 0;

    const BOX2I bounds = item->GetBoundingBox();
    if (!bounds.IsValid())
        return 0;

    const double left = static_cast<double>(bounds.GetLeft());
    const double top = static_cast<double>(bounds.GetTop());
    const double right = static_cast<double>(bounds.GetRight());
    const double bottom = static_cast<double>(bounds.GetBottom());
    if (!(left < right) || !(top < bottom))
        return 0;

    return ui_view_fit_bounds(editor_frame_handle, left, top, right, bottom, margin_fraction);
}

int32_t ui_cross_probe_highlight_net(uint64_t editor_frame_handle, const char* net_name)
{
    if (!gui_thread_callbacks_enabled() || !net_name)
        return -1;

    constexpr size_t kMaximumNetNameBytes = 4096;
    size_t net_name_length = 0;
    while (net_name_length <= kMaximumNetNameBytes && net_name[net_name_length] != '\0')
        ++net_name_length;
    if (net_name_length > kMaximumNetNameBytes)
        return -1;

    const std::string supplied_name(net_name, net_name_length);
    const wxString native_name = wxString::FromUTF8(net_name);
    if (net_name_length != 0) {
        const wxScopedCharBuffer round_trip = native_name.utf8_str();
        if (!round_trip.data() || supplied_name != round_trip.data())
            return -1;
    }

    CrossProbeFrameAccess access{};
    if (!resolve_cross_probe_frame_access(editor_frame_handle, &access) || !access.frame)
        return -1;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    constexpr FRAME_T target_frame = FRAME_SCH;
#else
    constexpr FRAME_T target_frame = FRAME_PCB_EDITOR;
#endif

    kiapi::internal::HighlightNets message;
    message.add_net_name(supplied_name);

    try {
        if (access.standalone)
            return CROSS_PROBE_CLIENT::SendToFrame(target_frame, message) ? 1 : -1;

        auto* kiway = static_cast<KIWAY*>(access.kiway);
        if (!kiway || !kiway->Player(target_frame, false))
            return -1;

        std::string payload;
        if (!kiapi::common::PackKiwayApiMessage(message, payload))
            return -1;

        kiway->ExpressMail(target_frame, MAIL_CROSS_PROBE, payload, static_cast<wxWindow*>(access.frame));
        // KIWAY mail is fire-and-forget; 1 confirms dispatch, not remote application.
        return 1;
    } catch (...) {
        return -1;
    }
}

int32_t ui_document_focus_items(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                const char* const* item_uuids, uint32_t item_count, double margin_fraction)
{
    constexpr uint32_t kMaxDocumentFocusItems = 256;
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuids || item_count == 0 ||
        item_count > kMaxDocumentFocusItems || !std::isfinite(margin_fraction) || margin_fraction < 0.0 ||
        margin_fraction >= 0.5)
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return -1;
#else
    if (sheet_path[0] == '\0')
        return -1;

    const wxString sheet_path_text = wxString::FromUTF8(sheet_path);
    const KIID_PATH requested_path(sheet_path_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path || actual_sheet_path != sheet_path)
        return -1;
#endif

    KIGFX::VIEW* view = nullptr;
    EDA_DRAW_PANEL_GAL* canvas = nullptr;
    if (!find_editor_view(editor_frame_handle, &view, &canvas) || !canvas)
        return -1;
    (void)view;

    std::vector<std::string> resolved_uuids;
    resolved_uuids.reserve(item_count);
    double left = std::numeric_limits<double>::max();
    double top = std::numeric_limits<double>::max();
    double right = std::numeric_limits<double>::lowest();
    double bottom = std::numeric_limits<double>::lowest();

    for (uint32_t index = 0; index < item_count; ++index) {
        if (!item_uuids[index])
            return -1;

        const wxString item_uuid_text = wxString::FromUTF8(item_uuids[index]);
        if (!KIID::SniffTest(item_uuid_text))
            return -1;

        const KIID item_id(item_uuid_text);
        const std::string item_key = item_id.AsStdString();
        if (std::find(resolved_uuids.begin(), resolved_uuids.end(), item_key) != resolved_uuids.end())
            continue;

        const EDA_ITEM* item = find_focus_item_by_uuid(draw_frame, item_id);
        if (!item)
            return 0;

        const BOX2I bounds = item->GetBoundingBox();
        if (!bounds.IsValid())
            return 0;

        const double item_left = static_cast<double>(bounds.GetLeft());
        const double item_top = static_cast<double>(bounds.GetTop());
        const double item_right = static_cast<double>(bounds.GetRight());
        const double item_bottom = static_cast<double>(bounds.GetBottom());
        if (!std::isfinite(item_left) || !std::isfinite(item_top) || !std::isfinite(item_right) ||
            !std::isfinite(item_bottom) || !(item_left < item_right) || !(item_top < item_bottom))
            return 0;

        left = std::min(left, item_left);
        top = std::min(top, item_top);
        right = std::max(right, item_right);
        bottom = std::max(bottom, item_bottom);
        resolved_uuids.push_back(item_key);
    }

    if (resolved_uuids.empty() || !(left < right) || !(top < bottom))
        return 0;

    // No camera state is changed until every unique UUID has been resolved
    // and contributed valid native geometry to the union.
    return ui_view_fit_bounds(editor_frame_handle, left, top, right, bottom, margin_fraction);
}

int32_t ui_canvas_query_unique_item_candidate(uint64_t editor_frame_handle, double world_x, double world_y,
                                              int32_t accuracy_iu, char* item_uuid, uint32_t item_uuid_capacity,
                                              char* item_class, uint32_t item_class_capacity, char* document_uuid,
                                              uint32_t document_uuid_capacity, char* sheet_path,
                                              uint32_t sheet_path_capacity, int32_t* view_layer, int32_t* has_bounds,
                                              double* left, double* top, double* right, double* bottom,
                                              uint32_t* candidate_count)
{
    if (!gui_thread_callbacks_enabled() || !std::isfinite(world_x) || !std::isfinite(world_y) || accuracy_iu < 0 ||
        !view_layer || !has_bounds || !left || !top || !right || !bottom || !candidate_count ||
        (!item_uuid && item_uuid_capacity != 0) || (item_uuid && item_uuid_capacity == 0) ||
        (!item_class && item_class_capacity != 0) || (item_class && item_class_capacity == 0) ||
        (!document_uuid && document_uuid_capacity != 0) || (document_uuid && document_uuid_capacity == 0) ||
        (!sheet_path && sheet_path_capacity != 0) || (sheet_path && sheet_path_capacity == 0))
        return -1;

    const void* outputs[] = {item_uuid, item_class, document_uuid, sheet_path, view_layer,     has_bounds,
                             left,      right,      top,           bottom,     candidate_count};
    const size_t output_sizes[] = {item_uuid_capacity,  item_class_capacity,     document_uuid_capacity,
                                   sheet_path_capacity, sizeof(*view_layer),     sizeof(*has_bounds),
                                   sizeof(*left),       sizeof(*right),          sizeof(*top),
                                   sizeof(*bottom),     sizeof(*candidate_count)};
    for (size_t i = 0; i < sizeof(outputs) / sizeof(outputs[0]); ++i) {
        for (size_t j = i + 1; j < sizeof(outputs) / sizeof(outputs[0]); ++j) {
            if (detail::output_ranges_overlap(outputs[i], output_sizes[i], outputs[j], output_sizes[j]))
                return -1;
        }
    }

    const long double rounded_x = std::round(static_cast<long double>(world_x));
    const long double rounded_y = std::round(static_cast<long double>(world_y));
    const long double minimum = static_cast<long double>(std::numeric_limits<int32_t>::min()) + accuracy_iu;
    const long double maximum = static_cast<long double>(std::numeric_limits<int32_t>::max()) - accuracy_iu;
    if (rounded_x < minimum || rounded_x > maximum || rounded_y < minimum || rounded_y > maximum)
        return -1;

    const int32_t point_x = static_cast<int32_t>(rounded_x);
    const int32_t point_y = static_cast<int32_t>(rounded_y);
    const VECTOR2I point(point_x, point_y);
    const BOX2I query_bounds = BOX2I::ByCorners(VECTOR2I(point_x - accuracy_iu, point_y - accuracy_iu),
                                                VECTOR2I(point_x + accuracy_iu, point_y + accuracy_iu));

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    std::vector<KIGFX::VIEW::LAYER_ITEM_PAIR> native_candidates;
    view->Query(query_bounds, native_candidates);

    std::vector<const EDA_ITEM*> unique_hits;
    std::vector<int32_t> unique_hit_layers;
    unique_hits.reserve(native_candidates.size());
    unique_hit_layers.reserve(native_candidates.size());

    for (const KIGFX::VIEW::LAYER_ITEM_PAIR& native_candidate : native_candidates) {
        const EDA_ITEM* item = as_native_eda_item(native_candidate.first);
        if (!item || std::find(unique_hits.begin(), unique_hits.end(), item) != unique_hits.end())
            continue;

        if (item->HitTest(point, accuracy_iu)) {
            unique_hits.push_back(item);
            unique_hit_layers.push_back(native_candidate.second);
        }
    }

    if (unique_hits.size() > std::numeric_limits<uint32_t>::max())
        return -1;

    const uint32_t count = static_cast<uint32_t>(unique_hits.size());
    if (count == 0) {
        *candidate_count = 0;
        return 0;
    }

    if (count > 1) {
        *candidate_count = count;
        return 2;
    }

    if (!item_uuid || !item_class || !document_uuid || !sheet_path)
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path))
        return -1;

    const EDA_ITEM* item = unique_hits.front();
    const std::string item_uuid_value = item->m_Uuid.AsStdString();
    const std::string item_class_value = wx_string_to_utf8(item->GetClass());
    const BOX2I bounds = item->GetBoundingBox();
    const int32_t bounds_available = bounds.IsValid() ? 1 : 0;
    const double native_left = bounds_available ? static_cast<double>(bounds.GetLeft()) : 0.0;
    const double native_top = bounds_available ? static_cast<double>(bounds.GetTop()) : 0.0;
    const double native_right = bounds_available ? static_cast<double>(bounds.GetRight()) : 0.0;
    const double native_bottom = bounds_available ? static_cast<double>(bounds.GetBottom()) : 0.0;

    if (item_uuid_value.empty() || item_class_value.empty() || item_uuid_value.size() >= item_uuid_capacity ||
        item_class_value.size() >= item_class_capacity || actual_document_uuid.empty() ||
        actual_document_uuid.size() >= document_uuid_capacity || actual_sheet_path.size() >= sheet_path_capacity)
        return -1;

    if (!detail::write_string_exact(item_uuid_value, item_uuid, item_uuid_capacity) ||
        !detail::write_string_exact(item_class_value, item_class, item_class_capacity) ||
        !detail::write_string_exact(actual_document_uuid, document_uuid, document_uuid_capacity) ||
        !detail::write_string_exact(actual_sheet_path, sheet_path, sheet_path_capacity))
        return -1;

    *view_layer = unique_hit_layers.front();
    *has_bounds = bounds_available;
    *left = native_left;
    *top = native_top;
    *right = native_right;
    *bottom = native_bottom;
    *candidate_count = 1;
    return 1;
}

namespace
{

int32_t resolve_project_net_settings(uint64_t editor_frame_handle, std::shared_ptr<NET_SETTINGS>* settings)
{
    if (!settings || !gui_thread_callbacks_enabled())
        return -1;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) || !access.kiway)
        return -1;

    PROJECT& project = access.kiway->Prj();
    if (project.IsNullProject()) {
        settings->reset();
        return 0;
    }

    std::shared_ptr<NET_SETTINGS> project_settings = project.GetProjectFile().NetSettings();
    if (!project_settings) {
        settings->reset();
        return 0;
    }

    *settings = std::move(project_settings);
    return 1;
}

std::shared_ptr<NETCLASS> project_net_class_at(const NET_SETTINGS& settings, uint32_t index)
{
    if (index == 0)
        return settings.GetDefaultNetclass();

    const auto& classes = settings.GetNetclasses();
    size_t position = 1;
    for (const auto& entry : classes) {
        if (position == index)
            return entry.second;

        ++position;
    }

    return {};
}

} // namespace

int32_t ui_schematic_read_symbol(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                 const char* item_uuid, KUA_SchematicSymbolVisitor visitor, void* user_data)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid || !visitor)
        return -1;
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    return 0;
#else
    try {
        EDA_DRAW_FRAME* frame = nullptr;
        std::string root_id, active_path;
        const auto uuid = wxString::FromUTF8(item_uuid);
        if (!KIID::SniffTest(uuid) || !resolve_selection_editor_frame(editor_frame, &frame) ||
            !get_selection_document_identity(frame, &root_id, &active_path) || root_id != document_uuid ||
            active_path != sheet_path)
            return -1;

        const auto* item = find_focus_item_by_uuid(frame, KIID(uuid));
        if (!item || item->Type() != SCH_SYMBOL_T)
            return 0;
        const auto* symbol = static_cast<const SCH_SYMBOL*>(item);
        auto* screen = static_cast<SCH_SCREEN*>(frame->GetScreen());
        auto* schematic = static_cast<SCHEMATIC*>(screen->GetParent());
        auto* root = schematic->CurrentSheet().at(0)->GetScreen();
        if (!root)
            return -1;
        const auto file = wx_string_to_utf8(root->GetFileName());
        const auto& id = symbol->GetLibId();
        std::string reference;
        std::vector<std::pair<std::string, std::string>> fields;

        // GetName() is KIFACE-private. The virtual field serializer runs inside
        // Eeschema and uses the exact build's untranslated name. Use its registered
        // protobuf descriptor, without linking a second copy of KiCad's schema.
        std::unique_ptr<google::protobuf::Message> data;
        const google::protobuf::FieldDescriptor* name = nullptr;
        for (const SCH_FIELD& field : symbol->GetFields()) {
            if (field.GetId() == FIELD_T::REFERENCE)
                reference = wx_string_to_utf8(field.EDA_TEXT::GetText());
            if (field.GetId() != FIELD_T::USER)
                continue;
            google::protobuf::Any packed;
            field.Serialize(packed);
            if (!data) {
                const auto* descriptor = google::protobuf::DescriptorPool::generated_pool()->FindMessageTypeByName(
                    "kiapi.schematic.types.SchematicField");
                if (!descriptor)
                    return -1;
                name = descriptor->FindFieldByName("name");
                const auto* prototype = google::protobuf::MessageFactory::generated_factory()->GetPrototype(descriptor);
                if (!prototype || !name || name->is_repeated() ||
                    name->type() != google::protobuf::FieldDescriptor::TYPE_STRING)
                    return -1;
                data.reset(prototype->New());
            }
            if (!packed.UnpackTo(data.get()))
                return -1;
            fields.emplace_back(data->GetReflection()->GetString(*data, name),
                                wx_string_to_utf8(field.EDA_TEXT::GetText()));
        }
        for (const auto& occurrence : symbol->GetInstances()) {
            if (wx_string_to_utf8(occurrence.m_Path.AsString()) == active_path) {
                reference = wx_string_to_utf8(occurrence.m_Reference);
                break;
            }
        }

        std::vector<KUA_SymbolFieldView> views;
        for (const auto& entry : fields)
            views.push_back({entry.first.c_str(), entry.second.c_str()});
        const KUA_SchematicSymbolView view{
            file.c_str(), id.GetLibNickname().c_str(),        id.GetLibItemName().c_str(), reference.c_str(),
            views.data(), static_cast<uint32_t>(views.size())};
        return visitor(&view, user_data) == 1 ? 1 : -1;
    } catch (...) {
        return -1;
    }
#endif
}

int32_t ui_document_get_builtin_field_value(uint64_t editor_frame_handle, const char* document_uuid,
                                            const char* sheet_path, const char* item_uuid, uint32_t field_kind,
                                            int32_t* field_found, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || !document_uuid || !sheet_path || !item_uuid || !field_found ||
        (!buffer && capacity != 0))
        return -1;

    if (detail::output_ranges_overlap(field_found, sizeof(*field_found), buffer, capacity))
        return -1;

    FIELD_T native_field = FIELD_T::USER;
    switch (field_kind) {
    case KUA_UI_DOCUMENT_FIELD_REFERENCE:
        native_field = FIELD_T::REFERENCE;
        break;
    case KUA_UI_DOCUMENT_FIELD_VALUE:
        native_field = FIELD_T::VALUE;
        break;
    case KUA_UI_DOCUMENT_FIELD_FOOTPRINT:
        native_field = FIELD_T::FOOTPRINT;
        break;
    case KUA_UI_DOCUMENT_FIELD_DATASHEET:
        native_field = FIELD_T::DATASHEET;
        break;
    case KUA_UI_DOCUMENT_FIELD_DESCRIPTION:
        native_field = FIELD_T::DESCRIPTION;
        break;
    default:
        return -1;
    }

    const wxString item_uuid_text = wxString::FromUTF8(item_uuid);
    if (!KIID::SniffTest(item_uuid_text))
        return -1;

    EDA_DRAW_FRAME* draw_frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &draw_frame))
        return -1;

    std::string actual_document_uuid;
    std::string actual_sheet_path;
    if (!get_selection_document_identity(draw_frame, &actual_document_uuid, &actual_sheet_path) ||
        actual_document_uuid != document_uuid)
        return -1;

#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (sheet_path[0] != '\0')
        return -1;
#else
    if (sheet_path[0] == '\0')
        return -1;

    const wxString sheet_path_text = wxString::FromUTF8(sheet_path);
    const KIID_PATH requested_path(sheet_path_text);
    if (wx_string_to_utf8(requested_path.AsString()) != sheet_path || actual_sheet_path != sheet_path)
        return -1;
#endif

    const EDA_ITEM* item = find_focus_item_by_uuid(draw_frame, KIID(item_uuid_text));
    if (!item) {
        *field_found = 0;
        return 0;
    }

    const wxString* native_text = nullptr;
#if KUA_EDITOR_KIND == KUA_EDITOR_KIND_PCB
    if (item->Type() != PCB_FOOTPRINT_T) {
        *field_found = 0;
        return 0;
    }

    const auto* footprint = static_cast<const FOOTPRINT*>(item);
    for (const PCB_FIELD* field : footprint->GetFields()) {
        if (field && field->GetId() == native_field) {
            // Call the inline EDA_TEXT getter only. PCB_FIELD name/metadata helpers
            // are KIFACE-private and are intentionally not imported by the proxy.
            native_text = &field->EDA_TEXT::GetText();
            break;
        }
    }
#else
    if (item->Type() != SCH_SYMBOL_T) {
        *field_found = 0;
        return 0;
    }

    const auto* symbol = static_cast<const SCH_SYMBOL*>(item);
    for (const SCH_FIELD& field : symbol->GetFields()) {
        if (field.GetId() == native_field) {
            // The raw stored EDA_TEXT value is inline/callable. Path- and variant-
            // resolved SCH_FIELD accessors are KIFACE-private and are not called here.
            native_text = &field.EDA_TEXT::GetText();
            break;
        }
    }
#endif

    if (!native_text) {
        *field_found = 0;
        return 0;
    }

    const int32_t required = detail::write_utf8_with_length(*native_text, buffer, capacity);
    if (required < 0)
        return -1;

    *field_found = 1;
    return required;
}

int32_t ui_project_get_net_class_count(uint64_t editor_frame_handle)
{
    std::shared_ptr<NET_SETTINGS> settings;
    const int32_t resolved = resolve_project_net_settings(editor_frame_handle, &settings);
    if (resolved <= 0)
        return resolved;

    if (!settings->GetDefaultNetclass())
        return -1;

    const size_t count = settings->GetNetclasses().size() + 1;
    if (count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    return static_cast<int32_t>(count);
}

int32_t ui_project_get_net_class_name(uint64_t editor_frame_handle, uint32_t index, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || (!buffer && capacity != 0))
        return -1;

    std::shared_ptr<NET_SETTINGS> settings;
    const int32_t resolved = resolve_project_net_settings(editor_frame_handle, &settings);
    if (resolved <= 0)
        return resolved;

    const std::shared_ptr<NETCLASS> net_class = project_net_class_at(*settings, index);
    if (!net_class)
        return 0;

    return detail::write_utf8_with_length(net_class->GetName(), buffer, capacity);
}

int32_t ui_project_get_net_class_properties(uint64_t editor_frame_handle, uint32_t index,
                                            KUA_NetClassProperties* properties)
{
    if (!properties || !gui_thread_callbacks_enabled())
        return -1;

    std::shared_ptr<NET_SETTINGS> settings;
    const int32_t resolved = resolve_project_net_settings(editor_frame_handle, &settings);
    if (resolved <= 0)
        return resolved;

    const std::shared_ptr<NETCLASS> net_class = project_net_class_at(*settings, index);
    if (!net_class)
        return 0;

    KUA_NetClassProperties snapshot{};
    snapshot.is_default = index == 0 ? 1 : 0;
    snapshot.clearance_iu = static_cast<int32_t>(net_class->GetClearance());
    snapshot.track_width_iu = static_cast<int32_t>(net_class->GetTrackWidth());
    snapshot.via_diameter_iu = static_cast<int32_t>(net_class->GetViaDiameter());
    snapshot.via_drill_iu = static_cast<int32_t>(net_class->GetViaDrill());
    snapshot.microvia_diameter_iu = static_cast<int32_t>(net_class->GetuViaDiameter());
    snapshot.microvia_drill_iu = static_cast<int32_t>(net_class->GetuViaDrill());
    snapshot.diff_pair_width_iu = static_cast<int32_t>(net_class->GetDiffPairWidth());
    snapshot.diff_pair_gap_iu = static_cast<int32_t>(net_class->GetDiffPairGap());
    snapshot.diff_pair_via_gap_iu = static_cast<int32_t>(net_class->GetDiffPairViaGap());

    *properties = snapshot;
    return 1;
}

} // namespace kua::proxy_internal

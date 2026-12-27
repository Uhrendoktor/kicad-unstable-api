#pragma once

#include <cstdint>

#include "kicad_unstable_api/extension_api.h"

class KIWAY;

namespace kua::proxy_internal
{

struct EditorFrameAccess
{
    void* frame{};
    // A registered frame can be usable before its GAL canvas/view is initialized.
    // View operations must check both pointers and validate canvas->GetView().
    void* canvas{};
    void* view{};
    KIWAY* kiway{};
};

// Cross-probe dispatch needs the owning KIWAY and KIFACE launch mode, but not a
// GAL canvas/view. These borrowed pointers are valid only for this synchronous
// GUI-thread call and must never be retained.
struct CrossProbeFrameAccess
{
    void* frame{};
    void* kiway{};
    int class_id{};
    bool standalone{};
};

// The proxy runtime remains the owner of the handle registry and shutdown gate.
// Other internal translation units may only obtain a validated, borrowed frame
// snapshot through this accessor. The snapshot is valid only on the GUI thread;
// callers must not retain its native pointers beyond the synchronous API call.
bool gui_thread_callbacks_enabled();
bool resolve_editor_frame_access(uint64_t editor_frame_handle, EditorFrameAccess* access);
bool resolve_cross_probe_frame_access(uint64_t editor_frame_handle, CrossProbeFrameAccess* access);

int32_t ui_cross_probe_highlight_net(uint64_t editor_frame_handle, const char* net_name);

int32_t ui_document_get_path(uint64_t editor_frame_handle, char* buffer, uint32_t capacity);
int32_t ui_document_get_identity(uint64_t editor_frame_handle, char* buffer, uint32_t capacity);
int32_t ui_document_is_modified(uint64_t editor_frame_handle);
int32_t ui_schematic_get_current_sheet_path(uint64_t editor_frame_handle, char* buffer, uint32_t capacity);
int32_t ui_schematic_get_sheet_path_count(uint64_t editor_frame_handle, const char* document_uuid, uint32_t* count);
int32_t ui_schematic_get_sheet_path_at(uint64_t editor_frame_handle, const char* document_uuid, uint32_t index,
                                       char* buffer, uint32_t capacity);
int32_t ui_board_get_item_counts(uint64_t editor_frame_handle, uint64_t* footprint_count, uint64_t* track_item_count,
                                 uint64_t* drawing_count, uint64_t* zone_count);
int32_t ui_selection_get_count(uint64_t editor_frame_handle);
int32_t ui_selection_get_item_identity(uint64_t editor_frame_handle, uint32_t index, char* item_uuid,
                                       uint32_t item_uuid_capacity, char* item_class, uint32_t item_class_capacity,
                                       char* document_uuid, uint32_t document_uuid_capacity, char* sheet_path,
                                       uint32_t sheet_path_capacity);
int32_t ui_selection_get_item_bounds(uint64_t editor_frame_handle, uint32_t index, int32_t* has_bounds, double* left,
                                     double* top, double* right, double* bottom);
int32_t ui_selection_set_item_selected(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                       const char* item_uuid, int32_t selected);
int32_t ui_selection_clear(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path);
int32_t ui_document_focus_item(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                               const char* item_uuid, double margin_fraction);
int32_t ui_document_focus_items(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                const char* const* item_uuids, uint32_t item_count, double margin_fraction);
int32_t ui_document_get_item_class(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                   const char* item_uuid, char* buffer, uint32_t capacity);
int32_t ui_document_get_item_bounds(uint64_t editor_frame_handle, const char* document_uuid, const char* sheet_path,
                                    const char* item_uuid, int32_t* has_bounds, double* left, double* top,
                                    double* right, double* bottom);
int32_t ui_project_get_net_class_count(uint64_t editor_frame_handle);
int32_t ui_project_get_net_class_name(uint64_t editor_frame_handle, uint32_t index, char* buffer, uint32_t capacity);
int32_t ui_project_get_net_class_properties(uint64_t editor_frame_handle, uint32_t index,
                                            KUA_NetClassProperties* properties);
int32_t ui_document_get_builtin_field_value(uint64_t editor_frame_handle, const char* document_uuid,
                                            const char* sheet_path, const char* item_uuid, uint32_t field_kind,
                                            int32_t* field_found, char* buffer, uint32_t capacity);

int32_t ui_schematic_read_symbol(uint64_t editor_frame, const char* document_uuid, const char* sheet_path,
                                 const char* item_uuid, KUA_SchematicSymbolVisitor visitor, void* user_data);

// Candidate lookup reports overlaps as ambiguous; it never guesses visible/topmost draw order.
int32_t ui_canvas_query_unique_item_candidate(uint64_t editor_frame_handle, double world_x, double world_y,
                                              int32_t accuracy_iu, char* item_uuid, uint32_t item_uuid_capacity,
                                              char* item_class, uint32_t item_class_capacity, char* document_uuid,
                                              uint32_t document_uuid_capacity, char* sheet_path,
                                              uint32_t sheet_path_capacity, int32_t* view_layer, int32_t* has_bounds,
                                              double* left, double* top, double* right, double* bottom,
                                              uint32_t* candidate_count);

int32_t ui_view_to_world(uint64_t editor_frame_handle, int32_t absolute, double screen_x, double screen_y,
                         double* world_x, double* world_y);
int32_t ui_view_to_screen(uint64_t editor_frame_handle, int32_t absolute, double world_x, double world_y,
                          double* screen_x, double* screen_y);
int32_t ui_view_get_scale(uint64_t editor_frame_handle, double* scale);
int32_t ui_view_get_center(uint64_t editor_frame_handle, double* center_x, double* center_y);
int32_t ui_view_get_screen_pixel_size(uint64_t editor_frame_handle, int32_t* width, int32_t* height);
int32_t ui_view_get_viewport(uint64_t editor_frame_handle, double* left, double* top, double* right, double* bottom);
int32_t ui_view_refresh(uint64_t editor_frame_handle);
int32_t ui_view_set_scale(uint64_t editor_frame_handle, double scale);
int32_t ui_view_set_center(uint64_t editor_frame_handle, double center_x, double center_y);
int32_t ui_view_fit_bounds(uint64_t editor_frame_handle, double left, double top, double right, double bottom,
                           double margin_fraction);
int32_t ui_view_set_layer_visible(uint64_t editor_frame_handle, int32_t layer, int32_t visible);
int32_t ui_view_set_layer_display_only(uint64_t editor_frame_handle, int32_t layer, int32_t display_only);

} // namespace kua::proxy_internal

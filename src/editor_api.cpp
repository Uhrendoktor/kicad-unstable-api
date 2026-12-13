#include "editor_api.h"
#include "utf8_buffer.h"

#include "kicad_unstable_api/extension_api.h"


#include <eda_draw_frame.h>
#include <base_screen.h>
#if defined(KUA_BUILD_EDITOR_PCB)
#  include <board.h>
#  include <pcb_base_frame.h>
#else
#  include <sch_screen.h>
#  include <sch_edit_frame.h>
#  include <sch_sheet_path.h>
#endif
#include <view/view.h>
#include <tool/selection.h>
#include <tool/tools_holder.h>
#include <eda_item.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace kua::proxy_internal
{
namespace
{

bool find_editor_view(uint64_t editor_frame_handle, KIGFX::VIEW** view,
                      EDA_DRAW_PANEL_GAL** canvas = nullptr)
{
    if (!view)
        return false;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) ||
        !access.view || !access.canvas)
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

bool find_editor_screen(uint64_t editor_frame_handle, EDA_DRAW_FRAME** draw_frame,
                        BASE_SCREEN** screen)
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

bool resolve_selection_editor_frame(uint64_t editor_frame_handle,
                                    EDA_DRAW_FRAME** frame_out)
{
    if (!gui_thread_callbacks_enabled() || !frame_out)
        return false;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame_handle, &access) || !access.frame)
        return false;

    *frame_out = static_cast<EDA_DRAW_FRAME*>(access.frame);
    return *frame_out != nullptr;
}

bool output_ranges_overlap(const void* first, size_t first_size, const void* second, size_t second_size)
{
    if (!first || !second || first_size == 0 || second_size == 0)
        return false;

    const std::uintptr_t first_begin = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t second_begin = reinterpret_cast<std::uintptr_t>(second);
    const std::uintptr_t maximum = std::numeric_limits<std::uintptr_t>::max();

    if (first_size > maximum - first_begin || second_size > maximum - second_begin)
        return true;

    const std::uintptr_t first_end = first_begin + first_size;
    const std::uintptr_t second_end = second_begin + second_size;
    return first_begin < second_end && second_begin < first_end;
}

bool get_selection_document_identity(EDA_DRAW_FRAME* draw_frame,
                                     std::string* document_uuid,
                                     std::string* sheet_path)
{
    if (!draw_frame || !document_uuid || !sheet_path)
        return false;

#if defined(KUA_BUILD_EDITOR_PCB)
    auto* editor_frame = static_cast<PCB_BASE_FRAME*>(draw_frame);
    BOARD* board = editor_frame->GetBoard();
    if (!board)
        return false;
    *document_uuid = board->m_Uuid.AsStdString();
    sheet_path->clear();
#else
    auto* schematic_screen = static_cast<SCH_SCREEN*>(draw_frame->GetScreen());
    if (!schematic_screen)
        return false;

    const auto& sheet_instances = schematic_screen->GetSheetInstances();

    // The root sheet has no serialized instance entry; its screen UUID is the
    // root document UUID and the complete one-element KIID path.
    if (sheet_instances.empty())
    {
        const KIID& root_uuid = schematic_screen->GetUuid();
        *document_uuid = wx_string_to_utf8(root_uuid.AsString());
        KIID_PATH root_path;
        root_path.push_back(root_uuid);
        *sheet_path = wx_string_to_utf8(root_path.AsString());
        return !document_uuid->empty();
    }

    const KIID_PATH& first_path = sheet_instances.front().m_Path;
    if (first_path.empty())
        return false;

    // The first KIID in each stored sheet-instance path is the root UUID.
    *document_uuid = wx_string_to_utf8(first_path.front().AsString());

    // A shared screen may have several valid sheet-instance paths. Do not pick
    // an arbitrary instance; report an empty path for that ambiguous case.
    if (sheet_instances.size() == 1)
        *sheet_path = wx_string_to_utf8(first_path.AsString());
    else
        sheet_path->clear();
#endif

    return !document_uuid->empty();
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
#if defined(KUA_BUILD_EDITOR_PCB)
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

int32_t ui_document_get_identity(uint64_t editor_frame_handle, char* buffer, uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    if (!resolve_selection_editor_frame(editor_frame_handle, &frame))
        return -1;

    std::string document_uuid;
    std::string sheet_path;
    if (!get_selection_document_identity(frame, &document_uuid, &sheet_path) || document_uuid.empty() ||
        document_uuid.size() > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    if (buffer && capacity > 0) {
        const size_t copied = std::min(document_uuid.size(), static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, document_uuid.data(), copied);
        buffer[copied] = '\0';
    }

    return static_cast<int32_t>(document_uuid.size());
}

int32_t ui_document_is_modified(uint64_t editor_frame_handle)
{
    if (!gui_thread_callbacks_enabled())
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

    (void) frame;
    return screen->IsContentModified() ? 1 : 0;
}

int32_t ui_schematic_get_current_sheet_path(uint64_t editor_frame_handle, char* buffer,
                                            uint32_t capacity)
{
    if (!gui_thread_callbacks_enabled() || (!buffer && capacity != 0))
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

#if defined(KUA_BUILD_EDITOR_PCB)
    (void) frame;
    (void) screen;
    return -1;
#else
    (void) frame;
    auto* schematic_screen = static_cast<SCH_SCREEN*>(screen);
    const auto& sheet_instances = schematic_screen->GetSheetInstances();

    // The root sheet's empty instance is intentionally omitted by the file
    // parser. Its stable KIID path is the root screen UUID by itself.
    // Non-root shared screens can represent several paths, so do not guess.
    KIID_PATH unique_path;
    if (sheet_instances.empty())
    {
        unique_path.push_back(schematic_screen->GetUuid());
    }
    else if (sheet_instances.size() == 1)
    {
        unique_path = sheet_instances.front().m_Path;
    }
    else
    {
        return -1;
    }

    if (unique_path.empty())
        return -1;

    return detail::write_utf8_with_length(unique_path.AsString(), buffer, capacity);
#endif
}

int32_t ui_board_get_item_counts(uint64_t editor_frame_handle,
                                 uint64_t* footprint_count,
                                 uint64_t* track_item_count,
                                 uint64_t* drawing_count,
                                 uint64_t* zone_count)
{
    if (!gui_thread_callbacks_enabled() || !footprint_count || !track_item_count ||
        !drawing_count || !zone_count || footprint_count == track_item_count ||
        footprint_count == drawing_count || footprint_count == zone_count ||
        track_item_count == drawing_count || track_item_count == zone_count ||
        drawing_count == zone_count)
        return -1;

    EDA_DRAW_FRAME* frame = nullptr;
    BASE_SCREEN* screen = nullptr;
    if (!find_editor_screen(editor_frame_handle, &frame, &screen))
        return -1;

#if defined(KUA_BUILD_EDITOR_PCB)
    (void) screen;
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
    (void) frame;
    (void) screen;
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

int32_t ui_selection_get_item_identity(
    uint64_t editor_frame_handle, uint32_t index,
    char* item_uuid, uint32_t item_uuid_capacity,
    char* item_class, uint32_t item_class_capacity,
    char* document_uuid, uint32_t document_uuid_capacity,
    char* sheet_path, uint32_t sheet_path_capacity)
{
    if (!gui_thread_callbacks_enabled() || !item_uuid || item_uuid_capacity == 0 ||
        !item_class || item_class_capacity == 0 ||
        !document_uuid || document_uuid_capacity == 0 ||
        !sheet_path || sheet_path_capacity == 0)
        return -1;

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
    if (item_uuid_value.empty() || item_class_value.empty() ||
        item_uuid_value.size() >= item_uuid_capacity ||
        item_class_value.size() >= item_class_capacity ||
        document_uuid_value.size() >= document_uuid_capacity ||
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
            if (output_ranges_overlap(outputs[i], output_sizes[i], outputs[j], output_sizes[j]))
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

int32_t ui_view_to_world(uint64_t editor_frame_handle, int32_t absolute,
                         double screen_x, double screen_y,
                         double* world_x, double* world_y)
{
    if (!gui_thread_callbacks_enabled() || !world_x || !world_y ||
        (absolute != 0 && absolute != 1) ||
        !std::isfinite(screen_x) || !std::isfinite(screen_y))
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

int32_t ui_view_to_screen(uint64_t editor_frame_handle, int32_t absolute,
                          double world_x, double world_y,
                          double* screen_x, double* screen_y)
{
    if (!gui_thread_callbacks_enabled() || !screen_x || !screen_y ||
        (absolute != 0 && absolute != 1) ||
        !std::isfinite(world_x) || !std::isfinite(world_y))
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

int32_t ui_view_get_center(uint64_t editor_frame_handle,
                           double* center_x, double* center_y)
{
    if (!gui_thread_callbacks_enabled() || !center_x || !center_y ||
        center_x == center_y)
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

int32_t ui_view_get_screen_pixel_size(uint64_t editor_frame_handle,
                                      int32_t* width, int32_t* height)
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

int32_t ui_view_get_viewport(uint64_t editor_frame_handle, double* left,
                             double* top, double* right, double* bottom)
{
    if (!gui_thread_callbacks_enabled() || !left || !top || !right || !bottom ||
        left == top || left == right || left == bottom ||
        top == right || top == bottom || right == bottom)
        return -1;

    KIGFX::VIEW* view = nullptr;
    if (!find_editor_view(editor_frame_handle, &view))
        return -1;

    const BOX2D viewport = view->GetViewport();
    const double l = viewport.GetLeft();
    const double t = viewport.GetTop();
    const double r = viewport.GetRight();
    const double b = viewport.GetBottom();
    if (!std::isfinite(l) || !std::isfinite(t) ||
        !std::isfinite(r) || !std::isfinite(b) || r < l || b < t)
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

int32_t ui_view_set_layer_visible(uint64_t editor_frame_handle, int32_t layer,
                                  int32_t visible)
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

int32_t ui_view_set_layer_display_only(uint64_t editor_frame_handle, int32_t layer,
                                       int32_t display_only)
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
    if (!gui_thread_callbacks_enabled() ||
        !std::isfinite(left) || !std::isfinite(top) ||
        !std::isfinite(right) || !std::isfinite(bottom) ||
        !(left < right) || !(top < bottom) ||
        !std::isfinite(margin_fraction) || margin_fraction < 0.0 || margin_fraction >= 0.5)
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

    if (!std::isfinite(world_width) || !std::isfinite(world_height) ||
        !std::isfinite(requested_scale) || requested_scale <= 0.0 ||
        !std::isfinite(center_x) || !std::isfinite(center_y))
        return -1;

    // Preserve native VIEW minimum/maximum zoom and drawing-boundary clamping.
    view->SetScale(requested_scale);
    view->SetCenter(VECTOR2D(center_x, center_y));
    canvas->Refresh(false);
    return 1;
}

} // namespace kua::proxy_internal


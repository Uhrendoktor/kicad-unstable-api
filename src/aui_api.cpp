#include "aui_api.h"
#include "utf8_buffer.h"

#include <wx/aui/aui.h>
#include <wx/string.h>
#include <wx/image.h>
#include <wx/bitmap.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>

namespace kua::proxy_internal
{
namespace
{

int32_t find_aui_pane(uint64_t manager_handle, uint64_t window_handle,
                      wxAuiPaneInfo** pane_out, wxAuiManager** manager_out = nullptr)
{
    if (!pane_out)
        return -1;

    void* manager_pointer = nullptr;
    void* pane_pointer = nullptr;
    const int32_t result = resolve_aui_pane_access(
        manager_handle, window_handle, &manager_pointer, &pane_pointer);
    if (result <= 0)
        return result;

    *pane_out = static_cast<wxAuiPaneInfo*>(pane_pointer);
    if (manager_out)
        *manager_out = static_cast<wxAuiManager*>(manager_pointer);
    return 1;
}

int32_t valid_aui_size_pair(int32_t width, int32_t height)
{
    return (width == -1 && height == -1) || (width >= 0 && height >= 0);
}

} // namespace

int32_t ui_aui_update(uint64_t manager_handle)
{
    void* manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &manager_pointer))
        return -1;
    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    manager->Update();
    return 1;
}

int32_t ui_aui_get_pane_state(uint64_t manager_handle, uint64_t window_handle,
                              KUA_AuiPaneState* state)
{
    if (!state)
        return -1;

    wxAuiPaneInfo* pane_pointer = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane_pointer);
    if (found <= 0)
        return found;
    const wxAuiPaneInfo& pane = *pane_pointer;

    state->is_ok = pane.IsOk() ? 1 : 0;
    state->is_shown = pane.IsShown() ? 1 : 0;
    state->is_docked = pane.IsDocked() ? 1 : 0;
    state->is_floating = pane.IsFloating() ? 1 : 0;
    state->is_fixed = pane.IsFixed() ? 1 : 0;
    state->is_movable = pane.IsMovable() ? 1 : 0;
    state->is_resizable = pane.IsResizable() ? 1 : 0;
    state->is_floatable = pane.IsFloatable() ? 1 : 0;
    state->is_dockable = pane.IsDockable() ? 1 : 0;
    if (pane.IsFloating())
        state->direction = KUA_AUI_FLOATING;
    else
    {
        switch (pane.dock_direction)
        {
        case wxAUI_DOCK_LEFT: state->direction = KUA_AUI_LEFT; break;
        case wxAUI_DOCK_RIGHT: state->direction = KUA_AUI_RIGHT; break;
        case wxAUI_DOCK_TOP: state->direction = KUA_AUI_TOP; break;
        case wxAUI_DOCK_BOTTOM: state->direction = KUA_AUI_BOTTOM; break;
        case wxAUI_DOCK_CENTER: state->direction = KUA_AUI_CENTER; break;
        default: state->direction = -1; break;
        }
    }
    state->layer = pane.dock_layer;
    state->row = pane.dock_row;
    state->position = pane.dock_pos;
    return 1;
}

int32_t ui_aui_pane_get_details(uint64_t manager_handle, uint64_t window_handle,
                                KUA_AuiPaneDetails* details)
{
    if (!details)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    details->best_width = pane->best_size.GetWidth();
    details->best_height = pane->best_size.GetHeight();
    details->min_width = pane->min_size.GetWidth();
    details->min_height = pane->min_size.GetHeight();
    details->max_width = pane->max_size.GetWidth();
    details->max_height = pane->max_size.GetHeight();
    details->floating_x = pane->floating_pos.x;
    details->floating_y = pane->floating_pos.y;
    details->floating_width = pane->floating_size.GetWidth();
    details->floating_height = pane->floating_size.GetHeight();
    details->is_maximized = pane->IsMaximized() ? 1 : 0;
    details->caption_visible = pane->HasCaption() ? 1 : 0;
    details->has_gripper = pane->HasGripper() ? 1 : 0;
    details->gripper_top = pane->HasGripperTop() ? 1 : 0;
    details->pane_border = pane->HasBorder() ? 1 : 0;
    details->close_button = pane->HasCloseButton() ? 1 : 0;
    details->maximize_button = pane->HasMaximizeButton() ? 1 : 0;
    details->minimize_button = pane->HasMinimizeButton() ? 1 : 0;
    details->pin_button = pane->HasPinButton() ? 1 : 0;
    details->destroy_on_close = pane->IsDestroyOnClose() ? 1 : 0;
    details->dock_fixed = pane->HasFlag(wxAuiPaneInfo::optionDockFixed) ? 1 : 0;
    details->top_dockable = pane->IsTopDockable() ? 1 : 0;
    details->bottom_dockable = pane->IsBottomDockable() ? 1 : 0;
    details->left_dockable = pane->IsLeftDockable() ? 1 : 0;
    details->right_dockable = pane->IsRightDockable() ? 1 : 0;
    details->is_toolbar = pane->IsToolbar() ? 1 : 0;
    details->has_icon = pane->icon.IsOk() ? 1 : 0;
    return 1;
}

int32_t ui_aui_pane_get_caption(uint64_t manager_handle, uint64_t window_handle,
                                char* buffer, uint32_t capacity)
{
    if (!buffer && capacity != 0)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    return detail::write_utf8_with_length(pane->caption, buffer, capacity);
}

int32_t ui_aui_pane_set_caption(uint64_t manager_handle, uint64_t window_handle,
                                const char* caption)
{
    constexpr size_t kMaxCaptionBytes = 4096;
    if (!caption || std::strlen(caption) > kMaxCaptionBytes)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->Caption(wxString::FromUTF8(caption));
    return 1;
}

int32_t ui_aui_pane_set_sizes(uint64_t manager_handle, uint64_t window_handle,
                              int32_t best_width, int32_t best_height,
                              int32_t min_width, int32_t min_height,
                              int32_t max_width, int32_t max_height)
{
    if (!valid_aui_size_pair(best_width, best_height) ||
        !valid_aui_size_pair(min_width, min_height) ||
        !valid_aui_size_pair(max_width, max_height))
        return -1;

    if (min_width >= 0 && max_width >= 0 &&
        (min_width > max_width || min_height > max_height))
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->BestSize(best_width, best_height)
        .MinSize(min_width, min_height)
        .MaxSize(max_width, max_height);
    return 1;
}

int32_t ui_aui_pane_set_floating_geometry(uint64_t manager_handle, uint64_t window_handle,
                                          int32_t x, int32_t y,
                                          int32_t width, int32_t height)
{
    if (!valid_aui_size_pair(width, height))
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->FloatingPosition(x, y).FloatingSize(width, height);
    return 1;
}

int32_t ui_aui_pane_set_flags(uint64_t manager_handle, uint64_t window_handle,
                              uint32_t flag_mask, uint32_t flag_values)
{
    constexpr uint32_t kKnownFlags =
        KUA_AUI_CLOSE_BUTTON | KUA_AUI_PIN_BUTTON | KUA_AUI_CAPTION_VISIBLE |
        KUA_AUI_PANE_BORDER | KUA_AUI_MOVABLE | KUA_AUI_RESIZABLE |
        KUA_AUI_FLOATABLE | KUA_AUI_DOCKABLE | KUA_AUI_MAXIMIZE_BUTTON |
        KUA_AUI_MINIMIZE_BUTTON | KUA_AUI_GRIPPER | KUA_AUI_GRIPPER_TOP |
        KUA_AUI_DESTROY_ON_CLOSE | KUA_AUI_DOCK_FIXED | KUA_AUI_TOP_DOCKABLE |
        KUA_AUI_BOTTOM_DOCKABLE | KUA_AUI_LEFT_DOCKABLE | KUA_AUI_RIGHT_DOCKABLE;

    if ((flag_mask & ~kKnownFlags) != 0 || (flag_values & ~flag_mask) != 0)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    auto set = [&](uint32_t flag, auto method)
    {
        if (flag_mask & flag)
            (pane->*method)((flag_values & flag) != 0);
    };

    set(KUA_AUI_CLOSE_BUTTON, &wxAuiPaneInfo::CloseButton);
    set(KUA_AUI_PIN_BUTTON, &wxAuiPaneInfo::PinButton);
    set(KUA_AUI_CAPTION_VISIBLE, &wxAuiPaneInfo::CaptionVisible);
    set(KUA_AUI_PANE_BORDER, &wxAuiPaneInfo::PaneBorder);
    set(KUA_AUI_MOVABLE, &wxAuiPaneInfo::Movable);
    set(KUA_AUI_RESIZABLE, &wxAuiPaneInfo::Resizable);
    set(KUA_AUI_FLOATABLE, &wxAuiPaneInfo::Floatable);
    set(KUA_AUI_MAXIMIZE_BUTTON, &wxAuiPaneInfo::MaximizeButton);
    set(KUA_AUI_MINIMIZE_BUTTON, &wxAuiPaneInfo::MinimizeButton);
    set(KUA_AUI_GRIPPER, &wxAuiPaneInfo::Gripper);
    set(KUA_AUI_GRIPPER_TOP, &wxAuiPaneInfo::GripperTop);
    set(KUA_AUI_DESTROY_ON_CLOSE, &wxAuiPaneInfo::DestroyOnClose);
    set(KUA_AUI_DOCK_FIXED, &wxAuiPaneInfo::DockFixed);

    if (flag_mask & KUA_AUI_DOCKABLE)
        pane->Dockable((flag_values & KUA_AUI_DOCKABLE) != 0);

    set(KUA_AUI_TOP_DOCKABLE, &wxAuiPaneInfo::TopDockable);
    set(KUA_AUI_BOTTOM_DOCKABLE, &wxAuiPaneInfo::BottomDockable);
    set(KUA_AUI_LEFT_DOCKABLE, &wxAuiPaneInfo::LeftDockable);
    set(KUA_AUI_RIGHT_DOCKABLE, &wxAuiPaneInfo::RightDockable);
    return 1;
}

int32_t ui_aui_pane_set_dock_location(uint64_t manager_handle, uint64_t window_handle, uint32_t direction,
                                      int32_t layer, int32_t row, int32_t position)
{
    if (direction > KUA_AUI_FLOATING || layer < 0 || row < 0 || position < 0 ||
        (direction == KUA_AUI_CENTER && (layer != 0 || row != 0 || position != 0)))
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    wxAuiManager* manager = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane, &manager);
    if (found <= 0)
        return found;
    if (!manager)
        return -1;

    switch (direction) {
    case KUA_AUI_LEFT:
        pane->Dock().Left();
        break;
    case KUA_AUI_RIGHT:
        pane->Dock().Right();
        break;
    case KUA_AUI_TOP:
        pane->Dock().Top();
        break;
    case KUA_AUI_BOTTOM:
        pane->Dock().Bottom();
        break;
    case KUA_AUI_CENTER:
        pane->Dock().Center();
        break;
    case KUA_AUI_FLOATING:
        pane->Float();
        break;
    default:
        return -1;
    }

    // Keep the native manager update explicit so multiple pane mutations can
    // be batched before the caller applies the resulting layout.
    pane->Layer(layer).Row(row).Position(position);
    return 1;
}

int32_t ui_aui_save_pane_info(uint64_t manager_handle, uint64_t window_handle,
                               char* buffer, uint32_t capacity)
{
    if (!buffer && capacity != 0)
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    wxAuiManager* manager = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane, &manager);
    if (found <= 0)
        return found;
    if (!manager)
        return -1;
    const wxString serialized = manager->SavePaneInfo(*pane);
    const wxScopedCharBuffer utf8 = serialized.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }
    return static_cast<int32_t>(length);
}

int32_t ui_aui_load_pane_info(uint64_t manager_handle, uint64_t window_handle,
                              const char* serialized_info)
{
    constexpr size_t kMaxSerializedPaneInfoBytes = 16384;
    if (!serialized_info)
        return -1;
    size_t length = 0;
    while (length <= kMaxSerializedPaneInfoBytes && serialized_info[length] != '\0')
        ++length;
    if (length == 0 || length > kMaxSerializedPaneInfoBytes)
        return -1;
    const std::string serialized_bytes(serialized_info, length);
    // Validate the full key set emitted by wxAuiManager::SavePaneInfo before
    // calling LoadPaneInfo, which has no error return.
    if (serialized_bytes.rfind("name=", 0) != 0)
        return -1;
    const char* required_fields[] = {
        "caption=", "state=", "dir=", "layer=", "row=", "pos=", "prop=",
        "bestw=", "besth=", "minw=", "minh=", "maxw=", "maxh=",
        "floatx=", "floaty=", "floatw=", "floath="
    };
    for (const char* field : required_fields)
    {
        const std::string marker = std::string(";") + field;
        if (serialized_bytes.find(marker) == std::string::npos)
            return -1;
    }
    const wxString serialized = wxString::FromUTF8(serialized_info);
    if (serialized.empty())
        return -1;
    wxAuiPaneInfo* pane = nullptr;
    wxAuiManager* manager = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane, &manager);
    if (found <= 0)
        return found;
    if (!manager)
        return -1;
    // Load into a value copy first. Native LoadPaneInfo preserves the window
    // pointer but may change the pane name, which must remain unique per manager.
    wxAuiPaneInfo candidate = *pane;
    wxWindow* const original_window = pane->window;
    manager->LoadPaneInfo(serialized, candidate);
    if (!candidate.IsOk() || candidate.window != original_window || candidate.name.empty())
        return -1;
    const wxAuiPaneInfoArray& all_panes = manager->GetAllPanes();
    for (size_t i = 0; i < all_panes.GetCount(); ++i)
    {
        const wxAuiPaneInfo& other = all_panes.Item(i);
        if (other.IsOk() && other.window != original_window && other.name == candidate.name)
            return -1;
    }
    *pane = candidate;
    manager->Update();
    return 1;
}

int32_t ui_aui_maximize_pane(uint64_t manager_handle, uint64_t window_handle)
{
    wxAuiPaneInfo* pane = nullptr;
    wxAuiManager* manager = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane, &manager);
    if (found <= 0)
        return found;
    if (!manager)
        return -1;
    manager->MaximizePane(*pane);
    manager->Update();
    return 1;
}

int32_t ui_aui_restore_pane(uint64_t manager_handle, uint64_t window_handle)
{
    wxAuiPaneInfo* pane = nullptr;
    wxAuiManager* manager = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane, &manager);
    if (found <= 0)
        return found;
    if (!manager)
        return -1;
    manager->RestorePane(*pane);
    manager->Update();
    return 1;
}

int32_t ui_aui_restore_maximized_pane(uint64_t manager_handle)
{
    void* manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &manager_pointer))
        return -1;
    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    manager->RestoreMaximizedPane();
    manager->Update();
    return 1;
}

int32_t ui_aui_pane_apply_preset(uint64_t manager_handle, uint64_t window_handle,
                                        uint32_t preset)
{
    if (preset > KUA_AUI_PANE_PRESET_CENTER)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    switch (preset)
    {
    case KUA_AUI_PANE_PRESET_DEFAULT: {
        // wxWidgets 3.4 validates DefaultPane() against the current dock
        // coordinates. A centre pane may have a nonzero dock_pos after
        // wxAuiManager::Update(), which makes DefaultPane() silently reject
        // its own default flags. The public coordinate setters assign
        // directly, so normalize only for the native call and then restore
        // the saved layout coordinates for the caller's subsequent Update().
        const int original_layer = pane->dock_layer;
        const int original_row = pane->dock_row;
        const int original_position = pane->dock_pos;
        const bool normalized_center = pane->dock_direction == wxAUI_DOCK_CENTER &&
                                       (original_layer != 0 || original_row != 0 || original_position != 0);

        if (normalized_center)
            pane->Layer(0).Row(0).Position(0);

        pane->DefaultPane();

        if (normalized_center)
            pane->Layer(original_layer).Row(original_row).Position(original_position);
        break;
    }
    case KUA_AUI_PANE_PRESET_TOOLBAR:
        pane->ToolbarPane();
        break;
    case KUA_AUI_PANE_PRESET_CENTER:
        pane->CenterPane();
        break;
    default:
        return -1;
    }

    return 1;
}

int32_t ui_aui_pane_set_icon(uint64_t manager_handle, uint64_t window_handle,
                             const uint8_t* rgba_pixels, uint32_t width,
                             uint32_t height, uint32_t byte_count)
{
    if (!rgba_pixels || width == 0 || height == 0 ||
        width > 256 || height > 256)
        return -1;

    const uint64_t expected_bytes = static_cast<uint64_t>(width) *
                                    static_cast<uint64_t>(height) * 4u;
    if (expected_bytes > 256u * 256u * 4u || expected_bytes != byte_count)
        return -1;

    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    wxImage image(static_cast<int>(width), static_cast<int>(height), false);
    if (!image.IsOk())
        return -1;

    unsigned char* rgb = image.GetData();
    if (!rgb)
        return -1;

    image.InitAlpha();
    unsigned char* alpha = image.GetAlpha();
    if (!alpha)
        return -1;

    for (uint64_t pixel = 0; pixel < static_cast<uint64_t>(width) * height; ++pixel)
    {
        const uint64_t source = pixel * 4u;
        const uint64_t destination = pixel * 3u;
        rgb[destination] = rgba_pixels[source];
        rgb[destination + 1] = rgba_pixels[source + 1];
        rgb[destination + 2] = rgba_pixels[source + 2];
        alpha[pixel] = rgba_pixels[source + 3];
    }

    wxBitmap bitmap(image);
    if (!bitmap.IsOk())
        return -1;

    const wxBitmapBundle bundle = wxBitmapBundle::FromBitmap(bitmap);
    if (!bundle.IsOk())
        return -1;

    pane->Icon(bundle);
    return 1;
}

int32_t ui_aui_pane_clear_icon(uint64_t manager_handle, uint64_t window_handle)
{
    wxAuiPaneInfo* pane = nullptr;
    const int32_t found = find_aui_pane(manager_handle, window_handle, &pane);
    if (found <= 0)
        return found;

    pane->Icon(wxBitmapBundle());
    return 1;
}

int32_t ui_aui_get_pane_count(uint64_t manager_handle)
{

    void* manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &manager_pointer))
        return -1;
    auto* manager = static_cast<wxAuiManager*>(manager_pointer);

    const size_t count = manager->GetAllPanes().GetCount();
    if (count > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;

    return static_cast<int32_t>(count);
}

int32_t ui_aui_save_perspective(uint64_t manager_handle, char* buffer, uint32_t capacity)
{
    if (!buffer && capacity != 0)
        return -1;
    void* manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &manager_pointer))
        return -1;
    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    const wxString perspective = manager->SavePerspective();
    const wxScopedCharBuffer utf8 = perspective.utf8_str();
    const char* source = utf8.data();
    const size_t length = source ? std::strlen(source) : 0;
    if (length > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
        return -1;
    if (buffer && capacity > 0)
    {
        const size_t copied = std::min(length, static_cast<size_t>(capacity - 1));
        if (copied)
            std::memcpy(buffer, source, copied);
        buffer[copied] = '\0';
    }
    return static_cast<int32_t>(length);
}

int32_t ui_aui_load_perspective(uint64_t manager_handle, const char* perspective, int32_t update)
{
    if (!perspective)
        return -1;
    void* manager_pointer = nullptr;
    if (!resolve_aui_manager_access(manager_handle, &manager_pointer))
        return -1;
    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    return manager->LoadPerspective(wxString::FromUTF8(perspective), update != 0) ? 1 : 0;
}

int32_t ui_aui_add_pane(uint64_t manager_handle, uint64_t window_handle, const KUA_AuiPaneOptions* options)
{
    if (!options || !options->name)
        return -1;

    void* manager_pointer = nullptr;
    void* window_pointer = nullptr;
    if (resolve_aui_window_access(manager_handle, window_handle, &manager_pointer, &window_pointer) < 0)
        return -1;

    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    auto* window = static_cast<wxWindow*>(window_pointer);

    wxAuiPaneInfo pane;
    pane.Name(wxString::FromUTF8(options->name))
        .Caption(wxString::FromUTF8(options->caption ? options->caption : options->name))
        .Layer(options->layer)
        .Row(options->row)
        .Position(options->position);

    switch (options->direction) {
    case KUA_AUI_LEFT:
        pane.Left();
        break;
    case KUA_AUI_RIGHT:
        pane.Right();
        break;
    case KUA_AUI_TOP:
        pane.Top();
        break;
    case KUA_AUI_BOTTOM:
        pane.Bottom();
        break;
    case KUA_AUI_CENTER:
        pane.CenterPane();
        break;
    case KUA_AUI_FLOATING:
        pane.Float();
        break;
    default:
        return -1;
    }

    if (options->best_width > 0 && options->best_height > 0)
        pane.BestSize(options->best_width, options->best_height);
    if (options->min_width > 0 && options->min_height > 0)
        pane.MinSize(options->min_width, options->min_height);

    pane.CloseButton((options->flags & KUA_AUI_CLOSE_BUTTON) != 0)
        .PinButton((options->flags & KUA_AUI_PIN_BUTTON) != 0)
        .CaptionVisible((options->flags & KUA_AUI_CAPTION_VISIBLE) != 0)
        .PaneBorder((options->flags & KUA_AUI_PANE_BORDER) != 0)
        .Movable((options->flags & KUA_AUI_MOVABLE) != 0)
        .Resizable((options->flags & KUA_AUI_RESIZABLE) != 0)
        .Floatable((options->flags & KUA_AUI_FLOATABLE) != 0)
        .Dockable((options->flags & KUA_AUI_DOCKABLE) != 0)
        .MaximizeButton((options->flags & KUA_AUI_MAXIMIZE_BUTTON) != 0)
        .MinimizeButton((options->flags & KUA_AUI_MINIMIZE_BUTTON) != 0)
        .Gripper((options->flags & KUA_AUI_GRIPPER) != 0)
        .GripperTop((options->flags & KUA_AUI_GRIPPER_TOP) != 0)
        .DestroyOnClose((options->flags & KUA_AUI_DESTROY_ON_CLOSE) != 0)
        .DockFixed((options->flags & KUA_AUI_DOCK_FIXED) != 0);

    if (options->flags & KUA_AUI_TOP_DOCKABLE)
        pane.TopDockable();
    if (options->flags & KUA_AUI_BOTTOM_DOCKABLE)
        pane.BottomDockable();
    if (options->flags & KUA_AUI_LEFT_DOCKABLE)
        pane.LeftDockable();
    if (options->flags & KUA_AUI_RIGHT_DOCKABLE)
        pane.RightDockable();

    return manager->AddPane(window, pane) ? 1 : 0;
}

int32_t ui_aui_detach_pane(uint64_t manager_handle, uint64_t window_handle)
{
    void* manager_pointer = nullptr;
    void* window_pointer = nullptr;
    if (resolve_aui_window_access(manager_handle, window_handle, &manager_pointer, &window_pointer) < 0)
        return -1;

    return static_cast<wxAuiManager*>(manager_pointer)->DetachPane(static_cast<wxWindow*>(window_pointer)) ? 1 : 0;
}

int32_t ui_aui_insert_pane(uint64_t manager_handle, uint64_t window_handle, uint64_t insert_location_window_handle,
                           uint32_t insert_level)
{
    void* manager_pointer = nullptr;
    void* window_pointer = nullptr;
    void* location_pointer = nullptr;
    if (resolve_aui_window_pair_access(manager_handle, window_handle, insert_location_window_handle, &manager_pointer,
                                       &window_pointer, &location_pointer) < 0)
        return -1;

    auto* manager = static_cast<wxAuiManager*>(manager_pointer);
    auto* window = static_cast<wxWindow*>(window_pointer);
    auto* location = static_cast<wxWindow*>(location_pointer);

    int native_insert_level = wxAUI_INSERT_PANE;
    switch (insert_level) {
    case KUA_AUI_INSERT_PANE:
        native_insert_level = wxAUI_INSERT_PANE;
        break;
    case KUA_AUI_INSERT_ROW:
        native_insert_level = wxAUI_INSERT_ROW;
        break;
    case KUA_AUI_INSERT_DOCK:
        native_insert_level = wxAUI_INSERT_DOCK;
        break;
    default:
        return -1;
    }

    const wxAuiPaneInfo& insert_location = manager->GetPane(location);
    if (!insert_location.IsOk())
        return -1;

    // InsertPane adjusts the manager's internal pane array and may reallocate it.
    // Pass a value copy rather than a reference into that array: wxAuiManager
    // reads the location again after shifting panes.
    wxAuiPaneInfo insert_location_snapshot = insert_location;
    // wxAuiManager::InsertPane uses the copied PaneInfo in AddPane when the
    // destination window is not already managed. Point that copy at the
    // destination (not the reference pane) and supply a manager-unique name;
    // otherwise AddPane sees the reference pane's existing window/name and
    // rejects the new pane as a duplicate. For an existing destination pane,
    // InsertPane uses this same snapshot only for its docking coordinates.
    insert_location_snapshot.window = window;
    insert_location_snapshot.name =
        wxString::Format("KUA_AuiPane_%llx", static_cast<unsigned long long>(window_handle));
    return manager->InsertPane(window, insert_location_snapshot, native_insert_level) ? 1 : 0;
}

int32_t ui_aui_pane_show(uint64_t manager_handle, uint64_t window_handle, int32_t shown)
{
    void* manager_pointer = nullptr;
    void* pane_pointer = nullptr;
    if (resolve_aui_pane_access(manager_handle, window_handle, &manager_pointer, &pane_pointer) <= 0)
        return -1;

    static_cast<wxAuiPaneInfo*>(pane_pointer)->Show(shown != 0);
    return 1;
}

} // namespace kua::proxy_internal


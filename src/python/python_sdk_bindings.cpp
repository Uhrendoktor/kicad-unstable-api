#include <kicad_unstable_api/python_sdk.hpp>

#include <pybind11/embed.h>

namespace py = pybind11;

#include "kua_python_sdk_bindings.generated.hpp"

#include <kicad_unstable_api/aui_client.hpp>
#include <kicad_unstable_api/canvas_client.hpp>
#include <kicad_unstable_api/menu_client.hpp>
#include <kicad_unstable_api/properties_client.hpp>
#include <kicad_unstable_api/window_client.hpp>
#include <kicad_unstable_api/editor_client.hpp>
#include <kicad_unstable_api/graphics_client.hpp>
#include <stdexcept>
#include <vector>

namespace kua
{
namespace python_sdk
{

WindowHandle::WindowHandle(std::uint64_t value) noexcept : m_value(value) {}

std::uint64_t WindowHandle::value() const noexcept { return m_value; }

bool WindowHandle::is_nonzero() const noexcept { return m_value != 0; }

OverlayHandle::OverlayHandle(std::uint64_t value) noexcept : m_value(value) {}
std::uint64_t OverlayHandle::value() const noexcept { return m_value; }
bool OverlayHandle::is_nonzero() const noexcept { return m_value != 0; }

namespace
{
template <typename T> T require(std::optional<T> result, const char* operation)
{
    if (!result)
        throw std::runtime_error(std::string("KUA editor operation unavailable or rejected: ") + operation);
    return std::move(*result);
}

void checked(graphics_operation_result result)
{
    if (result != graphics_operation_result::applied)
        throw std::runtime_error("KUA view operation unavailable or rejected");
}

bool applied(editor_result result)
{
    if (result == editor_result::error)
        throw std::runtime_error("KUA editor operation unavailable or rejected");
    return result == editor_result::applied;
}

SelectionItem snapshot(item_identity identity)
{
    auto& ref = identity.item;
    return {std::move(ref.uuid), std::move(identity.class_name), std::move(ref.scope.document_uuid),
            std::move(ref.scope.sheet_path)};
}

item_ref address(const SelectionItem& item) { return {{item.document_uuid, item.sheet_path}, item.uuid}; }
} // namespace

EditorContext::EditorContext(const KUA_EditorContext& context, const KUA_HostApi* host,
                             const std::shared_ptr<embedded_python::editor_session>& lifetime) noexcept
    : m_host(host), m_lifetime(lifetime), m_editor_kind(context.editor_kind), m_window(context.editor_window)
{}

EditorKind EditorContext::kind() const noexcept
{
    switch (m_editor_kind) {
    case KUA_EDITOR_SCHEMATIC:
        return EditorKind::Schematic;
    case KUA_EDITOR_PCB:
        return EditorKind::PCB;
    case KUA_EDITOR_SYMBOL_EDITOR:
        return EditorKind::SymbolEditor;
    default:
        return EditorKind::Unknown;
    }
}

std::uint32_t EditorContext::raw_kind() const noexcept { return m_editor_kind; }

WindowHandle EditorContext::window() const noexcept { return WindowHandle(m_window); }

std::string EditorContext::path() const
{
    return require(editor_client(host(), editor_frame_handle(m_window)).path(), "path");
}

bool EditorContext::modified() const
{
    return require(editor_client(host(), editor_frame_handle(m_window)).modified(), "modified");
}

std::string EditorContext::document_uuid() const
{
    return require(editor_client(host(), editor_frame_handle(m_window)).document_uuid(), "document_uuid");
}

std::string EditorContext::sheet_path() const
{
    return require(editor_client(host(), editor_frame_handle(m_window)).active_scope(), "sheet_path").sheet_path;
}

std::vector<std::string> EditorContext::sheet_paths() const
{
    return require(editor_client(host(), editor_frame_handle(m_window)).sheet_paths(document_uuid()), "sheet_paths");
}

std::vector<SelectionItem> EditorContext::selection() const
{
    auto items = require(editor_client(host(), editor_frame_handle(m_window)).selection(), "selection");
    std::vector<SelectionItem> result;
    result.reserve(items.size());
    for (auto& item : items)
        result.push_back(snapshot(std::move(item)));
    return result;
}

SelectionItem EditorContext::item(const std::string& uuid, const std::string& sheet_path) const
{
    const editor_client editor(host(), editor_frame_handle(m_window));
    auto scope = sheet_path.empty() ? require(editor.active_scope(), "active_scope")
                                    : document_scope{document_uuid(), sheet_path};
    item_ref ref{std::move(scope), uuid};
    auto type = require(editor.item_class(ref), "item");
    if (type.empty())
        throw py::key_error(uuid);
    return snapshot({std::move(ref), std::move(type)});
}

SchematicSymbol EditorContext::symbol(const SelectionItem& item) const
{
    auto value = require(editor_client(host(), editor_frame_handle(m_window)).symbol(address(item)), "symbol");
    return {std::move(value.root_file), std::move(value.library), std::move(value.name), std::move(value.reference),
            std::move(value.fields)};
}

Bounds EditorContext::bounds(const SelectionItem& item) const
{
    auto result = require(editor_client(host(), editor_frame_handle(m_window)).bounds(address(item)), "bounds");
    if (!result.found)
        throw py::key_error(item.uuid);
    if (!result.rect)
        throw py::value_error("Item has no initialized bounds");
    const auto& box = *result.rect;
    return {box.left, box.top, box.right, box.bottom};
}

bool EditorContext::set_selected(const SelectionItem& item, bool selected) const
{
    return applied(editor_client(host(), editor_frame_handle(m_window)).set_selected(address(item), selected));
}

void EditorContext::clear_selection() const
{
    const editor_client editor(host(), editor_frame_handle(m_window));
    applied(editor.clear_selection(require(editor.active_scope(), "active_scope")));
}

bool EditorContext::focus(const std::vector<SelectionItem>& items, double margin) const
{
    if (items.empty() || items.size() > 256 || !(margin >= 0 && margin < 0.5))
        throw py::value_error("focus requires 1 to 256 items and a margin in [0, 0.5)");
    const editor_client editor(host(), editor_frame_handle(m_window));
    if (items.size() == 1)
        return applied(editor.focus(address(items.front()), margin));
    std::vector<item_ref> addresses;
    for (const auto& item : items)
        addresses.push_back(address(item));
    return applied(editor.focus(addresses, margin));
}

WindowHandle EditorContext::open_symbol_editor() const
{
    return WindowHandle(
        require(editor_client(host(), editor_frame_handle(m_window)).open_symbol_editor(), "open_symbol_editor")
            .value());
}

BoardCounts EditorContext::board_counts() const
{
    const auto counts = require(editor_client(host(), editor_frame_handle(m_window)).board_items(), "board_counts");
    return {counts.footprints, counts.track_items, counts.drawings, counts.zones};
}

Bounds EditorContext::viewport() const
{
    const auto box = require(graphics_client(host()).viewport(editor_frame_handle(m_window)), "viewport");
    return {box.left, box.top, box.right, box.bottom};
}

std::pair<double, double> EditorContext::view_center() const
{
    const auto point = require(graphics_client(host()).view_center(editor_frame_handle(m_window)), "view_center");
    return {point.x, point.y};
}

void EditorContext::set_view_center(double x, double y) const
{
    checked(graphics_client(host()).set_view_center(editor_frame_handle(m_window), {x, y}));
}

double EditorContext::view_scale() const
{
    return require(graphics_client(host()).view_scale(editor_frame_handle(m_window)), "view_scale");
}

void EditorContext::set_view_scale(double scale) const
{
    checked(graphics_client(host()).set_view_scale(editor_frame_handle(m_window), scale));
}

std::pair<double, double> EditorContext::to_world(double x, double y, bool absolute) const
{
    const auto point =
        require(graphics_client(host()).view_to_world(editor_frame_handle(m_window), {x, y}, absolute), "to_world");
    return {point.x, point.y};
}

std::pair<double, double> EditorContext::to_screen(double x, double y, bool absolute) const
{
    const auto point =
        require(graphics_client(host()).view_to_screen(editor_frame_handle(m_window), {x, y}, absolute), "to_screen");
    return {point.x, point.y};
}

void EditorContext::fit_bounds(const Bounds& bounds, double margin) const
{
    checked(graphics_client(host()).fit_bounds(editor_frame_handle(m_window),
                                               {bounds.left, bounds.top, bounds.right, bounds.bottom}, margin));
}

OverlayHandle EditorContext::create_overlay() const
{
    const auto overlay = require(graphics_client(host()).create_overlay(editor_frame_handle(m_window)),
                                 "create_overlay");
    return OverlayHandle(overlay.value());
}

void EditorContext::clear_overlay(OverlayHandle overlay) const
{
    checked(graphics_client(host()).clear_overlay(kua::overlay_handle(overlay.value())));
}

void EditorContext::destroy_overlay(OverlayHandle overlay) const
{
    checked(graphics_client(host()).destroy_overlay(kua::overlay_handle(overlay.value())));
}

void EditorContext::set_overlay_style(OverlayHandle overlay, GraphicsColor stroke, GraphicsColor fill,
                                      double line_width, bool stroke_enabled, bool fill_enabled) const
{
    checked(graphics_client(host()).set_style(kua::overlay_handle(overlay.value()),
        {stroke.red, stroke.green, stroke.blue, stroke.alpha},
        {fill.red, fill.green, fill.blue, fill.alpha}, line_width, stroke_enabled, fill_enabled));
}

void EditorContext::draw_line(OverlayHandle overlay, GraphicsPoint start, GraphicsPoint end) const
{
    checked(graphics_client(host()).line(kua::overlay_handle(overlay.value()),
                                         {start.x, start.y}, {end.x, end.y}));
}

void EditorContext::draw_circle(OverlayHandle overlay, GraphicsPoint center, double radius) const
{
    checked(graphics_client(host()).circle(kua::overlay_handle(overlay.value()), {center.x, center.y}, radius));
}

void EditorContext::draw_rectangle(OverlayHandle overlay, GraphicsPoint first, GraphicsPoint second) const
{
    checked(graphics_client(host()).rectangle(kua::overlay_handle(overlay.value()),
                                              {first.x, first.y}, {second.x, second.y}));
}

void EditorContext::draw_segment(OverlayHandle overlay, GraphicsPoint start, GraphicsPoint end, double width) const
{
    checked(graphics_client(host()).segment(kua::overlay_handle(overlay.value()),
                                            {start.x, start.y}, {end.x, end.y}, width));
}

void EditorContext::draw_arc(OverlayHandle overlay, GraphicsPoint center, double radius, double start_degrees,
                             double end_degrees) const
{
    checked(graphics_client(host()).arc(kua::overlay_handle(overlay.value()), {center.x, center.y},
                                        radius, start_degrees, end_degrees));
}

void EditorContext::draw_polygon(OverlayHandle overlay, const std::vector<GraphicsPoint>& points) const
{
    checked(graphics_client(host()).polygon(kua::overlay_handle(overlay.value()), world_points(points)));
}

void EditorContext::draw_polyline(OverlayHandle overlay, const std::vector<GraphicsPoint>& points) const
{
    checked(graphics_client(host()).polyline(kua::overlay_handle(overlay.value()), world_points(points)));
}

void EditorContext::draw_bitmap_text(OverlayHandle overlay, const std::string& text, std::int32_t x, std::int32_t y,
                                     double angle_degrees, std::int32_t glyph_width,
                                     std::int32_t glyph_height) const
{
    if (!detail::valid_string(text) || text.size() > 4096)
        throw py::value_error("Bitmap text must be valid text without NUL and at most 4096 bytes");
    checked(graphics_client(host()).bitmap_text(kua::overlay_handle(overlay.value()), text.c_str(), x, y,
                                                angle_degrees, glyph_width, glyph_height));
}

Candidate EditorContext::candidate(double x, double y, std::int32_t accuracy) const
{
    detail::identity_buffers identity;
    Candidate hit{};
    std::int32_t has{};
    auto& box = hit.bounds;
    const auto status = canvas_client(host()).query_unique_item_candidate(
        editor_frame_handle(m_window), x, y, accuracy, identity.uuid, sizeof(identity.uuid), identity.type,
        sizeof(identity.type), identity.document, sizeof(identity.document), identity.path, sizeof(identity.path),
        &hit.view_layer, &has, &box.left, &box.top, &box.right, &box.bottom, &hit.count);
    if (status == canvas_candidate_result::error)
        throw std::runtime_error("KUA candidate query unavailable or rejected");
    if (status == canvas_candidate_result::unique) {
        hit.item = snapshot(require(identity.copy(), "candidate"));
        hit.has_bounds = has == 1;
    }
    return hit;
}

std::vector<WindowHandle> EditorContext::panes() const
{
    const aui_client client(host());
    auto manager = require(client.manager_for(window_handle(m_window)), "pane manager");
    auto count = require(client.pane_count(manager), "pane count");
    std::vector<WindowHandle> windows;
    for (std::uint32_t i = 0; i < count; ++i)
        windows.push_back(WindowHandle(require(client.pane_window(manager, i), "pane window").value()));
    return windows;
}

std::string EditorContext::pane_caption(WindowHandle pane) const
{
    const aui_client client(host());
    auto manager = require(client.manager_for(window_handle(m_window)), "pane manager");
    return require(detail::read_text([&](char* out, std::uint32_t n) {
                       return client.pane_caption(manager, window_handle(pane.value()), out, n);
                   }),
                   "pane caption");
}

void EditorContext::show_pane(WindowHandle pane, bool visible) const
{
    const aui_client client(host());
    auto manager = require(client.manager_for(window_handle(m_window)), "pane manager");
    if (client.show_pane(manager, window_handle(pane.value()), visible) != aui_operation_result::applied ||
        client.update(manager) != aui_operation_result::applied)
        throw std::runtime_error("KUA could not update the requested pane");
}

void EditorContext::set_focus(WindowHandle window) const
{
    if (window_client(host()).set_focus(window_handle(window.value())) != window_operation_result::applied)
        throw std::runtime_error("KUA window focus rejected");
}

std::pair<std::int32_t, std::int32_t> EditorContext::window_size(WindowHandle window) const
{
    const auto* api = host()->windows;
    std::int32_t width{}, height{};
    if (!api || !api->ui_window_get_size || api->ui_window_get_size(window.value(), &width, &height) != 1)
        throw std::runtime_error("KUA window size unavailable");
    return {width, height};
}

namespace
{
// Some v1 getters report success after truncating an output. Grow the
// buffer until even a four-byte UTF-8 code point would have fitted.
template <class Read> std::string display_text(Read read)
{
    for (std::uint32_t n = 256; n <= 1024 * 1024; n *= 2) {
        std::string text(n, '\x7f');
        if (!read(text.data(), n))
            break;
        auto length = text.find('\0');
        if (length < n - 4)
            return text.substr(0, length);
    }
    throw std::runtime_error("KUA display text unavailable or too long");
}

property_grid_handle property_grid(const properties_client& client, std::uint64_t frame)
{
    const auto panel = require(client.panel_for(editor_frame_handle(frame)), "properties panel");
    return require(client.grid_for(panel), "property grid");
}

property_grid_handle grid(const properties_client& client, std::uint64_t frame, const std::string& name)
{
    if (!detail::valid_string(name) || name.empty())
        throw py::value_error("A nonempty property name without NUL is required");
    return property_grid(client, frame);
}

void validate_property_text(const std::string& value, const char* field, bool allow_empty = false)
{
    if ((!allow_empty && value.empty()) || !detail::valid_string(value))
        throw py::value_error(std::string(field) + " must be valid text without NUL");
}

void checked_property(property_operation_result result, const char* operation)
{
    if (result != property_operation_result::applied)
        throw std::runtime_error(std::string("KUA Properties operation unavailable or rejected: ") + operation);
}

std::vector<world_point> world_points(const std::vector<GraphicsPoint>& points)
{
    std::vector<world_point> result;
    result.reserve(points.size());
    for (const auto& point : points)
        result.push_back({point.x, point.y});
    return result;
}
} // namespace

std::string EditorContext::save_perspective() const
{
    const aui_client client(host());
    const auto manager = require(client.manager_for(window_handle(m_window)), "pane manager");
    const std::int32_t length = client.save_perspective(manager, nullptr, 0);
    if (length < 0 || length > 1024 * 1024)
        throw std::runtime_error("KUA AUI perspective unavailable or larger than 1 MiB");

    const auto required = static_cast<std::size_t>(length);
    std::string perspective(required + 1, '\0');
    const auto copied =
        client.save_perspective(manager, perspective.data(), static_cast<std::uint32_t>(perspective.size()));
    if (copied != length || perspective.find('\0') != required)
        throw std::runtime_error("KUA AUI perspective changed or was truncated while being copied");

    perspective.resize(required);
    return perspective;
}

bool EditorContext::load_perspective(const std::string& perspective, bool update) const
{
    if (!detail::valid_string(perspective))
        throw py::value_error("AUI perspective cannot contain NUL");

    const aui_client client(host());
    const auto manager = require(client.manager_for(window_handle(m_window)), "pane manager");
    const auto result = client.load_perspective(manager, perspective.c_str(), update);
    if (result == aui_operation_result::error)
        throw std::runtime_error("KUA could not load the requested AUI perspective");
    return result == aui_operation_result::applied;
}

std::vector<std::pair<std::string, std::uint32_t>> EditorContext::menus() const
{
    const auto* api = host()->menus;
    if (!api || !api->ui_menu_bar_get || !api->ui_menu_bar_get_menu_count || !api->ui_menu_bar_get_menu ||
        !api->ui_menu_bar_get_label)
        throw std::runtime_error("KUA menu capability unavailable");
    auto bar = api->ui_menu_bar_get(m_window);
    auto count = bar ? api->ui_menu_bar_get_menu_count(bar) : -1;
    if (count < 0)
        throw std::runtime_error("KUA menu bar unavailable");
    const menu_client client(host());
    std::vector<std::pair<std::string, std::uint32_t>> entries;
    for (int i = 0; i < count; ++i) {
        auto label =
            display_text([&](char* out, std::uint32_t n) { return api->ui_menu_bar_get_label(bar, i, out, n) == 1; });
        auto size = require(client.item_count(menu_handle(api->ui_menu_bar_get_menu(bar, i))), "menu items");
        entries.emplace_back(std::move(label), size);
    }
    return entries;
}

std::string EditorContext::property_text(const std::string& name) const
{
    const properties_client client(host());
    auto handle = grid(client, m_window, name);
    return display_text([&](char* out, std::uint32_t n) {
        return client.get_string(handle, name.c_str(), out, n) == property_operation_result::applied;
    });
}

bool EditorContext::property_bool(const std::string& name) const
{
    const properties_client client(host());
    return require(client.get_bool(grid(client, m_window, name), name.c_str()).value, "property_bool");
}

std::int64_t EditorContext::property_int(const std::string& name) const
{
    const properties_client client(host());
    return require(client.get_int(grid(client, m_window, name), name.c_str()).value, "property_int");
}

double EditorContext::property_float(const std::string& name) const
{
    const properties_client client(host());
    return require(client.get_float(grid(client, m_window, name), name.c_str()).value, "property_float");
}

void EditorContext::property_append_category(const std::string& label, const std::string& name) const
{
    validate_property_text(label, "Category label");
    validate_property_text(name, "Category name");
    const properties_client client(host());
    checked_property(client.append_category(property_grid(client, m_window), label.c_str(), name.c_str()),
                     "append_category");
}

void EditorContext::property_append_string_in_category(const std::string& category, const std::string& label,
                                                        const std::string& name, const std::string& value) const
{
    validate_property_text(category, "Category name");
    validate_property_text(label, "Property label");
    validate_property_text(name, "Property name");
    validate_property_text(value, "Property value", true);
    const properties_client client(host());
    checked_property(client.append_string_in_category(property_grid(client, m_window), category.c_str(),
                                                       label.c_str(), name.c_str(), value.c_str()),
                     "append_string_in_category");
}

void EditorContext::property_append_bool_in_category(const std::string& category, const std::string& label,
                                                      const std::string& name, bool value) const
{
    validate_property_text(category, "Category name");
    validate_property_text(label, "Property label");
    validate_property_text(name, "Property name");
    const properties_client client(host());
    checked_property(client.append_bool_in_category(property_grid(client, m_window), category.c_str(),
                                                     label.c_str(), name.c_str(), value), "append_bool_in_category");
}

void EditorContext::property_append_int_in_category(const std::string& category, const std::string& label,
                                                     const std::string& name, std::int64_t value) const
{
    validate_property_text(category, "Category name");
    validate_property_text(label, "Property label");
    validate_property_text(name, "Property name");
    const properties_client client(host());
    checked_property(client.append_int_in_category(property_grid(client, m_window), category.c_str(),
                                                    label.c_str(), name.c_str(), value), "append_int_in_category");
}

void EditorContext::property_append_float_in_category(const std::string& category, const std::string& label,
                                                       const std::string& name, double value) const
{
    validate_property_text(category, "Category name");
    validate_property_text(label, "Property label");
    validate_property_text(name, "Property name");
    const properties_client client(host());
    checked_property(client.append_float_in_category(property_grid(client, m_window), category.c_str(),
                                                      label.c_str(), name.c_str(), value), "append_float_in_category");
}

void EditorContext::property_remove(const std::string& name) const
{
    validate_property_text(name, "Property name");
    const properties_client client(host());
    checked_property(client.remove(grid(client, m_window, name), name.c_str()), "remove");
}

void EditorContext::property_set_attribute_string(const std::string& name, const std::string& attribute,
                                                  const std::string& value) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    validate_property_text(value, "Attribute value", true);
    const properties_client client(host());
    checked_property(client.set_attribute_string(grid(client, m_window, name), name.c_str(),
                                                  attribute.c_str(), value.c_str()), "set_attribute_string");
}

std::string EditorContext::property_attribute_string(const std::string& name, const std::string& attribute) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    const auto handle = grid(client, m_window, name);
    return display_text([&](char* out, std::uint32_t capacity) {
        return client.get_attribute_string(handle, name.c_str(), attribute.c_str(), out, capacity) ==
               property_operation_result::applied;
    });
}

void EditorContext::property_set_attribute_bool(const std::string& name, const std::string& attribute, bool value) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    checked_property(client.set_attribute_bool(grid(client, m_window, name), name.c_str(),
                                                attribute.c_str(), value), "set_attribute_bool");
}

bool EditorContext::property_attribute_bool(const std::string& name, const std::string& attribute) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    return require(client.get_attribute_bool(grid(client, m_window, name), name.c_str(),
                                              attribute.c_str()).value, "property_attribute_bool");
}

void EditorContext::property_set_attribute_int(const std::string& name, const std::string& attribute,
                                               std::int64_t value) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    checked_property(client.set_attribute_int(grid(client, m_window, name), name.c_str(),
                                               attribute.c_str(), value), "set_attribute_int");
}

std::int64_t EditorContext::property_attribute_int(const std::string& name, const std::string& attribute) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    return require(client.get_attribute_int(grid(client, m_window, name), name.c_str(),
                                             attribute.c_str()).value, "property_attribute_int");
}

void EditorContext::property_set_attribute_float(const std::string& name, const std::string& attribute,
                                                 double value) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    checked_property(client.set_attribute_float(grid(client, m_window, name), name.c_str(),
                                                 attribute.c_str(), value), "set_attribute_float");
}

double EditorContext::property_attribute_float(const std::string& name, const std::string& attribute) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    return require(client.get_attribute_float(grid(client, m_window, name), name.c_str(),
                                               attribute.c_str()).value, "property_attribute_float");
}

void EditorContext::property_clear_attribute(const std::string& name, const std::string& attribute) const
{
    validate_property_text(name, "Property name");
    validate_property_text(attribute, "Attribute name");
    const properties_client client(host());
    checked_property(client.clear_attribute(grid(client, m_window, name), name.c_str(), attribute.c_str()),
                     "clear_attribute");
}

void EditorContext::refresh() const { checked(graphics_client(host()).refresh(editor_frame_handle(m_window))); }

CoreClient::CoreClient(const KUA_CoreApi* api) noexcept : m_api(api) {}

void CoreClient::log(std::int32_t level, const std::string& message) const
{
    if (!m_api || !m_api->log)
        throw std::runtime_error("KUA core logging capability is unavailable.");

    m_api->log(level, message.c_str());
}

EditorClient::EditorClient(const KUA_HostApi* api) noexcept : m_api(api) {}

std::int32_t EditorClient::document_is_modified(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_document_is_modified)
        throw std::runtime_error("KUA editor modified-state capability is unavailable.");
    return m_api->editor->ui_document_is_modified(editor_frame.value());
}

std::pair<std::int32_t, std::string> EditorClient::document_path(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_document_get_path)
        throw std::runtime_error("KUA editor document-path capability is unavailable.");
    auto path = editor_client(m_api, editor_frame_handle(editor_frame.value())).path();
    if (!path)
        return {-1, {}};
    return {static_cast<std::int32_t>(path->size()), std::move(*path)};
}

std::int32_t EditorClient::selection_count(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_selection_get_count)
        throw std::runtime_error("KUA selection-count capability is unavailable.");
    return m_api->editor->ui_selection_get_count(editor_frame.value());
}

SelectionItemResult EditorClient::selection_item_at(WindowHandle editor_frame, std::uint32_t index) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_selection_get_item_identity)
        throw std::runtime_error("KUA selection-identity capability is unavailable.");
    auto item = editor_client(m_api, editor_frame_handle(editor_frame.value())).selected(index);
    if (!item)
        return {-1, false, {}};
    return {1, true, snapshot(std::move(*item))};
}

WindowClient::WindowClient(const KUA_HostApi* api) noexcept : m_api(api) {}

bool WindowClient::available() const noexcept { return window_client(m_api).available(); }

WindowCreateResult WindowClient::create(WindowHandle parent, WindowKind kind, std::int32_t id, const std::string& text,
                                        std::int32_t style) const
{
    if (!detail::valid_string(text))
        throw py::value_error("Window text cannot contain NUL");
    const auto window = window_client(m_api).create(window_handle(parent.value()), static_cast<std::uint32_t>(kind), id,
                                                    text.c_str(), style);
    return {window.has_value(), WindowHandle(window ? window->value() : 0)};
}

WindowOperationResult WindowClient::show(WindowHandle window, bool visible) const noexcept
{
    return static_cast<WindowOperationResult>(window_client(m_api).show(window_handle(window.value()), visible));
}

WindowOperationResult WindowClient::destroy(WindowHandle window) const noexcept
{
    return static_cast<WindowOperationResult>(window_client(m_api).destroy(window_handle(window.value())));
}

WindowOperationResult WindowClient::set_text(WindowHandle window, const std::string& text) const noexcept
{
    if (!detail::valid_string(text))
        return WindowOperationResult::Error;
    return static_cast<WindowOperationResult>(
        window_client(m_api).set_text(window_handle(window.value()), text.c_str()));
}

Host::Host(const KUA_HostApi* api) noexcept : m_api(api) {}

std::uint32_t Host::abi_version() const noexcept { return m_api ? m_api->abi_version : 0; }

std::string Host::host_build_tag() const
{
    return m_api && m_api->host_build_tag ? std::string(m_api->host_build_tag) : std::string{};
}

EditorKind Host::editor_kind() const noexcept
{
    if (!m_api)
        return EditorKind::Unknown;

    switch (m_api->editor_kind) {
    case KUA_EDITOR_SCHEMATIC:
        return EditorKind::Schematic;
    case KUA_EDITOR_PCB:
        return EditorKind::PCB;
    case KUA_EDITOR_SYMBOL_EDITOR:
        return EditorKind::SymbolEditor;
    default:
        return EditorKind::Unknown;
    }
}

std::uint32_t Host::raw_editor_kind() const noexcept { return m_api ? m_api->editor_kind : 0; }

CoreClient Host::core() const noexcept { return CoreClient(m_api ? m_api->core : nullptr); }

EditorClient Host::editor() const noexcept { return EditorClient(m_api); }
WindowClient Host::window() const noexcept { return WindowClient(m_api); }

} // namespace python_sdk
} // namespace kua

PYBIND11_EMBEDDED_MODULE(kua, module, py::multiple_interpreters::per_interpreter_gil())
{
    // These are host/runtime metadata, not generated methods. The complete
    // class, enum, method and docstring surface is generated from the C++ SDK.
    module.attr("API_VERSION") = 1;
    module.attr("HOST_ABI_VERSION") = KUA_EXTENSION_ABI_V1;

    kua::python_sdk::generated::bind(module);

    // These globals belong to this particular subinterpreter. The native
    // runtime injects/clears their values for each plugin and editor lifecycle.
    module.attr("host") = py::none();
    module.attr("current_editor") = py::none();
}
void EditorContext::refresh() const { checked(graphics_client(host()).refresh(editor_frame_handle(m_window))); }

CoreClient::CoreClient(const KUA_CoreApi* api) noexcept : m_api(api) {}

void CoreClient::log(std::int32_t level, const std::string& message) const
{
    if (!m_api || !m_api->log)
        throw std::runtime_error("KUA core logging capability is unavailable.");

    m_api->log(level, message.c_str());
}

EditorClient::EditorClient(const KUA_HostApi* api) noexcept : m_api(api) {}

std::int32_t EditorClient::document_is_modified(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_document_is_modified)
        throw std::runtime_error("KUA editor modified-state capability is unavailable.");
    return m_api->editor->ui_document_is_modified(editor_frame.value());
}

std::pair<std::int32_t, std::string> EditorClient::document_path(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_document_get_path)
        throw std::runtime_error("KUA editor document-path capability is unavailable.");
    auto path = editor_client(m_api, editor_frame_handle(editor_frame.value())).path();
    if (!path)
        return {-1, {}};
    return {static_cast<std::int32_t>(path->size()), std::move(*path)};
}

std::int32_t EditorClient::selection_count(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_selection_get_count)
        throw std::runtime_error("KUA selection-count capability is unavailable.");
    return m_api->editor->ui_selection_get_count(editor_frame.value());
}

SelectionItemResult EditorClient::selection_item_at(WindowHandle editor_frame, std::uint32_t index) const
{
    if (!m_api || !m_api->editor || !m_api->editor->ui_selection_get_item_identity)
        throw std::runtime_error("KUA selection-identity capability is unavailable.");
    auto item = editor_client(m_api, editor_frame_handle(editor_frame.value())).selected(index);
    if (!item)
        return {-1, false, {}};
    return {1, true, snapshot(std::move(*item))};
}

WindowClient::WindowClient(const KUA_HostApi* api) noexcept : m_api(api) {}

bool WindowClient::available() const noexcept { return window_client(m_api).available(); }

WindowCreateResult WindowClient::create(WindowHandle parent, WindowKind kind, std::int32_t id, const std::string& text,
                                        std::int32_t style) const
{
    if (!detail::valid_string(text))
        throw py::value_error("Window text cannot contain NUL");
    const auto window = window_client(m_api).create(window_handle(parent.value()), static_cast<std::uint32_t>(kind), id,
                                                    text.c_str(), style);
    return {window.has_value(), WindowHandle(window ? window->value() : 0)};
}

WindowOperationResult WindowClient::show(WindowHandle window, bool visible) const noexcept
{
    return static_cast<WindowOperationResult>(window_client(m_api).show(window_handle(window.value()), visible));
}

WindowOperationResult WindowClient::destroy(WindowHandle window) const noexcept
{
    return static_cast<WindowOperationResult>(window_client(m_api).destroy(window_handle(window.value())));
}

WindowOperationResult WindowClient::set_text(WindowHandle window, const std::string& text) const noexcept
{
    if (!detail::valid_string(text))
        return WindowOperationResult::Error;
    return static_cast<WindowOperationResult>(
        window_client(m_api).set_text(window_handle(window.value()), text.c_str()));
}

Host::Host(const KUA_HostApi* api) noexcept : m_api(api) {}

std::uint32_t Host::abi_version() const noexcept { return m_api ? m_api->abi_version : 0; }

std::string Host::host_build_tag() const
{
    return m_api && m_api->host_build_tag ? std::string(m_api->host_build_tag) : std::string{};
}

EditorKind Host::editor_kind() const noexcept
{
    if (!m_api)
        return EditorKind::Unknown;

    switch (m_api->editor_kind) {
    case KUA_EDITOR_SCHEMATIC:
        return EditorKind::Schematic;
    case KUA_EDITOR_PCB:
        return EditorKind::PCB;
    case KUA_EDITOR_SYMBOL_EDITOR:
        return EditorKind::SymbolEditor;
    default:
        return EditorKind::Unknown;
    }
}

std::uint32_t Host::raw_editor_kind() const noexcept { return m_api ? m_api->editor_kind : 0; }

CoreClient Host::core() const noexcept { return CoreClient(m_api ? m_api->core : nullptr); }

EditorClient Host::editor() const noexcept { return EditorClient(m_api); }
WindowClient Host::window() const noexcept { return WindowClient(m_api); }

} // namespace python_sdk
} // namespace kua

PYBIND11_EMBEDDED_MODULE(kua, module, py::multiple_interpreters::per_interpreter_gil())
{
    // These are host/runtime metadata, not generated methods. The complete
    // class, enum, method and docstring surface is generated from the C++ SDK.
    module.attr("API_VERSION") = 1;
    module.attr("HOST_ABI_VERSION") = KUA_EXTENSION_ABI_V1;

    kua::python_sdk::generated::bind(module);

    // These globals belong to this particular subinterpreter. The native
    // runtime injects/clears their values for each plugin and editor lifecycle.
    module.attr("host") = py::none();
    module.attr("current_editor") = py::none();
}

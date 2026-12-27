#include "kua_python_sdk.hpp"

#include <pybind11/embed.h>

namespace py = pybind11;

#include "kua_python_sdk_bindings.generated.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <vector>

namespace kua
{
namespace python_sdk
{

WindowHandle::WindowHandle() noexcept : m_value(0) {}

WindowHandle::WindowHandle(std::uint64_t value) noexcept : m_value(value) {}

std::uint64_t WindowHandle::value() const noexcept { return m_value; }

bool WindowHandle::is_nonzero() const noexcept { return m_value != 0; }

EditorContext::EditorContext(const KUA_EditorContext& context) noexcept
    : m_editor_kind(context.editor_kind), m_window(context.editor_window)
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

CoreClient::CoreClient(const KUA_CoreApi* api) noexcept : m_api(api) {}

void CoreClient::log(std::int32_t level, const std::string& message) const
{
    if (!m_api || !m_api->log)
        throw std::runtime_error("KUA core logging capability is unavailable.");

    m_api->log(level, message.c_str());
}

EditorClient::EditorClient(const KUA_EditorApi* api) noexcept : m_api(api) {}

std::int32_t EditorClient::document_is_modified(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->ui_document_is_modified)
        throw std::runtime_error("KUA editor modified-state capability is unavailable.");

    // Keep the host's exact tri-state return: 1=modified, 0=clean, -1=invalid
    // handle or thread/lifecycle failure. Do not silently coerce to bool.
    return m_api->ui_document_is_modified(editor_frame.value());
}

std::pair<std::int32_t, std::string> EditorClient::document_path(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->ui_document_get_path)
        throw std::runtime_error("KUA editor document-path capability is unavailable.");

    const std::int32_t required = m_api->ui_document_get_path(editor_frame.value(), nullptr, 0);
    if (required < 0)
        return {required, {}};

    const auto capacity = static_cast<std::uint32_t>(required) + 1U;
    std::vector<char> buffer(capacity, '\0');
    const std::int32_t copied = m_api->ui_document_get_path(editor_frame.value(), buffer.data(), capacity);
    if (copied < 0)
        return {copied, {}};

    const auto end = std::find(buffer.begin(), buffer.end(), '\0');
    return {copied, std::string(buffer.begin(), end)};
}

std::int32_t EditorClient::selection_count(WindowHandle editor_frame) const
{
    if (!m_api || !m_api->ui_selection_get_count)
        throw std::runtime_error("KUA selection-count capability is unavailable.");

    // Preserve the host's exact result: nonnegative item count or -1 on
    // invalid/stale editor context, missing selection or a GUI-thread violation.
    return m_api->ui_selection_get_count(editor_frame.value());
}

SelectionItemResult EditorClient::selection_item_at(WindowHandle editor_frame, std::uint32_t index) const
{
    if (!m_api || !m_api->ui_selection_get_item_identity)
        throw std::runtime_error("KUA selection-identity capability is unavailable.");

    // Match the fixed, bounded capacities used by KUA's native selection
    // example. The C ABI rejects the operation unless all four outputs fit.
    constexpr std::uint32_t kUuidCapacity = 128;
    constexpr std::uint32_t kClassCapacity = 128;
    constexpr std::uint32_t kDocumentUuidCapacity = 128;
    constexpr std::uint32_t kSheetPathCapacity = 1024;

    std::array<char, kUuidCapacity> uuid{};
    std::array<char, kClassCapacity> item_class{};
    std::array<char, kDocumentUuidCapacity> document_uuid{};
    std::array<char, kSheetPathCapacity> sheet_path{};

    const std::int32_t result = m_api->ui_selection_get_item_identity(
        editor_frame.value(), index, uuid.data(), kUuidCapacity, item_class.data(), kClassCapacity,
        document_uuid.data(), kDocumentUuidCapacity, sheet_path.data(), kSheetPathCapacity);
    if (result != 1)
        return SelectionItemResult{result, false, SelectionItem{}};

    SelectionItem item{std::string(uuid.data()), std::string(item_class.data()), std::string(document_uuid.data()),
                       std::string(sheet_path.data())};
    return SelectionItemResult{result, true, std::move(item)};
}

namespace
{
WindowOperationResult map_window_operation_result(std::int32_t result) noexcept
{
    switch (result) {
    case 1:
        return WindowOperationResult::Applied;
    case 0:
        return WindowOperationResult::NotApplied;
    default:
        return WindowOperationResult::Error;
    }
}
} // namespace

WindowClient::WindowClient(const KUA_HostApi* host) noexcept
    : m_host(host), m_api(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->windows : nullptr)
{}

bool WindowClient::available() const noexcept { return m_api != nullptr; }

WindowCreateResult WindowClient::create(WindowHandle parent, WindowKind kind, std::int32_t id, const std::string& text,
                                        std::int32_t style) const
{
    if (!m_api || !m_api->ui_window_create || !parent.is_nonzero())
        return WindowCreateResult{false, WindowHandle{}};

    const std::uint64_t token =
        m_api->ui_window_create(parent.value(), static_cast<std::uint32_t>(kind), id, text.c_str(), style);
    if (token == 0)
        return WindowCreateResult{false, WindowHandle{}};

    return WindowCreateResult{true, WindowHandle(token)};
}

WindowOperationResult WindowClient::show(WindowHandle window, bool visible) const noexcept
{
    if (!m_api || !m_api->ui_window_show || !window.is_nonzero())
        return WindowOperationResult::Error;
    return map_window_operation_result(m_api->ui_window_show(window.value(), visible ? 1 : 0));
}

WindowOperationResult WindowClient::destroy(WindowHandle window) const noexcept
{
    if (!m_api || !m_api->ui_window_destroy || !window.is_nonzero())
        return WindowOperationResult::Error;
    return map_window_operation_result(m_api->ui_window_destroy(window.value()));
}

WindowOperationResult WindowClient::set_text(WindowHandle window, const std::string& text) const noexcept
{
    if (!m_api || !m_api->ui_window_set_text || !window.is_nonzero())
        return WindowOperationResult::Error;
    return map_window_operation_result(m_api->ui_window_set_text(window.value(), text.c_str()));
}

WindowOperationResult WindowClient::layout(WindowHandle window) const noexcept
{
    if (!m_host || !window.is_nonzero())
        return WindowOperationResult::Error;

    switch (::kua::window_client(m_host).layout(::kua::window_handle(window.value()))) {
    case ::kua::window_operation_result::applied:
        return WindowOperationResult::Applied;
    case ::kua::window_operation_result::not_applied:
        return WindowOperationResult::NotApplied;
    default:
        return WindowOperationResult::Error;
    }
}

WindowChildrenResult WindowClient::children(WindowHandle parent) const
{
    if (!m_host || !m_api || !parent.is_nonzero())
        return WindowChildrenResult{false, {}};

    const auto snapshot = ::kua::window_client(m_host).children(::kua::window_handle(parent.value()));
    if (!snapshot)
        return WindowChildrenResult{false, {}};

    std::vector<WindowHandle> children;
    children.reserve(snapshot->size());
    for (const auto handle : *snapshot)
        children.emplace_back(WindowHandle(handle.value()));

    return WindowChildrenResult{true, std::move(children)};
}

SizerHandle::SizerHandle(std::uint64_t value) noexcept : m_value(value) {}

std::uint64_t SizerHandle::value() const noexcept { return m_value; }

bool SizerHandle::is_nonzero() const noexcept { return m_value != 0; }

SizerClient::SizerClient(const KUA_HostApi* host) noexcept : m_client(host) {}

bool SizerClient::available() const noexcept { return m_client.available(); }

SizerHandle SizerClient::create_box(SizerOrientation orientation) const noexcept
{
    const auto value = m_client.create_box(static_cast<::kua::sizer_orientation>(orientation));
    return SizerHandle(value ? value->value() : 0);
}

SizerHandle SizerClient::create_flex_grid(std::int32_t rows, std::int32_t cols, std::int32_t vgap,
                                          std::int32_t hgap) const noexcept
{
    const auto value = m_client.create_flex_grid(rows, cols, vgap, hgap);
    return SizerHandle(value ? value->value() : 0);
}

SizerOperationResult SizerClient::add_window(SizerHandle sizer, WindowHandle child, std::int32_t proportion,
                                             std::int32_t flags, std::int32_t border) const noexcept
{
    return m_client.add_window(::kua::sizer_handle(sizer.value()), ::kua::window_handle(child.value()), proportion,
                               flags, border) == ::kua::sizer_operation_result::applied
               ? SizerOperationResult::Applied
               : SizerOperationResult::Error;
}

SizerOperationResult SizerClient::add_sizer(SizerHandle sizer, SizerHandle child, std::int32_t proportion,
                                            std::int32_t flags, std::int32_t border) const noexcept
{
    return m_client.add_sizer(::kua::sizer_handle(sizer.value()), ::kua::sizer_handle(child.value()), proportion, flags,
                              border) == ::kua::sizer_operation_result::applied
               ? SizerOperationResult::Applied
               : SizerOperationResult::Error;
}

SizerOperationResult SizerClient::set_root_sizer(WindowHandle window, SizerHandle sizer) const noexcept
{
    return m_client.set_root_sizer(::kua::window_handle(window.value()), ::kua::sizer_handle(sizer.value())) ==
                   ::kua::sizer_operation_result::applied
               ? SizerOperationResult::Applied
               : SizerOperationResult::Error;
}

AuiManagerHandle::AuiManagerHandle() noexcept : m_value(0) {}

AuiManagerHandle::AuiManagerHandle(std::uint64_t value) noexcept : m_value(value) {}

std::uint64_t AuiManagerHandle::value() const noexcept { return m_value; }

bool AuiManagerHandle::is_nonzero() const noexcept { return m_value != 0; }

AuiClient::AuiClient(const KUA_HostApi* api) noexcept : m_api(api) {}

bool AuiClient::available() const noexcept { return ::kua::aui_client(m_api).available(); }

AuiManagerResult AuiClient::manager_for(WindowHandle window) const noexcept
{
    if (!m_api || !window.is_nonzero())
        return AuiManagerResult{false, AuiManagerHandle{}};

    const auto manager = ::kua::aui_client(m_api).manager_for(::kua::window_handle(window.value()));
    if (!manager)
        return AuiManagerResult{false, AuiManagerHandle{}};

    return AuiManagerResult{true, AuiManagerHandle(manager->value())};
}

AuiCountResult AuiClient::pane_count(AuiManagerHandle manager) const noexcept
{
    if (!m_api || !manager.is_nonzero())
        return AuiCountResult{false, 0};

    const auto count = ::kua::aui_client(m_api).pane_count(::kua::aui_manager_handle(manager.value()));
    if (!count)
        return AuiCountResult{false, 0};

    return AuiCountResult{true, *count};
}

AuiWindowResult AuiClient::pane_window(AuiManagerHandle manager, std::uint32_t index) const noexcept
{
    if (!m_api || !manager.is_nonzero())
        return AuiWindowResult{false, WindowHandle{}};

    const auto window = ::kua::aui_client(m_api).pane_window(::kua::aui_manager_handle(manager.value()), index);
    if (!window)
        return AuiWindowResult{false, WindowHandle{}};

    return AuiWindowResult{true, WindowHandle(window->value())};
}

MenuBarHandle::MenuBarHandle() noexcept : m_value(0) {}
MenuBarHandle::MenuBarHandle(std::uint64_t value) noexcept : m_value(value) {}
std::uint64_t MenuBarHandle::value() const noexcept { return m_value; }
bool MenuBarHandle::is_nonzero() const noexcept { return m_value != 0; }

MenuHandle::MenuHandle() noexcept : m_value(0) {}
MenuHandle::MenuHandle(std::uint64_t value) noexcept : m_value(value) {}
std::uint64_t MenuHandle::value() const noexcept { return m_value; }
bool MenuHandle::is_nonzero() const noexcept { return m_value != 0; }

PropertyGridHandle::PropertyGridHandle(std::uint64_t value) noexcept : m_value(value) {}

std::uint64_t PropertyGridHandle::value() const noexcept { return m_value; }

bool PropertyGridHandle::is_nonzero() const noexcept { return m_value != 0; }

PropertiesClient::PropertiesClient(const KUA_HostApi* api) noexcept : m_client(api) {}

bool PropertiesClient::available() const noexcept { return m_client.available(); }

WindowHandle PropertiesClient::panel_for(WindowHandle editor_frame) const noexcept
{
    const auto panel = m_client.panel_for(::kua::editor_frame_handle(editor_frame.value()));
    return panel ? WindowHandle(panel->value()) : WindowHandle{};
}

PropertyGridResult PropertiesClient::grid_for(WindowHandle panel) const noexcept
{
    const auto grid = m_client.grid_for(::kua::window_handle(panel.value()));
    return grid ? PropertyGridResult(true, PropertyGridHandle(grid->value()))
                : PropertyGridResult(false, PropertyGridHandle(0));
}

PropertyOperationResult PropertiesClient::append_string(PropertyGridHandle grid, const std::string& label,
                                                           const std::string& name, const std::string& value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.append_string(::kua::property_grid_handle(grid.value()), label.c_str(), name.c_str(), value.c_str()));
}

PropertyOperationResult PropertiesClient::append_bool(PropertyGridHandle grid, const std::string& label,
                                                         const std::string& name, bool value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.append_bool(::kua::property_grid_handle(grid.value()), label.c_str(), name.c_str(), value));
}

PropertyOperationResult PropertiesClient::append_int(PropertyGridHandle grid, const std::string& label,
                                                        const std::string& name, std::int64_t value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.append_int(::kua::property_grid_handle(grid.value()), label.c_str(), name.c_str(), value));
}

PropertyOperationResult PropertiesClient::append_float(PropertyGridHandle grid, const std::string& label,
                                                          const std::string& name, double value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.append_float(::kua::property_grid_handle(grid.value()), label.c_str(), name.c_str(), value));
}

PropertyOperationResult PropertiesClient::set_string(PropertyGridHandle grid, const std::string& name,
                                                        const std::string& value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_string(::kua::property_grid_handle(grid.value()), name.c_str(), value.c_str()));
}

PropertyTextResult PropertiesClient::get_string(PropertyGridHandle grid, const std::string& name) const
{
    std::array<char, 512> buffer{};
    const auto status =
        m_client.get_string(::kua::property_grid_handle(grid.value()), name.c_str(), buffer.data(),
                            static_cast<std::uint32_t>(buffer.size()));
    return PropertyTextResult{static_cast<PropertyOperationResult>(status),
                              status == ::kua::property_operation_result::applied ? std::string(buffer.data())
                                                                                  : std::string{}};
}

PropertyOperationResult PropertiesClient::set_bool(PropertyGridHandle grid, const std::string& name,
                                                      bool value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_bool(::kua::property_grid_handle(grid.value()), name.c_str(), value));
}

PropertyBoolResult PropertiesClient::get_bool(PropertyGridHandle grid, const std::string& name) const noexcept
{
    const auto result = m_client.get_bool(::kua::property_grid_handle(grid.value()), name.c_str());
    return PropertyBoolResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(false)};
}

PropertyOperationResult PropertiesClient::set_int(PropertyGridHandle grid, const std::string& name,
                                                     std::int64_t value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_int(::kua::property_grid_handle(grid.value()), name.c_str(), value));
}

PropertyIntResult PropertiesClient::get_int(PropertyGridHandle grid, const std::string& name) const noexcept
{
    const auto result = m_client.get_int(::kua::property_grid_handle(grid.value()), name.c_str());
    return PropertyIntResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(0)};
}

PropertyOperationResult PropertiesClient::set_float(PropertyGridHandle grid, const std::string& name,
                                                       double value) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_float(::kua::property_grid_handle(grid.value()), name.c_str(), value));
}

PropertyFloatResult PropertiesClient::get_float(PropertyGridHandle grid, const std::string& name) const noexcept
{
    const auto result = m_client.get_float(::kua::property_grid_handle(grid.value()), name.c_str());
    return PropertyFloatResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(0.0)};
}

PropertyOperationResult PropertiesClient::remove(PropertyGridHandle grid, const std::string& name) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.remove(::kua::property_grid_handle(grid.value()), name.c_str()));
}

PropertyIndexResult PropertiesClient::property_index(PropertyGridHandle grid, const std::string& name) const noexcept
{
    const auto index = m_client.property_index(::kua::property_grid_handle(grid.value()), name.c_str());
    return PropertyIndexResult{index.has_value(), index.value_or(0)};
}

PropertyOperationResult PropertiesClient::set_label(PropertyGridHandle grid, const std::string& name,
                                                       const std::string& label) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_label(::kua::property_grid_handle(grid.value()), name.c_str(), label.c_str()));
}

PropertyTextResult PropertiesClient::get_label(PropertyGridHandle grid, const std::string& name) const
{
    std::array<char, 512> buffer{};
    const auto status = m_client.get_label(::kua::property_grid_handle(grid.value()), name.c_str(),
                                           buffer.data(), static_cast<std::uint32_t>(buffer.size()));
    return PropertyTextResult{static_cast<PropertyOperationResult>(status),
                              status == ::kua::property_operation_result::applied ? std::string(buffer.data())
                                                                                  : std::string{}};
}

PropertyOperationResult PropertiesClient::set_help(PropertyGridHandle grid, const std::string& name,
                                                      const std::string& help) const noexcept
{
    return static_cast<PropertyOperationResult>(
        m_client.set_help(::kua::property_grid_handle(grid.value()), name.c_str(), help.c_str()));
}

PropertyTextResult PropertiesClient::get_help(PropertyGridHandle grid, const std::string& name) const
{
    std::array<char, 512> buffer{};
    const auto status = m_client.get_help(::kua::property_grid_handle(grid.value()), name.c_str(),
                                          buffer.data(), static_cast<std::uint32_t>(buffer.size()));
    return PropertyTextResult{static_cast<PropertyOperationResult>(status),
                              status == ::kua::property_operation_result::applied ? std::string(buffer.data())
                                                                                  : std::string{}};
}

PropertyOperationResult PropertiesClient::set_attribute_string(PropertyGridHandle grid, const std::string& name,
                                                                 const std::string& attribute,
                                                                 const std::string& value) const noexcept
{
    return static_cast<PropertyOperationResult>(m_client.set_attribute_string(
        ::kua::property_grid_handle(grid.value()), name.c_str(), attribute.c_str(), value.c_str()));
}

PropertyTextResult PropertiesClient::get_attribute_string(PropertyGridHandle grid, const std::string& name,
                                                            const std::string& attribute) const
{
    std::array<char, 512> buffer{};
    const auto status = m_client.get_attribute_string(::kua::property_grid_handle(grid.value()), name.c_str(),
                                                       attribute.c_str(), buffer.data(),
                                                       static_cast<std::uint32_t>(buffer.size()));
    return PropertyTextResult{static_cast<PropertyOperationResult>(status),
                              status == ::kua::property_operation_result::applied ? std::string(buffer.data())
                                                                                  : std::string{}};
}

PropertyOperationResult PropertiesClient::set_attribute_bool(PropertyGridHandle grid, const std::string& name,
                                                               const std::string& attribute, bool value) const noexcept
{
    return static_cast<PropertyOperationResult>(m_client.set_attribute_bool(
        ::kua::property_grid_handle(grid.value()), name.c_str(), attribute.c_str(), value));
}

PropertyBoolResult PropertiesClient::get_attribute_bool(PropertyGridHandle grid, const std::string& name,
                                                          const std::string& attribute) const noexcept
{
    const auto result = m_client.get_attribute_bool(::kua::property_grid_handle(grid.value()), name.c_str(),
                                                    attribute.c_str());
    return PropertyBoolResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(false)};
}

PropertyOperationResult PropertiesClient::set_attribute_int(PropertyGridHandle grid, const std::string& name,
                                                              const std::string& attribute,
                                                              std::int64_t value) const noexcept
{
    return static_cast<PropertyOperationResult>(m_client.set_attribute_int(
        ::kua::property_grid_handle(grid.value()), name.c_str(), attribute.c_str(), value));
}

PropertyIntResult PropertiesClient::get_attribute_int(PropertyGridHandle grid, const std::string& name,
                                                        const std::string& attribute) const noexcept
{
    const auto result = m_client.get_attribute_int(::kua::property_grid_handle(grid.value()), name.c_str(),
                                                   attribute.c_str());
    return PropertyIntResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(0)};
}

PropertyOperationResult PropertiesClient::set_attribute_float(PropertyGridHandle grid, const std::string& name,
                                                                const std::string& attribute,
                                                                double value) const noexcept
{
    return static_cast<PropertyOperationResult>(m_client.set_attribute_float(
        ::kua::property_grid_handle(grid.value()), name.c_str(), attribute.c_str(), value));
}

PropertyFloatResult PropertiesClient::get_attribute_float(PropertyGridHandle grid, const std::string& name,
                                                            const std::string& attribute) const noexcept
{
    const auto result = m_client.get_attribute_float(::kua::property_grid_handle(grid.value()), name.c_str(),
                                                     attribute.c_str());
    return PropertyFloatResult{static_cast<PropertyOperationResult>(result.status), result.value.value_or(0.0)};
}

PropertyOperationResult PropertiesClient::clear_attribute(PropertyGridHandle grid, const std::string& name,
                                                            const std::string& attribute) const noexcept
{
    return static_cast<PropertyOperationResult>(m_client.clear_attribute(
        ::kua::property_grid_handle(grid.value()), name.c_str(), attribute.c_str()));
}

NotebookClient::NotebookClient(const KUA_HostApi* api) noexcept : m_client(api) {}

bool NotebookClient::available() const noexcept { return m_client.available(); }

WindowOperationResult NotebookClient::add_page(WindowHandle notebook, WindowHandle page, const std::string& label,
                                               bool select) const noexcept
{
    return static_cast<WindowOperationResult>(m_client.add_page(
        ::kua::window_handle(notebook.value()), ::kua::window_handle(page.value()), label.c_str(), select));
}

WindowOperationResult NotebookClient::insert_page(WindowHandle notebook, std::uint32_t index, WindowHandle page,
                                                  const std::string& label, bool select) const noexcept
{
    return static_cast<WindowOperationResult>(m_client.insert_page(
        ::kua::window_handle(notebook.value()), index, ::kua::window_handle(page.value()), label.c_str(), select));
}

WindowOperationResult NotebookClient::remove_page(WindowHandle notebook, std::uint32_t index) const noexcept
{
    return static_cast<WindowOperationResult>(m_client.remove_page(::kua::window_handle(notebook.value()), index));
}

WindowOperationResult NotebookClient::delete_page(WindowHandle notebook, std::uint32_t index) const noexcept
{
    return static_cast<WindowOperationResult>(m_client.delete_page(::kua::window_handle(notebook.value()), index));
}

NotebookCountResult NotebookClient::page_count(WindowHandle notebook) const noexcept
{
    const auto count = m_client.page_count(::kua::window_handle(notebook.value()));
    return NotebookCountResult{count.has_value(), count.value_or(0)};
}

WindowOperationResult NotebookClient::set_selection(WindowHandle notebook, std::int32_t index) const noexcept
{
    const auto result = m_client.set_selection(::kua::window_handle(notebook.value()), index);
    return result == ::kua::window_operation_result::applied ? WindowOperationResult::Applied
                                                             : WindowOperationResult::Error;
}

std::int32_t NotebookClient::selection(WindowHandle notebook) const noexcept
{
    return m_client.selection(::kua::window_handle(notebook.value()));
}

NotebookPageResult NotebookClient::page(WindowHandle notebook, std::uint32_t index) const noexcept
{
    const auto page = m_client.page(::kua::window_handle(notebook.value()), index);
    if (!page)
        return NotebookPageResult{false, WindowHandle{}};
    return NotebookPageResult{true, WindowHandle(page->value())};
}

NotebookTextResult NotebookClient::page_text(WindowHandle notebook, std::uint32_t index) const
{
    const auto text = m_client.page_text(::kua::window_handle(notebook.value()), index);
    return NotebookTextResult{text.has_value(), text.value_or(std::string{})};
}

WindowOperationResult NotebookClient::set_page_text(WindowHandle notebook, std::uint32_t index,
                                                    const std::string& text) const noexcept
{
    return static_cast<WindowOperationResult>(
        m_client.set_page_text(::kua::window_handle(notebook.value()), index, text.c_str()));
}

MenuClient::MenuClient(const KUA_HostApi* api) noexcept : m_api(api) {}

bool MenuClient::available() const noexcept { return ::kua::menu_client(m_api).available(); }

MenuBarResult MenuClient::menu_bar_for(WindowHandle frame) const noexcept
{
    if (!m_api || !frame.is_nonzero())
        return MenuBarResult{false, MenuBarHandle{}};

    const auto menu_bar = ::kua::menu_client(m_api).get_menu_bar(::kua::editor_frame_handle(frame.value()));
    if (!menu_bar)
        return MenuBarResult{false, MenuBarHandle{}};

    return MenuBarResult{true, MenuBarHandle(menu_bar->value())};
}

MenuCountResult MenuClient::menu_bar_count(MenuBarHandle menu_bar) const noexcept
{
    if (!m_api || !menu_bar.is_nonzero())
        return MenuCountResult{false, 0};

    const auto count = ::kua::menu_client(m_api).menu_bar_count(::kua::menu_bar_handle(menu_bar.value()));
    if (!count)
        return MenuCountResult{false, 0};

    return MenuCountResult{true, *count};
}

MenuResult MenuClient::menu_at(MenuBarHandle menu_bar, std::uint32_t index) const noexcept
{
    if (!m_api || !menu_bar.is_nonzero())
        return MenuResult{false, MenuHandle{}};

    const auto menu = ::kua::menu_client(m_api).menu_bar_menu_at(::kua::menu_bar_handle(menu_bar.value()), index);
    if (!menu)
        return MenuResult{false, MenuHandle{}};

    return MenuResult{true, MenuHandle(menu->value())};
}

MenuTextResult MenuClient::menu_bar_title(MenuBarHandle menu_bar, std::uint32_t index) const
{
    if (!m_api || !menu_bar.is_nonzero())
        return MenuTextResult{false, {}};

    std::array<char, 512> buffer{};
    const auto status = ::kua::menu_client(m_api).copy_menu_bar_title(
        ::kua::menu_bar_handle(menu_bar.value()), index, buffer.data(), static_cast<std::uint32_t>(buffer.size()));
    if (status != ::kua::menu_operation_result::applied)
        return MenuTextResult{false, {}};

    const auto end = std::find(buffer.begin(), buffer.end(), '\0');
    return MenuTextResult{true, std::string(buffer.begin(), end)};
}

MenuCountResult MenuClient::item_count(MenuHandle menu) const noexcept
{
    if (!m_api || !menu.is_nonzero())
        return MenuCountResult{false, 0};

    const auto count = ::kua::menu_client(m_api).item_count(::kua::menu_handle(menu.value()));
    if (!count)
        return MenuCountResult{false, 0};

    return MenuCountResult{true, *count};
}

MenuTextResult MenuClient::item_label(MenuHandle menu, std::int32_t command_id) const
{
    if (!m_api || !menu.is_nonzero())
        return MenuTextResult{false, {}};

    std::array<char, 512> buffer{};
    const auto status = ::kua::menu_client(m_api).get_item_label(
        ::kua::menu_handle(menu.value()), command_id, buffer.data(), static_cast<std::uint32_t>(buffer.size()));
    if (status != ::kua::menu_operation_result::applied)
        return MenuTextResult{false, {}};

    const auto end = std::find(buffer.begin(), buffer.end(), '\0');
    return MenuTextResult{true, std::string(buffer.begin(), end)};
}

MenuBoolResult MenuClient::item_enabled(MenuHandle menu, std::int32_t command_id) const noexcept
{
    if (!m_api || !menu.is_nonzero())
        return MenuBoolResult{false, false};

    const auto value = ::kua::menu_client(m_api).item_enabled(::kua::menu_handle(menu.value()), command_id);
    if (!value)
        return MenuBoolResult{false, false};

    return MenuBoolResult{true, *value};
}

MenuBoolResult MenuClient::item_checked(MenuHandle menu, std::int32_t command_id) const noexcept
{
    if (!m_api || !menu.is_nonzero())
        return MenuBoolResult{false, false};

    const auto value = ::kua::menu_client(m_api).item_checked(::kua::menu_handle(menu.value()), command_id);
    if (!value)
        return MenuBoolResult{false, false};

    return MenuBoolResult{true, *value};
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

EditorClient Host::editor() const noexcept { return EditorClient(m_api ? m_api->editor : nullptr); }
WindowClient Host::window() const noexcept { return WindowClient(m_api); }
SizerClient Host::sizers() const noexcept { return SizerClient(m_api); }
AuiClient Host::aui() const noexcept { return AuiClient(m_api); }
MenuClient Host::menus() const noexcept { return MenuClient(m_api); }
NotebookClient Host::notebooks() const noexcept { return NotebookClient(m_api); }
PropertiesClient Host::properties() const noexcept { return PropertiesClient(m_api); }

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

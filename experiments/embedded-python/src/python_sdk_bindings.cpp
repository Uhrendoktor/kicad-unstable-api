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

WindowClient::WindowClient(const KUA_WindowsApi* api) noexcept : m_api(api) {}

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
WindowClient Host::window() const noexcept { return WindowClient(m_api ? m_api->windows : nullptr); }
AuiClient Host::aui() const noexcept { return AuiClient(m_api); }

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

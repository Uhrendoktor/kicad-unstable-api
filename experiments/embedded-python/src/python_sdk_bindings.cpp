#include "kua_python_sdk.hpp"

#include <pybind11/embed.h>
#include <pybind11/stl.h>

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace py = pybind11;

namespace kua::python_sdk
{

KUA_EditorKind editor_context::kind() const noexcept
{
    switch (m_editor_kind) {
    case KUA_EDITOR_SCHEMATIC:
        return KUA_EDITOR_SCHEMATIC;
    case KUA_EDITOR_PCB:
        return KUA_EDITOR_PCB;
    case KUA_EDITOR_SYMBOL_EDITOR:
        return KUA_EDITOR_SYMBOL_EDITOR;
    default:
        return KUA_EDITOR_UNKNOWN;
    }
}

void core_client::log(std::int32_t level, const std::string& message) const
{
    if (!m_api || !m_api->log)
        throw std::runtime_error("KUA core logging capability is unavailable.");

    m_api->log(level, message.c_str());
}

std::int32_t editor_client::document_is_modified(window_handle editor_frame) const
{
    if (!m_api || !m_api->ui_document_is_modified)
        throw std::runtime_error("KUA editor modified-state capability is unavailable.");

    // Keep the host's exact tri-state return: 1=modified, 0=clean, -1=invalid
    // handle or thread/lifecycle failure. Do not silently coerce to bool.
    return m_api->ui_document_is_modified(editor_frame.value());
}

std::pair<std::int32_t, std::string> editor_client::document_path(window_handle editor_frame) const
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

std::string host::host_build_tag() const
{
    return m_api && m_api->host_build_tag ? std::string(m_api->host_build_tag) : std::string{};
}

KUA_EditorKind host::editor_kind() const noexcept
{
    if (!m_api)
        return KUA_EDITOR_UNKNOWN;

    switch (m_api->editor_kind) {
    case KUA_EDITOR_SCHEMATIC:
        return KUA_EDITOR_SCHEMATIC;
    case KUA_EDITOR_PCB:
        return KUA_EDITOR_PCB;
    case KUA_EDITOR_SYMBOL_EDITOR:
        return KUA_EDITOR_SYMBOL_EDITOR;
    default:
        return KUA_EDITOR_UNKNOWN;
    }
}

} // namespace kua::python_sdk

PYBIND11_EMBEDDED_MODULE(kua, module, py::multiple_interpreters::per_interpreter_gil())
{
    // Version the Python binding surface independently from the host C ABI.
    // Additive changes keep API_VERSION; breaking Python surface changes bump it.
    module.attr("API_VERSION") = 1;
    module.attr("HOST_ABI_VERSION") = KUA_EXTENSION_ABI_V1;

    using kua::python_sdk::core_client;
    using kua::python_sdk::editor_client;
    using kua::python_sdk::editor_context;
    using kua::python_sdk::host;
    using kua::python_sdk::window_handle;

    py::enum_<KUA_EditorKind>(module, "EditorKind")
        .value("UNKNOWN", KUA_EDITOR_UNKNOWN)
        .value("SCHEMATIC", KUA_EDITOR_SCHEMATIC)
        .value("PCB", KUA_EDITOR_PCB)
        .value("SYMBOL_EDITOR", KUA_EDITOR_SYMBOL_EDITOR)
        .export_values();

    py::class_<window_handle>(module, "WindowHandle")
        .def_property_readonly("value", &window_handle::value,
                               "Opaque editor-scoped KUA token; never a native pointer.")
        .def_property_readonly("is_nonzero", &window_handle::is_nonzero)
        .def("__bool__", &window_handle::is_nonzero)
        .def("__repr__",
             [](const window_handle& value) { return "WindowHandle(" + std::to_string(value.value()) + ")"; });

    py::class_<editor_context>(module, "EditorContext")
        .def_property_readonly("kind", &editor_context::kind)
        .def_property_readonly("raw_kind", &editor_context::raw_kind)
        .def_property_readonly("window", &editor_context::window);

    py::class_<core_client>(module, "CoreClient")
        .def("log", &core_client::log, py::arg("level"), py::arg("message"),
             "Write a UTF-8 message to the host diagnostic log.");

    py::class_<editor_client>(module, "EditorClient")
        .def("document_is_modified", &editor_client::document_is_modified, py::arg("editor_frame"),
             "Return the exact KUA tri-state result: 1=modified, 0=clean, -1=invalid/thread failure.")
        .def("document_path", &editor_client::document_path, py::arg("editor_frame"),
             "Return (required_utf8_bytes, copied_path); errors retain the C ABI -1 result.");

    py::class_<host, std::shared_ptr<host>>(module, "Host")
        .def_property_readonly("abi_version", &host::abi_version)
        .def_property_readonly("host_build_tag", &host::host_build_tag)
        .def_property_readonly("editor_kind", &host::editor_kind)
        .def_property_readonly("raw_editor_kind", &host::raw_editor_kind)
        .def_property_readonly("core", &host::core)
        .def_property_readonly("editor", &host::editor);

    // These globals belong to this particular subinterpreter. The native
    // runtime injects/clears their values for each plugin and editor lifecycle.
    module.attr("host") = py::none();
    module.attr("current_editor") = py::none();
}

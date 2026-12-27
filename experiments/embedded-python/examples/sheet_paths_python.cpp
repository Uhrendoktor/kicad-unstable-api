#include <pybind11/pybind11.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace py = pybind11;

/**
 * @file sheet_paths_python.cpp
 * @brief Python entry point for the existing KUA schematic-sheet-paths example.
 *
 * The C implementation in sheet_paths.c exports KUA_GetExtension. This file
 * adds a CPython PyInit entry point to the same shared library so KUA loads the
 * binary natively and the matching plugin interpreter imports it.
 */

PYBIND11_MODULE(kua_schematic_sheet_paths, module, py::multiple_interpreters::per_interpreter_gil())
{
    auto counter = std::make_shared<std::int64_t>(0);

    module.def("plugin_id", []() { return "org.kicad-unstable-api.schematic-sheet-paths"; });
    module.def("native_api_family", []() { return "schematic sheet-instance paths"; });
    module.def("native_operation", [](std::int64_t value, std::int64_t factor) { return value * factor; });
    module.def("format_value",
               [](const std::string& prefix, std::int64_t value) { return prefix + ":" + std::to_string(value); });
    module.def("set_counter", [counter](std::int64_t value) { *counter = value; });
    // These functions are deliberately implemented in the pure-Python fixture:
    // it imports the common built-in 'kua' module in this plugin interpreter.

    module.def("sdk_selection_count", []() { return py::module_::import("sdk_smoke").attr("selection_count")(); });
    module.def("sdk_selection_item_at",
               [](std::uint32_t index) { return py::module_::import("sdk_smoke").attr("selection_item_at")(index); });
    module.def("sdk_document_path", []() { return py::module_::import("sdk_smoke").attr("document_path")(); });
    module.def("sdk_document_is_modified",
               []() { return py::module_::import("sdk_smoke").attr("document_is_modified")(); });
    module.def("sdk_editor_context", []() { return py::module_::import("sdk_smoke").attr("editor_context")(); });
    module.def("sdk_api_versions", []() { return py::module_::import("sdk_smoke").attr("api_versions")(); });
    module.def("sdk_host_metadata", []() { return py::module_::import("sdk_smoke").attr("host_metadata")(); });
    module.def("sdk_documentation", []() { return py::module_::import("sdk_smoke").attr("sdk_documentation")(); });
    module.def("sdk_generated_surface_parity", [](const std::string& stub_path) {
        return py::module_::import("sdk_smoke").attr("generated_surface_parity")(stub_path);
    });
    module.def("sdk_window_operations",
               []() { return py::module_::import("sdk_smoke").attr("sdk_window_operations")(); });
    module.def("sdk_sizer_operations",
               []() { return py::module_::import("sdk_smoke").attr("sdk_sizer_operations")(); });
    module.def("sdk_notebook_operations",
               []() { return py::module_::import("sdk_smoke").attr("sdk_notebook_operations")(); });
    module.def("sdk_window_children", []() { return py::module_::import("sdk_smoke").attr("sdk_window_children")(); });
    module.def("sdk_aui_operations", []() { return py::module_::import("sdk_smoke").attr("sdk_aui_operations")(); });
    module.def("sdk_aui_thread_guard",
               []() { return py::module_::import("sdk_smoke").attr("sdk_aui_thread_guard")(); });
    module.def("sdk_menu_operations", []() { return py::module_::import("sdk_smoke").attr("sdk_menu_operations")(); });
    module.def("sdk_menu_thread_guard",
               []() { return py::module_::import("sdk_smoke").attr("sdk_menu_thread_guard")(); });
    module.def("sdk_property_operations",
               []() { return py::module_::import("sdk_smoke").attr("sdk_property_operations")(); });
    module.def("sdk_property_thread_guard",
               []() { return py::module_::import("sdk_smoke").attr("sdk_property_thread_guard")(); });
    module.def("sdk_log", [](std::int32_t level, const std::string& message) {
        py::module_::import("sdk_smoke").attr("log")(level, message);
    });
    module.def("sdk_increment", []() { return py::module_::import("sdk_smoke").attr("increment")(); });
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error",
               []() -> std::int64_t { throw std::runtime_error("expected schematic-sheet-paths example exception"); });
    module.def("shutdown", [counter]() { *counter = -1; });
}

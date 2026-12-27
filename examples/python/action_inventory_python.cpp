#include <kicad_unstable_api/native_editor.hpp>
#include <pybind11/pybind11.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

namespace py = pybind11;

/**
 * @file action_inventory_python.cpp
 * @brief Python entry point for the existing KUA native action-inventory example.
 *
 * The C implementation in action_inventory.c exports KUA_GetExtension. This
 * file supplies plugin-specific functions. The build helper generates the
 * CPython entry point and derives the plugin identity from the manifest.
 */

void kua_bind_plugin(py::module_& module)
{
    module.def("make_handler", [](const py::function& function) {
        auto emit = kua::embedded_python::native_editor::callback(function);
        return py::cpp_function([emit](int value) { return emit(value); });
    });
    auto counter = std::make_shared<std::int64_t>(0);

    module.def("native_api_family", []() { return "native action descriptors"; });
    module.def("native_operation", [](std::int64_t value, std::int64_t offset) { return value + offset; });
    module.def("format_value",
               [](const std::string& prefix, std::int64_t value) { return prefix + ":" + std::to_string(value); });
    module.def("set_counter", [counter](std::int64_t value) { *counter = value; });
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error",
               []() -> std::int64_t { throw std::runtime_error("expected action-inventory example exception"); });
    module.def("shutdown", [counter]() { *counter = -1; });
}

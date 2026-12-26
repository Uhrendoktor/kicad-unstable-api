#include <pybind11/pybind11.h>

#include <cstdint>
#include <memory>
#include <stdexcept>

namespace py = pybind11;

/**
 * @file action_inventory_python.cpp
 * @brief Python entry point for the existing KUA native action-inventory example.
 *
 * The C implementation in action_inventory.c exports KUA_GetExtension. This
 * file adds a CPython PyInit entry point to the same shared library so KUA
 * loads the binary natively and the matching plugin interpreter imports it.
 */

PYBIND11_MODULE(kua_py_action_inventory, module, py::multiple_interpreters::per_interpreter_gil())
{
    auto counter = std::make_shared<std::int64_t>(0);

    module.def("plugin_id", []() { return "org.kicad-unstable-api.action-inventory"; });
    module.def("native_api_family", []() { return "native action descriptors"; });
    module.def("native_operation", [](std::int64_t value) { return value + 17; });
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error", []() -> std::int64_t {
        throw std::runtime_error("expected action-inventory example exception");
    });
    module.def("shutdown", [counter]() { *counter = -1; });
}

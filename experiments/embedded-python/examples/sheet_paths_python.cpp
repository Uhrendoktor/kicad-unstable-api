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
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error",
               []() -> std::int64_t { throw std::runtime_error("expected schematic-sheet-paths example exception"); });
    module.def("shutdown", [counter]() { *counter = -1; });
}

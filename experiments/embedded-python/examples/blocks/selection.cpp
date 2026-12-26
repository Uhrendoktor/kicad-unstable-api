/**
 * @file selection.cpp
 * @brief A plugin-owned C++ operation called from Python on the GUI thread.
 *
 * The build helper supplies both module entry points, the identity and the
 * isolated Python archive. Replace the log sink here with a plugin-owned
 * panel built against matching wxWidgets. Python sees only copied values.
 * @code
 * kua_add_python_extension(kua_block_selection ENTRY blocks.py BINDINGS selection.cpp)
 * @endcode
 */
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

void kua_bind_plugin(pybind11::module_& module)
{
    module.def(
        "show_selection", [](const std::string& root, const std::string& sheet, const std::vector<std::string>& ids) {
            const auto text = root.empty()
                                  ? "Block selection reset"
                                  : "Block selection ready " + root + sheet + " symbols " + std::to_string(ids.size());
            pybind11::module_::import("kua").attr("host").attr("core")().attr("log")(1, text);
        });
}

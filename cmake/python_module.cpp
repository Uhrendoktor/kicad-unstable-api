/**
 * @file python_module.cpp
 * @brief Shared entry point compiled into each mixed C++ and Python extension.
 *
 * @code
 * include(path/to/cmake/KuaPythonExtensions.cmake)
 * kua_add_python_extension(blocks ENTRY blocks_plugin BINDINGS bindings.cpp PACKAGES kicad_blocks)
 * @endcode
 * ENTRY accepts a .py file or a package directory. The optional BINDINGS
 * source defines void kua_bind_plugin(pybind11::module_&) for plugin-owned
 * functions. Keep GUI state in C++, and interpreter data on the module.
 * SOURCES supplies an existing KUA native extension when needed.
 * For locked pure Python dependencies, add PYPROJECT pyproject.toml and
 * optional EXTRAS names. A sibling uv.lock and uv 0.13.15 are required.
 * Set UV_OFFLINE=1 for cached wheels. Native wheels need separate lifecycle
 * validation and cannot be loaded from the generated archive.
 * Reuse the same KUA_PYTHON_HOST_LIBRARY build across installed plugins.
 * @see experiments/embedded-python/examples/blocks/selection.cpp
 */
#include <kicad_unstable_api/plugin_metadata.h>
#include <pybind11/pybind11.h>

#ifdef KUA_PLUGIN_BINDINGS
void kua_bind_plugin(pybind11::module_& module);
#endif

#ifdef KUA_DEFAULT_NATIVE_ENTRY
KUA_DEFINE_PLUGIN(nullptr, nullptr, nullptr)
#endif

PYBIND11_MODULE(KUA_PYTHON_MODULE, module, pybind11::multiple_interpreters::per_interpreter_gil())
{
    module.def("plugin_id", [] { return KUA_PLUGIN_EXTENSION_ID; });
    module.attr("_kua_entry") = KUA_PYTHON_ENTRY;
#ifdef KUA_PLUGIN_BINDINGS
    kua_bind_plugin(module);
#endif
}

// The marker also permits the host to reject mismatched CPython builds before
// loading this extension through ExtensionFileLoader.
extern "C" KUA_EXTENSION_EXPORT std::uint32_t KUA_PythonABI() { return PY_VERSION_HEX & 0xFFFF0000u; }

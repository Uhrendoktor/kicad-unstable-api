/**
 * @file python_host.cpp
 * @brief Lazy process-wide host for extensions built with kua_add_python_extension.
 *
 * Install kua_python_host alongside the mixed extensions. Keep the base
 * interpreter compatible with this host available next to its shared library.
 * A virtual environment provides build tools. Its site-packages are excluded.
 * Use the matching CPython runtime for both host and extensions. The KUA loader
 * initializes native code first. The Python entry module may define
 * initialize(native), on_editor_created(), on_selection_changed(),
 * on_editor_reset() and shutdown(). Access kua.current_editor in GUI hooks.
 * Plugins defining on_selection_changed() or on_canvas_input() stay on
 * their drawing frame when Eeschema opens a window-only Symbol Editor.
 * Reset revokes callbacks and clears the active context. Python shutdown runs
 * before native shutdown. Pure Python packages come from the private archive.
 * Its __kua__/plugin.json metadata is checked against the host's Python SDK API
 * version and compiled ENTRY before initialize() is invoked. Archive format 2
 * records every base PEP 508 marker value exposed by pinned uv 0.13.15, plus
 * CPython's cache tag and pointer width. Every marker value is compared before
 * Python entry import for formats 2 and 3. Format 4 allows different kernel
 * release and build strings for portable workers with no such markers.
 * Native wheels are not included; native dependencies
 * share process-global state.
 */
#include "plugin_runtime.hpp"
#include "module_loader.h"
#include "python_bridge.hpp"

#include <Python.h>

namespace
{
using kua::embedded_python::plugin_runtime;
using kua::proxy_internal::PythonExtension;

// The two KIFACEs may load the same plugin. Each owner needs its own host
// table and must never receive the other editor's opaque handles.
std::unique_ptr<plugin_runtime> runtime;

// Use the runtime actually loaded by the OS. A CI runner's installation
// path is not a reliable Python home on another desktop.
std::filesystem::path python_home()
{
    const auto library =
        kua::proxy_internal::current_module_path(reinterpret_cast<kua::proxy_internal::ModuleAnchor>(&Py_GetVersion));
#if !defined(_WIN32)
    const auto version = "python" + std::to_string(PY_MAJOR_VERSION) + "." + std::to_string(PY_MINOR_VERSION);
#endif
    auto directory = library.parent_path();
    for (int level = 0; level < 3 && !directory.empty(); ++level) {
#if defined(_WIN32)
        const auto standard_library = directory / "Lib";
#else
        const auto standard_library = directory / "lib" / version;
#endif
        if (std::filesystem::is_regular_file(standard_library / "encodings" / "__init__.py"))
            return directory;
        directory = directory.parent_path();
    }
    return std::filesystem::u8path(KUA_PYTHON_HOME);
}

struct Instance
{
    const KUA_HostApi* host;
    std::string key;

    void report(const char* message) const noexcept
    {
        if (host->core && host->core->log)
            host->core->log(3, message);
    }
};

void editor(void* data, const KUA_EditorContext* context) noexcept
{
    const auto& plugin = *static_cast<Instance*>(data);
    try {
        runtime->set_editor_context(plugin.key, context ? *context : KUA_EditorContext{});
    } catch (const std::exception& error) {
        plugin.report(error.what());
    }
}

void stop(void* data) noexcept
{
    std::unique_ptr<Instance> plugin(static_cast<Instance*>(data));
    try {
        runtime->unload_plugin(plugin->key);
    } catch (const std::exception& error) {
        plugin->report(error.what());
    }
    if (!runtime->plugin_count())
        runtime.reset();
}
} // namespace

extern "C" KUA_EXTENSION_EXPORT int KUA_AttachPythonV1(const KUA_HostApi* host, const char* id, const char* path,
                                                       std::uint32_t python_abi, PythonExtension* result)
{
    if (!host || !id || !path || !result || python_abi != (PY_VERSION_HEX & 0xFFFF0000u))
        return 0;
    try {
        const auto file = std::filesystem::u8path(path);
        auto plugin = std::make_unique<Instance>();
        plugin->host = host;
        plugin->key = std::to_string(host->editor_kind) + "/" + id;
        if (!runtime)
            runtime = std::make_unique<plugin_runtime>(python_home());
        runtime->load_plugin(id, file.stem().string(), file, host, plugin->key);
        *result = {plugin.release(), editor, stop};
        return 1;
    } catch (const std::exception& error) {
        if (host->core && host->core->log)
            host->core->log(3, error.what());
        if (runtime && !runtime->plugin_count())
            runtime.reset();
        return 0;
    }
}

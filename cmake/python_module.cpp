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
 * WX provides native.is_dark() for the current wxWidgets appearance.
 * Add WORKER ipc.py to package a one-shot Python script in the same archive.
 * From a GUI callback, native.launch_worker(["action", path]) runs it
 * asynchronously. An installed worker uses the interpreter from the loaded
 * Python home. Development builds use the build interpreter. The optional
 * python= argument selects a specific interpreter.
 * The worker receives KUA_APPEARANCE (light or dark) and its own sys.argv.
 * It has no borrowed editor pointers and can safely call the editor over IPC.
 * WORKER_REQUIREMENTS requirements.txt bundles binary wheels for the IPC
 * installer. These are private to the worker and never enter the embedded
 * interpreter. Without an installed runtime the worker uses its normal paths.
 * For the plugin's own dependencies, pass PLUGIN_PROJECT pyproject.toml and
 * optional PLUGIN_EXTRAS names. A sibling uv.lock is required, and [tool.kua]
 * must declare api-version = 1 and python-entry matching ENTRY. The canonical
 * kua-plugin.toml must independently declare the same [tool.kicad-unstable-api]
 * python-entry; CMake validates it while generating the native identity header.
 * The archive embeds __kua__/plugin.json; the host checks its SDK API version,
 * manifest-bound entry and CMake entry before invoking initialize(). PYPROJECT and EXTRAS remain available
 * for adding a separate dependency project to the same archive.
 * uv 0.13.15 is pinned. Set UV_OFFLINE=1 for cached wheels. Only universal
 * pure-Python wheels are accepted; native/platform wheels are rejected.
 * Reuse the same KUA_PYTHON_HOST_LIBRARY build across installed plugins.
 * @see examples/python/blocks/selection.cpp
 */
#include <kicad_unstable_api/plugin_metadata.h>
#include <pybind11/pybind11.h>

#ifdef KUA_PLUGIN_WX
#include <kicad_unstable_api/kua.hpp>
#endif

#ifdef KUA_WORKER_PYTHON
#include <pybind11/stl.h>
#include <wx/utils.h>
#include <filesystem>

namespace
{
// Keep every argument in owned storage through wxExecute, including empty
// arguments. Passing the vector directly avoids any platform shell quoting.
long launch_worker(const std::vector<std::string>& args, const std::string& python)
{
    namespace py = pybind11;
    auto module = py::module_::import(PYBIND11_TOSTRING(KUA_PYTHON_MODULE));
    auto archive = std::filesystem::u8path(module.attr("__file__").cast<std::string>());
    archive.replace_extension(".python.zip");
    if (!std::filesystem::is_regular_file(archive))
        throw std::runtime_error("Missing KUA worker archive");

    auto executable = std::filesystem::u8path(python);
    const auto worker = archive.parent_path().parent_path() / (std::string(KUA_PLUGIN_EXTENSION_ID) + ".worker");
    if (python == KUA_WORKER_PYTHON && std::filesystem::is_regular_file(worker / "kua-worker.json")) {
        const auto home = std::filesystem::u8path(py::module_::import("sys").attr("base_prefix").cast<std::string>());
#if defined(_WIN32)
        executable = home / "python.exe";
#else
        executable =
            home / "bin" / ("python" + std::to_string(PY_MAJOR_VERSION) + "." + std::to_string(PY_MINOR_VERSION));
#endif
        if (!std::filesystem::is_regular_file(executable))
            throw std::runtime_error("Missing Python interpreter for the installed KUA worker");
    }
    std::vector<std::wstring> values{wxString::FromUTF8(executable.u8string()).ToStdWstring(), L"-E",
                                     wxString::FromUTF8(archive.u8string()).ToStdWstring()};
    for (const auto& value : args)
        values.push_back(wxString::FromUTF8(value).ToStdWstring());
    std::vector<const wchar_t*> argv;
    for (const auto& value : values)
        argv.push_back(value.c_str());
    argv.push_back(nullptr);

    wxExecuteEnv env;
    if (!wxGetEnvMap(&env.env))
        throw std::runtime_error("Cannot read the editor environment");
    env.env["KUA_APPEARANCE"] = kua::is_dark() ? "dark" : "light";
    const auto pid = wxExecute(argv.data(), wxEXEC_ASYNC, nullptr, &env);
    if (!pid)
        throw std::runtime_error("Cannot launch the KUA Python worker");
    return pid;
}
} // namespace
#endif

#ifdef KUA_PLUGIN_BINDINGS
void kua_bind_plugin(pybind11::module_& module);
#endif

#ifdef KUA_DEFAULT_NATIVE_ENTRY
KUA_DEFINE_PLUGIN(nullptr, nullptr, nullptr)
#endif

PYBIND11_MODULE(KUA_PYTHON_MODULE, module, pybind11::multiple_interpreters::per_interpreter_gil())
{
    module.def("plugin_id", [] { return KUA_PLUGIN_EXTENSION_ID; });
    module.attr("_kua_distribution_name") = KUA_PLUGIN_DISTRIBUTION_NAME;
    module.attr("_kua_distribution_version") = KUA_PLUGIN_DISTRIBUTION_VERSION;
    module.attr("_kua_manifest_entry") = KUA_PLUGIN_PYTHON_ENTRY;
    module.attr("_kua_entry") = KUA_PYTHON_ENTRY;
#ifdef KUA_PLUGIN_WX
    module.def("is_dark", &kua::is_dark, "Return the current native control appearance on the GUI thread.");
#endif
#ifdef KUA_WORKER_PYTHON
    module.def("launch_worker", &launch_worker, pybind11::arg("args"), pybind11::arg("python") = KUA_WORKER_PYTHON,
               "Start this extension's packaged worker asynchronously and return its process ID.");
#endif
#ifdef KUA_PLUGIN_BINDINGS
    kua_bind_plugin(module);
#endif
}

// The marker also permits the host to reject mismatched CPython builds before
// loading this extension through ExtensionFileLoader.
extern "C" KUA_EXTENSION_EXPORT std::uint32_t KUA_PythonABI() { return PY_VERSION_HEX & 0xFFFF0000u; }

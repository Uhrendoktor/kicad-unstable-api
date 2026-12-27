#pragma once

/**
 * @file native_editor.hpp
 * @brief Give a plugin-owned C++ binding access to its own editor's C++ clients.
 *
 * Use inside kua_bind_plugin callbacks on the GUI thread. Resolve the current
 * context per call. Do not retain native objects, cast integers to pointers or
 * keep a process-global "last host" across editor kinds.
 */
#include <kicad_unstable_api/python_sdk.hpp>
#include <kicad_unstable_api/editor_client.hpp>
#include <pybind11/pybind11.h>
#include <pybind11/subinterpreter.h>

namespace kua::embedded_python
{
/** @brief Native-only view of the active interpreter's borrowed host and editor frame. */
struct native_editor
{
    const KUA_HostApi* host;   ///< Use to construct other KUA clients in native bindings.
    editor_frame_handle frame; ///< Borrowed frame for the synchronous GUI call.

    /** @brief Resolve the caller's active context, rejecting absent, expired and off-thread access. */
    static native_editor current()
    {
        const auto& editor = context();
        return {editor.host(), editor_frame_handle(editor.m_window)};
    }

    /** @brief Return the editor client for the current callback. */
    editor_client editor() const { return editor_client(host, frame); }

    /**
     * @brief Bind a Python module function to a native GUI event in this editor.
     *
     * Call during on_editor_created. Pass ordinary C++ values to the returned
     * callable. It enters the owning interpreter before converting arguments,
     * logs Python exceptions and returns false after reset or on another thread.
     * No Python references are retained by a delayed native handler.
     */
    static auto callback(const pybind11::function& function)
    {
        namespace py = pybind11;
        const auto& editor = context();
        const auto* host = editor.host();
        auto module = function.attr("__module__").cast<std::string>();
        auto name = function.attr("__name__").cast<std::string>();
        if (!py::getattr(py::module_::import(module.c_str()), name.c_str(), py::none()).is(function))
            throw std::invalid_argument("Expected a module-level Python function");

        return [host, owner = editor.m_owner, lifetime = editor.m_lifetime, module, name,
                interpreter =
                    std::make_shared<py::subinterpreter>(py::subinterpreter::current())](const auto&... args) noexcept {
            if (owner != std::this_thread::get_id() || lifetime.expired())
                return false;
            try {
                py::subinterpreter_scoped_activate active(*interpreter);
                try {
                    py::module_::import(module.c_str()).attr(name.c_str())(args...);
                    return true;
                } catch (const std::exception& error) {
                    if (host->core && host->core->log)
                        host->core->log(3, error.what());
                }
            } catch (...) {
                // Never unwind through the native event loop.
            }
            return false;
        };
    }

  private:
    static const python_sdk::EditorContext& context()
    {
        auto object = pybind11::module_::import("kua").attr("current_editor");
        if (object.is_none())
            throw std::runtime_error("No active KUA editor");
        return object.cast<const python_sdk::EditorContext&>();
    }
};
} // namespace kua::embedded_python

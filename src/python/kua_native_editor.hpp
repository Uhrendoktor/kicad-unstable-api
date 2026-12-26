#pragma once

/**
 * @file kua_native_editor.hpp
 * @brief Give a plugin-owned C++ binding access to its own editor's C++ clients.
 *
 * Use inside kua_bind_plugin callbacks on the GUI thread. Resolve the current
 * context per call. Do not retain native objects, cast integers to pointers or
 * keep a process-global "last host" across editor kinds.
 */
#include <kicad_unstable_api/python_sdk.hpp>
#include <kicad_unstable_api/editor_client.hpp>
#include <pybind11/pybind11.h>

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
        auto object = pybind11::module_::import("kua").attr("current_editor");
        if (object.is_none())
            throw std::runtime_error("No active KUA editor");
        const auto& editor = object.cast<const python_sdk::EditorContext&>();
        return {editor.host(), editor_frame_handle(editor.m_window)};
    }

    /** @brief Return the editor client for the current callback. */
    editor_client editor() const { return editor_client(host, frame); }
};
} // namespace kua::embedded_python

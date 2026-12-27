/**
 * @file selection.cpp
 * @brief A native selection pane driven by Python business logic.
 *
 * @code
 * include(path/to/cmake/KuaPythonExtensions.cmake)
 * kua_add_python_extension(kua_block_selection ENTRY blocks/blocks.py
 *     BINDINGS blocks/selection.cpp PLUGIN_PROJECT blocks/pyproject.toml)
 * @endcode
 *
 * The plugin's PEP 621 project declares its dependencies and the adjacent
 * uv.lock pins their resolved versions. [tool.kua] declares the SDK API version
 * and entry module. KUA packages universal pure-Python wheels in this plugin's
 * private archive and checks the embedded metadata before Python activation.
 * The build helper supplies both module entry points and the native manifest.
 * Run the package installer on the staged
 * plugins/kua_block_selection/kua-plugin.toml. The native binding owns the
 * pane, receives copied values and uses the caller's interpreter-local host.
 * See blocks.py for the corresponding Python hooks.
 */
#include <kicad_unstable_api/native_editor.hpp>
#include <kicad_unstable_api/aui_client.hpp>
#include <kicad_unstable_api/window_client.hpp>
#include <pybind11/stl.h>

namespace
{
struct selection_pane
{
    const KUA_HostApi* host{};
    kua::aui_manager_handle manager{};
    kua::window_handle label{};

    void close()
    {
        if (!label)
            return;
        kua::aui_client layout(host);
        auto detached = layout.detach_pane(manager, label);
        if (detached == kua::aui_operation_result::applied) {
            (void)layout.update(manager);
            (void)kua::window_client(host).destroy(label);
        }
        label = {};
    }

    void update(const std::string& root, const std::string& sheet, const std::vector<std::string>& ids)
    {
        const auto editor = kua::embedded_python::native_editor::current();
        host = editor.host;
        const auto count = std::to_string(ids.size());
        const auto message = "Block selection ready " + root + sheet + " symbols " + count;
        if (host->core->log)
            host->core->log(1, message.c_str());

        const kua::window_client windows(host);
        const kua::aui_client layout(host);
        // Opening an empty pane during editor creation moves the canvas under
        // the cursor. Wait for a symbol, then keep the pane updated on deselect.
        if (!label && ids.empty())
            return;
        if (!label) {
            auto owner = layout.manager_for(editor.frame);
            if (!owner)
                return;
            auto child = windows.create(editor.frame, KUA_UI_WINDOW_STATIC_TEXT, -1, "", 0);
            if (!child)
                return;
            KUA_AuiPaneOptions options{"kua.blocks.selection",
                                       "Blocks",
                                       KUA_AUI_RIGHT,
                                       2,
                                       0,
                                       0,
                                       240,
                                       120,
                                       120,
                                       60,
                                       KUA_AUI_CLOSE_BUTTON | KUA_AUI_CAPTION_VISIBLE | KUA_AUI_RESIZABLE |
                                           KUA_AUI_DOCKABLE};
            if (layout.add_pane(*owner, *child, options) != kua::aui_operation_result::applied) {
                (void)windows.destroy(*child);
                return;
            }
            manager = *owner;
            label = *child;
            (void)layout.update(manager);
        }
        const auto text = "Selected symbols: " + count + "\n" + sheet;
        (void)windows.set_text(label, text.c_str());
    }
};
} // namespace

void kua_bind_plugin(pybind11::module_& module)
{
    auto pane = std::make_shared<selection_pane>();
    module.def("show_selection", [pane](const std::string& root, const std::string& sheet,
                                        const std::vector<std::string>& ids) { pane->update(root, sheet, ids); });
    module.def("close_pane", [pane] { pane->close(); });
}

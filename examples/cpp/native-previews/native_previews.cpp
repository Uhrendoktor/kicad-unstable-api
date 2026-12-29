/**
 * @file native_previews.cpp
 * @brief Demonstrate the typed C++ SDK for all four native preview kinds.
 *
 * Extensions retain a preview_widget, add its native child window to their own sizer and use
 * fit(), refresh(), viewport() and destroy() for renderer-neutral control.
 *
 * @see kua::preview_client
 * @see KUA_PreviewApi
 */

#include <kicad_unstable_api/editor_client.hpp>
#include <kicad_unstable_api/kua.hpp>
#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/window_client.hpp>

#include <wx/button.h>
#include <wx/filedlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include <optional>
#include <utility>
#include <variant>

namespace
{
const KUA_HostApi* g_host{};
kua::window_handle g_panel{};
std::optional<kua::preview_widget> g_preview;

/** @brief Require a matching host with preview and native-window support. */
int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->previews || !host->previews->ui_preview_create ||
        !host->windows)
        return 0;
    g_host = host;
    return 1;
}

void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || !context->editor_window || g_panel)
        return;

    const kua::window_client windows(g_host);
    const auto parent = windows.create(kua::window_handle(context->editor_window), KUA_UI_WINDOW_PANEL, -1,
                                       "Native preview example", 0);
    if (!parent)
        return;
    g_panel = *parent;

    auto* panel_window = static_cast<wxPanel*>(kua::borrowed_wx_window(g_host, g_panel.value()).get());
    if (!panel_window) {
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    panel_window->SetSizer(sizer);

    // create_and_load derives the renderer from the source. A document chooser can
    // also supply schematic_preview_source or pcb_layout_preview_source here.
    const kua::preview_source source =
        context->editor_kind == KUA_EDITOR_SCHEMATIC
            ? kua::preview_source{kua::symbol_preview_source{"Device", "R"}}
            : kua::preview_source{kua::footprint_preview_source{"Resistor_SMD", "R_0603_1608Metric"}};
    const kua::preview_client previews(g_host, kua::editor_frame_handle(context->editor_window));
    auto created = previews.create_and_load(g_panel, source);
    if (!created.widget) {
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }

    auto* child = kua::borrowed_wx_window(g_host, created.widget->window().value()).get();
    if (!child) {
        (void)created.widget->destroy();
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }

    sizer->Add(child, 1, wxEXPAND | wxALL, panel_window->FromDIP(6));
    if (context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        auto* edit = new wxButton(panel_window, wxID_ANY, "Open Device:R in Symbol Editor…");
        const kua::editor_client editor(g_host, kua::editor_frame_handle(context->editor_window));
        edit->Bind(wxEVT_BUTTON, [editor, panel_window](wxCommandEvent&) {
            wxFileDialog library(panel_window, "Verify Device library", {}, {}, "*.kicad_sym",
                                 wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (library.ShowModal() == wxID_OK)
                (void)editor.open_library_symbol("Device", "R", library.GetPath().ToStdString(wxConvUTF8));
        });
        sizer->Add(edit, 0, wxEXPAND);
    }
    panel_window->Layout();
    panel_window->Show();
    g_preview.emplace(std::move(*created.widget));
}

void on_editor_reset(uint32_t editor_kind)
{
    (void)editor_kind;
    if (g_preview) {
        (void)g_preview->destroy();
        g_preview.reset();
    }
    if (g_panel && g_host) {
        const kua::window_client windows(g_host);
        (void)windows.destroy(g_panel);
        g_panel = {};
    }
}

void shutdown_extension()
{
    // KUA disables native calls before shutdown. preview_widget's destructor is intentionally inert.
    g_preview.reset();
    g_panel = {};
    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, on_editor_reset, shutdown_extension)

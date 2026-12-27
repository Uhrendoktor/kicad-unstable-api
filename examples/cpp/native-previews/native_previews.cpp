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

#include <kicad_unstable_api/kua.hpp>
#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/window_client.hpp>

#include <wx/panel.h>
#include <wx/sizer.h>

#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace
{
const KUA_HostApi* g_host{};
kua::window_handle g_panel{};
std::optional<kua::preview_widget> g_preview;

/**
 * @brief Infer the native renderer required by one typed preview source.
 * @details This keeps source/kind pairing in one place instead of spreading renderer enums through extension code.
 */
kua::preview_kind kind_for(const kua::preview_source& source)
{
    return std::visit(
        [](const auto& value) -> kua::preview_kind {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, kua::symbol_preview_source>)
                return kua::preview_kind::symbol;
            else if constexpr (std::is_same_v<T, kua::schematic_preview_source>)
                return kua::preview_kind::schematic;
            else if constexpr (std::is_same_v<T, kua::footprint_preview_source>)
                return kua::preview_kind::footprint;
            else
                return kua::preview_kind::pcb_layout;
        },
        source);
}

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

    const window_client windows(g_host);
    const auto parent = windows.create(window_handle(context->editor_window), KUA_UI_WINDOW_PANEL, -1,
                                       "Native preview example", 0);
    if (!parent)
        return;
    g_panel = *parent;

    auto* panel_window = static_cast<wxPanel*>(borrowed_wx_window(g_host, g_panel.value()).get());
    if (!panel_window) {
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    panel_window->SetSizer(sizer);

    // Extensions choose among these typed sources based on the selected library record or block implementation.
    const kua::preview_source symbol = kua::symbol_preview_source{"Device", "R", 1,
                                                                  kua::preview_symbol_body_style::normal};
    const kua::preview_source schematic =
        kua::schematic_preview_source{"project.kicad_pro", "root.kicad_sch"};
    const kua::preview_source footprint =
        kua::footprint_preview_source{"Resistor_SMD", "R_0603_1608Metric"};
    const kua::preview_source board = kua::pcb_layout_preview_source{"project.kicad_pro", "layout.kicad_pcb"};
    (void)symbol;
    (void)schematic;
    (void)board;

    const preview_client previews(g_host, editor_frame_handle(context->editor_window));
    auto created = previews.create(g_panel, kind_for(footprint));
    if (created.status != preview_create_status::created || !created.widget) {
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }
    if (created.widget->load(footprint) != preview_status::applied) {
        (void)created.widget->destroy();
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }

    auto* child = borrowed_wx_window(g_host, created.widget->window().value()).get();
    if (!child) {
        (void)created.widget->destroy();
        (void)windows.destroy(g_panel);
        g_panel = {};
        return;
    }

    sizer->Add(child, 1, wxEXPAND | wxALL, panel_window->FromDIP(6));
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
        const window_client windows(g_host);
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

/**
 * @file wx_panel_extension.cpp
 * @brief Minimal C++17 extension using wxWidgets directly with a borrowed KUA parent.
 *
 * Build this example with examples/cpp/CMakeLists.txt and wxWidgets configured
 * to use the exact binary runtime loaded by the target KiCad installation.
 */

#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/kua.hpp>

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/weakref.h>
#include <wx/version.h>

#if wxMAJOR_VERSION != KUA_EXPECTED_WX_MAJOR || wxMINOR_VERSION != KUA_EXPECTED_WX_MINOR ||                            \
    wxRELEASE_NUMBER != KUA_EXPECTED_WX_RELEASE
#error "C++ extension headers do not match the wxWidgets runtime configuration used by KiCad"
#endif
#if defined(KUA_EXPECTED_WX_PORT_GTK) && !defined(__WXGTK__)
#error "wxWidgets port mismatch: expected GTK"
#endif
#if defined(KUA_EXPECTED_WX_PORT_MSW) && !defined(__WXMSW__)
#error "wxWidgets port mismatch: expected MSW"
#endif
#if defined(KUA_EXPECTED_WX_PORT_OSX) && !defined(__WXOSX__)
#error "wxWidgets port mismatch: expected macOS"
#endif
#if KUA_EXPECTED_WX_UNICODE != wxUSE_UNICODE
#error "wxWidgets Unicode configuration mismatch"
#endif

namespace
{

const KUA_HostApi* g_host{};
wxWeakRef<wxDialog> g_dialog;
wxWeakRef<wxButton> g_button;

/**
 * @brief Handle the example dialog's button click.
 *
 * @param event Native wxWidgets button event. The event is forwarded after
 * updating the dialog title.
 *
 * @return No value.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void on_button(wxCommandEvent& event)
{
    if (wxDialog* dialog = g_dialog.get())
        dialog->SetTitle("KUA wxWidgets example - clicked");

    event.Skip();
}

/**
 * @brief Validate the KUA capabilities needed by this example.
 *
 * @param host Process-lifetime KUA host descriptor supplied by the loader.
 *
 * @return Nonzero to accept the extension; zero to reject it.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->windows ||
        !host->windows->ui_window_get_native_window)
        return 0;

    g_host = host;
    return 1;
}

/**
 * @brief Create a native wxWidgets dialog owned by the current editor window.
 *
 * @param context Callback-scoped editor identity. The callback does not retain
 * this pointer; it copies the KUA window handle into a borrowed wrapper.
 *
 * @return No value. The callback is GUI-thread-only.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || g_dialog.get())
        return;

    const kua::borrowed_wx_window parent = kua::editor_window(g_host, context);
    wxWindow* native_parent = parent.get();

    if (!native_parent)
        return;

    // wxWidgets owns this dialog through its native parent relationship.
    // KUA and the wrapper do not own or extend the parent window's lifetime.
    auto* dialog = new wxDialog(native_parent, wxID_ANY, "KUA wxWidgets example", wxDefaultPosition, wxSize(320, 150));

    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* panel = new wxPanel(dialog, wxID_ANY);
    auto* panel_layout = new wxBoxSizer(wxVERTICAL);

    panel_layout->Add(new wxStaticText(panel, wxID_ANY, "This panel and its controls use wxWidgets directly."), 0,
                      wxALL, 12);

    auto* button = new wxButton(panel, wxID_ANY, "Click");
    panel_layout->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    panel->SetSizer(panel_layout);

    layout->Add(panel, 1, wxEXPAND | wxALL, 8);
    dialog->SetSizerAndFit(layout);

    button->Bind(wxEVT_BUTTON, &on_button);
    g_button = button;
    g_dialog = dialog;

    dialog->Show();
}

/**
 * @brief Release extension-owned event bindings and dialog state.
 *
 * @return No value. Native module code remains mapped after this callback;
 * the extension must still revoke callbacks and clear state.
 *
 * @example examples/cpp/wx_panel_extension.cpp
 */
void shutdown()
{
    if (wxButton* button = g_button.get())
        button->Unbind(wxEVT_BUTTON, &on_button);

    if (wxDialog* dialog = g_dialog.get())
        dialog->Destroy();

    g_button = nullptr;
    g_dialog = nullptr;
    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);

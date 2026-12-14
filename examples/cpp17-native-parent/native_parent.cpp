#include <kicad_unstable_api/cpp17.hpp>
#include <kicad_unstable_api/plugin_metadata.h>

#include <wx/button.h>
#include <wx/event.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

namespace
{

struct WindowState
{
    explicit WindowState(uint32_t kind, kua::BorrowedWindow borrowed_parent)
        : editor_kind(kind), parent(std::move(borrowed_parent))
    {}

    uint32_t editor_kind{};
    kua::BorrowedWindow parent;
    wxWeakRef<wxPanel> panel;
    bool event_seen{};
    bool panel_destroyed{};
};

std::vector<std::unique_ptr<WindowState>> g_windows;

void record(const char* name, uint32_t editor_kind, const char* details) noexcept
{
    const char* path = std::getenv("KUA_SMOKE_LOG");
    if (!path || !*path)
        return;

    std::FILE* file = std::fopen(path, "a");
    if (!file)
        return;

    std::fprintf(file, "%s|editor=%u|%s\n", name, editor_kind, details ? details : "");
    std::fclose(file);
}

int32_t initialize(const KUA_HostApi* host) noexcept
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || host->struct_size < sizeof(KUA_HostApi))
        return 0;

    record("cpp17-native-initialize", 0, "accepted=1");
    return 1;
}

void on_editor_window_created(const KUA_EditorContext* raw_context) noexcept
{
    try {
        const auto context = kua::EditorContext::from(raw_context);
        if (!context) {
            record("cpp17-native-parent-rejected", KUA_EDITOR_UNKNOWN, "context=0");
            return;
        }

        const uint32_t kind = context->editor_kind();
        if (kind != KUA_EDITOR_SCHEMATIC && kind != KUA_EDITOR_PCB)
            return;

        const auto borrowed_parent = context->native_parent();
        if (!borrowed_parent)
            return;

        wxWindow* parent = borrowed_parent->get();
        if (!parent)
            return;

        for (const auto& existing : g_windows) {
            if (existing->parent.get() == parent)
                return;
        }

        auto state = std::make_unique<WindowState>(kind, *borrowed_parent);
        WindowState* state_ptr = state.get();
        g_windows.push_back(std::move(state));

        // wxWidgets' native parent owns this child. KUA stores no ownership
        // wrapper and the extension retains only a wxWeakRef for teardown.
        auto* panel = new wxPanel(parent, wxID_ANY, wxPoint(12, 150), wxSize(280, 76), wxBORDER_SIMPLE);
        state_ptr->panel = wxWeakRef<wxPanel>(panel);

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(new wxStaticText(panel, wxID_ANY, "KUA C++17 native wxWidgets"), 0, wxALL, 5);
        auto* button = new wxButton(panel, wxID_ANY, "Dispatch native wx event");
        sizer->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 5);
        panel->SetSizer(sizer);
        panel->SetSize(wxSize(280, 76));
        panel->SetPosition(wxPoint(12, 150));

        panel->Bind(wxEVT_DESTROY, [state_ptr](wxWindowDestroyEvent& event) noexcept {
            state_ptr->panel_destroyed = true;
            record("cpp17-native-panel-destroyed", state_ptr->editor_kind, "destroy_event=1");
            event.Skip();
        });
        button->Bind(wxEVT_BUTTON, [state_ptr](wxCommandEvent& event) noexcept {
            state_ptr->event_seen = true;
            record("cpp17-native-button-event", state_ptr->editor_kind, "seen=1");
            event.Skip();
        });

        panel->Show();
        wxCommandEvent click(wxEVT_BUTTON, button->GetId());
        click.SetEventObject(button);
        const bool dispatched = button->GetEventHandler()->ProcessEvent(click);

        record(
            "cpp17-native-parent-ready", kind,
            dispatched && state_ptr->event_seen
                ? "context=1|parent_weak=1|panel=1|controls=1|sizer=1|button_bound=1|event_dispatched=1|event_seen=1"
                : "context=1|parent_weak=1|panel=1|controls=1|sizer=1|button_bound=1|event_dispatched=0|event_seen=0");
    } catch (...) {
        record("cpp17-native-parent-failed", KUA_EDITOR_UNKNOWN, "exception_contained=1");
    }
}

void shutdown() noexcept
{
    for (const auto& state : g_windows) {
        wxWindow* parent = state->parent.get();
        wxPanel* panel = state->panel.get();
        bool destroy_requested = false;

        if (panel) {
            panel->Disable();
            panel->Hide();
            destroy_requested = panel->Destroy();
        }

        const bool parent_live = parent != nullptr;
        const bool panel_expired = state->panel.get() == nullptr;
        const bool cleanup = state->panel_destroyed || destroy_requested;
        char details[192]{};
        std::snprintf(details, sizeof(details),
                      "parent_live=%d|panel_expired=%d|destroy_event_seen=%d|destroy_requested=%d|cleanup=%d",
                      parent_live ? 1 : 0, panel_expired ? 1 : 0, state->panel_destroyed ? 1 : 0,
                      destroy_requested ? 1 : 0, cleanup ? 1 : 0);
        record("cpp17-native-shutdown", state->editor_kind, details);
    }
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, nullptr, shutdown);

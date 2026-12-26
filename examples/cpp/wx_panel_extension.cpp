/**
 * @file wx_panel_extension.cpp
 * @brief Lifecycle-safe C++ extension using wxWidgets directly.
 *
 * The example creates one extension-owned panel per editor window. Parent
 * windows own their child panels; KUA supplies only a borrowed parent handle.
 * The lifecycle smoke can be enabled with KUA_WX_LIFECYCLE_SMOKE=1.
 */

/**
 * @page kua_cpp_wx_parent_lifecycle C++ wxWidgets parent and child lifetime
 * @brief Demonstrates safe child-window ownership under a borrowed KiCad editor parent.
 *
 * The extension creates one child panel per editor root. The host owns the editor
 * The example is compiled against the exact wxWidgets build selected for the host runtime.
 * parent; the extension must never delete, reparent or retain it beyond the
 * documented borrowed-window lifetime. The sample stores weak references for
 * native windows and binds parent/panel/button handlers only while the matching
 * extension state remains alive.
 *
 * Unbind handlers before releasing callback state. A wx destroy event bubbles
 * from descendants, so the parent handler compares GetWindow() against the
 * exact parent identity and does not mistake a child's event for parent teardown.
 * The borrowed KUA handle is stale by the time the parent DESTROY callback runs.
 *
 * The KIFACE-shutdown fallback probe creates a hidden extension-owned parent
 * with a child panel beneath it. It requests child Destroy(), waits for its
 * weak reference to clear on a later GUI timer turn, then requests destruction
 * of the hidden probe parent and separately verifies that its weak reference
 * clears while the real borrowed editor parent remains alive. A successful
 * probe therefore proves cleanup of both extension-created windows, not only
 * the inner panel. The same cleanup helper is used during actual KIFACE shutdown.
 *
 * All operations are synchronous on the editor GUI thread. The example does
 * not transfer ownership of the borrowed KiCad parent to the extension.
 *
 * @see kua::borrowed_wx_window
 * @see KUA_WindowsApi
 */

#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/kua.hpp>

#include <wx/button.h>
#include <wx/event.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/timer.h>
#include <wx/weakref.h>
#include <wx/window.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

namespace
{

const KUA_HostApi* g_host{};
bool g_lifecycle_smoke_enabled{};
bool g_shutdown_fallback_probe_done{};
int32_t g_fallback_probe_records_completed{};

struct PanelState;
struct FallbackDestroyVerifier;
std::vector<std::shared_ptr<FallbackDestroyVerifier>> g_fallback_verifiers;
std::unordered_map<wxWindow*, std::shared_ptr<PanelState>> g_panels;

void write_record(const char* name, uint32_t editor_kind, const char* details = "")
{
    const char* path = std::getenv("KUA_SMOKE_LOG");
    if (!path || !*path)
        return;

    if (FILE* file = std::fopen(path, "a")) {
        std::fprintf(file, "%s|editor=%u|%s\n", name, editor_kind, details ? details : "");
        std::fflush(file);
        std::fclose(file);
    }
}

std::shared_ptr<PanelState> retain_state(PanelState* raw_state);

struct PanelState
{
    const uint32_t editor_kind;
    wxWindow* const parent_identity; // Borrowed identity key only; never dereferenced.
    wxPanel* panel_identity{};       // Borrowed identity key only; never dereferenced.
    kua::borrowed_wx_window borrowed_parent;
    wxWeakRef<wxWindow> parent;
    wxWeakRef<wxPanel> panel;
    wxWeakRef<wxButton> button;
    wxWeakRef<wxStaticText> status;
    int button_clicks{};
    bool panel_destroy_seen{};
    bool parent_destroy_seen{};
    bool borrowed_parent_stale{};
    bool button_handler_revoked{};
    bool panel_handler_revoked{};
    bool parent_handler_revoked{};

    PanelState(const KUA_HostApi* host, const KUA_EditorContext* context, wxWindow* native_parent)
        : editor_kind(context->editor_kind), parent_identity(native_parent),
          borrowed_parent(host, context->editor_window), parent(native_parent)
    {}

    void on_button(wxCommandEvent& event);
    void on_panel_destroy(wxWindowDestroyEvent& event);
    void on_parent_destroy(wxWindowDestroyEvent& event);
    void finish_destroy_if_ready();

    bool revoke_button_handler()
    {
        if (button_handler_revoked)
            return true;
        wxButton* native_button = button.get();
        button_handler_revoked = !native_button || native_button->Unbind(wxEVT_BUTTON, &PanelState::on_button, this);
        return button_handler_revoked;
    }

    bool revoke_panel_destroy_handler()
    {
        if (panel_handler_revoked)
            return true;
        wxPanel* native_panel = panel.get();
        panel_handler_revoked =
            !native_panel || native_panel->Unbind(wxEVT_DESTROY, &PanelState::on_panel_destroy, this);
        return panel_handler_revoked;
    }

    bool revoke_parent_destroy_handler()
    {
        if (parent_handler_revoked)
            return true;
        wxWindow* native_parent = parent.get();
        parent_handler_revoked =
            !native_parent || native_parent->Unbind(wxEVT_DESTROY, &PanelState::on_parent_destroy, this);
        return parent_handler_revoked;
    }
};

struct CleanupCounts
{
    int32_t parent_handlers_revoked{};
    int32_t panel_handlers_revoked{};
    int32_t button_handlers_revoked{};
    int32_t panels_destroy_requested{};
};

CleanupCounts cleanup_panel_state(const std::shared_ptr<PanelState>& state)
{
    CleanupCounts result;
    result.parent_handlers_revoked = state->revoke_parent_destroy_handler() ? 1 : 0;
    result.panel_handlers_revoked = state->revoke_panel_destroy_handler() ? 1 : 0;
    result.button_handlers_revoked = state->revoke_button_handler() ? 1 : 0;

    wxWindow* native_parent = state->parent.get();
    if (wxPanel* native_panel = state->panel.get()) {
        // The parent owns the panel. Let its in-flight destruction finish
        // rather than queueing a second Destroy() from KIFACE shutdown.
        const bool parent_is_destroying = !native_parent || native_parent->IsBeingDeleted();
        if (!parent_is_destroying && !native_panel->IsBeingDeleted())
            result.panels_destroy_requested = native_panel->Destroy() ? 1 : 0;
    }
    return result;
}

struct FallbackDestroyVerifier final : wxTimer
{
    FallbackDestroyVerifier(wxWeakRef<wxPanel> panel_ref, wxWeakRef<wxPanel> probe_parent_ref,
                            wxWeakRef<wxWindow> host_parent_ref, uint32_t editor, const CleanupCounts& cleanup,
                            bool host_parent_alive_before, bool state_was_removed)
        : panel(std::move(panel_ref)), probe_parent(std::move(probe_parent_ref)),
          host_parent(std::move(host_parent_ref)), editor_kind(editor), counts(cleanup),
          borrowed_parent_alive_before(host_parent_alive_before), state_removed(state_was_removed)
    {}

    void Notify() override
    {
        if (record_written)
            return;

        ++poll_attempts;
        const bool panel_destroyed = panel.get() == nullptr;
        const bool borrowed_parent_alive_after = host_parent.get() != nullptr;
        const bool timed_out = poll_attempts >= 80;

        // First wait for the probe child to finish its deferred wx destruction.
        if (!panel_destroyed && borrowed_parent_alive_after && !timed_out && StartOnce(10))
            return;

        // Only after the child is gone, explicitly destroy the hidden probe parent.
        // Track the accepted Destroy request separately from weak-reference expiry.
        if (panel_destroyed && borrowed_parent_alive_after && !probe_parent_destroy_attempted) {
            probe_parent_destroy_attempted = true;
            if (wxPanel* native_probe_parent = probe_parent.get())
                probe_parent_destroy_requested = native_probe_parent->Destroy();
        }

        const bool probe_parent_destroyed = probe_parent.get() == nullptr;
        if (panel_destroyed && probe_parent_destroy_requested && !probe_parent_destroyed &&
            borrowed_parent_alive_after && !timed_out && StartOnce(10))
            return;

        char details[512]{};
        std::snprintf(details, sizeof(details),
                      "probe_panels_before=1|parent_handler_revoked=%d|panel_handler_revoked=%d|"
                      "button_handler_revoked=%d|panel_destroy_requested=%d|panel_destroyed=%d|"
                      "probe_parent_destroy_requested=%d|probe_parent_destroyed=%d|"
                      "borrowed_parent_alive=%d|borrowed_parent_alive_after=%d|state_removed=%d|poll_attempts=%d",
                      counts.parent_handlers_revoked, counts.panel_handlers_revoked, counts.button_handlers_revoked,
                      counts.panels_destroy_requested, panel_destroyed ? 1 : 0, probe_parent_destroy_requested ? 1 : 0,
                      probe_parent_destroyed ? 1 : 0, borrowed_parent_alive_before ? 1 : 0,
                      borrowed_parent_alive_after ? 1 : 0, state_removed ? 1 : 0, poll_attempts);
        write_record("cpp-wx-shutdown-fallback-probe", editor_kind, details);
        record_written = true;
        if (counts.parent_handlers_revoked == 1 && counts.panel_handlers_revoked == 1 &&
            counts.button_handlers_revoked == 1 && counts.panels_destroy_requested == 1 && panel_destroyed &&
            probe_parent_destroy_requested && probe_parent_destroyed && borrowed_parent_alive_before &&
            borrowed_parent_alive_after && state_removed)
            ++g_fallback_probe_records_completed;
        Stop();
    }

    wxWeakRef<wxPanel> panel;
    wxWeakRef<wxPanel> probe_parent;
    wxWeakRef<wxWindow> host_parent;
    uint32_t editor_kind{};
    CleanupCounts counts{};
    bool borrowed_parent_alive_before{};
    bool state_removed{};
    bool probe_parent_destroy_attempted{};
    bool probe_parent_destroy_requested{};
    int poll_attempts{};
    bool record_written{};
};

std::shared_ptr<PanelState> retain_state(PanelState* raw_state)
{
    for (const auto& entry : g_panels) {
        if (entry.second.get() == raw_state)
            return entry.second;
    }
    return {};
}

void PanelState::on_button(wxCommandEvent& event)
{
    const std::shared_ptr<PanelState> keep_alive = retain_state(this);
    if (!keep_alive)
        return;

    ++button_clicks;
    if (wxStaticText* native_status = status.get())
        native_status->SetLabel(wxString::Format("Button clicked %d time(s).", button_clicks));

    char details[96]{};
    std::snprintf(details, sizeof(details), "clicks=%d|label_updated=%d", button_clicks, status.get() ? 1 : 0);
    write_record("cpp-wx-button-clicked", editor_kind, details);
    event.Skip();
}

void PanelState::on_panel_destroy(wxWindowDestroyEvent& event)
{
    const std::shared_ptr<PanelState> keep_alive = retain_state(this);
    if (!keep_alive)
        return;

    if (event.GetWindow() != panel_identity) {
        event.Skip();
        return;
    }

    panel_destroy_seen = true;
    const bool panel_handler_revoked = revoke_panel_destroy_handler();
    const bool button_handler_revoked = revoke_button_handler();
    char details[160]{};
    std::snprintf(details, sizeof(details), "panel_handler_revoked=%d|button_handler_revoked=%d",
                  panel_handler_revoked ? 1 : 0, button_handler_revoked ? 1 : 0);
    write_record("cpp-wx-panel-destroyed", editor_kind, details);

    // Keep the state alive until the borrowed parent is also destroyed. wx
    // may deliver the parent destroy event before or after this child event.
    finish_destroy_if_ready();
    event.Skip();
}

void PanelState::on_parent_destroy(wxWindowDestroyEvent& event)
{
    const std::shared_ptr<PanelState> keep_alive = retain_state(this);
    if (!keep_alive)
        return;

    // wxEVT_DESTROY bubbles from children. Do not mistake a child teardown
    // event for destruction of the borrowed editor parent.
    if (event.GetWindow() != parent_identity) {
        event.Skip();
        return;
    }

    parent_destroy_seen = true;
    borrowed_parent_stale = borrowed_parent.get() == nullptr;
    (void)revoke_parent_destroy_handler();
    (void)revoke_button_handler();

    // Do not unbind the panel observer here. wxWidgets can destroy the parent
    // before its children, and the panel event is the authoritative proof that
    // the extension-owned child has finished teardown.
    finish_destroy_if_ready();
    event.Skip();
}

void PanelState::finish_destroy_if_ready()
{
    if (!parent_destroy_seen || !panel_destroy_seen)
        return;

    const bool parent_handler_revoked = revoke_parent_destroy_handler();
    const bool panel_handler_revoked = revoke_panel_destroy_handler();
    const bool button_handler_revoked = revoke_button_handler();

    char details[224]{};
    std::snprintf(details, sizeof(details),
                  "borrowed_parent_stale=%d|parent_handler_revoked=%d|panel_handler_revoked=%d|"
                  "button_handler_revoked=%d|panel_destroy_seen=%d|state_removed=1",
                  borrowed_parent_stale ? 1 : 0, parent_handler_revoked ? 1 : 0, panel_handler_revoked ? 1 : 0,
                  button_handler_revoked ? 1 : 0, panel_destroy_seen ? 1 : 0);
    write_record("cpp-wx-parent-destroyed", editor_kind, details);

    const auto found = g_panels.find(parent_identity);
    if (found != g_panels.end() && found->second.get() == this)
        g_panels.erase(found);
}

void run_shutdown_fallback_probe(const KUA_EditorContext* context, wxWindow* native_parent)
{
    if (g_shutdown_fallback_probe_done || !context || !native_parent)
        return;

    // This hidden extension-owned child window remains live while its host
    // editor parent is alive. It exercises the exact per-panel cleanup helper
    // used by KIFACE shutdown without leaving a top-level window that prevents
    // KiCad's normal last-window-close path.
    auto* probe_parent = new wxPanel(native_parent, wxID_ANY, wxPoint(12, 172), wxSize(300, 88));
    probe_parent->Hide();
    auto state = std::make_shared<PanelState>(g_host, context, probe_parent);
    auto* panel = new wxPanel(probe_parent, wxID_ANY);
    state->panel_identity = panel;
    state->panel = panel;

    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* status = new wxStaticText(panel, wxID_ANY, "KUA shutdown fallback probe");
    auto* button = new wxButton(panel, wxID_ANY, "Probe");
    layout->Add(status, 0, wxALL, 4);
    layout->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 4);
    panel->SetSizer(layout);
    state->status = status;
    state->button = button;

    g_panels.emplace(probe_parent, state);
    probe_parent->Bind(wxEVT_DESTROY, &PanelState::on_parent_destroy, state.get());
    panel->Bind(wxEVT_DESTROY, &PanelState::on_panel_destroy, state.get());
    button->Bind(wxEVT_BUTTON, &PanelState::on_button, state.get());

    const wxWeakRef<wxPanel> weak_probe_panel = state->panel;
    const wxWeakRef<wxPanel> weak_probe_parent(probe_parent);
    const wxWeakRef<wxWindow> weak_host_parent(state->borrowed_parent.get());
    const bool borrowed_parent_alive_before = weak_host_parent.get() != nullptr;
    const CleanupCounts counts = cleanup_panel_state(state);
    const auto found = g_panels.find(probe_parent);
    const bool state_removed = found != g_panels.end();
    if (state_removed)
        g_panels.erase(found);

    auto verifier = std::make_shared<FallbackDestroyVerifier>(weak_probe_panel, weak_probe_parent, weak_host_parent,
                                                              context->editor_kind, counts,
                                                              borrowed_parent_alive_before, state_removed);
    g_fallback_verifiers.push_back(verifier);
    // The timer first waits for the child, then destroys and verifies the
    // hidden probe parent while the borrowed editor parent remains alive.
    if (!verifier->StartOnce(10))
        verifier->Notify();
    g_shutdown_fallback_probe_done = true;
}

int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->windows ||
        !host->windows->ui_window_get_native_window)
        return 0;

    g_host = host;
    const char* smoke_value = std::getenv("KUA_WX_LIFECYCLE_SMOKE");
    g_lifecycle_smoke_enabled = smoke_value && std::string(smoke_value) == "1";

    write_record("cpp-wx-initialize", KUA_EDITOR_UNKNOWN,
                 g_lifecycle_smoke_enabled ? "lifecycle_smoke=1" : "lifecycle_smoke=0");
    return 1;
}

void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || !context->editor_window || !g_lifecycle_smoke_enabled)
        return;

    const kua::borrowed_wx_window borrowed_parent = kua::editor_window(g_host, context);
    wxWindow* native_parent = borrowed_parent.get();
    if (!native_parent || native_parent->IsBeingDeleted() || g_panels.find(native_parent) != g_panels.end())
        return;

    // The editor frame owns this panel and all controls beneath it. Neither the
    // wrapper nor this extension deletes or reparents the borrowed parent.
    auto state = std::make_shared<PanelState>(g_host, context, native_parent);
    auto* panel = new wxPanel(native_parent, wxID_ANY, wxPoint(12, 72), wxSize(320, 92));
    state->panel_identity = panel;
    state->panel = panel;

    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* status = new wxStaticText(panel, wxID_ANY, "KUA wxWidgets lifecycle example");
    auto* button = new wxButton(panel, wxID_ANY, "Click");
    layout->Add(status, 0, wxALL, 8);
    layout->Add(button, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
    panel->SetSizer(layout);

    state->status = status;
    state->button = button;
    g_panels.emplace(native_parent, state);

    native_parent->Bind(wxEVT_DESTROY, &PanelState::on_parent_destroy, state.get());
    panel->Bind(wxEVT_DESTROY, &PanelState::on_panel_destroy, state.get());
    button->Bind(wxEVT_BUTTON, &PanelState::on_button, state.get());
    panel->Show();
    panel->Layout();

    // Exercise the same native event handler used by an interactive click. The
    // live-editor diagnostic requires proof that the callback ran, not merely
    // that the extension compiled or successfully bound the event.
    wxCommandEvent click_event(wxEVT_BUTTON, button->GetId());
    click_event.SetEventObject(button);
    button->GetEventHandler()->ProcessEvent(click_event);

    char details[160]{};
    std::snprintf(details, sizeof(details), "parent=1|panel=1|button=1|button_clicks=%d|handler_bound=1",
                  state->button_clicks);
    write_record(state->button_clicks == 1 ? "cpp-wx-panel-created" : "cpp-wx-panel-create-failed",
                 context->editor_kind, details);
    run_shutdown_fallback_probe(context, native_parent);
}

void shutdown()
{
    const size_t active_panels_before_shutdown = g_panels.size();
    CleanupCounts total;
    std::vector<std::shared_ptr<PanelState>> remaining;
    remaining.reserve(active_panels_before_shutdown);
    for (const auto& entry : g_panels)
        remaining.push_back(entry.second);

    // Shutdown is a fallback for hosts that stop a KIFACE before all parents
    // close. Use the same cleanup helper exercised by the live fallback probe.
    for (const auto& state : remaining) {
        const CleanupCounts counts = cleanup_panel_state(state);
        total.parent_handlers_revoked += counts.parent_handlers_revoked;
        total.panel_handlers_revoked += counts.panel_handlers_revoked;
        total.button_handlers_revoked += counts.button_handlers_revoked;
        total.panels_destroy_requested += counts.panels_destroy_requested;
    }

    g_panels.clear();
    const size_t active_panels_after_shutdown = g_panels.size();
    const int32_t fallback_probe_records_completed = g_fallback_probe_records_completed;
    for (const auto& verifier : g_fallback_verifiers)
        verifier->Stop();
    g_fallback_verifiers.clear();
    g_lifecycle_smoke_enabled = false;
    g_host = nullptr;

    char details[320]{};
    std::snprintf(details, sizeof(details),
                  "active_panels_before_shutdown=%zu|active_panels_after_shutdown=%zu|"
                  "parent_handlers_revoked=%d|panel_handlers_revoked=%d|"
                  "button_handlers_revoked=%d|panels_destroy_requested=%d|"
                  "fallback_probe_records_completed=%d",
                  active_panels_before_shutdown, active_panels_after_shutdown, total.parent_handlers_revoked,
                  total.panel_handlers_revoked, total.button_handlers_revoked, total.panels_destroy_requested,
                  fallback_probe_records_completed);
    write_record("cpp-wx-shutdown", KUA_EDITOR_UNKNOWN, details);
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);

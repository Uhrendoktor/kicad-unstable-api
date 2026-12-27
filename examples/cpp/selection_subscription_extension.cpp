/**
 * @file selection_subscription_extension.cpp
 * @brief Demonstrate move-only ownership of native selection observers through the KUA C++ facade.
 *
 * The extension subscribes on the GUI thread, handles one coalesced selection
 * snapshot, and unregisters itself from inside that callback. Callback state is
 * retained until module shutdown, so even an in-flight notification cannot
 * outlive its user_data. The live smoke validator consumes the diagnostic
 * records emitted through the host's core logging capability.
 */

#include <kicad_unstable_api/plugin_metadata.h>
#include <kicad_unstable_api/kua.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <wx/event.h>
#include <wx/timer.h>
#include <wx/weakref.h>
#include <wx/window.h>

namespace
{

constexpr std::size_t kMaxEditorSubscriptions = 8;

const KUA_HostApi* g_host{};
std::vector<std::unique_ptr<struct SelectionObserverState>> g_observers;

/**
 * @brief Extension-owned state passed as callback user_data.
 *
 * @details This object remains at a stable address in a unique_ptr until
 * shutdown(), after a successful reset() and completion of the current
 * callback. The selection_subscription owns only its opaque token; it does
 * not own this object.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
/**
 * @brief Own a delayed GUI-thread action used to verify close-veto resumption.
 *
 * @details The timer is owned by one editor's observer state and never outlives
 * its callback context. It executes only after the KUA close-resume timer has
 * restarted selection sampling from a fresh snapshot.
 */
class SelectionVetoMutationTimer final : public wxTimer
{
  public:
    explicit SelectionVetoMutationTimer(std::function<void()> callback) : m_callback(std::move(callback)) {}

    /** @brief Perform the test mutation when the GUI event loop reaches the one-shot deadline. */
    void Notify() override
    {
        if (m_callback)
            m_callback();
    }

  private:
    std::function<void()> m_callback;
};

/**
 * @brief Extension-owned state passed as callback user_data.
 *
 * @details This object remains at a stable address in a unique_ptr until
 * shutdown(), after a successful reset() and completion of the current
 * callback. The selection_subscription owns only its opaque token. The optional
 * close handler vetoes one live editor close during the exact-source smoke and
 * schedules a selection mutation after the host resumes sampling.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
struct SelectionObserverState final : wxEvtHandler
{
    std::uint32_t editor_kind{};
    std::uint64_t editor_frame{};
    std::uint64_t observer_token{};
    std::int32_t callback_count{};
    std::int32_t callbacks_after_unsubscribe{};
    bool unsubscribed{};
    bool close_veto_enabled{};
    bool close_veto_attempted{};
    bool close_veto_hook_bound{};
    bool close_vetoed{};
    wxWeakRef<wxWindow> frame;
    std::string document_uuid;
    std::string sheet_path;
    std::string item_uuid;
    std::unique_ptr<SelectionVetoMutationTimer> mutation_timer;
    // The host pauses polling during close dispatch and automatically resumes
    // the same token when KiCad vetoes the close. Accepted destruction revokes it.
    std::optional<kua::selection_subscription> subscription;

    /** @brief Handle the one deliberate close veto in the real-editor lifecycle probe. */
    void on_close(wxCloseEvent& event);
};

/**
 * @brief Write one machine-readable lifecycle record to the host diagnostic log.
 *
 * @param event Lifecycle event name.
 * @param editor_kind KUA editor kind that owns the subscription.
 * @param editor_frame Opaque frame handle, or zero before a frame subscription exists.
 * @param observer_token Original opaque subscription token, or zero when unavailable.
 * @param selection_count Copied selection count, or -1 when not applicable.
 * @param callbacks Number of selection callbacks observed so far.
 * @param callbacks_after_unsubscribe Number of callbacks delivered after reset() succeeded.
 * @param unsubscribed Whether reset() has removed the observer.
 * @param result Operation result, encoded as 1 for success or 0 for failure.
 * @param host_revoked Whether shutdown disarmed a token already revoked by the host.
 *
 * @return No value.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
void log_lifecycle_event(const char* event, std::uint32_t editor_kind, std::uint64_t editor_frame,
                         std::uint64_t observer_token, std::int32_t selection_count, std::int32_t callbacks,
                         std::int32_t callbacks_after_unsubscribe, bool unsubscribed, bool result,
                         bool host_revoked = false, bool close_vetoed = false)
{
    if (!g_host || !g_host->core || !g_host->core->log)
        return;

    char message[384];
    std::snprintf(
        message, sizeof(message),
        "KUA_CPP_SELECTION|event=%s|editor_kind=%u|frame=%llu|observer_token=%llu|selection_count=%d|"
        "callbacks=%d|callbacks_after_unsubscribe=%d|unsubscribed=%d|result=%d|host_revoked=%d|close_vetoed=%d",
        event ? event : "unknown", static_cast<unsigned>(editor_kind), static_cast<unsigned long long>(editor_frame),
        static_cast<unsigned long long>(observer_token), static_cast<int>(selection_count), static_cast<int>(callbacks),
        static_cast<int>(callbacks_after_unsubscribe), unsubscribed ? 1 : 0, result ? 1 : 0, host_revoked ? 1 : 0,
        close_vetoed ? 1 : 0);
    g_host->core->log(1, message);
}

/**
 * @brief Veto one user-close event and schedule a selection change after sampling resumes.
 *
 * @details This branch is enabled only by KUA_SMOKE_SELECTION_CLOSE_VETO in the
 * paired live-editor test. It copies the selected item identity before vetoing
 * the close. The delayed mutation fires after the host's 250 ms resume timer,
 * so the next native sampling interval must deliver a callback for the same
 * observer token. Normal plugin sessions never veto editor close.
 */
void SelectionObserverState::on_close(wxCloseEvent& event)
{
    if (!close_veto_enabled || close_veto_attempted) {
        event.Skip();
        return;
    }

    close_veto_attempted = true;
    const KUA_EditorApi* editor = g_host ? g_host->editor : nullptr;
    if (!editor || !event.CanVeto() || !editor->ui_selection_get_count || !editor->ui_selection_get_item_identity ||
        !editor->ui_selection_set_item_selected) {
        log_lifecycle_event("close-veto-failed", editor_kind, editor_frame, observer_token, -1, callback_count,
                            callbacks_after_unsubscribe, unsubscribed, false, false, false);
        event.Skip();
        return;
    }

    const std::int32_t selection_count = editor->ui_selection_get_count(editor_frame);
    char selected_item_uuid[64]{};
    char selected_item_class[128]{};
    char selected_document_uuid[64]{};
    char selected_sheet_path[4096]{};
    const std::int32_t identity_result =
        selection_count == 1
            ? editor->ui_selection_get_item_identity(editor_frame, 0, selected_item_uuid, sizeof(selected_item_uuid),
                                                     selected_item_class, sizeof(selected_item_class),
                                                     selected_document_uuid, sizeof(selected_document_uuid),
                                                     selected_sheet_path, sizeof(selected_sheet_path))
            : -1;
    if (identity_result != 1 || selected_item_uuid[0] == '\0' || selected_document_uuid[0] == '\0') {
        log_lifecycle_event("close-veto-failed", editor_kind, editor_frame, observer_token, selection_count,
                            callback_count, callbacks_after_unsubscribe, unsubscribed, false, false, false);
        event.Skip();
        return;
    }

    document_uuid = selected_document_uuid;
    sheet_path = selected_sheet_path;
    item_uuid = selected_item_uuid;
    event.Veto();
    close_vetoed = true;
    log_lifecycle_event("close-vetoed", editor_kind, editor_frame, observer_token, selection_count, callback_count,
                        callbacks_after_unsubscribe, unsubscribed, true, false, true);

    mutation_timer = std::make_unique<SelectionVetoMutationTimer>([this] {
        const KUA_EditorApi* active_editor = g_host ? g_host->editor : nullptr;
        if (!active_editor || !active_editor->ui_selection_set_item_selected || document_uuid.empty() ||
            item_uuid.empty()) {
            log_lifecycle_event("selection-mutated-after-close-veto", editor_kind, editor_frame, observer_token, -1,
                                callback_count, callbacks_after_unsubscribe, unsubscribed, false, false, close_vetoed);
            return;
        }

        const std::int32_t before =
            active_editor->ui_selection_get_count ? active_editor->ui_selection_get_count(editor_frame) : -1;
        const std::int32_t changed = active_editor->ui_selection_set_item_selected(
            editor_frame, document_uuid.c_str(), sheet_path.c_str(), item_uuid.c_str(), 0);
        const std::int32_t after =
            active_editor->ui_selection_get_count ? active_editor->ui_selection_get_count(editor_frame) : -1;
        const bool ok = before == 1 && changed == 1 && after == 0;
        log_lifecycle_event("selection-mutated-after-close-veto", editor_kind, editor_frame, observer_token, after,
                            callback_count, callbacks_after_unsubscribe, unsubscribed, ok, false, close_vetoed);
    });
    if (!mutation_timer->StartOnce(500)) {
        log_lifecycle_event("selection-mutation-timer-failed", editor_kind, editor_frame, observer_token,
                            selection_count, callback_count, callbacks_after_unsubscribe, unsubscribed, false, false,
                            close_vetoed);
    }
    // Do not call Skip() after Veto(): continuing propagation reaches the
    // default wxFrame close handler, which destroys the frame anyway.
    // Returning preserves the same observer token for the host's delayed
    // post-veto resume timer.
    return;
}

/**
 * @brief Receive a coalesced native selection snapshot and unregister on delivery.
 *
 * @param editor_frame Opaque KUA editor-frame handle for the reported snapshot.
 * @param event_kind Native KUA event kind; only KUA_UI_SELECTION_CHANGED is accepted.
 * @param selection_count Current selection count sampled on the GUI thread.
 * @param user_data Stable extension-owned SelectionObserverState pointer.
 *
 * @return No value. The callback runs synchronously on the KiCad GUI thread.
 *
 * @details The host explicitly permits an observer to unregister itself from
 * inside this callback. The state object is not destroyed here: reset() stops
 * future notifications but does not wait for the current callback to return.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
void on_selection_changed(std::uint64_t editor_frame, std::uint32_t event_kind, std::int32_t selection_count,
                          void* user_data)
{
    auto* state = static_cast<SelectionObserverState*>(user_data);
    if (!state || event_kind != KUA_UI_SELECTION_CHANGED || editor_frame != state->editor_frame)
        return;

    if (state->unsubscribed) {
        ++state->callbacks_after_unsubscribe;
        log_lifecycle_event("callback-after-unsubscribe", state->editor_kind, state->editor_frame,
                            state->observer_token, selection_count, state->callback_count,
                            state->callbacks_after_unsubscribe, state->unsubscribed, false);
        return;
    }

    if (state->close_veto_enabled && !state->close_vetoed)
        return;

    ++state->callback_count;
    const char* event = state->close_veto_enabled ? "callback-after-close-veto" : "callback";
    log_lifecycle_event(event, state->editor_kind, state->editor_frame, state->observer_token, selection_count,
                        state->callback_count, state->callbacks_after_unsubscribe, false, true, false,
                        state->close_vetoed);

    // Exercise reentrant removal only after the post-veto callback in the live
    // lifecycle probe; ordinary runs still unsubscribe on their first callback.
    const bool removed = state->subscription && state->subscription->reset();
    state->unsubscribed = removed;
    log_lifecycle_event("unsubscribed", state->editor_kind, state->editor_frame, state->observer_token, selection_count,
                        state->callback_count, state->callbacks_after_unsubscribe, state->unsubscribed, removed, false,
                        state->close_vetoed);
}

/**
 * @brief Validate the observer capabilities and prepare stable callback storage.
 *
 * @param host Process-lifetime KUA host descriptor supplied by the loader.
 *
 * @return Nonzero to accept the extension; zero when the required capability
 * table is unavailable or callback storage cannot be reserved.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
std::int32_t initialize(const KUA_HostApi* host)
{
    if (!host || host->abi_version != KUA_EXTENSION_ABI_V1 || !host->core || !host->core->log || !host->editor ||
        !host->editor->ui_selection_observe || !host->editor->ui_selection_unobserve ||
        (host->editor_kind != KUA_EDITOR_SCHEMATIC && host->editor_kind != KUA_EDITOR_PCB))
        return 0;

    try {
        g_observers.clear();
        g_observers.reserve(kMaxEditorSubscriptions);
    } catch (...) {
        return 0;
    }

    g_host = host;
    log_lifecycle_event("initialized", host->editor_kind, 0, 0, -1, 0, 0, false, true);
    return 1;
}

/**
 * @brief Subscribe to selection changes for the primary editor frame.
 *
 * @param context Callback-scoped editor identity. Only its editor kind and opaque frame handle are used.
 *
 * @return No value. The callback is GUI-thread-only.
 *
 * @details The state object is allocated before registration and stored at a
 * stable address. The module refuses excess editor frames rather than allowing
 * vector growth to invalidate callback user_data.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
void on_editor_window_created(const KUA_EditorContext* context)
{
    if (!g_host || !context || context->editor_kind != g_host->editor_kind || context->editor_window == 0)
        return;

    if (g_observers.size() >= kMaxEditorSubscriptions) {
        log_lifecycle_event("subscription-capacity-exceeded", context->editor_kind, context->editor_window, 0, -1, 0, 0,
                            false, false);
        return;
    }

    try {
        auto state = std::make_unique<SelectionObserverState>();
        state->editor_kind = context->editor_kind;
        state->editor_frame = context->editor_window;
        const char* close_veto_probe = std::getenv("KUA_SMOKE_SELECTION_CLOSE_VETO");
        state->close_veto_enabled = close_veto_probe && std::strcmp(close_veto_probe, "1") == 0;
        state->subscription.emplace(
            kua::observe_selection(g_host, context->editor_window, &on_selection_changed, state.get()));
        if (!*state->subscription) {
            log_lifecycle_event("subscription-failed", state->editor_kind, state->editor_frame, 0, -1, 0, 0, false,
                                false);
            return;
        }

        state->observer_token = state->subscription->handle();
        auto* stable_state = state.get();
        g_observers.push_back(std::move(state));
        if (stable_state->close_veto_enabled) {
            auto* frame = kua::borrowed_wx_window(g_host, context->editor_window).get();
            if (frame) {
                stable_state->frame = frame;
                // wxEvtHandler::Bind() returns void; the live lifecycle probe
                // proves the handler is active by requiring the veto event.
                frame->Bind(wxEVT_CLOSE_WINDOW, &SelectionObserverState::on_close, stable_state);
                stable_state->close_veto_hook_bound = true;
                log_lifecycle_event("close-veto-hook-bound", stable_state->editor_kind, stable_state->editor_frame,
                                    stable_state->observer_token, -1, 0, 0, false, true);
            } else {
                log_lifecycle_event("close-veto-hook-failed", stable_state->editor_kind, stable_state->editor_frame,
                                    stable_state->observer_token, -1, 0, 0, false, false);
            }
        }
        log_lifecycle_event("subscribed", stable_state->editor_kind, stable_state->editor_frame,
                            stable_state->observer_token, -1, 0, 0, false, true);
        if (stable_state->close_veto_enabled && stable_state->close_veto_hook_bound &&
            stable_state->observer_token != 0) {
            const char* readiness_path = std::getenv("KUA_SMOKE_LOG");
            bool marker_written = false;
            if (readiness_path && *readiness_path) {
                if (FILE* readiness_file = std::fopen(readiness_path, "a")) {
                    std::fprintf(readiness_file,
                                 "selection-observer-ready|editor=%u|frame=%llu|observer_token=%llu\\n",
                                 static_cast<unsigned>(stable_state->editor_kind),
                                 static_cast<unsigned long long>(stable_state->editor_frame),
                                 static_cast<unsigned long long>(stable_state->observer_token));
                    std::fflush(readiness_file);
                    std::fclose(readiness_file);
                    marker_written = true;
                }
            }
            log_lifecycle_event(marker_written ? "close-veto-ready" : "close-veto-ready-marker-failed",
                                stable_state->editor_kind, stable_state->editor_frame,
                                stable_state->observer_token, -1, 0, 0, false, marker_written);
        }
    } catch (...) {
        log_lifecycle_event("subscription-allocation-failed", context->editor_kind, context->editor_window, 0, -1, 0, 0,
                            false, false);
    }
}

/**
 * @brief Release all retained callback state after ensuring each observer is removed.
 *
 * @return No value. This callback runs on the KiCad GUI thread during host shutdown.
 *
 * @details A close veto preserves the same observer token; the host resumes its
 * timer automatically after close-event dispatch. Accepted frame destruction
 * revokes the token before extension shutdown. An observer that already
 * unregistered from its selection callback is empty here and reset() succeeds
 * idempotently. A still-live local wrapper can therefore contain a token that
 * the host has already revoked. In that case reset() reports a stale-token
 * failure; release() disarms the local wrapper without issuing another native
 * call. Callback state remains alive until host dispatch is disabled.
 *
 * @see examples/cpp/selection_subscription_extension.cpp
 */
void shutdown()
{
    for (const auto& state : g_observers) {
        if (state->frame && !state->frame->IsBeingDeleted())
            state->frame->Unbind(wxEVT_CLOSE_WINDOW, &SelectionObserverState::on_close, state.get());
        if (state->mutation_timer)
            state->mutation_timer->Stop();
        bool removed = !state->subscription || state->subscription->reset();
        bool host_revoked = false;
        if (!removed && state->subscription) {
            // Host shutdown has already disabled dispatch and cleared native
            // observer entries before calling this extension callback.
            host_revoked = state->subscription->release() == state->observer_token;
            removed = host_revoked;
        }
        state->unsubscribed = state->unsubscribed || removed;
        log_lifecycle_event("shutdown", state->editor_kind, state->editor_frame, state->observer_token, -1,
                            state->callback_count, state->callbacks_after_unsubscribe, state->unsubscribed, removed,
                            host_revoked, state->close_vetoed);
    }

    g_observers.clear();
    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);

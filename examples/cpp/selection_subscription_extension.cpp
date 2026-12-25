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
#include <memory>
#include <optional>
#include <utility>
#include <vector>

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
 * @example examples/cpp/selection_subscription_extension.cpp
 */
struct SelectionObserverState
{
    std::uint32_t editor_kind{};
    std::uint64_t editor_frame{};
    std::uint64_t observer_token{};
    std::int32_t callback_count{};
    std::int32_t callbacks_after_unsubscribe{};
    bool unsubscribed{};
    // Close-veto recovery: after the host has revoked a token, reset() on the
    // stale wrapper returns false and move assignment preserves that token.
    // Destroy/recreate this optional owner instead of assigning into it:
    // subscription.reset();
    // subscription.emplace(kua::observe_selection(g_host, editor_frame, &on_selection_changed, state));
    std::optional<kua::selection_subscription> subscription;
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
 *
 * @return No value.
 *
 * @example examples/cpp/selection_subscription_extension.cpp
 */
void log_lifecycle_event(const char* event, std::uint32_t editor_kind, std::uint64_t editor_frame,
                         std::uint64_t observer_token, std::int32_t selection_count, std::int32_t callbacks,
                         std::int32_t callbacks_after_unsubscribe, bool unsubscribed, bool result)
{
    if (!g_host || !g_host->core || !g_host->core->log)
        return;

    char message[384];
    std::snprintf(message, sizeof(message),
                  "KUA_CPP_SELECTION|event=%s|editor_kind=%u|frame=%llu|observer_token=%llu|selection_count=%d|"
                  "callbacks=%d|callbacks_after_unsubscribe=%d|unsubscribed=%d|result=%d",
                  event ? event : "unknown", static_cast<unsigned>(editor_kind),
                  static_cast<unsigned long long>(editor_frame), static_cast<unsigned long long>(observer_token),
                  static_cast<int>(selection_count), static_cast<int>(callbacks),
                  static_cast<int>(callbacks_after_unsubscribe), unsubscribed ? 1 : 0, result ? 1 : 0);
    g_host->core->log(1, message);
}

/**
 * @brief Receive a coalesced native selection snapshot and unregister on first delivery.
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
 * @example examples/cpp/selection_subscription_extension.cpp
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

    ++state->callback_count;
    log_lifecycle_event("callback", state->editor_kind, state->editor_frame, state->observer_token, selection_count,
                        state->callback_count, state->callbacks_after_unsubscribe, false, true);

    // Exercise the documented reentrant removal path while the frame is live.
    const bool removed = state->subscription && state->subscription->reset();
    state->unsubscribed = removed;
    log_lifecycle_event("unsubscribed", state->editor_kind, state->editor_frame, state->observer_token, selection_count,
                        state->callback_count, state->callbacks_after_unsubscribe, state->unsubscribed, removed);
}

/**
 * @brief Validate the observer capabilities and prepare stable callback storage.
 *
 * @param host Process-lifetime KUA host descriptor supplied by the loader.
 *
 * @return Nonzero to accept the extension; zero when the required capability
 * table is unavailable or callback storage cannot be reserved.
 *
 * @example examples/cpp/selection_subscription_extension.cpp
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
 * @example examples/cpp/selection_subscription_extension.cpp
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
        state->subscription.emplace(
            kua::observe_selection(g_host, context->editor_window, &on_selection_changed, state.get()));
        if (!*state->subscription) {
            log_lifecycle_event("subscription-failed", state->editor_kind, state->editor_frame, 0, -1, 0, 0, false,
                                false);
            return;
        }

        state->observer_token = state->subscription->handle();
        const auto* stable_state = state.get();
        g_observers.push_back(std::move(state));
        log_lifecycle_event("subscribed", stable_state->editor_kind, stable_state->editor_frame,
                            stable_state->observer_token, -1, 0, 0, false, true);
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
 * @details A frame normally revokes its observer when close begins. An observer
 * that already unregistered from its selection callback is empty here and reset()
 * succeeds idempotently. If close is later vetoed before this callback runs,
 * the optional owner must be destroyed and re-emplaced around a fresh
 * observe_selection() call; do not move-assign into the stale token.
 * Callback state remains alive until this function has confirmed the token is
 * empty and the callback dispatch stack has unwound.
 *
 * @example examples/cpp/selection_subscription_extension.cpp
 */
void shutdown()
{
    for (const auto& state : g_observers) {
        const bool removed = !state->subscription || state->subscription->reset();
        state->unsubscribed = state->unsubscribed || removed;
        log_lifecycle_event("shutdown", state->editor_kind, state->editor_frame, state->observer_token, -1,
                            state->callback_count, state->callbacks_after_unsubscribe, state->unsubscribed, removed);
    }

    g_observers.clear();
    g_host = nullptr;
}

} // namespace

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, shutdown);

#include <kicad_unstable_api/kua.hpp>

#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace
{

constexpr std::uint64_t kWindowHandle = UINT64_C(0x1020304050607080);

std::uint64_t g_expected_handle = kWindowHandle;
void* g_native_window{};
int g_resolution_calls{};
std::uint64_t g_reverse_handle{};
std::uint32_t g_reverse_calls{};

std::uint64_t resolve_native_handle(void* native_window)
{
    ++g_reverse_calls;
    return native_window == g_native_window ? g_reverse_handle : 0;
}

void* resolve_native_window(std::uint64_t handle)
{
    ++g_resolution_calls;
    return handle == g_expected_handle ? g_native_window : nullptr;
}

constexpr std::uint64_t kEditorFrameHandle = UINT64_C(0x8877665544332211);
constexpr std::uint64_t kObserverToken = UINT64_C(0x1122334455667788);
int g_observe_calls{};
int g_unobserve_calls{};
bool g_fail_unobserve_once{};
std::uint64_t g_host_revoked_token{};
std::uint64_t g_observed_frame{};
KUA_UiSelectionEventCallback g_registered_callback{};
void* g_registered_user_data{};

void on_selection_changed(std::uint64_t, std::uint32_t, std::int32_t, void*) {}

std::uint64_t observe_selection(std::uint64_t editor_frame, KUA_UiSelectionEventCallback callback, void* user_data)
{
    ++g_observe_calls;
    g_observed_frame = editor_frame;
    g_registered_callback = callback;
    g_registered_user_data = user_data;
    return kObserverToken + static_cast<std::uint64_t>(g_observe_calls);
}

std::int32_t unobserve_selection(std::uint64_t observer_token)
{
    if (observer_token == g_host_revoked_token)
        return -1;

    if (g_fail_unobserve_once) {
        g_fail_unobserve_once = false;
        return -1;
    }

    ++g_unobserve_calls;
    return observer_token > kObserverToken ? 1 : -1;
}

} // namespace

int main()
{
    KUA_WindowsApi windows{};
    windows.ui_window_get_native_window = &resolve_native_window;
    windows.ui_window_get_handle = &resolve_native_handle;

    KUA_EditorApi editor_api{};
    editor_api.ui_selection_observe = &observe_selection;
    editor_api.ui_selection_unobserve = &unobserve_selection;

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.windows = &windows;
    host.editor = &editor_api;

    std::uintptr_t native_window_storage{};
    g_native_window = &native_window_storage;

    const kua::borrowed_wx_window borrowed(&host, kWindowHandle);
    if (!borrowed || borrowed.handle() != kWindowHandle)
        return 1;

    auto* const expected_window = static_cast<wxWindow*>(g_native_window);
    if (borrowed.get() != expected_window || g_resolution_calls != 1)
        return 2;

    g_reverse_handle = kWindowHandle;
    const auto converted = kua::window_handle_from_native(&host, expected_window);
    if (!converted || converted->value() != kWindowHandle || g_reverse_calls != 1)
        return 11;
    if (kua::window_handle_from_native(&host, nullptr).has_value() || g_reverse_calls != 1)
        return 12;
    std::uintptr_t foreign_storage{};
    if (kua::window_handle_from_native(&host, reinterpret_cast<wxWindow*>(&foreign_storage)).has_value() ||
        g_reverse_calls != 2)
        return 13;
    g_reverse_handle = 0;
    if (kua::window_handle_from_native(&host, expected_window).has_value() || g_reverse_calls != 3)
        return 14;

    KUA_HostApi wrong_version_host = host;
    wrong_version_host.abi_version = 0;
    if (kua::window_handle_from_native(&wrong_version_host, expected_window).has_value() || g_reverse_calls != 3)
        return 15;
    KUA_WindowsApi no_reverse_api{};
    KUA_HostApi no_reverse_host{};
    no_reverse_host.abi_version = KUA_EXTENSION_ABI_V1;
    no_reverse_host.windows = &no_reverse_api;
    if (kua::window_handle_from_native(&no_reverse_host, expected_window).has_value())
        return 16;

    // Resolution is deliberately repeated instead of caching a raw wxWindow*.
    if (borrowed.get() != expected_window || g_resolution_calls != 2)
        return 3;

    KUA_EditorContext context{};
    context.editor_kind = KUA_EDITOR_SCHEMATIC;
    context.editor_window = kWindowHandle;
    const auto from_context = kua::editor_window(&host, &context);
    if (!from_context || from_context.handle() != kWindowHandle)
        return 4;
    if (from_context.get() != expected_window || g_resolution_calls != 3)
        return 5;

    // Once the host revokes the handle, a stored wrapper resolves to nullptr.
    g_native_window = nullptr;
    if (borrowed.get() != nullptr || g_resolution_calls != 4)
        return 6;

    // bool tests whether the wrapper carries a token, not whether it is still live.
    if (!borrowed)
        return 7;

    const auto empty_context = kua::editor_window(&host, nullptr);
    if (empty_context || empty_context.handle() != 0 || empty_context.get() != nullptr)
        return 8;
    if (g_resolution_calls != 4)
        return 9;

    KUA_HostApi host_without_windows{};
    const kua::borrowed_wx_window no_host_window_api(&host_without_windows, kWindowHandle);
    if (no_host_window_api || no_host_window_api.get() != nullptr)
        return 10;

    static_assert(!std::is_copy_constructible_v<kua::selection_subscription>);
    static_assert(!std::is_copy_assignable_v<kua::selection_subscription>);
    static_assert(std::is_move_constructible_v<kua::selection_subscription>);
    static_assert(std::is_move_assignable_v<kua::selection_subscription>);

    int callback_state = 42;
    {
        auto subscription = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        if (!subscription || subscription.handle() != kObserverToken + 1 || g_observe_calls != 1)
            return 11;
        if (g_observed_frame != kEditorFrameHandle || g_registered_callback != &on_selection_changed ||
            g_registered_user_data != &callback_state)
            return 12;

        kua::selection_subscription moved(std::move(subscription));
        if (subscription || !moved || moved.handle() != kObserverToken + 1)
            return 13;
        if (!moved.reset() || moved || moved.handle() != 0 || g_unobserve_calls != 1)
            return 14;
    }

    // Destruction automatically removes a still-live observer.
    {
        auto subscription = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        if (!subscription || subscription.handle() != kObserverToken + 2)
            return 15;
    }
    if (g_unobserve_calls != 2)
        return 16;

    // release() transfers the token and deliberately suppresses RAII unsubscription.
    std::uint64_t released_token{};
    {
        auto subscription = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        released_token = subscription.release();
        if (released_token != kObserverToken + 3 || subscription || subscription.handle() != 0)
            return 17;
    }
    if (g_unobserve_calls != 2)
        return 18;
    if (host.editor->ui_selection_unobserve(released_token) != 1 || g_unobserve_calls != 3)
        return 19;

    // Move assignment first releases the destination token, then adopts the source.
    {
        auto destination = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        auto source = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        const auto source_token = source.handle();
        const int before_move_assignment = g_unobserve_calls;
        destination = std::move(source);
        if (source || !destination || destination.handle() != source_token ||
            g_unobserve_calls != before_move_assignment + 1)
            return 20;
    }
    if (g_unobserve_calls != 5)
        return 21;

    // A failed reset keeps the token so a GUI-thread retry can remove it.
    {
        auto subscription = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        const auto token = subscription.handle();
        const int before_retry = g_unobserve_calls;
        if (!subscription || token == 0)
            return 27;

        g_fail_unobserve_once = true;
        if (subscription.reset())
            return 28;
        if (!subscription || subscription.handle() != token || g_unobserve_calls != before_retry)
            return 29;
        if (!subscription.reset() || subscription || g_unobserve_calls != before_retry + 1)
            return 30;
    }

    // Move assignment leaves both owners intact when the destination cannot reset.
    {
        auto destination = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        auto source = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        const auto destination_token = destination.handle();
        const auto source_token = source.handle();
        const int before_failed_move = g_unobserve_calls;

        g_fail_unobserve_once = true;
        destination = std::move(source);
        if (!destination || !source || destination.handle() != destination_token || source.handle() != source_token ||
            g_unobserve_calls != before_failed_move)
            return 31;
        if (!destination.reset() || !source.reset() || g_unobserve_calls != before_failed_move + 2)
            return 32;
    }

    // Frame close revokes the host token before the close can be vetoed.
    // reset() must retain that stale token on failure; optional::emplace then
    // destroys the old wrapper and constructs a fresh owner with a new token.
    {
        std::optional<kua::selection_subscription> subscription;
        subscription.emplace(kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state));
        const auto stale_token = subscription->handle();
        const int before_close_veto = g_unobserve_calls;
        if (!*subscription || stale_token == 0)
            return 33;

        g_host_revoked_token = stale_token;
        if (subscription->reset())
            return 34;
        if (!*subscription || subscription->handle() != stale_token || g_unobserve_calls != before_close_veto)
            return 35;

        auto replacement = kua::observe_selection(&host, kEditorFrameHandle, &on_selection_changed, &callback_state);
        const auto replacement_token = replacement.handle();
        if (!replacement || replacement_token == 0 || replacement_token == stale_token)
            return 36;

        // optional::emplace ends the stale wrapper's lifetime before taking ownership.
        subscription.emplace(std::move(replacement));
        if (!*subscription || subscription->handle() != replacement_token || replacement)
            return 37;

        g_host_revoked_token = 0;
        if (!subscription->reset() || *subscription || g_unobserve_calls != before_close_veto + 1)
            return 38;
    }

    KUA_HostApi host_without_editor_api{};
    if (kua::observe_selection(&host_without_editor_api, kEditorFrameHandle, &on_selection_changed, &callback_state))
        return 22;

    KUA_EditorApi editor_without_unobserve{};
    editor_without_unobserve.ui_selection_observe = &observe_selection;
    KUA_HostApi host_without_unobserve{};
    host_without_unobserve.editor = &editor_without_unobserve;

    const int observe_calls_before_missing_unobserve = g_observe_calls;
    if (kua::observe_selection(&host_without_unobserve, kEditorFrameHandle, &on_selection_changed, &callback_state))
        return 23;
    if (g_observe_calls != observe_calls_before_missing_unobserve)
        return 24;

    // The public adopting constructor also refuses ownership without unobserve.
    kua::selection_subscription not_adopted(&host_without_unobserve, kObserverToken + 99);
    if (not_adopted || not_adopted.handle() != 0 || !not_adopted.reset())
        return 25;

    if (kua::observe_selection(&host, kEditorFrameHandle, nullptr, &callback_state) ||
        g_observe_calls != observe_calls_before_missing_unobserve)
        return 26;
    return 0;
}

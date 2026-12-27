#include <kicad_unstable_api/gui_callback_adapter.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

static_assert(std::is_same_v<KUA_GuiCallback, void (*)(void*)>);

namespace
{
KUA_Status g_fake_post_result = KUA_STATUS_OK;
KUA_GuiCallback g_queued_callback{};
void* g_queued_user_data{};
std::uint32_t g_post_calls{};

KUA_Status fake_post_to_gui(KUA_GuiCallback callback, void* user_data)
{
    ++g_post_calls;
    g_queued_callback = callback;
    g_queued_user_data = user_data;
    return g_fake_post_result;
}

void raw_gui_callback(void* user_data)
{
    auto* call_count = static_cast<int*>(user_data);
    if (call_count)
        ++*call_count;
}
} // namespace

int main()
{
    int call_count = 0;
    auto normal = kua::make_gui_callback_adapter([&call_count] { ++call_count; });
    static_assert(!std::is_copy_constructible_v<decltype(normal)>);
    static_assert(!std::is_copy_assignable_v<decltype(normal)>);
    static_assert(!std::is_move_constructible_v<decltype(normal)>);
    static_assert(!std::is_move_assignable_v<decltype(normal)>);

    KUA_GuiCallback callback = normal.callback();
    void* user_data = normal.user_data();
    if (!callback || !user_data || normal.has_exception())
        return 1;

    callback(user_data);
    if (call_count != 1 || normal.has_exception() || normal.take_exception())
        return 2;

    // A defensive null user-data call is a no-op and must not unwind.
    callback(nullptr);
    if (call_count != 1 || normal.has_exception())
        return 3;

    int throw_count = 0;
    auto throwing = kua::make_gui_callback_adapter([&throw_count] {
        ++throw_count;
        throw std::runtime_error("extension callback failure");
    });
    KUA_GuiCallback throwing_callback = throwing.callback();

    // This call must return normally: the exception is caught inside the C callback
    // trampoline.
    throwing_callback(throwing.user_data());
    if (throw_count != 1 || !throwing.has_exception())
        return 4;

    std::exception_ptr captured = throwing.take_exception();
    if (!captured || throwing.has_exception())
        return 5;

    bool caught_expected = false;
    try {
        std::rethrow_exception(captured);
    } catch (const std::runtime_error& error) {
        caught_expected = std::string(error.what()) == "extension callback failure";
    } catch (...) {
        return 6;
    }
    if (!caught_expected)
        return 7;

    // When multiple invocations fail, the first pending exception is preserved until
    // taken.
    throwing_callback(throwing.user_data());
    throwing_callback(throwing.user_data());
    if (throw_count != 3 || !throwing.has_exception())
        return 8;
    captured = throwing.take_exception();
    if (!captured || throwing.has_exception() || throwing.take_exception())
        return 9;

    // The adapter can be reused after the extension retrieves the previous failure.
    bool recovered = false;
    auto recoverable = kua::make_gui_callback_adapter([&recovered] { recovered = true; });
    recoverable.callback()(recoverable.user_data());
    if (!recovered || recoverable.has_exception())
        return 10;

    // The Dispatch facade borrows the optional table from a v1 host.
    kua::dispatch_client null_dispatch(nullptr);
    if (null_dispatch.available() ||
        null_dispatch.post(static_cast<KUA_GuiCallback>(nullptr), nullptr) != kua::dispatch_result::unavailable)
        return 11;

    KUA_DispatchApi empty_dispatch_api{};
    KUA_HostApi missing_dispatch_host{};
    missing_dispatch_host.abi_version = KUA_EXTENSION_ABI_V1;
    kua::dispatch_client missing_dispatch(&missing_dispatch_host);
    if (missing_dispatch.available() ||
        missing_dispatch.post(static_cast<KUA_GuiCallback>(nullptr), nullptr) != kua::dispatch_result::unavailable)
        return 12;

    KUA_HostApi wrong_version_host{};
    wrong_version_host.abi_version = 0;
    wrong_version_host.dispatch = &empty_dispatch_api;
    kua::dispatch_client wrong_version(&wrong_version_host);
    if (wrong_version.available())
        return 13;

    KUA_DispatchApi dispatch_api{};
    dispatch_api.post_to_gui = &fake_post_to_gui;
    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.dispatch = &dispatch_api;
    kua::dispatch_client dispatch(&host);
    if (!dispatch.available())
        return 14;

    int queued_call_count = 0;
    auto queued_adapter = kua::make_gui_callback_adapter([&queued_call_count] { ++queued_call_count; });
    g_fake_post_result = KUA_STATUS_OK;
    const auto queued = dispatch.post(queued_adapter);
    if (queued != kua::dispatch_result::queued || g_post_calls != 1 || g_queued_callback != queued_adapter.callback() ||
        g_queued_user_data != queued_adapter.user_data() || queued_call_count != 0)
        return 15;

    // The fake host captures but does not invoke callbacks inline. Delivery is a
    // separate event-loop action, and the adapter remains owned by this scope.
    g_queued_callback(g_queued_user_data);
    if (queued_call_count != 1 || queued_adapter.has_exception())
        return 16;

    g_fake_post_result = KUA_STATUS_INVALID_ARGUMENT;
    const auto invalid_argument = dispatch.post(nullptr, nullptr);
    if (invalid_argument != kua::dispatch_result::invalid_argument || g_post_calls != 2 || queued_call_count != 1)
        return 17;

    g_fake_post_result = KUA_STATUS_UNAVAILABLE;
    const auto unavailable_result = dispatch.post(queued_adapter);
    if (unavailable_result != kua::dispatch_result::unavailable || g_post_calls != 3 || queued_call_count != 1)
        return 18;

    g_fake_post_result = KUA_STATUS_SHUTTING_DOWN;
    const auto shutting_down = dispatch.post(queued_adapter);
    if (shutting_down != kua::dispatch_result::shutting_down || g_post_calls != 4 || queued_call_count != 1)
        return 19;

    g_fake_post_result = KUA_STATUS_INTERNAL_ERROR;
    const auto internal_error = dispatch.post(queued_adapter);
    if (internal_error != kua::dispatch_result::internal_error || g_post_calls != 5 || queued_call_count != 1)
        return 20;

    g_fake_post_result = KUA_STATUS_NOT_FOUND;
    const auto unexpected_defined = dispatch.post(queued_adapter);
    if (unexpected_defined != kua::dispatch_result::unexpected_status || g_post_calls != 6 || queued_call_count != 1)
        return 21;

    g_fake_post_result = 1;
    const auto unexpected_legacy = dispatch.post(queued_adapter);
    if (unexpected_legacy != kua::dispatch_result::unexpected_status || g_post_calls != 7 || queued_call_count != 1)
        return 22;

    g_fake_post_result = -99;
    const auto unexpected_unknown = dispatch.post(queued_adapter);
    if (unexpected_unknown != kua::dispatch_result::unexpected_status || g_post_calls != 8 || queued_call_count != 1)
        return 23;

    // The raw callback overload preserves the callback and user-data addresses.
    int raw_call_count = 0;
    g_fake_post_result = KUA_STATUS_OK;
    if (dispatch.post(&raw_gui_callback, &raw_call_count) != kua::dispatch_result::queued || g_post_calls != 9 ||
        g_queued_callback != &raw_gui_callback || g_queued_user_data != &raw_call_count || raw_call_count != 0)
        return 24;
    g_queued_callback(g_queued_user_data);
    if (raw_call_count != 1)
        return 25;

    return 0;
}

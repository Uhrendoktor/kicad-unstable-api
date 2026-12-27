#include <kicad_unstable_api/kua.hpp>

#include <cstdint>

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

} // namespace

int main()
{
    KUA_WindowsApi windows{};
    windows.ui_window_get_native_window = &resolve_native_window;
    windows.ui_window_get_handle = &resolve_native_handle;

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.windows = &windows;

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

    return 0;
}

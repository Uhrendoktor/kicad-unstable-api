#include "ui_handle_registry.h"

#include <cstdlib>
#include <iostream>

namespace
{

[[noreturn]] void fail(const char* message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
}

void check(bool condition, const char* message)
{
    if (!condition)
        fail(message);
}

} // namespace

int main()
{
    using kua::proxy_internal::UiHandleKind;
    using kua::proxy_internal::UiHandleRegistry;

    struct FrameTag
    {
        int value{};
    };

    UiHandleRegistry registry;
    wxWindow window;
    wxWindow owner_window;
    wxWindow competing_owner_window;
    wxWindow replacement_window;
    wxSizer sizer;
    FrameTag frame;
    FrameTag other_frame;

    check(registry.register_handle(nullptr, UiHandleKind::Window, &frame, &owner_window) == 0,
          "null pointers must not receive handles");
    check(registry.find(0, UiHandleKind::Window) == nullptr, "zero is not a valid registered handle");

    const std::uint64_t window_handle = registry.register_handle(&window, UiHandleKind::Window, &frame, nullptr);
    check(window_handle == 1, "the first registered handle must use the first nonzero token");

    auto* entry = registry.find(window_handle, UiHandleKind::Window);
    check(entry != nullptr, "registered handles must be found using their matching kind");
    check(entry->pointer == &window && entry->frame == &frame && entry->owner_window == nullptr,
          "new entries must preserve their pointer, frame and optional owner");

    const std::uint64_t duplicate_handle =
        registry.register_handle(&window, UiHandleKind::Window, &other_frame, &owner_window);
    check(duplicate_handle == window_handle, "registering the same pointer and kind must be idempotent");
    entry = registry.find(window_handle, UiHandleKind::Window);
    check(entry != nullptr && entry->frame == &frame && entry->owner_window == &owner_window,
          "duplicate registration must preserve established frame identity and backfill a missing owner");

    const std::uint64_t conflicting_owner_duplicate =
        registry.register_handle(&window, UiHandleKind::Window, &other_frame, &competing_owner_window);
    check(conflicting_owner_duplicate == window_handle,
          "duplicate registration with a different owner must keep the original token");
    entry = registry.find(window_handle, UiHandleKind::Window);
    check(entry != nullptr && entry->frame == &frame && entry->owner_window == &owner_window,
          "duplicate registration must not replace an established frame or owner window");

    const std::uint64_t same_pointer_different_kind =
        registry.register_handle(&window, UiHandleKind::Menu, &frame, &owner_window);
    check(same_pointer_different_kind != window_handle,
          "registering one pointer under a different kind must allocate a distinct handle");
    check(registry.find(same_pointer_different_kind, UiHandleKind::Menu) != nullptr,
          "a pointer registered under a distinct kind must resolve by that kind");

    const std::uint64_t sizer_handle = registry.register_handle(&sizer, UiHandleKind::Sizer, &frame, &owner_window);
    check(sizer_handle != window_handle && sizer_handle != same_pointer_different_kind,
          "different native objects must receive different tokens");
    check(registry.find(sizer_handle, UiHandleKind::Sizer) != nullptr,
          "sizer handles must resolve using the matching kind");
    check(registry.find(window_handle, UiHandleKind::Sizer) == nullptr, "a window token must not resolve as a sizer");
    check(registry.find(sizer_handle, UiHandleKind::Window) == nullptr, "a sizer token must not resolve as a window");
    check(registry.find_window(window_handle) == &window, "window lookup must return the registered wxWindow");
    check(registry.find_window(sizer_handle) == nullptr, "window lookup must reject non-window handles");

    const std::uint64_t allocated = registry.allocate_token();
    check(allocated == 4, "standalone tokens must share the same monotonic ID space");

    registry.entries().erase(window_handle);
    check(registry.find(window_handle, UiHandleKind::Window) == nullptr, "an erased token must no longer resolve");
    check(registry.find_window(window_handle) == nullptr, "erased window tokens must be stale");

    const std::uint64_t replacement_handle =
        registry.register_handle(&replacement_window, UiHandleKind::Window, &frame, &owner_window);
    check(replacement_handle == 5 && replacement_handle != window_handle &&
              replacement_handle != same_pointer_different_kind,
          "tokens must never be reused after a handle is invalidated");
    check(registry.find_window(replacement_handle) == &replacement_window,
          "a replacement object must resolve only through its new token");

    std::cout << "PASS: UI handle registry token, kind, duplicate-registration and stale-handle contracts.\n";
    return 0;
}

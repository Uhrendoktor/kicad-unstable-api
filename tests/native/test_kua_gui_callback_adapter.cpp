#include <kicad_unstable_api/gui_callback_adapter.hpp>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <type_traits>

static_assert(std::is_same_v<KUA_GuiCallback, void (*)(void*)>);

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

    return 0;
}
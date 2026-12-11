#include "callback_guard.h"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
int g_void_callback_count = 0;

[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

void check(bool condition, const std::string& message)
{
    if (!condition)
        fail(message);
}

void successful_void_callback() { ++g_void_callback_count; }

void throwing_void_callback() { throw std::runtime_error("expected void callback failure"); }

void throwing_nonstandard_callback() { throw 17; }

int successful_value_callback(int value) { return value * 2; }

int throwing_value_callback() { throw std::runtime_error("expected value callback failure"); }
} // namespace

int main()
{
    using VoidCallback = void (*)();
    VoidCallback null_callback = nullptr;

    kua::proxy_internal::detail::invoke_extension_callback("successful void callback", &successful_void_callback);
    check(g_void_callback_count == 1, "successful void callback was not invoked");

    // Neither standard nor non-standard exceptions may escape the host wrapper.
    kua::proxy_internal::detail::invoke_extension_callback("throwing void callback", &throwing_void_callback);
    kua::proxy_internal::detail::invoke_extension_callback("throwing non-standard callback",
                                                           &throwing_nonstandard_callback);
    check(g_void_callback_count == 1, "throwing callback changed successful callback state");

    const int value = kua::proxy_internal::detail::invoke_extension_callback("successful value callback",
                                                                             &successful_value_callback, 21);
    check(value == 42, "successful value callback result was changed");

    const int failure_value =
        kua::proxy_internal::detail::invoke_extension_callback("throwing value callback", &throwing_value_callback);
    check(failure_value == 0, "throwing value callback did not receive a zero fallback");

    kua::proxy_internal::detail::invoke_extension_callback("null callback", null_callback);
    std::cout << "PASS: extension callback exceptions are contained and value callbacks use safe fallbacks.\n";
    return 0;
}

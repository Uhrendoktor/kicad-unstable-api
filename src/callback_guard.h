#pragma once

#include <cstdio>
#include <exception>
#include <type_traits>
#include <utility>

namespace kua::proxy_internal::detail
{

inline void report_extension_callback_exception(const char* callback_name, const char* message) noexcept
{
    std::fprintf(stderr, "[kicad-unstable-api] Extension callback '%s' threw: %s\n",
                 callback_name ? callback_name : "<unnamed>", message ? message : "<unknown exception>");
    std::fflush(stderr);
}

// Invoke an extension callback without allowing C++ exceptions to escape into
// KiCad, wxWidgets event dispatch, or the host's C ABI. A value-returning
// callback receives its value-initialized fallback on failure (0 for the
// integer callbacks used by KUA); void notifications are simply contained.
template <typename Callback, typename... Args>
auto invoke_extension_callback(const char* callback_name, Callback callback, Args&&... args) noexcept
    -> decltype(callback(std::forward<Args>(args)...))
{
    using Result = decltype(callback(std::forward<Args>(args)...));
    static_assert(std::is_pointer_v<Callback> && std::is_function_v<std::remove_pointer_t<Callback>>,
                  "Extension callbacks must be plain C function pointers");

    if (!callback)
    {
        if constexpr (std::is_void_v<Result>)
            return;
        else
            return Result{};
    }

    try
    {
        if constexpr (std::is_void_v<Result>)
        {
            callback(std::forward<Args>(args)...);
            return;
        }
        else
        {
            return callback(std::forward<Args>(args)...);
        }
    }
    catch (const std::exception& error)
    {
        report_extension_callback_exception(callback_name, error.what());
    }
    catch (...)
    {
        report_extension_callback_exception(callback_name, "<non-standard exception>");
    }

    if constexpr (!std::is_void_v<Result>)
        return Result{};
}

} // namespace kua::proxy_internal::detail

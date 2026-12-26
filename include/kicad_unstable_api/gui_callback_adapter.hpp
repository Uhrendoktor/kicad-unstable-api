#ifndef KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP
#define KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP

/**
 * @file gui_callback_adapter.hpp
 * @brief Exception-contained adapter for C++ callables passed as KUA GUI callbacks.
 *
 * @details The adapter provides a C-compatible KUA_GuiCallback trampoline.
 * Exceptions thrown by the extension callable are caught before control
 * returns to the host and can be retrieved later with take_exception().
 *
 * @see KUA_GuiCallback
 * @example tests/native/test_kua_gui_callback_adapter.cpp
 */

#include <kicad_unstable_api/extension_api.h>

#include <exception>
#include <functional>
#include <type_traits>
#include <utility>

namespace kua
{

/**
 * @brief Stable-address, exception-contained adapter for one no-argument C++ callable.
 * @ingroup kua_cpp_sdk
 * @see KUA_GuiCallback
 * @see KUA_DispatchApi
 *
 * @tparam Callable A callable invocable as `Callable&()`.
 *
 * @details The adapter is neither copyable nor movable because its address
 * is passed to the host as callback user data. Keep it alive until the host
 * binding has been explicitly removed or its owning editor has been destroyed.
 *
 * Callback invocations are expected on the KUA GUI thread. The adapter does
 * not add locking; do not invoke it concurrently or call take_exception()
 * from another thread.
 */
template <typename Callable> class gui_callback_adapter final
{
    static_assert(std::is_invocable_v<Callable&>, "KUA GUI callback callable must be invocable with no arguments");

  public:
    /**
     * @brief Store the callable whose exceptions will be contained.
     *
     * @param callable Callable object invoked by the static C ABI trampoline.
     */
    explicit gui_callback_adapter(Callable callable) noexcept(std::is_nothrow_move_constructible_v<Callable>)
        : m_callable(std::move(callable))
    {}

    gui_callback_adapter(const gui_callback_adapter&) = delete;
    gui_callback_adapter& operator=(const gui_callback_adapter&) = delete;
    gui_callback_adapter(gui_callback_adapter&&) = delete;
    gui_callback_adapter& operator=(gui_callback_adapter&&) = delete;

    /** @brief Return the C-compatible exception-contained callback function pointer. */
    [[nodiscard]] KUA_GuiCallback callback() const noexcept { return &invoke; }

    /** @brief Return this stable adapter address as the callback's user-data pointer. */
    [[nodiscard]] void* user_data() noexcept { return this; }

    /**
     * @brief Test whether an invocation has stored an exception.
     *
     * @return True when a callback exception is available from take_exception().
     */
    [[nodiscard]] bool has_exception() const noexcept { return static_cast<bool>(m_exception); }

    /**
     * @brief Retrieve and clear the first exception captured by the trampoline.
     *
     * @return The captured exception, or an empty exception_ptr when no
     * callback invocation has failed since the previous retrieval.
     *
     * @details The first exception is retained until retrieved; later failures
     * do not replace it. The caller may rethrow or translate it after control
     * has returned from the C ABI callback.
     */
    [[nodiscard]] std::exception_ptr take_exception() noexcept
    {
        return std::exchange(m_exception, std::exception_ptr{});
    }

  private:
    static void invoke(void* user_data) noexcept
    {
        auto* self = static_cast<gui_callback_adapter*>(user_data);
        if (!self)
            return;

        try {
            std::invoke(self->m_callable);
        } catch (...) {
            if (!self->m_exception)
                self->m_exception = std::current_exception();
        }
    }

    Callable m_callable;
    std::exception_ptr m_exception;
};

/**
 * @brief Construct a non-copyable GUI callback adapter with type deduction.
 *
 * @param callable Callable to invoke on each host callback.
 * @return A stable-address adapter. Store the returned object in a variable
 * whose lifetime extends until callback unbinding or editor destruction.
 */
template <typename Callable> [[nodiscard]] auto make_gui_callback_adapter(Callable&& callable)
{
    using callable_type = std::decay_t<Callable>;
    return gui_callback_adapter<callable_type>(std::forward<Callable>(callable));
}

} // namespace kua

#endif // KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP
#ifndef KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP
#define KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP

/**
 * @file gui_callback_adapter.hpp
 * @brief Exception-contained C++ callbacks and typed deferred GUI dispatch.
 *
 * @details gui_callback_adapter provides a C-compatible KUA_GuiCallback
 * trampoline. dispatch_client queues that adapter through the worker-to-GUI
 * KUA_DispatchApi capability. Queue acceptance is reported separately from
 * callback completion, and callbacks are never invoked inline. The adapter
 * is non-owning from the host's point of view: its stable address must remain
 * valid until delivery or host shutdown has made further delivery impossible.
 *
 * @see KUA_GuiCallback
 * @see KUA_DispatchApi
 * @example tests/native/test_kua_gui_callback_adapter.cpp
 */

/**
 * @page kua_cpp_gui_dispatch C++ worker-to-GUI dispatch
 * @brief Queue an exception-contained C++ callable on the editor GUI thread.
 *
 * Construct dispatch_client from the process-lifetime KUA_HostApi descriptor.
 * It borrows the optional KUA_DispatchApi table selected by ABI v1. A
 * dispatch_result::queued result means that the host accepted the callback
 * into its event queue; it does not mean that the callback has run.
 * invalid_argument, unavailable, shutting_down and internal_error preserve
 * the corresponding KUA_Status outcomes; unexpected_status reports a value
 * outside the result domain defined for this operation.
 *
 * The overload taking gui_callback_adapter queues its stable C trampoline and
 * the adapter's address as user_data. Keep that adapter alive and at the same
 * address until it has run or shutdown has made further delivery impossible.
 * The host does not copy, own or cancel extension user_data. A queued callback
 * may be suppressed during shutdown and there is no cancellation token.
 * Exceptions thrown by the callable are contained by the adapter and can be
 * retrieved with take_exception() after callback delivery.
 *
 * @see KUA_DispatchApi
 * @see KUA_GuiCallback
 * @see kua::dispatch_client
 * @see kua::dispatch_result
 * @see gui_callback_adapter
 * @see tests/native/test_kua_gui_callback_adapter.cpp
 */

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <exception>
#include <functional>
#include <type_traits>
#include <utility>

namespace kua
{

/**
 * @brief Stable-address, exception-contained adapter for one no-argument C++ callable.
 *
 * @tparam Callable A callable invocable as `Callable&()`.
 *
 * @details The adapter is neither copyable nor movable because its address
 * is passed to the host as callback user data. Keep it alive until the host
 * binding has been explicitly removed or its owning editor has been destroyed.
 *
 * Callback invocations are expected on the KUA GUI thread. The adapter does
 * not add locking; do not invoke it concurrently. Call has_exception() and
 * take_exception() only after callback delivery has returned and on the
 * owning KUA GUI thread.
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
     *
     * @details This reads the adapter's unsynchronized exception state. Call
     * only after callback delivery has returned and on the owning KUA GUI
     * thread.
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
     * has returned from the C ABI callback. Call this only after callback
     * delivery has returned and on the owning KUA GUI thread.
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

/**
 * @brief Outcome of a request to queue work on the editor GUI thread.
 *
 * @details queued means the host accepted the callback, not that it has
 * completed. The remaining values preserve the relevant KUA_Status failures
 * for this operation. unexpected_status is returned for a valid KUA_Status
 * value that is not part of this operation's documented result domain.
 * @see KUA_DispatchApi::post_to_gui
 * @see kua_cpp_gui_dispatch
 */
enum class dispatch_result : std::uint8_t
{
    /** @brief The host accepted the callback for later GUI-thread delivery. */
    queued,
    /** @brief The callback pointer was NULL. */
    invalid_argument,
    /** @brief The host descriptor, dispatch callback or wx event loop is unavailable. */
    unavailable,
    /** @brief The host has disabled GUI dispatch during shutdown. */
    shutting_down,
    /** @brief The host could not queue the event because of an internal failure. */
    internal_error,
    /** @brief The host returned a status outside the documented Dispatch result domain. */
    unexpected_status
};

/**
 * @brief Non-owning C++ client for deferred worker-to-GUI callback dispatch.
 *
 * @details The client borrows the immutable process-lifetime dispatch table
 * from a v1 KUA_HostApi descriptor. It owns neither the table nor callback
 * user_data. post() is asynchronous: success confirms queue acceptance only.
 * A queued callback may be suppressed when GUI dispatch is disabled during
 * shutdown; the API has no cancellation token. Keep callback state alive
 * until delivery or until host shutdown makes further delivery impossible.
 * @see KUA_DispatchApi
 * @see kua_cpp_gui_dispatch
 */
class dispatch_client final
{
  public:
    /**
     * @brief Borrow the optional Dispatch capability from an ABI v1 host.
     *
     * @param host Process-lifetime host descriptor supplied to extension initialization.
     * @details A null descriptor or a descriptor with an unsupported ABI
     * version creates an unavailable client. The dispatch table itself is
     * optional in ABI v1 and is not independently versioned.
     * @see KUA_HostApi
     */
    explicit dispatch_client(const KUA_HostApi* host) noexcept
        : m_dispatch(host && host->abi_version == KUA_EXTENSION_ABI_V1 ? host->dispatch : nullptr)
    {}

    /**
     * @brief Test whether the host supplied the deferred dispatch callback.
     *
     * @return True when the borrowed table and post_to_gui function are both
     * non-null; false when dispatch is unavailable.
     * @see KUA_DispatchApi::post_to_gui
     */
    [[nodiscard]] bool available() const noexcept { return m_dispatch && m_dispatch->post_to_gui; }

    /**
     * @brief Queue a raw C-compatible callback for later GUI-thread delivery.
     *
     * @param callback Non-null KUA callback invoked asynchronously while host
     * GUI dispatch remains enabled.
     * @param user_data Extension-owned context pointer passed unchanged to
     * the callback; the host never copies or owns it.
     * @return queued for KUA_STATUS_OK; invalid_argument, unavailable,
     * shutting_down or internal_error for the corresponding KUA_Status;
     * unavailable when the Dispatch callback is absent; or unexpected_status
     * for a status that is not defined for this operation.
     *
     * @details The callback is not invoked inline. A queued result does not
     * prove completion. Keep user_data alive until callback delivery or until
     * shutdown has made further delivery impossible.
     * @see KUA_DispatchApi::post_to_gui
     */
    [[nodiscard]] dispatch_result post(KUA_GuiCallback callback, void* user_data) const noexcept
    {
        if (!available())
            return dispatch_result::unavailable;

        const KUA_Status result = m_dispatch->post_to_gui(callback, user_data);
        switch (result) {
        case KUA_STATUS_OK:
            return dispatch_result::queued;
        case KUA_STATUS_INVALID_ARGUMENT:
            return dispatch_result::invalid_argument;
        case KUA_STATUS_UNAVAILABLE:
            return dispatch_result::unavailable;
        case KUA_STATUS_SHUTTING_DOWN:
            return dispatch_result::shutting_down;
        case KUA_STATUS_INTERNAL_ERROR:
            return dispatch_result::internal_error;
        default:
            return dispatch_result::unexpected_status;
        }
    }

    /**
     * @brief Queue an exception-contained C++ callback adapter.
     *
     * @tparam Callable Callable type stored by the adapter.
     * @param callback Non-copyable, stable-address adapter that must outlive
     * the queued callback or host revocation during shutdown.
     * @return The same queue-acceptance outcomes as the raw callback overload.
     *
     * @details The adapter's C trampoline and its address are passed unchanged
     * to the host. This overload does not transfer ownership or make the
     * adapter movable. Retrieve any captured exception only after delivery.
     * @see gui_callback_adapter
     * @see KUA_DispatchApi::post_to_gui
     */
    template <typename Callable>
    [[nodiscard]] dispatch_result post(gui_callback_adapter<Callable>& callback) const noexcept
    {
        return post(callback.callback(), callback.user_data());
    }

  private:
    const KUA_DispatchApi* m_dispatch{};
};

} // namespace kua

#endif // KICAD_UNSTABLE_API_GUI_CALLBACK_ADAPTER_HPP
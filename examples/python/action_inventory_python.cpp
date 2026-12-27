#include <kicad_unstable_api/native_editor.hpp>
#include <pybind11/pybind11.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>

namespace py = pybind11;

namespace
{
struct blocked_gui_post_state
{
    std::thread worker;
    std::atomic<int> accepted{-1};
    std::atomic<int> invoked{0};
};
} // namespace

/**
 * @file action_inventory_python.cpp
 * @brief Python entry point for the existing KUA native action-inventory example.
 *
 * The C implementation in action_inventory.c exports KUA_GetExtension. This
 * file supplies plugin-specific functions. The build helper generates the
 * CPython entry point and derives the plugin identity from the manifest.
 */

void kua_bind_plugin(py::module_& module)
{
    auto first_accepted = std::make_shared<std::atomic<int>>(-1);
    auto second_accepted = std::make_shared<std::atomic<int>>(-1);
    auto first_called = std::make_shared<std::atomic<int>>(0);
    auto second_called = std::make_shared<std::atomic<int>>(0);
    auto blocked_post = std::make_shared<blocked_gui_post_state>();

    module.def("start_blocked_gui_post", [blocked_post] {
        if (blocked_post->worker.joinable())
            throw std::runtime_error("Previous blocked GUI post was not joined");
        auto context = py::module_::import("kua").attr("current_editor").cast<kua::python_sdk::EditorContext>();
        blocked_post->accepted.store(-1, std::memory_order_relaxed);
        blocked_post->invoked.store(0, std::memory_order_relaxed);
        blocked_post->worker = std::thread([blocked_post, context] {
            const bool accepted = context.post_to_gui([blocked_post] {
                blocked_post->invoked.fetch_add(1, std::memory_order_relaxed);
            });
            blocked_post->accepted.store(accepted ? 1 : 0, std::memory_order_release);
        });
    });

    module.def("finish_blocked_gui_post", [blocked_post] {
        if (blocked_post->worker.joinable())
            blocked_post->worker.join();
        return std::make_pair(blocked_post->accepted.load(std::memory_order_acquire),
                              blocked_post->invoked.load(std::memory_order_acquire));
    });

    // Exercise EditorContext::post_to_gui from two native worker threads.
    // The host fixture deliberately rejects the first dispatch attempt while
    // the second worker is already trying to enqueue its callback.
    module.def("post_competing_gui_callbacks",
               [first_accepted, second_accepted, first_called, second_called]() {
        auto context = py::module_::import("kua").attr("current_editor").cast<kua::python_sdk::EditorContext>();
        first_accepted->store(-1, std::memory_order_relaxed);
        second_accepted->store(-1, std::memory_order_relaxed);
        first_called->store(0, std::memory_order_relaxed);
        second_called->store(0, std::memory_order_relaxed);

        // Start the second post only after the first call has entered the host
        // dispatcher. Its short delay makes the insertion order deterministic.
        std::thread second([context, second_accepted, second_called] {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            const bool accepted = context.post_to_gui([second_called] {
                second_called->fetch_add(1, std::memory_order_relaxed);
            });
            second_accepted->store(accepted ? 1 : 0, std::memory_order_release);
        });

        const bool accepted = context.post_to_gui([first_called] {
            first_called->fetch_add(1, std::memory_order_relaxed);
        });
        first_accepted->store(accepted ? 1 : 0, std::memory_order_release);
        second.join();

        return std::make_pair(first_accepted->load(std::memory_order_acquire),
                              second_accepted->load(std::memory_order_acquire));
    });

    module.def("gui_callback_results", [first_accepted, second_accepted, first_called, second_called] {
        return std::make_tuple(first_accepted->load(std::memory_order_acquire),
                               second_accepted->load(std::memory_order_acquire),
                               first_called->load(std::memory_order_acquire),
                               second_called->load(std::memory_order_acquire));
    });

    module.def("make_handler", [](const py::function& function) {
        auto emit = kua::embedded_python::native_editor::callback(function);
        return py::cpp_function([emit](int value) { return emit(value); });
    });
    auto counter = std::make_shared<std::int64_t>(0);

    module.def("native_api_family", []() { return "native action descriptors"; });
    module.def("native_operation", [](std::int64_t value, std::int64_t offset) { return value + offset; });
    module.def("format_value",
               [](const std::string& prefix, std::int64_t value) { return prefix + ":" + std::to_string(value); });
    module.def("set_counter", [counter](std::int64_t value) { *counter = value; });
    module.def("next_counter", [counter]() { return ++(*counter); });
    module.def("raise_error",
               []() -> std::int64_t { throw std::runtime_error("expected action-inventory example exception"); });
    module.def("shutdown", [counter]() { *counter = -1; });
}

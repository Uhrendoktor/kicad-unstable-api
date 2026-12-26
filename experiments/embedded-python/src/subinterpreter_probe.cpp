#include "plugin_runtime.hpp"

#include <atomic>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#ifndef KUA_WX_PLUGIN_PATH
#error "KUA_WX_PLUGIN_PATH must identify the built wxWidgets example KUA extension."
#endif

#ifndef KUA_SELECTION_PLUGIN_PATH
#error "KUA_SELECTION_PLUGIN_PATH must identify the built selection example KUA extension."
#endif

namespace
{

constexpr const char* kWxPluginId = "org.kicad-unstable-api.examples.cpp-wxwidgets";
constexpr const char* kWxModuleName = "kua_cpp_wxwidgets_example";
constexpr const char* kSelectionPluginId = "org.kicad-unstable-api.examples.cpp-selection-window-api";
constexpr const char* kSelectionModuleName = "kua_cpp_selection_window_api";

void require(bool condition, const std::string& message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Callback>
void run_worker(Callback&& callback, std::atomic<int>& failures)
{
    try {
        callback();
    } catch (const std::exception& error) {
        std::cerr << "worker failed: " << error.what() << '\n';
        failures.fetch_add(1, std::memory_order_relaxed);
    } catch (...) {
        std::cerr << "worker failed with a non-standard exception\n";
        failures.fetch_add(1, std::memory_order_relaxed);
    }
}

void verify_example_plugins()
{
    kua::embedded_python::plugin_runtime runtime;

    runtime.load_plugin(kWxPluginId, kWxModuleName, KUA_WX_PLUGIN_PATH);
    runtime.load_plugin(kSelectionPluginId, kSelectionModuleName, KUA_SELECTION_PLUGIN_PATH);

    require(runtime.plugin_count() == 2, "runtime did not register both existing example plugins");

    // Confirm each Python extension module is the same dual-entry-point binary
    // whose KUA_GetExtension descriptor was loaded first by the native loader.
    require(runtime.call_string(kWxPluginId, "plugin_id") == kWxPluginId,
            "wxWidgets example reported a different extension identity");
    require(runtime.call_string(kSelectionPluginId, "plugin_id") == kSelectionPluginId,
            "selection example reported a different extension identity");

    require(runtime.call_string(kWxPluginId, "native_ui_owner") == "C++/wxWidgets",
            "wxWidgets example module returned the wrong native UI owner");
    require(runtime.call_string(kSelectionPluginId, "native_api_family") == "Eeschema selection and window",
            "selection example module returned the wrong KUA API family");

    require(runtime.call_integer(kWxPluginId, "native_operation", 5) == 22,
            "wxWidgets example native operation returned an incorrect result");
    require(runtime.call_integer(kSelectionPluginId, "native_operation", 5) == 15,
            "selection example native operation returned an incorrect result");

    // The function object and its captured state are created separately by
    // PYBIND11_MODULE in each subinterpreter. They must not be shared.
    require(runtime.call_integer(kWxPluginId, "next_counter") == 1,
            "wxWidgets example did not start with its own module counter");
    require(runtime.call_integer(kSelectionPluginId, "next_counter") == 1,
            "selection example did not start with its own module counter");
    require(runtime.call_integer(kWxPluginId, "next_counter") == 2,
            "wxWidgets example module state did not persist within its interpreter");

    bool python_exception_contained = false;
    try {
        (void)runtime.call_integer(kSelectionPluginId, "raise_error");
    } catch (const std::runtime_error& error) {
        python_exception_contained =
            std::string(error.what()).find("expected example plugin exception") != std::string::npos;
    }
    require(python_exception_contained, "native exception was not translated and contained by the plugin runtime");

    // Exercise both plugin interpreters at once from independent native
    // worker threads. Each callback activates the correct interpreter/GIL;
    // no Python objects or exception objects cross the thread boundary.
    std::atomic<int> failures{};
    constexpr int kCallsPerPlugin = 96;
    std::thread wx_worker([&] {
        run_worker(
            [&] {
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call_integer(kWxPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 3))
                        throw std::runtime_error("wxWidgets example interpreter counter was not sequential");
                }
            },
            failures);
    });
    std::thread selection_worker([&] {
        run_worker(
            [&] {
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call_integer(kSelectionPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 2))
                        throw std::runtime_error("selection example interpreter counter was not sequential");
                }
            },
            failures);
    });

    wx_worker.join();
    selection_worker.join();

    require(failures.load(std::memory_order_relaxed) == 0,
            "concurrent native worker calls failed or crossed plugin interpreter state");
    require(runtime.call_integer(kWxPluginId, "next_counter") == kCallsPerPlugin + 3,
            "wxWidgets example final interpreter counter is incorrect");
    require(runtime.call_integer(kSelectionPluginId, "next_counter") == kCallsPerPlugin + 2,
            "selection example final interpreter counter is incorrect");

    runtime.unload_plugin(kSelectionPluginId);
    require(runtime.plugin_count() == 1, "selection example interpreter did not unload");
    runtime.unload_plugin(kWxPluginId);
    require(runtime.plugin_count() == 0, "wxWidgets example interpreter did not unload");

    std::cout << "PASS existing KUA example plugins: KUA native loading, CPython extension import, "
                 "own-GIL module isolation, concurrent worker calls, exception containment and teardown\n";
}

} // namespace

int main()
{
    try {
        verify_example_plugins();
        std::cout << "PASS embedded CPython KUA plugin runtime integration probe\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL embedded CPython KUA plugin runtime integration probe: " << error.what() << '\n';
        return 1;
    }
}

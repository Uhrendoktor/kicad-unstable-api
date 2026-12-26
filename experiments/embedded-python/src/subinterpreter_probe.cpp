#include "plugin_runtime.hpp"

#include <atomic>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#ifndef KUA_ACTION_PLUGIN_PATH
#error "KUA_ACTION_PLUGIN_PATH must identify the action-inventory example KUA extension."
#endif

#ifndef KUA_SHEET_PLUGIN_PATH
#error "KUA_SHEET_PLUGIN_PATH must identify the schematic-sheet-paths example KUA extension."
#endif

namespace
{

constexpr const char* kActionPluginId = "org.kicad-unstable-api.action-inventory";
constexpr const char* kActionModuleName = "kua_action_inventory";
constexpr const char* kSheetPluginId = "org.kicad-unstable-api.schematic-sheet-paths";
constexpr const char* kSheetModuleName = "kua_schematic_sheet_paths";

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

    runtime.load_plugin(kActionPluginId, kActionModuleName, KUA_ACTION_PLUGIN_PATH);
    runtime.load_plugin(kSheetPluginId, kSheetModuleName, KUA_SHEET_PLUGIN_PATH);

    require(runtime.plugin_count() == 2, "runtime did not register both existing example plugins");

    // Confirm each Python extension module is the same dual-entry-point binary
    // whose KUA_GetExtension descriptor was loaded first by the native loader.
    require(runtime.call<std::string>(kActionPluginId, "plugin_id") == kActionPluginId,
            "action-inventory example reported a different extension identity");
    require(runtime.call<std::string>(kSheetPluginId, "plugin_id") == kSheetPluginId,
            "schematic-sheet-paths example reported a different extension identity");

    require(runtime.call<std::string>(kActionPluginId, "native_api_family") == "native action descriptors",
            "action-inventory example module returned the wrong KUA API family");
    require(runtime.call<std::string>(kSheetPluginId, "native_api_family") == "schematic sheet-instance paths",
            "schematic-sheet-paths example module returned the wrong KUA API family");

    require(runtime.call<std::int64_t>(kActionPluginId, "native_operation", 5, 17) == 22,
            "action-inventory example native operation returned an incorrect result");
    require(runtime.call<std::int64_t>(kSheetPluginId, "native_operation", 5, 3) == 15,
            "schematic-sheet-paths example native operation returned an incorrect result");

    require(runtime.call<std::string>(kActionPluginId, "format_value", "action", 7) == "action:7",
            "action-inventory module did not convert C++ string and integer arguments");
    require(runtime.call<std::string>(kSheetPluginId, "format_value", "sheet", 9) == "sheet:9",
            "schematic-sheet-paths module did not convert C++ string and integer arguments");

    const std::string scoped_family = runtime.with_interpreter(kSheetPluginId, [](pybind11::module_& module) {
        return module.attr("native_api_family")().cast<std::string>();
    });
    require(scoped_family == "schematic sheet-instance paths",
            "with_interpreter did not expose the selected plugin module in its scope");

    // A void invocation is useful for setters and lifecycle operations; its
    // Python return object is discarded while the correct interpreter is active.
    runtime.call<void>(kActionPluginId, "set_counter", 7);
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 8,
            "void invocation did not execute a Python setter");
    runtime.call<void>(kActionPluginId, "set_counter", 0);

    // The function object and its captured state are created separately by
    // PYBIND11_MODULE in each subinterpreter. They must not be shared.
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 1,
            "action-inventory example did not start with its own module counter");
    require(runtime.call<std::int64_t>(kSheetPluginId, "next_counter") == 1,
            "schematic-sheet-paths example did not start with its own module counter");
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == 2,
            "action-inventory module state did not persist within its interpreter");

    bool python_exception_contained = false;
    try {
        (void)runtime.call<std::int64_t>(kSheetPluginId, "raise_error");
    } catch (const std::runtime_error& error) {
        python_exception_contained =
            std::string(error.what()).find("expected schematic-sheet-paths example exception") != std::string::npos;
    }
    require(python_exception_contained, "native exception was not translated and contained by the plugin runtime");

    // Exercise both plugin interpreters at once from independent native
    // worker threads. Each call activates the correct interpreter/GIL;
    // no Python objects or exception objects cross the thread boundary.
    std::atomic<int> failures{};
    constexpr int kCallsPerPlugin = 96;
    std::thread action_worker([&] {
        run_worker(
            [&] {
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call<std::int64_t>(kActionPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 3))
                        throw std::runtime_error("action-inventory interpreter counter was not sequential");
                }
            },
            failures);
    });
    std::thread sheet_worker([&] {
        run_worker(
            [&] {
                for (int i = 0; i < kCallsPerPlugin; ++i) {
                    const auto value = runtime.call<std::int64_t>(kSheetPluginId, "next_counter");
                    if (value != static_cast<std::int64_t>(i + 2))
                        throw std::runtime_error("schematic-sheet-paths interpreter counter was not sequential");
                }
            },
            failures);
    });

    action_worker.join();
    sheet_worker.join();

    require(failures.load(std::memory_order_relaxed) == 0,
            "concurrent native worker calls failed or crossed plugin interpreter state");
    require(runtime.call<std::int64_t>(kActionPluginId, "next_counter") == kCallsPerPlugin + 3,
            "action-inventory final interpreter counter is incorrect");
    require(runtime.call<std::int64_t>(kSheetPluginId, "next_counter") == kCallsPerPlugin + 2,
            "schematic-sheet-paths final interpreter counter is incorrect");

    runtime.unload_plugin(kSheetPluginId);
    require(runtime.plugin_count() == 1, "schematic-sheet-paths interpreter did not unload");
    runtime.unload_plugin(kActionPluginId);
    require(runtime.plugin_count() == 0, "action-inventory interpreter did not unload");

    std::cout << "PASS existing KUA C example plugins: native loading, CPython extension import, "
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

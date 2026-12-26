#ifndef KUA_EMBEDDED_PYTHON_PLUGIN_RUNTIME_HPP
#define KUA_EMBEDDED_PYTHON_PLUGIN_RUNTIME_HPP

/**
 * @file plugin_runtime.hpp
 * @brief Experimental process-wide CPython host with one subinterpreter per native KUA plugin.
 *
 * The class is intentionally standalone until the lifecycle tests pass. It
 * loads an existing KUA native module first, verifies its C ABI descriptor,
 * then imports that same binary through its pybind11 entry point in a private
 * subinterpreter. Each plugin gets a separate import root and module cache.
 *
 * @see experiments/embedded-python/src/plugin_runtime.cpp
 *
 * @page kua_embedded_python_runtime Embedded CPython plugin runtime experiment
 * @brief Build and run the multi-plugin interpreter lifecycle acceptance test.
 *
 * The experiment compiles the existing C examples
 * `examples/c/action-inventory/action_inventory.c` and
 * `examples/c/schematic-sheet-paths/sheet_paths.c` with thin pybind11 entry
 * points. Each resulting library exports both `KUA_GetExtension` and
 * `PyInit_<module>`. The test opens each library through KUA's native module
 * loader first, then imports the same library through CPython's
 * `ExtensionFileLoader` in a separate own-GIL subinterpreter.
 *
 * Configure from the repository root:
 * @code
 * cmake -S experiments/embedded-python -B build/embedded-python -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/embedded-python --config Release --parallel
 * ctest --test-dir build/embedded-python -C Release --output-on-failure
 * @endcode
 *
 * Requirements: CPython 3.12+ embedding/development files, CMake 3.20+,
 * C++17 and pybind11 3.1.0. If pybind11 3.1.0 is not installed, CMake fetches
 * the pinned upstream tag. The experiment is independent of wxWidgets and
 * KiCad's live-editor build configuration.
 *
 * Passing this test proves only the tested dual-entry-point examples, the
 * isolated interpreter lifecycle, exception containment and concurrent
 * native calls. It does not prove arbitrary third-party extension safety,
 * Python package dependency installation or KUA live-editor lifecycle wiring.
 */

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace kua::embedded_python
{

class process_interpreter;

/**
 * @brief Own a single process CPython runtime and independent Python plugin interpreters.
 *
 * The runtime must be constructed, loaded, unloaded and destroyed on one host
 * thread. Python calls may be made concurrently from native worker threads;
 * each call activates the correct plugin interpreter and its own GIL. Plugin
 * interpreters are always destroyed on the owning host thread.
 *
 * This is not a security sandbox. Python interpreters and native extensions
 * still share a process and native-library address space.
 */
class plugin_runtime final
{
  public:
    /**
     * @brief Start the isolated process-wide CPython runtime.
     *
     * @param python_home Optional CPython home directory for a bundled runtime.
     * When empty, CPython uses the standard-library paths compiled into the
     * embedding runtime. Ambient environment variables, user site-packages and
     * sitecustomize are disabled in both cases.
     *
     * @throws std::runtime_error If CPython is already initialized or cannot
     * be initialized from the selected home directory.
     */
    explicit plugin_runtime(std::filesystem::path python_home = {});

    plugin_runtime(const plugin_runtime&) = delete;
    plugin_runtime& operator=(const plugin_runtime&) = delete;
    plugin_runtime(plugin_runtime&&) = delete;
    plugin_runtime& operator=(plugin_runtime&&) = delete;

    /**
     * @brief Destroy plugin interpreters and then finalize the process runtime.
     *
     * The destructor must run on the same host thread that constructed the
     * runtime. It waits for active calls by taking the registry write lock,
     * invokes optional Python shutdown hooks, destroys every subinterpreter,
     * and only then finalizes CPython.
     */
    ~plugin_runtime() noexcept;

    /**
     * @brief Load one existing KUA module and import its pybind11 entry point.
     *
     * @param extension_id Expected KUA extension ID from KUA_ExtensionApi.
     * @param python_module Python import name exported by PYBIND11_MODULE.
     * It must match the native module filename stem.
     * @param native_module Absolute path to the exact shared library that the
     * KUA loader would load for this plugin.
     *
     * @throws std::runtime_error If the extension cannot be loaded, does not
     * export KUA_GetExtension, has a different extension ID, is missing the
     * Python entry point, or its Python module reports a different plugin ID.
     */
    void load_plugin(std::string extension_id,
                     std::string python_module,
                     const std::filesystem::path& native_module);

    /**
     * @brief Call a zero-argument Python function and return its UTF-8 string result.
     *
     * @param extension_id Loaded plugin identity.
     * @param function_name Exported zero-argument function name.
     * @return A copied standard-library string; no Python object crosses the
     * interpreter boundary.
     *
     * @throws std::runtime_error If the plugin/function is unavailable or the
     * Python call raises an exception.
     */
    [[nodiscard]] std::string call_string(const std::string& extension_id,
                                          const std::string& function_name) const;

    /**
     * @brief Call a zero-argument Python function and return its integer result.
     *
     * @param extension_id Loaded plugin identity.
     * @param function_name Exported zero-argument function name.
     * @return A copied signed 64-bit integer.
     *
     * @throws std::runtime_error If the plugin/function is unavailable or the
     * Python call raises an exception or returns a non-integer value.
     */
    [[nodiscard]] std::int64_t call_integer(const std::string& extension_id,
                                            const std::string& function_name) const;

    /**
     * @brief Call a Python function with one integer argument.
     *
     * @param extension_id Loaded plugin identity.
     * @param function_name Exported function name.
     * @param value Integer argument passed by value.
     * @return A copied signed 64-bit integer.
     */
    [[nodiscard]] std::int64_t call_integer(const std::string& extension_id,
                                            const std::string& function_name,
                                            std::int64_t value) const;

    /**
     * @brief Unload one plugin interpreter after all concurrent calls finish.
     *
     * The function must be called on the runtime's owning host thread. It
     * invokes an optional Python `shutdown()` function, removes the plugin
     * module from `sys.modules`, and destroys the subinterpreter. The native
     * module remains mapped until the plugin record is destroyed.
     *
     * @param extension_id Loaded plugin identity.
     */
    void unload_plugin(const std::string& extension_id);

    /**
     * @brief Return the number of loaded plugin interpreters.
     */
    [[nodiscard]] std::size_t plugin_count() const;

  private:
    struct plugin_record;

    void require_owner_thread(const char* operation) const;
    [[nodiscard]] plugin_record& require_plugin(const std::string& extension_id) const;

    std::thread::id m_owner_thread;
    std::unique_ptr<process_interpreter> m_process_interpreter;
    mutable std::shared_mutex m_plugins_mutex;
    std::unordered_map<std::string, std::unique_ptr<plugin_record>> m_plugins;
};

} // namespace kua::embedded_python

#endif

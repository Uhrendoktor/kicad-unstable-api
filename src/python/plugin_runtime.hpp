#ifndef KUA_EMBEDDED_PYTHON_PLUGIN_RUNTIME_HPP
#define KUA_EMBEDDED_PYTHON_PLUGIN_RUNTIME_HPP

#include <kicad_unstable_api/extension_api.h>

/**
 * @file plugin_runtime.hpp
 * @brief Process-wide CPython host with one subinterpreter per native KUA plugin.
 *
 * The process-wide host and the standalone lifecycle probe share this class. It
 * loads an existing KUA native module first, verifies its C ABI descriptor,
 * then imports that same binary through its pybind11 entry point in a private
 * subinterpreter. Each plugin gets a separate import root and module cache.
 *
 * @see src/python/plugin_runtime.cpp
 *
 * @page kua_embedded_python_runtime Mixed C++ and Python plugin runtime
 * @brief Build and run the multi-plugin interpreter lifecycle acceptance test.
 *
 * The runtime tests compile the existing C examples
 * `examples/c/action-inventory/action_inventory.c` and
 * `examples/c/schematic-sheet-paths/sheet_paths.c` with thin pybind11 entry
 * points. Each resulting library exports both `KUA_GetExtension` and
 * `PyInit_<module>`. The test opens each library through KUA's native module
 * loader first, then imports the same library through CPython's
 * `ExtensionFileLoader` in a separate own-GIL subinterpreter.
 *
 * Enable the runtime in the repository's main build.
 * @code
 * python -m pip install -r tools/python-sdk-codegen-requirements.txt
 * cmake -S . -B build/python -DKUA_BUILD_PYTHON_RUNTIME=ON -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/python --config Release \
 *   --target kua_python_examples kua_subinterpreter_probe \
 *   kua_bridge_probe --parallel
 * ctest --test-dir build/python -C Release \
 *   -R 'kua_python_native_bridge|kua_embedded_python_subinterpreters' \
 *   --output-on-failure
 * @endcode
 *
 * Requirements: CPython 3.12+ embedding/development files, CMake 3.20+,
 * C++17 and pybind11 3.1.0. If pybind11 3.1.0 is not installed, CMake fetches
 * the pinned upstream tag. The portable runtime build is independent of wxWidgets and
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
#include <functional>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <pybind11/pybind11.h>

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
     * @param host_api Owner-scoped host descriptor for this interpreter.
     * @param registry_key Optional owner-qualified key for subsequent runtime calls.
     * @throws std::runtime_error If the extension cannot be loaded, does not
     * export KUA_GetExtension, has a different extension ID, is missing the
     * Python entry point, or its Python module reports a different plugin ID.
     */
    void load_plugin(std::string extension_id, std::string python_module, const std::filesystem::path& native_module,
                     const KUA_HostApi* host_api = nullptr, std::string registry_key = {});

    /**
     * @brief Publish a copied editor lifecycle snapshot into one plugin's Python SDK module.
     *
     * @details The context is copied; its KUA window token remains owner-scoped
     * and is validated by each native operation. Call on the host/GUI thread
     * after the editor frame is ready. Python receives an immutable
     * kua.EditorContext value in that plugin's own subinterpreter.
     */
    void set_editor_context(const std::string& extension_id, const KUA_EditorContext& context);

    /**
     * @brief Execute a callback with the plugin's Python module in its interpreter.
     *
     * The callback runs synchronously while the plugin interpreter is active
     * and its GIL is held. The module reference is valid only for the callback.
     * Return copied native C++ values only: references, pointers and pybind11
     * handles are rejected so interpreter-owned objects cannot escape.
     *
     * @tparam Callback Callable accepting `pybind11::module_&`.
     * @param extension_id Loaded plugin identity.
     * @param callback Synchronous callback invoked with the imported module.
     * @return The callback's native C++ value, or void.
     *
     * @throws std::runtime_error If the plugin is unavailable or Python raises
     * an exception during the callback.
     */
    template <typename Callback>
    auto with_interpreter(const std::string& extension_id, Callback&& callback) const
        -> std::invoke_result_t<Callback&&, pybind11::module_&>
    {
        using result_type = std::invoke_result_t<Callback&&, pybind11::module_&>;
        using value_type = std::remove_cv_t<std::remove_reference_t<result_type>>;

        static_assert(std::is_void_v<result_type> ||
                          (!std::is_reference_v<result_type> && !std::is_pointer_v<result_type> &&
                           !std::is_base_of_v<pybind11::handle, value_type>),
                      "with_interpreter callbacks must return native C++ values, not references, pointers or "
                      "pybind11 objects.");

        if constexpr (std::is_void_v<result_type>) {
            auto invoke = [&](pybind11::module_& module) { std::invoke(std::forward<Callback>(callback), module); };
            with_interpreter_impl(extension_id, invoke);
        } else {
            std::optional<result_type> result;
            auto invoke = [&](pybind11::module_& module) {
                result.emplace(std::invoke(std::forward<Callback>(callback), module));
            };
            with_interpreter_impl(extension_id, invoke);
            return std::move(*result);
        }
    }

    /**
     * @brief Call an exported Python function with pybind11 argument/result conversion.
     *
     * This is the normal invocation API. Any number of C++ arguments may be
     * forwarded and converted by pybind11. The result is cast to `Result`
     * before leaving the interpreter; use `void` to discard the Python result.
     * Python handles, references and pointers cannot be returned.
     *
     * @tparam Result Native C++ result type, or void.
     * @tparam Args Native C++ argument types supported by pybind11.
     * @param extension_id Loaded plugin identity.
     * @param function_name Exported Python function name.
     * @param args Arguments forwarded to the Python function.
     * @return A copied native C++ value, or void.
     *
     * @throws std::runtime_error If the plugin/function is unavailable or
     * Python raises an exception.
     */
    template <typename Result, typename... Args>
    [[nodiscard]] Result call(const std::string& extension_id, const std::string& function_name, Args&&... args) const
    {
        auto invoke = [&](pybind11::module_& module) -> Result {
            const auto* name = function_name.c_str();
            auto callable = pybind11::hasattr(module, name) ? module.attr(name) : module.attr("plugin").attr(name);
            auto result = callable(std::forward<Args>(args)...);
            if constexpr (!std::is_void_v<Result>)
                return result.template cast<Result>();
        };

        if constexpr (std::is_void_v<Result>) {
            with_interpreter(extension_id, invoke);
        } else {
            return with_interpreter(extension_id, invoke);
        }
    }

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

    void with_interpreter_impl(const std::string& extension_id,
                               const std::function<void(pybind11::module_&)>& callback) const;
    void require_owner_thread(const char* operation) const;
    [[nodiscard]] plugin_record& require_plugin(const std::string& extension_id) const;

    std::thread::id m_owner_thread;
    std::unique_ptr<process_interpreter> m_process_interpreter;
    mutable std::shared_mutex m_plugins_mutex;
    std::unordered_map<std::string, std::unique_ptr<plugin_record>> m_plugins;
};

} // namespace kua::embedded_python

#endif

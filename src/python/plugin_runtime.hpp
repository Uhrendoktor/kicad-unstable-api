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
 * The root build enables this host with KUA_BUILD_PYTHON_RUNTIME.
 * Run the CTest group labelled python to exercise the lifecycle and the
 * external extension build without requiring wxWidgets or a KiCad process.
 *
 * Passing this test proves only the tested dual-entry-point examples, the
 * isolated interpreter lifecycle, exception containment and concurrent
 * native calls. It does not prove arbitrary third-party extension safety,
 * Python package dependency installation or KUA live-editor lifecycle wiring.
 *
 * The lifecycle probe also imports a compiled downstream-style C-API fixture
 * that declares Py_MOD_PER_INTERPRETER_GIL_SUPPORTED and verifies that its
 * module state is isolated per plugin interpreter. A second fixture declares
 * Py_MOD_MULTIPLE_INTERPRETERS_NOT_SUPPORTED and must fail with ImportError.
 * These fixtures verify CPython's compatibility gate; they are not a vendor
 * compatibility certification or permission to package native wheels. KUA's
 * v1 dependency installer continues to reject all compiled/native wheels.
 *
 * @page kua_python_plugin_dependency_contract Per-plugin Python dependency contract
 * @brief Build a locked, isolated import archive for one mixed C++/Python plugin.
 *
 * A plugin's `pyproject.toml` uses ordinary PEP 621 `[project]` metadata:
 * `name`, `version`, `requires-python`, `dependencies`, and optional
 * dependency groups. KUA adds only two fields in `[tool.kua]`:
 *
 * - `api-version = 1` identifies the KUA Python SDK surface required by the
 *   plugin. It is separate from the native KUA ABI version and the native
 *   extension's existing `kua-version` manifest field.
 * - `python-entry = "module_name"` identifies the ASCII importable Python entry
 *   module. It must match both `python-entry` in the canonical
 *   `[tool.kicad-unstable-api]` table of `kua-plugin.toml` and the CMake
 *   `ENTRY` value compiled into the native extension.
 *
 * The adjacent `uv.lock` is the authoritative dependency graph. KUA pins
 * `uv==0.13.15`, exports the lock for the exact build interpreter and
 * requested optional groups, then installs only hash-verified binary wheels.
 * The resulting deterministic ZIP contains the plugin's pure-Python
 * dependencies, Python package and a reserved `__kua__/plugin.json` record.
 * The canonical native manifest also declares `python-entry`; the generated
 * identity header embeds it in the binding module. The host compares the
 * archive's entry against both the manifest-derived native constant and the
 * CMake-compiled entry before calling the plugin's initialize() hook. Format v2 records all 11 base
 * PEP 508 marker fields used by pinned uv 0.13.15: implementation name/version,
 * OS name, platform machine/Python implementation/release/system/version,
 * Python full/short version and sys.platform. It additionally records the
 * CPython cache tag and pointer width. The runtime compares every marker field
 * before importing the Python entry module. The archive is built in a
 * temporary directory and atomically replaces the previous archive only after
 * validation succeeds.
 *
 * The archive is inserted into the owning plugin's subinterpreter `sys.path`,
 * not into process-global import paths. Two plugins may therefore use
 * different versions of the same pure-Python package.
 *
 * **Native dependency policy:** KUA currently accepts only universal
 * `py3-none-any` or `py2.py3-none-any` wheels. Platform-specific wheels,
 * compiled extension modules and `.pth` startup files are rejected. CPython
 * ABI, operating-system wheel tags and native-library state are not isolated
 * by subinterpreters; native modules share process-global state and must not
 * be treated as safe merely because their package metadata permits
 * subinterpreters. Support for selected compiled dependencies requires a
 * separate explicit compatibility and lifecycle design.
 *
 * @section kua_python_plugin_dependency_build Build and offline cache
 *
 * `PLUGIN_PROJECT` points CMake at the plugin's `pyproject.toml`; that file
 * must have an adjacent `uv.lock`. `PLUGIN_EXTRAS` selects optional groups
 * from `[project.optional-dependencies]`. uv exports the lock for the exact
 * interpreter selected by CMake, so PEP 508 environment markers are evaluated
 * for that interpreter. The build uses `--only-binary :all:`; source
 * distributions are not built as part of this package step.
 *
 * Set `UV_OFFLINE=1` in the build environment to make uv use its local cache
 * only. Every wheel selected by the lock and requested extras must already be
 * cached; a cache miss fails packaging rather than downloading a substitute.
 * Packaging writes the ZIP into a temporary directory and replaces the target
 * only after all checks succeed, so an earlier known-good archive survives a
 * failed or incomplete offline build.
 *
 * Dependency resolution and installation happen at build time. The embedded
 * runtime does not run uv, contact a package index, activate a virtual
 * environment or install into a global/user site-packages directory. At
 * runtime, the completed ZIP itself is the plugin's import root.
 *
 * @section kua_python_plugin_dependency_deployment Install, upgrade and rollback
 *
 * The bootstrap package discovers a sibling `.python.zip` for each native
 * extension module. When a Python archive is present, the matching
 * `kua_python_host` platform library is also required. The installer stages
 * the native extension, its Python archive and the shared host as files owned
 * by that plugin's extension ID. A per-plugin
 * `.kua-plugin-<extension-id>.json` ownership manifest records the plugin
 * version and SHA-256 digest of every owned file.
 *
 * On upgrade, the installer first verifies that previously owned files still
 * match their recorded digests and that the requested names do not collide
 * with another plugin's ownership. It stages replacements, applies file
 * replacements, removes stale files previously owned by this plugin, checks
 * the resulting digests, and commits the new ownership manifest last. If any
 * step fails, the extension-file transaction restores the previous files and
 * ownership manifest, and removes paths that did not exist before the
 * transaction. A file that was modified outside the installer is not silently
 * overwritten; the operation fails with a contextual `PluginInstallError`.
 *
 * The Python host library may be shared by multiple plugins only when each
 * plugin requests the exact same host-file digest. A different host build is
 * rejected while another plugin owns the existing host. Uninstalling one
 * plugin leaves a shared host in place while another ownership manifest still
 * references it; the final owner removes it.
 *
 * Uninstall removes only files recorded for the requested extension ID and
 * verifies their recorded digests before removal. Symlinked or externally
 * modified owned files are refused. By default KUA itself is retained. The
 * optional KUA uninstall path is refused while any other plugin ownership
 * manifest remains, then restores the original KiCad KIFACE modules using the
 * KIFACE modloader's separate restore transaction.
 *
 * **Transaction boundary:** rollback of the plugin's native extension,
 * `.python.zip`, shared host and ownership manifest is one transaction. The
 * KIFACE proxy install/update/restore has its own transaction. The bootstrap
 * operation does not combine both transaction domains into one global
 * rollback; a later phase failing does not rewind a phase that already
 * completed successfully.
 *
 * @section kua_python_plugin_dependency_operations Scheduling and diagnostics
 *
 * `install_plugin_now()` is synchronous and does not discover or wait for
 * KiCad processes. Call it only after every process that may load the target
 * KIFACE modules has exited. IPC add-ons should use
 * `schedule_plugin_install()`: the detached worker revalidates the supplied
 * KiCad process identities, serializes operations for one installation with
 * an installation lock, waits for all supplied hosts to exit, and then applies
 * the operation. A normal KiCad close can be requested only when the caller
 * supplies an explicit confirmation callback; the worker does not kill KiCad.
 *
 * `PluginInstallSchedule.scheduled` means only that the detached worker was
 * launched. It is not a completion or success result. Worker stdout and stderr
 * are appended to `~/.kicad-unstable-api-plugin-installer.log` by default;
 * callers may supply `log_path` to use another file. Inspect that log for the
 * eventual worker result or failure. `get_installation_info()` verifies and
 * reports the KUA proxy installation manifest and its module hashes; it does
 * not report a resolved Python dependency tree. The per-plugin ownership
 * manifest records deployed file hashes. The native `kua-plugin.toml`
 * supplies the extension ID, CMake module target, distribution name and
 * distribution version; the generated identity header embeds those values in
 * the native binary, and archive format 3 repeats them with the Python entry.
 * The host compares the archive's extension ID/target before importing the
 * native Python module, then compares distribution name/version against the
 * constants compiled into that module before importing the Python entry.
 * `__kua__/plugin.json` also records `requires-python` and the KUA Python API
 * version where available. Archive format 2 remains loadable during the
 * transition using its target/API/entry checks; format 3 is required for new
 * canonical-manifest identity checks.
 *
 * @see cmake/KuaPythonExtensions.cmake
 * @see cmake/package_python.py
 * @see kicad_unstable_api/_plugin_installation.py
 * @see kicad_unstable_api/_plugin_worker.py
 * @see kicad_unstable_api/plugin.py
 * @see tests/test_python_package.py
 * @see tests/test_plugin_installer.py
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
     *
     * Session reset revokes the lifetime on the owner/GUI thread before native
     * subscriptions are removed or the owning reference is dropped. Concurrent
     * EditorContext.post_to_gui() calls are serialized with revocation; accepted
     * callbacks that have not started are discarded, and worker-held temporary
     * references do not keep the old editor callbacks active.
     *
     * If on_editor_created() raises, the runtime revokes the new session,
     * clears kua.current_editor, then invokes on_editor_reset() as a rollback
     * hook when editor creation had started. Cleanup errors are logged without
     * replacing the original creation failure. Implement reset hooks so they
     * are safe after partial initialization.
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

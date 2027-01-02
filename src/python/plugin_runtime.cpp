#include "plugin_runtime.hpp"
#include <kicad_unstable_api/python_sdk.hpp>

#include "module_loader.h"

#include <kicad_unstable_api/editor_client.hpp>
#include <kicad_unstable_api/gui_callback_adapter.hpp>
#include <kicad_unstable_api/selection_subscription.hpp>
#include <deque>
#include <map>

#include <pybind11/embed.h>
#include <pybind11/subinterpreter.h>

#include <Python.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace py = pybind11;

namespace kua::embedded_python
{
namespace
{

[[nodiscard]] PyInterpreterConfig make_plugin_interpreter_config()
{
    PyInterpreterConfig config{};
    config.use_main_obmalloc = 0;
    config.allow_fork = 0;
    config.allow_exec = 0;
    config.allow_threads = 1;
    config.allow_daemon_threads = 0;
    config.check_multi_interp_extensions = 1;
    config.gil = PyInterpreterConfig_OWN_GIL;
    return config;
}

[[nodiscard]] std::string exception_message(const py::error_already_set& error)
{
    // This helper must only be called while the exception's owning interpreter
    // is active. The returned std::string no longer contains Python objects.
    return error.what();
}

[[nodiscard]] py::object import_native_extension(const std::string& module_name,
                                                 const std::filesystem::path& module_path)
{
    const py::module_ machinery = py::module_::import("importlib.machinery");
    const py::module_ utilities = py::module_::import("importlib.util");
    const py::object loader = machinery.attr("ExtensionFileLoader")(module_name, module_path.string());
    const py::object spec = utilities.attr("spec_from_loader")(module_name, loader);
    if (spec.is_none())
        throw std::runtime_error("CPython could not create an extension import spec for " + module_path.string());

    const py::object module = utilities.attr("module_from_spec")(spec);
    const py::dict modules = py::module_::import("sys").attr("modules").cast<py::dict>();
    modules[py::str(module_name)] = module;

    try {
        loader.attr("exec_module")(module);
    } catch (...) {
        modules.attr("pop")(module_name, py::none());
        throw;
    }

    return module;
}

[[nodiscard]] bool valid_python_identifier(const std::string& name)
{
    if (name.empty() || !(std::isalpha(static_cast<unsigned char>(name.front())) || name.front() == '_'))
        return false;

    return std::all_of(name.begin() + 1, name.end(), [](unsigned char ch) { return std::isalnum(ch) || ch == '_'; });
}

void clear_python_sdk_state()
{
    const py::module_ sdk = py::module_::import("kua");
    sdk.attr("current_editor") = py::none();
    sdk.attr("host") = py::none();
}

void validate_extension_path(const std::filesystem::path& path, const std::string& module_name)
{
    if (!path.is_absolute())
        throw std::runtime_error("KUA Python test module path must be absolute: " + path.string());

    std::error_code error;
    const auto canonical = std::filesystem::canonical(path, error);
    if (error || !std::filesystem::is_regular_file(canonical))
        throw std::runtime_error("KUA Python test module does not exist: " + path.string());

    if (canonical.stem().string() != module_name)
        throw std::runtime_error("Python import name '" + module_name + "' does not match native module filename '" +
                                 canonical.stem().string() + "'");
}

} // namespace

class process_interpreter final
{
  public:
    explicit process_interpreter(const std::filesystem::path& python_home)
    {
        if (Py_IsInitialized() != 0)
            throw std::runtime_error("CPython is already initialized in this process; KUA requires one owner.");

        PyConfig config;
        PyConfig_InitIsolatedConfig(&config);
        config.site_import = 0;
        config.user_site_directory = 0;
        config.use_environment = 0;
        config.install_signal_handlers = 0;
        config.parse_argv = 0;

        if (!python_home.empty()) {
            const std::string path = std::filesystem::absolute(python_home).string();
            const PyStatus status = PyConfig_SetBytesString(&config, &config.home, path.c_str());
            if (PyStatus_Exception(status) != 0) {
                const std::string message = status.err_msg ? status.err_msg : "unknown CPython configuration error";
                PyConfig_Clear(&config);
                throw std::runtime_error("Cannot configure embedded CPython home: " + message);
            }
        }

        // pybind11 owns CPython initialization/finalization and its internal
        // interpreter registry. Do not mix in raw Py_Initialize/Py_Finalize.
        m_guard = std::make_unique<py::scoped_interpreter>(&config, 0, nullptr, false);
    }

    ~process_interpreter() = default;

  private:
    std::unique_ptr<py::scoped_interpreter> m_guard;
};

// Host callbacks can be suppressed or delivered after reset. Pass a non-reused
// cookie rather than a pointer to Python state. Only the GUI thread touches
// the registry, and only the active interpreter touches pending callables.
struct editor_session
{
    static inline thread_local std::uintptr_t next_cookie{};
    static inline thread_local std::unordered_map<void*, std::weak_ptr<editor_session>> active;
    void* cookie = reinterpret_cast<void*>(++next_cookie);
    py::subinterpreter& interpreter;
    const KUA_HostApi* host;
    std::string module;
    editor_client editor;
    std::optional<kua::selection_subscription> observer;
    std::uint64_t canvas_token{};
    std::thread::id owner_thread{std::this_thread::get_id()};
    std::mutex pending_mutex;
    bool accepting_work{true};
    std::deque<std::function<void()>> pending;
    using selection_callback = std::function<void(std::vector<python_sdk::SelectionItem>)>;
    mutable std::mutex selection_mutex;
    std::map<std::uint64_t, selection_callback> selection_callbacks;
    std::uint64_t next_selection_subscription{1};
    bool legacy_selection_hook{};

    editor_session(py::subinterpreter& owner, const KUA_HostApi* api, const std::string& name, std::uint64_t frame)
        : interpreter(owner), host(api), module(name), editor(api, editor_frame_handle(frame))
    {}

    void ensure_selection_observer()
    {
        if (observer && static_cast<bool>(*observer))
            return;
        if (std::this_thread::get_id() != owner_thread)
            throw std::runtime_error("KUA selection subscription registration requires the GUI thread");

        auto subscription =
            kua::observe_selection(host, editor.frame().value(), &editor_session::selection_changed, cookie);
        if (!subscription)
            throw std::runtime_error("KUA native selection observation is unavailable");
        observer.emplace(std::move(subscription));
    }

    std::uint64_t add_selection_callback(selection_callback callback)
    {
        if (!callback)
            throw std::invalid_argument("KUA selection callback must not be empty");
        if (std::this_thread::get_id() != owner_thread)
            throw std::runtime_error("KUA selection subscription registration requires the GUI thread");
        {
            std::lock_guard lock(pending_mutex);
            if (!accepting_work)
                throw std::runtime_error("KUA editor context is no longer active");
        }

        // Register the shared native observer lazily when no legacy
        // on_selection_changed hook was present at editor creation.
        ensure_selection_observer();

        std::lock_guard lock(selection_mutex);
        if (next_selection_subscription == 0 ||
            next_selection_subscription == std::numeric_limits<std::uint64_t>::max())
            throw std::runtime_error("KUA selection subscription identifier space is exhausted");
        const auto token = next_selection_subscription++;
        selection_callbacks.emplace(token, std::move(callback));
        return token;
    }

    bool remove_selection_callback(std::uint64_t token) noexcept
    {
        if (!token)
            return true;
        selection_callback removed;
        try {
            {
                std::lock_guard lock(selection_mutex);
                const auto it = selection_callbacks.find(token);
                if (it == selection_callbacks.end())
                    return true;
                removed = std::move(it->second);
                selection_callbacks.erase(it);
            }
            // Destroy the Python callable after unlocking: its finalizer may
            // re-enter SelectionSubscription.reset().
            return true;
        } catch (...) {
            return false;
        }
    }

    bool has_selection_callback(std::uint64_t token) const noexcept
    {
        try {
            std::lock_guard lock(selection_mutex);
            return token != 0 && selection_callbacks.find(token) != selection_callbacks.end();
        } catch (...) {
            return false;
        }
    }

    // Revoke on the GUI/owner thread before dropping the plugin's owning
    // reference. A concurrent post_to_gui() may temporarily keep this object
    // alive on a worker; its eventual destructor must not call KiCad APIs.
    void revoke() noexcept
    {
        std::deque<std::function<void()>> abandoned;
        {
            std::lock_guard lock(pending_mutex);
            if (!accepting_work)
                return;
            if (std::this_thread::get_id() != owner_thread)
                std::terminate();
            accepting_work = false;
            // Detach interpreter-owned callables while revoking the queue;
            // destroy them after unlocking to avoid re-entrant destructors
            // deadlocking if they attempt another post.
            abandoned.swap(pending);
        }

        active.erase(cookie);
        if (canvas_token) {
            if (host && host->graphics && host->graphics->ui_canvas_input_unsubscribe)
                host->graphics->ui_canvas_input_unsubscribe(canvas_token);
            canvas_token = 0;
        }
        if (observer) {
            if (!observer->reset())
                (void)observer->release();
            observer.reset();
        }

        std::map<std::uint64_t, selection_callback> abandoned_selection_callbacks;
        {
            std::lock_guard lock(selection_mutex);
            abandoned_selection_callbacks.swap(selection_callbacks);
        }
    }

    ~editor_session() { revoke(); }

    template <class F> static void deliver(void* key, F call) noexcept
    {
        const auto it = active.find(key);
        if (it == active.end())
            return;
        auto session = it->second.lock();
        if (!session)
            return;
        try {
            py::subinterpreter_scoped_activate activate(session->interpreter);
            try {
                call(*session);
            } catch (const std::exception& error) {
                if (session->host && session->host->core && session->host->core->log)
                    session->host->core->log(3, error.what());
            }
        } catch (...) {
            // Native dispatch cannot unwind through the C ABI.
        }
    }

    static void selection_changed(std::uint64_t frame, std::uint32_t event, std::int32_t, void* key) noexcept
    {
        deliver(key, [&](editor_session& session) {
            if (event != KUA_UI_SELECTION_CHANGED || session.editor.frame().value() != frame)
                return;

            const auto report = [&](const std::string& message) {
                if (session.host && session.host->core && session.host->core->log)
                    session.host->core->log(3, message.c_str());
            };

            if (session.legacy_selection_hook) {
                try {
                    py::module_::import(session.module.c_str()).attr("plugin").attr("on_selection_changed")();
                } catch (const std::exception& error) {
                    report(std::string("KUA legacy selection callback failed: ") + error.what());
                } catch (...) {
                    report("KUA legacy selection callback failed with an unknown exception");
                }
            }

            std::vector<std::pair<std::uint64_t, selection_callback>> callbacks;
            {
                std::lock_guard lock(session.selection_mutex);
                callbacks.reserve(session.selection_callbacks.size());
                for (const auto& entry : session.selection_callbacks)
                    callbacks.push_back(entry);
            }
            if (callbacks.empty())
                return;

            const auto selected = session.editor.selection();
            if (!selected) {
                report("KUA could not copy the selection snapshot for Python subscribers");
                return;
            }

            std::vector<python_sdk::SelectionItem> snapshot;
            snapshot.reserve(selected->size());
            for (const auto& item : *selected) {
                const auto& address = item.item;
                snapshot.push_back(
                    {address.uuid, item.class_name, address.scope.document_uuid, address.scope.sheet_path});
            }

            for (auto& entry : callbacks) {
                bool still_registered = false;
                {
                    std::lock_guard lock(session.selection_mutex);
                    still_registered =
                        session.selection_callbacks.find(entry.first) != session.selection_callbacks.end();
                }
                if (!still_registered)
                    continue;
                try {
                    entry.second(snapshot);
                } catch (const std::exception& error) {
                    report(std::string("KUA Python selection subscriber failed: ") + error.what());
                } catch (...) {
                    report("KUA Python selection subscriber failed with an unknown exception");
                }
            }
        });
    }

    static std::int32_t canvas_input(std::uint64_t frame, const KUA_UiCanvasInputEvent* event, void* key) noexcept
    {
        bool consume = false;
        deliver(key, [&](editor_session& session) {
            if (!event || session.editor.frame().value() != frame)
                return;
            python_sdk::CanvasEvent value{static_cast<python_sdk::CanvasEventKind>(event->event_kind),
                                          event->modifiers,
                                          event->buttons,
                                          event->screen_x,
                                          event->screen_y,
                                          event->canvas_x,
                                          event->canvas_y,
                                          event->world_x,
                                          event->world_y,
                                          event->wheel_rotation,
                                          event->wheel_delta,
                                          event->key_code};
            auto handler = py::module_::import(session.module.c_str()).attr("plugin").attr("on_canvas_input");
            consume = handler(py::cast(std::move(value))).is(py::bool_(true));
        });
        return consume ? 1 : 0;
    }

    static void run_pending(void* key) noexcept
    {
        deliver(key, [](editor_session& session) {
            std::function<void()> call;
            {
                std::lock_guard lock(session.pending_mutex);
                if (!session.accepting_work || session.pending.empty())
                    return;
                call = std::move(session.pending.front());
                session.pending.pop_front();
            }
            call();
        });
    }
};

} // namespace kua::embedded_python

kua::python_sdk::SelectionSubscription::SelectionSubscription(
    const std::weak_ptr<kua::embedded_python::editor_session>& lifetime, std::uint64_t subscription) noexcept
    : m_lifetime(lifetime), m_subscription(subscription)
{}

kua::python_sdk::SelectionSubscription::~SelectionSubscription() noexcept { (void)reset(); }

bool kua::python_sdk::SelectionSubscription::reset() noexcept
{
    if (!m_subscription) {
        m_lifetime.reset();
        return true;
    }
    const auto session = m_lifetime.lock();
    if (!session) {
        m_subscription = 0;
        m_lifetime.reset();
        return true;
    }
    if (!session->remove_selection_callback(m_subscription))
        return false;
    m_subscription = 0;
    m_lifetime.reset();
    return true;
}

bool kua::python_sdk::SelectionSubscription::active() const noexcept
{
    const auto session = m_lifetime.lock();
    return session && session->has_selection_callback(m_subscription);
}

std::unique_ptr<kua::python_sdk::SelectionSubscription>
kua::python_sdk::EditorContext::subscribe_selection(std::function<void(std::vector<SelectionItem>)> callback) const
{
    (void)host();
    if (!callback)
        throw std::invalid_argument("KUA selection callback must not be empty");
    const auto session = m_lifetime.lock();
    if (!session)
        throw std::runtime_error("KUA editor context is no longer active");

    // Allocate the Python-visible handle before registration. If allocation
    // or callback insertion throws, no native or interpreter-owned listener
    // can be stranded without a unique owner.
    auto handle = std::unique_ptr<SelectionSubscription>(new SelectionSubscription(session, 0));
    handle->m_subscription = session->add_selection_callback(std::move(callback));
    return handle;
}

bool kua::python_sdk::EditorContext::post_to_gui(std::function<void()> callback) const
{
    auto session = m_lifetime.lock();
    if (!session || !callback)
        return false;

    // Serialize enqueue + host dispatch. Besides protecting the deque, this
    // ensures a failed post removes this call rather than another worker's
    // most-recently-enqueued callback. The lock is per editor session, so an
    // unrelated editor can continue posting while this host call is pending.
    // The host queues run_pending; it never invokes it inline before post()
    // reports its enqueue result.
    std::function<void()> rejected;
    {
        std::lock_guard lock(session->pending_mutex);
        if (!session->accepting_work)
            return false;
        session->pending.push_back(std::move(callback));
        if (dispatch_client(m_host).post(&embedded_python::editor_session::run_pending, session->cookie) ==
            dispatch_result::queued)
            return true;

        // A callable may own the final Python reference to a user object. Its
        // finalizer can re-enter post_to_gui(), so detach it under the lock but
        // let it destruct only after the session mutex has been released.
        rejected = std::move(session->pending.back());
        session->pending.pop_back();
    }
    return false;
}

namespace kua::embedded_python
{

struct plugin_runtime::plugin_record
{
    plugin_record(std::string identity, std::string import_name, kua::proxy_internal::NativeModule module,
                  std::shared_ptr<python_sdk::Host> host_client, py::subinterpreter subinterpreter)
        : extension_id(std::move(identity)), python_module(std::move(import_name)), native_module(std::move(module)),
          host_client(std::move(host_client)), interpreter(std::move(subinterpreter))
    {}

    std::string extension_id;
    std::string python_module;
    kua::proxy_internal::NativeModule native_module;
    std::shared_ptr<python_sdk::Host> host_client;
    py::subinterpreter interpreter;
    std::shared_ptr<editor_session> editor_lifetime;

    void stop()
    {
        if (editor_lifetime)
            editor_lifetime->revoke();
        editor_lifetime.reset();
        const py::module_ module = py::module_::import(python_module.c_str());
        if (py::hasattr(module, "plugin") && py::hasattr(module.attr("plugin"), "shutdown"))
            module.attr("plugin").attr("shutdown")();
        if (py::hasattr(module, "shutdown"))
            module.attr("shutdown")();
        py::module_::import("sys").attr("modules").attr("pop")(python_module, py::none());
        clear_python_sdk_state();
        py::module_::import("gc").attr("collect")();
    }
};

plugin_runtime::plugin_runtime(std::filesystem::path python_home)
    : m_owner_thread(std::this_thread::get_id()),
      m_process_interpreter(std::make_unique<process_interpreter>(python_home))
{}

plugin_runtime::~plugin_runtime() noexcept
{
    if (std::this_thread::get_id() != m_owner_thread)
        std::terminate();

    try {
        std::unique_lock lock(m_plugins_mutex);
        while (!m_plugins.empty()) {
            auto it = m_plugins.begin();
            plugin_record& plugin = *it->second;

            {
                py::subinterpreter_scoped_activate activate(plugin.interpreter);
                try {
                    plugin.stop();
                } catch (const py::error_already_set& error) {
                    const std::string message = exception_message(error);
                    (void)message;
                }
            }

            m_plugins.erase(it);
        }

        m_process_interpreter.reset();
    } catch (...) {
        std::terminate();
    }
}

void plugin_runtime::require_owner_thread(const char* operation) const
{
    if (std::this_thread::get_id() != m_owner_thread)
        throw std::runtime_error(std::string(operation) + " must execute on the CPython runtime's owning host thread.");
}

plugin_runtime::plugin_record& plugin_runtime::require_plugin(const std::string& extension_id) const
{
    const auto it = m_plugins.find(extension_id);
    if (it == m_plugins.end())
        throw std::runtime_error("KUA Python plugin is not loaded: " + extension_id);
    return *it->second;
}

void plugin_runtime::with_interpreter_impl(const std::string& extension_id,
                                           const std::function<void(py::module_&)>& callback) const
{
    std::shared_lock lock(m_plugins_mutex);
    plugin_record& plugin = require_plugin(extension_id);
    py::subinterpreter_scoped_activate activate(plugin.interpreter);

    try {
        py::module_ module = py::module_::import(plugin.python_module.c_str());
        callback(module);
    } catch (const py::error_already_set& error) {
        throw std::runtime_error("Python callback failed for plugin '" + extension_id + "': " + error.what());
    }
}

void plugin_runtime::load_plugin(std::string extension_id, std::string python_module,
                                 const std::filesystem::path& native_module_path, const KUA_HostApi* host_api,
                                 std::string registry_key)
{
    require_owner_thread("load_plugin");
    if (extension_id.empty())
        throw std::runtime_error("KUA extension ID must not be empty.");
    if (!valid_python_identifier(python_module))
        throw std::runtime_error("KUA Python module name must be a valid Python identifier.");

    validate_extension_path(native_module_path, python_module);
    if (host_api && (host_api->abi_version != KUA_EXTENSION_ABI_V1 || !host_api->core)) {
        throw std::runtime_error("KUA Python host requires a valid ABI v1 descriptor with the core capability.");
    }

    std::unique_lock lock(m_plugins_mutex);
    if (registry_key.empty())
        registry_key = extension_id;
    if (m_plugins.find(registry_key) != m_plugins.end())
        throw std::runtime_error("KUA Python plugin is already loaded: " + extension_id);

    // KUA's loader opens this exact binary first and retains its KUA ABI entry
    // point. CPython then opens the same file through its PyInit_<module> symbol.
    kua::proxy_internal::NativeModule native(native_module_path);
    if (!native)
        throw std::runtime_error("KUA native loader could not load module: " + native_module_path.string());

    auto getter = reinterpret_cast<KUA_GetExtensionApi>(native.symbol("KUA_GetExtension"));
    if (!getter)
        throw std::runtime_error("Dual-entry-point module is missing KUA_GetExtension: " + native_module_path.string());

    const KUA_ExtensionApi* api = getter(KUA_EXTENSION_ABI_V1);
    if (!api || api->abi_version != KUA_EXTENSION_ABI_V1 || !api->extension_id || extension_id != api->extension_id)
        throw std::runtime_error("KUA native extension identity does not match the requested Python plugin: " +
                                 extension_id);

    const auto module_directory = std::filesystem::canonical(native_module_path).parent_path();
    const PyInterpreterConfig config = make_plugin_interpreter_config();
    py::subinterpreter interpreter = py::subinterpreter::create(config);

    auto host_client = host_api ? std::shared_ptr<python_sdk::Host>(new python_sdk::Host(host_api)) : nullptr;

    {
        py::subinterpreter_scoped_activate activate(interpreter);
        try {

            // The built-in KUA module is initialized independently in every
            // subinterpreter and retains no process-global Python objects.
            py::module_ sdk = py::module_::import("kua");
            sdk.attr("current_editor") = py::none();
            if (host_client)
                sdk.attr("host") = py::cast(*host_client);
            else
                sdk.attr("host") = py::none();

            // The import archive contains only this plugin's locked pure-Python
            // dependencies and package files. sys.path is interpreter-local, so
            // conflicting pure-Python dependency versions do not cross plugins.
            // No native extension wheel is installed into the archive: native
            // modules share process-global state and require a separate policy.
            auto archive = module_directory / (python_module + ".python.zip");
            const bool has_archive = std::filesystem::is_regular_file(archive);
            const auto search_path = has_archive ? archive : module_directory;
            py::module_::import("sys").attr("path").attr("insert")(0, search_path.u8string());

            std::string archived_python_entry;
            std::string archived_distribution_name;
            std::string archived_distribution_version;
            bool has_manifest_identity = false;
            if (has_archive) {
                // Validate the build-time package contract in this plugin's own
                // interpreter before importing or activating its Python entry.
                const py::object zip = py::module_::import("zipfile").attr("ZipFile")(archive.u8string());
                const auto metadata_json = zip.attr("read")("__kua__/plugin.json").cast<std::string>();
                zip.attr("close")();
                const py::object metadata = py::module_::import("json").attr("loads")(metadata_json);
                const auto format_version = metadata.attr("get")("format_version").cast<std::uint32_t>();
                const auto package_api_version = metadata.attr("get")("api_version").cast<std::uint32_t>();
                const auto runtime_api_version = py::module_::import("kua").attr("API_VERSION").cast<std::uint32_t>();
                if (format_version != 2 && format_version != 3 && format_version != 4)
                    throw std::runtime_error("Unsupported KUA Python archive format version.");
                has_manifest_identity = format_version >= 3;
                if (package_api_version != runtime_api_version)
                    throw std::runtime_error("KUA Python SDK API version mismatch: plugin requires " +
                                             std::to_string(package_api_version) + ", host provides " +
                                             std::to_string(runtime_api_version) + ".");

                if (has_manifest_identity) {
                    const py::dict metadata_fields = metadata.cast<py::dict>();
                    const auto metadata_string = [&](const char* key) {
                        const py::str field(key);
                        if (!metadata_fields.contains(field) || !py::isinstance<py::str>(metadata_fields[field]))
                            throw std::runtime_error(std::string("KUA Python archive is missing manifest field '") +
                                                     key + "'.");
                        return metadata_fields[field].cast<std::string>();
                    };
                    if (metadata_string("extension_id") != extension_id)
                        throw std::runtime_error(
                            "KUA Python archive manifest extension ID does not match the native module.");
                    if (metadata_string("native_module") != native_module_path.stem().string())
                        throw std::runtime_error("KUA Python archive native module does not match the loaded binary.");
                    archived_distribution_name = metadata_string("distribution_name");
                    archived_distribution_version = metadata_string("distribution_version");
                    const py::str manifest_version_key("manifest_version");
                    if (!metadata_fields.contains(manifest_version_key) ||
                        metadata_fields[manifest_version_key].cast<std::uint32_t>() != 1)
                        throw std::runtime_error("Unsupported KUA native plugin manifest version.");
                }

                const py::object target_value = metadata.attr("get")("target_environment");
                if (!py::isinstance<py::dict>(target_value))
                    throw std::runtime_error("KUA Python archive is missing target environment metadata.");
                const py::dict target = target_value.cast<py::dict>();
                const py::object sys = py::module_::import("sys");
                const py::object implementation = sys.attr("implementation");
                const py::object os_module = py::module_::import("os");
                const py::object platform = py::module_::import("platform");
                const auto require_string = [&](const char* key, const std::string& actual) {
                    const py::str field(key);
                    if (!target.contains(field) || !py::isinstance<py::str>(target[field]))
                        throw std::runtime_error(
                            std::string("KUA Python archive has invalid target environment field '") + key + "'.");
                    const auto expected = target[field].cast<std::string>();
                    if (expected != actual)
                        throw std::runtime_error(std::string("KUA Python archive target environment mismatch for '") +
                                                 key + "': archive requires '" + expected + "', host provides '" +
                                                 actual + "'.");
                };
                require_string("implementation_name", implementation.attr("name").cast<std::string>());
                const py::object implementation_info = implementation.attr("version");
                std::string implementation_version =
                    std::to_string(implementation_info.attr("major").cast<std::uint32_t>()) + "." +
                    std::to_string(implementation_info.attr("minor").cast<std::uint32_t>()) + "." +
                    std::to_string(implementation_info.attr("micro").cast<std::uint32_t>());
                const auto release_level = implementation_info.attr("releaselevel").cast<std::string>();
                if (release_level != "final")
                    implementation_version += release_level.substr(0, 1) +
                                              std::to_string(implementation_info.attr("serial").cast<std::uint32_t>());
                require_string("implementation_version", implementation_version);
                require_string("os_name", os_module.attr("name").cast<std::string>());
                require_string("platform_python_implementation",
                               platform.attr("python_implementation")().cast<std::string>());
                // Format 4 is emitted for offline workers whose dependencies do
                // not select by kernel release or build string. Preserve all
                // identity, Python ABI, machine, OS and pointer-width checks.
                if (format_version != 4) {
                    require_string("platform_release", platform.attr("release")().cast<std::string>());
                    require_string("platform_version", platform.attr("version")().cast<std::string>());
                }
                require_string("platform_system", platform.attr("system")().cast<std::string>());
                const py::tuple python_version = platform.attr("python_version_tuple")().cast<py::tuple>();
                require_string("python_version",
                               python_version[0].cast<std::string>() + "." + python_version[1].cast<std::string>());
                const py::object cache_tag = implementation.attr("cache_tag");
                if (cache_tag.is_none())
                    throw std::runtime_error(
                        "The embedded CPython runtime does not expose an implementation cache tag.");
                require_string("python_cache_tag", cache_tag.cast<std::string>());
                require_string("python_full_version", platform.attr("python_version")().cast<std::string>());
                require_string("sys_platform", sys.attr("platform").cast<std::string>());
                require_string("platform_machine", platform.attr("machine")().cast<std::string>());

                const py::str pointer_bits_field("pointer_bits");
                if (!target.contains(pointer_bits_field))
                    throw std::runtime_error("KUA Python archive has an invalid target pointer width.");
                const py::object pointer_bits_value = target[pointer_bits_field];
                if (!PyLong_CheckExact(pointer_bits_value.ptr()))
                    throw std::runtime_error("KUA Python archive has an invalid target pointer width.");
                const auto archive_pointer_bits = pointer_bits_value.cast<std::uint32_t>();
                const auto runtime_pointer_bits =
                    py::module_::import("struct").attr("calcsize")("P").cast<std::uint32_t>() * 8u;
                if (archive_pointer_bits != runtime_pointer_bits)
                    throw std::runtime_error("KUA Python archive target environment mismatch for 'pointer_bits': " +
                                             std::to_string(archive_pointer_bits) + " vs host " +
                                             std::to_string(runtime_pointer_bits) + ".");

                archived_python_entry = metadata.attr("get")("python_entry").cast<std::string>();
                if (!valid_python_identifier(archived_python_entry))
                    throw std::runtime_error("KUA Python archive contains an invalid entry module name.");
            }

            const py::object module =
                import_native_extension(python_module, std::filesystem::canonical(native_module_path));
            const std::string python_extension_id = module.attr("plugin_id")().cast<std::string>();
            if (python_extension_id != extension_id)
                throw std::runtime_error("Python module identity '" + python_extension_id +
                                         "' does not match KUA extension ID '" + extension_id + "'.");
            if (has_manifest_identity) {
                const auto native_manifest_entry = module.attr("_kua_manifest_entry").cast<std::string>();
                if (!valid_python_identifier(native_manifest_entry))
                    throw std::runtime_error("Native KUA manifest contains an invalid Python entry module.");
                if (native_manifest_entry != archived_python_entry)
                    throw std::runtime_error("Python archive entry does not match the native plugin manifest.");
                const auto native_distribution_name = module.attr("_kua_distribution_name").cast<std::string>();
                if (native_distribution_name != archived_distribution_name)
                    throw std::runtime_error(
                        "KUA Python archive distribution name does not match its native module manifest.");
                const auto native_distribution_version = module.attr("_kua_distribution_version").cast<std::string>();
                if (native_distribution_version != archived_distribution_version)
                    throw std::runtime_error(
                        "KUA Python archive distribution version does not match its native module manifest.");
            }

            // Prove the module was imported by CPython from the same binary the
            // KUA native loader already opened.
            const std::string loaded_path =
                std::filesystem::canonical(module.attr("__file__").cast<std::string>()).string();
            if (loaded_path != std::filesystem::canonical(native_module_path).string())
                throw std::runtime_error("Python import resolved a different module binary: " + loaded_path);
            if (py::hasattr(module, "_kua_entry")) {
                if (!std::filesystem::is_regular_file(archive))
                    throw std::runtime_error("Missing Python archive: " + archive.string());
                auto entry = module.attr("_kua_entry").cast<std::string>();
                if (!valid_python_identifier(entry))
                    throw std::runtime_error("Invalid Python entry module: " + entry);
                if (entry != archived_python_entry)
                    throw std::runtime_error("Python entry module does not match the packaged [tool.kua] metadata.");
                auto plugin = py::module_::import(entry.c_str());
                module.attr("plugin") = plugin;
                if (py::hasattr(plugin, "initialize"))
                    plugin.attr("initialize")(module);
            }
        } catch (const py::error_already_set& error) {
            const std::string message = exception_message(error);
            throw std::runtime_error("Cannot import KUA Python plugin '" + extension_id + "': " + message);
        }
    }

    auto record = std::make_unique<plugin_record>(extension_id, python_module, std::move(native),
                                                  std::move(host_client), std::move(interpreter));
    m_plugins.emplace(std::move(registry_key), std::move(record));
}

void plugin_runtime::set_editor_context(const std::string& extension_id, const KUA_EditorContext& context)
{
    require_owner_thread("set_editor_context");

    std::shared_lock lock(m_plugins_mutex);
    plugin_record& plugin = require_plugin(extension_id);
    py::subinterpreter_scoped_activate activate(plugin.interpreter);
    bool editor_created_callback_started = false;

    const auto log_cleanup_error = [&](const std::string& message) {
        const auto* host = plugin.host_client ? plugin.host_client->m_api : nullptr;
        if (host && host->core && host->core->log)
            host->core->log(3, message.c_str());
    };

    // An editor-created hook can attach menus/windows before a later step
    // raises. Roll that partial UI back after the host has revoked the session
    // and cleared current_editor; cleanup must not mask the original failure.
    const auto rollback_editor_creation = [&]() noexcept {
        if (!editor_created_callback_started)
            return;
        try {
            const auto module = py::module_::import(plugin.python_module.c_str());
            const auto entry = py::getattr(module, "plugin", py::none());
            if (!entry.is_none() && py::hasattr(entry, "on_editor_reset"))
                entry.attr("on_editor_reset")();
        } catch (const py::error_already_set& cleanup_error) {
            log_cleanup_error(exception_message(cleanup_error));
        } catch (const std::exception& cleanup_error) {
            log_cleanup_error(cleanup_error.what());
        } catch (...) {
            log_cleanup_error("Unknown failure while rolling back KUA editor creation");
        }
    };

    try {
        py::module_ sdk = py::module_::import("kua");
        const auto module = py::module_::import(plugin.python_module.c_str());
        const auto entry = py::getattr(module, "plugin", py::none());
        const bool observe_selection = py::hasattr(entry, "on_selection_changed");
        const bool observe_canvas = py::hasattr(entry, "on_canvas_input");
        // Eeschema also announces its Symbol Editor through this KIFACE.
        // That window only has a root handle and is not a replacement for the
        // active schematic's drawing context. Keep an existing primary session
        // intact even when its selection listener was registered dynamically
        // from on_editor_created() rather than through the legacy hook. Retain
        // the hook check for plugins that require a drawing frame before the
        // first session has been published.
        if (context.editor_kind == KUA_EDITOR_SYMBOL_EDITOR &&
            (plugin.editor_lifetime || observe_selection || observe_canvas))
            return;

        const bool resetting = static_cast<bool>(plugin.editor_lifetime);
        if (plugin.editor_lifetime)
            plugin.editor_lifetime->revoke();
        plugin.editor_lifetime.reset();
        sdk.attr("current_editor") = py::none();
        if (resetting && py::hasattr(entry, "on_editor_reset"))
            entry.attr("on_editor_reset")();
        if (context.editor_window) {
            const auto* host = plugin.host_client ? plugin.host_client->m_api : nullptr;
            auto session =
                std::make_shared<editor_session>(plugin.interpreter, host, plugin.python_module, context.editor_window);
            editor_session::active.emplace(session->cookie, session);
            session->legacy_selection_hook = observe_selection;
            if (observe_selection)
                session->ensure_selection_observer();
            if (observe_canvas) {
                const auto* api = host ? host->graphics : nullptr;
                if (api && api->ui_canvas_input_subscribe && api->ui_canvas_input_unsubscribe)
                    session->canvas_token = api->ui_canvas_input_subscribe(
                        context.editor_window, &editor_session::canvas_input, session->cookie);
                if (!session->canvas_token)
                    throw std::runtime_error("KUA canvas input unavailable for " + extension_id);
            }
            sdk.attr("current_editor") = py::cast(python_sdk::EditorContext(context, host, session));
            plugin.editor_lifetime = std::move(session);
            if (py::hasattr(entry, "on_editor_created")) {
                // Arm rollback before entering Python: the callback may allocate
                // native UI or register handlers before its first later failure.
                editor_created_callback_started = true;
                entry.attr("on_editor_created")();
            }
        }
    } catch (const py::error_already_set& error) {
        const std::string message = exception_message(error);
        if (plugin.editor_lifetime)
            plugin.editor_lifetime->revoke();
        plugin.editor_lifetime.reset();
        py::module_::import("kua").attr("current_editor") = py::none();
        rollback_editor_creation();
        throw std::runtime_error("Cannot publish editor context to KUA Python plugin '" + extension_id +
                                 "': " + message);
    }
}

void plugin_runtime::unload_plugin(const std::string& extension_id)
{
    require_owner_thread("unload_plugin");
    std::unique_lock lock(m_plugins_mutex);
    auto it = m_plugins.find(extension_id);
    if (it == m_plugins.end())
        return;

    std::string failure;
    {
        py::subinterpreter_scoped_activate activate(it->second->interpreter);
        try {
            it->second->stop();
        } catch (const py::error_already_set& error) {
            failure = exception_message(error);
        }
    }
    m_plugins.erase(it);
    if (!failure.empty())
        throw std::runtime_error("Python shutdown failed for plugin '" + extension_id + "': " + failure);
}

std::size_t plugin_runtime::plugin_count() const
{
    std::shared_lock lock(m_plugins_mutex);
    return m_plugins.size();
}

} // namespace kua::embedded_python

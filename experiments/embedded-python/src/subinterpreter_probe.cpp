#include <pybind11/embed.h>
#include <pybind11/eval.h>
#include <pybind11/subinterpreter.h>

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

namespace py = pybind11;
namespace fs = std::filesystem;

namespace
{

enum class GilPolicy
{
    shared,
    own
};

struct FixtureSnapshot
{
    std::string marker;
    int counter{};
    std::int64_t interpreter_id{};
};

void require(bool condition, const std::string& message)
{
    if (!condition)
        throw std::runtime_error(message);
}

class FixtureTree final
{
  public:
    FixtureTree()
    {
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        m_root = fs::temp_directory_path() / ("kua-python-subinterpreters-" + std::to_string(nonce));
        m_plugin_a = m_root / "plugin-a";
        m_plugin_b = m_root / "plugin-b";

        fs::create_directories(m_plugin_a);
        fs::create_directories(m_plugin_b);
        write_fixture(m_plugin_a / "plugin_fixture.py", "plugin-a");
        write_fixture(m_plugin_b / "plugin_fixture.py", "plugin-b");
    }

    FixtureTree(const FixtureTree&) = delete;
    FixtureTree& operator=(const FixtureTree&) = delete;

    ~FixtureTree()
    {
        std::error_code error;
        fs::remove_all(m_root, error);
    }

    [[nodiscard]] const fs::path& plugin_a() const noexcept { return m_plugin_a; }
    [[nodiscard]] const fs::path& plugin_b() const noexcept { return m_plugin_b; }

  private:
    static void write_fixture(const fs::path& path, const std::string& marker)
    {
        std::ofstream output(path, std::ios::binary);
        if (!output)
            throw std::runtime_error("could not create Python fixture: " + path.string());

        output << "MARKER = \"" << marker << "\"\n"
                  "COUNTER = 0\n";
        if (!output)
            throw std::runtime_error("could not write Python fixture: " + path.string());
    }

    fs::path m_root;
    fs::path m_plugin_a;
    fs::path m_plugin_b;
};

[[nodiscard]] PyInterpreterConfig interpreter_config(GilPolicy policy)
{
    PyInterpreterConfig config{};

    // Use a private allocator in both modes. CPython requires multi-phase
    // extension checks whenever use_main_obmalloc is false.
    config.use_main_obmalloc = 0;
    config.allow_fork = 0;
    config.allow_exec = 0;
    config.allow_threads = 1;
    config.allow_daemon_threads = 0;
    config.check_multi_interp_extensions = 1;
    config.gil = policy == GilPolicy::own ? PyInterpreterConfig_OWN_GIL : PyInterpreterConfig_SHARED_GIL;

    return config;
}

[[nodiscard]] const char* policy_name(GilPolicy policy) noexcept
{
    return policy == GilPolicy::own ? "per-interpreter GIL" : "shared GIL";
}

void verify_interpreter_search_path()
{
    const py::module_ sys = py::module_::import("sys");
    const py::dict modules = sys.attr("modules").cast<py::dict>();
    require(!modules.contains("site"), "subinterpreter unexpectedly imported site/sitecustomize");

    const py::list search_paths = sys.attr("path").cast<py::list>();
    for (const py::handle entry : search_paths)
    {
        const std::string path = py::str(entry).cast<std::string>();
        require(path.find("site-packages") == std::string::npos,
                "subinterpreter exposed an ambient site-packages directory: " + path);
    }
}

[[nodiscard]] FixtureSnapshot inspect_fixture(py::subinterpreter& interpreter, const fs::path& import_root)
{
    py::subinterpreter_scoped_activate active(interpreter);

    try
    {
        verify_interpreter_search_path();
        py::module_::import("sys").attr("path").attr("insert")(0, import_root.string());

        const py::module_ fixture = py::module_::import("plugin_fixture");
        const std::string marker = fixture.attr("MARKER").cast<std::string>();
        const int counter = fixture.attr("COUNTER").cast<int>();
        fixture.attr("COUNTER") = counter + 1;

        const auto interpreter_id = py::subinterpreter::current().id();
        require(interpreter_id == interpreter.id(), "Python code is running in the wrong subinterpreter");

        return {marker, counter, interpreter_id};
    }
    catch (const py::error_already_set& error)
    {
        // Format Python exceptions while the owning subinterpreter is active.
        throw std::runtime_error(error.what());
    }
}

void verify_isolated_runtime()
{
    const py::module_ sys = py::module_::import("sys");
    const py::dict modules = sys.attr("modules").cast<py::dict>();
    require(!modules.contains("site"), "isolated CPython startup unexpectedly imported site/sitecustomize");

    const py::list search_paths = sys.attr("path").cast<py::list>();
    for (const py::handle entry : search_paths)
    {
        const std::string path = py::str(entry).cast<std::string>();
        require(path.find("site-packages") == std::string::npos,
                "isolated CPython startup exposed an ambient site-packages directory: " + path);
    }
}

void verify_exception_containment(py::subinterpreter& interpreter)
{
    bool caught_expected_exception = false;

    {
        py::subinterpreter_scoped_activate active(interpreter);
        try
        {
            py::exec("raise RuntimeError('expected subinterpreter probe exception')");
        }
        catch (const py::error_already_set& error)
        {
            const std::string message = error.what();
            caught_expected_exception =
                message.find("expected subinterpreter probe exception") != std::string::npos;
        }
    }

    require(caught_expected_exception, "Python exception was not contained in its interpreter activation scope");

    // The interpreter remains usable after an exception has been handled.
    {
        py::subinterpreter_scoped_activate active(interpreter);
        const auto interpreter_id = py::subinterpreter::current().id();
        require(interpreter_id == interpreter.id(), "interpreter identity changed after exception handling");
    }
}

void exercise_worker_thread(py::subinterpreter& interpreter, const std::string& expected_marker)
{
    std::string observed_marker;
    std::string python_error;
    std::exception_ptr native_error;

    std::thread worker([&] {
        try
        {
            // A reusable thread state is tied to this worker OS thread. It must
            // be destroyed here, before the owning subinterpreter is destroyed.
            py::subinterpreter_thread_state thread_state(interpreter);

            {
                py::subinterpreter_scoped_activate active(thread_state);
                try
                {
                    const py::module_ fixture = py::module_::import("plugin_fixture");
                    observed_marker = fixture.attr("MARKER").cast<std::string>();
                    const int counter = fixture.attr("COUNTER").cast<int>();
                    fixture.attr("COUNTER") = counter + 10;
                }
                catch (const py::error_already_set& error)
                {
                    // Do not let a Python exception object escape the activation
                    // scope that owns its interpreter.
                    python_error = error.what();
                }
            }

            // Re-enter the same interpreter on the same thread using the
            // same PyThreadState, as a native event loop would.
            if (python_error.empty())
            {
                py::subinterpreter_scoped_activate active(thread_state);
                try
                {
                    const py::module_ fixture = py::module_::import("plugin_fixture");
                    const std::string marker = fixture.attr("MARKER").cast<std::string>();
                    if (marker != expected_marker ||
                        py::subinterpreter::current().id() != interpreter.id())
                        python_error = "worker thread re-entered the wrong plugin interpreter";
                }
                catch (const py::error_already_set& error)
                {
                    python_error = error.what();
                }
            }
        }
        catch (...)
        {
            native_error = std::current_exception();
        }
    });

    // The main thread still owns the main interpreter GIL from
    // scoped_interpreter. Release it while waiting so a shared-GIL
    // subinterpreter can make progress on this worker thread.
    {
        py::gil_scoped_release release;
        worker.join();
    }

    if (native_error)
        std::rethrow_exception(native_error);

    require(python_error.empty(), "worker-thread Python call failed: " + python_error);
    require(observed_marker == expected_marker, "worker thread observed another plugin's module state");
}

void run_policy(GilPolicy policy, const FixtureTree& fixtures)
{
    const PyInterpreterConfig config = interpreter_config(policy);
    py::subinterpreter plugin_a = py::subinterpreter::create(config);
    py::subinterpreter plugin_b = py::subinterpreter::create(config);

    require(plugin_a.id() != plugin_b.id(), "CPython returned duplicate interpreter identifiers");

    const FixtureSnapshot a_first = inspect_fixture(plugin_a, fixtures.plugin_a());
    const FixtureSnapshot b_first = inspect_fixture(plugin_b, fixtures.plugin_b());
    const FixtureSnapshot a_second = inspect_fixture(plugin_a, fixtures.plugin_a());
    const FixtureSnapshot b_second = inspect_fixture(plugin_b, fixtures.plugin_b());

    require(a_first.marker == "plugin-a", "plugin A imported the wrong package");
    require(b_first.marker == "plugin-b", "plugin B imported the wrong package");
    require(a_first.counter == 0 && a_second.counter == 1, "plugin A module cache/state is not persistent");
    require(b_first.counter == 0 && b_second.counter == 1, "plugin B module cache/state is not persistent");
    require(a_first.interpreter_id == plugin_a.id(), "plugin A import ran in the wrong interpreter");
    require(b_first.interpreter_id == plugin_b.id(), "plugin B import ran in the wrong interpreter");
    require(a_first.interpreter_id != b_first.interpreter_id, "plugin interpreters share interpreter identity");

    verify_exception_containment(plugin_a);
    exercise_worker_thread(plugin_a, "plugin-a");

    const FixtureSnapshot a_after_worker = inspect_fixture(plugin_a, fixtures.plugin_a());
    const FixtureSnapshot b_after_worker = inspect_fixture(plugin_b, fixtures.plugin_b());

    require(a_after_worker.counter == 12, "worker thread did not update plugin A's interpreter-local module state");
    require(b_after_worker.counter == 2, "plugin A worker thread mutated plugin B's module state");

    std::cout << "PASS " << policy_name(policy)
              << ": interpreter ids " << plugin_a.id() << " and " << plugin_b.id()
              << ", independent import state, exception containment, worker-thread activation and teardown\n";
}

} // namespace

int main()
{
    try
    {
        // pybind11 owns CPython initialization/finalization. Do not mix this
        // with raw Py_Initialize() / Py_Finalize() calls.
        PyConfig runtime_config;
        PyConfig_InitIsolatedConfig(&runtime_config);
        runtime_config.site_import = 0;
        runtime_config.user_site_directory = 0;
        runtime_config.use_environment = 0;
        runtime_config.install_signal_handlers = 0;
        runtime_config.parse_argv = 0;

        // KUA must not inherit ambient PYTHONPATH/site-packages or run an
        // unrelated sitecustomize while initializing its process runtime.
        // The bundled runtime will supply its own stdlib/home configuration.
        py::scoped_interpreter runtime(&runtime_config, 0, nullptr, false);
        verify_isolated_runtime();

        const FixtureTree fixtures;
        run_policy(GilPolicy::shared, fixtures);
        run_policy(GilPolicy::own, fixtures);

        std::cout << "PASS embedded CPython subinterpreter feasibility probe\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL embedded CPython subinterpreter feasibility probe: " << error.what() << '\n';
        return 1;
    }
}

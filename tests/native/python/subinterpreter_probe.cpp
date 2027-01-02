#include "plugin_runtime.hpp"
#include <kicad_unstable_api/python_sdk.hpp>

#include <pybind11/eval.h>
#include <pybind11/stl.h>

#include <algorithm>

#include <atomic>
#include <condition_variable>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <chrono>
#include <deque>
#include <exception>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#ifndef KUA_ACTION_PLUGIN_PATH
#error "KUA_ACTION_PLUGIN_PATH must identify the action-inventory example KUA extension."
#endif

#ifndef KUA_SHEET_PLUGIN_PATH
#error "KUA_SHEET_PLUGIN_PATH must identify the schematic-sheet-paths example KUA extension."
#endif
#ifndef KUA_PYTHON_SDK_STUB_PATH
#error "KUA_PYTHON_SDK_STUB_PATH must identify the generated kua.pyi file."
#endif

namespace
{

namespace py = pybind11;

constexpr const char* kActionPluginId = "org.kicad-unstable-api.action-inventory";
constexpr const char* kActionModuleName = "kua_action_inventory_python";
constexpr const char* kSheetPluginId = "org.kicad-unstable-api.schematic-sheet-paths";
constexpr const char* kSheetModuleName = "kua_schematic_sheet_paths_python";

#ifndef KUA_NATIVE_DEPENDENCY_FIXTURE_DIR
#error "KUA_NATIVE_DEPENDENCY_FIXTURE_DIR must identify the compiled dependency fixtures."
#endif

std::thread::id g_gui_thread;
struct Observer
{
    KUA_UiSelectionEventCallback callback{};
    void* data{};
};
Observer observers[2];
KUA_UiCanvasInputCallback canvas_input{};
void* canvas_data{};
std::deque<std::pair<KUA_GuiCallback, void*>> g_queued_gui_callbacks;
std::mutex g_dispatch_mutex;
std::condition_variable g_dispatch_condition;
std::atomic<int> g_dispatch_attempts{};
std::atomic<bool> g_fail_first_dispatch{};
std::atomic<bool> g_block_next_dispatch{};

struct ReentrantPostState final
{
    explicit ReentrantPostState(kua::python_sdk::EditorContext context) : editor(std::move(context)) {}

    kua::python_sdk::EditorContext editor;
    std::mutex mutex;
    std::condition_variable condition;
    bool completed{};
    bool completed_before_destructor_return{};
    bool accepted{};
    std::exception_ptr worker_error;
    std::atomic<int> invoked{};
    std::thread worker;
};

struct ReentrantPostCapture final
{
    std::shared_ptr<ReentrantPostState> state;

    ~ReentrantPostCapture()
    {
        const auto shared = state;
        try {
            shared->worker = std::thread([shared] {
                bool accepted = false;
                std::exception_ptr worker_error;
                try {
                    accepted = shared->editor.post_to_gui(
                        [shared] { shared->invoked.fetch_add(1, std::memory_order_relaxed); });
                } catch (...) {
                    worker_error = std::current_exception();
                }
                {
                    std::lock_guard lock(shared->mutex);
                    shared->accepted = accepted;
                    shared->worker_error = worker_error;
                    shared->completed = true;
                }
                shared->condition.notify_one();
            });

            std::unique_lock lock(shared->mutex);
            shared->completed_before_destructor_return =
                shared->condition.wait_for(lock, std::chrono::seconds(2), [&] { return shared->completed; });
        } catch (...) {
            {
                std::lock_guard lock(shared->mutex);
                shared->worker_error = std::current_exception();
                shared->completed = true;
            }
            shared->condition.notify_one();
        }
    }
};

bool g_dispatch_waiting{};
bool g_release_blocked_dispatch{};
std::mutex g_log_mutex;
std::vector<std::pair<std::int32_t, std::string>> g_log_messages;
bool g_sdk_string_attribute_cleared{};

std::uint64_t g_window_parent{};
std::uint64_t g_window_token{};
std::uint32_t g_window_kind{};
std::int32_t g_window_id{};
std::int32_t g_window_style{};
std::string g_window_create_text;
std::string g_window_set_text;
bool g_window_destroyed{};
std::uint32_t g_window_create_calls{};
std::uint32_t g_window_show_calls{};
std::uint32_t g_window_destroy_calls{};
std::uint32_t g_window_set_text_calls{};

const std::string g_test_perspective = [] {
    std::string value = "layout:";
    for (int i = 0; i < 40; ++i)
        value += "dock-state-";
    value += "\xCE\xA9";
    return value;
}();
std::vector<std::pair<std::string, std::int32_t>> g_perspective_load_calls;

void fake_core_log(std::int32_t level, const char* message)
{
    std::lock_guard lock(g_log_mutex);
    g_log_messages.emplace_back(level, message ? message : "");
}

std::uint64_t fake_window_create(std::uint64_t parent, std::uint32_t kind, std::int32_t id, const char* text,
                                 std::int32_t style)
{
    if (std::this_thread::get_id() != g_gui_thread || !text || (parent != 101 && parent != 202))
        return 0;
    ++g_window_create_calls;
    g_window_parent = parent;
    g_window_kind = kind;
    g_window_id = id;
    g_window_style = style;
    g_window_create_text = text;
    g_window_token = parent + 1000;
    g_window_destroyed = false;
    return g_window_token;
}

std::int32_t fake_window_show(std::uint64_t window, std::int32_t visible)
{
    ++g_window_show_calls;
    if (std::this_thread::get_id() != g_gui_thread || window != g_window_token || g_window_destroyed)
        return -1;
    return visible != 0 ? 1 : 0;
}

std::int32_t fake_window_destroy(std::uint64_t window)
{
    ++g_window_destroy_calls;
    if (std::this_thread::get_id() != g_gui_thread || window != g_window_token || g_window_destroyed)
        return -1;
    g_window_destroyed = true;
    return 1;
}

std::int32_t fake_window_set_text(std::uint64_t window, const char* text)
{
    ++g_window_set_text_calls;
    if (std::this_thread::get_id() != g_gui_thread || window != g_window_token || g_window_destroyed || !text)
        return -1;
    g_window_set_text = text;
    return 1;
}

std::string fake_document_path(std::uint64_t editor_frame)
{
    if (editor_frame == 101)
        return "/project/action-"
               "\xCE\xA9"
               ".kicad_sch";
    if (editor_frame == 202)
        return "/project/board.kicad_pcb";
    return {};
}

std::int32_t fake_document_get_path(std::uint64_t editor_frame, char* buffer, std::uint32_t capacity)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;

    const std::string path = fake_document_path(editor_frame);
    if (path.empty())
        return -1;
    if (!buffer)
        return capacity == 0 ? static_cast<std::int32_t>(path.size()) : -1;
    if (capacity == 0)
        return -1;

    const auto copied = std::min(path.size(), static_cast<std::size_t>(capacity - 1));
    std::copy_n(path.data(), copied, buffer);
    buffer[copied] = '\0';
    return static_cast<std::int32_t>(path.size());
}

std::int32_t fake_document_is_modified(std::uint64_t editor_frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;
    if (editor_frame == 101)
        return 1;
    if (editor_frame == 202)
        return 0;
    return -1;
}

std::int32_t fake_selection_get_count(std::uint64_t editor_frame)
{
    if (std::this_thread::get_id() != g_gui_thread)
        return -1;
    if (editor_frame == 101)
        return 2;
    if (editor_frame == 202)
        return 1;
    return -1;
}

std::int32_t fake_selection_get_item_identity(std::uint64_t editor_frame, std::uint32_t index, char* item_uuid,
                                              std::uint32_t item_uuid_capacity, char* item_class,
                                              std::uint32_t item_class_capacity, char* document_uuid,
                                              std::uint32_t document_uuid_capacity, char* sheet_path,
                                              std::uint32_t sheet_path_capacity)
{
    if (std::this_thread::get_id() != g_gui_thread || !item_uuid || item_uuid_capacity == 0 || !item_class ||
        item_class_capacity == 0 || !document_uuid || document_uuid_capacity == 0 || !sheet_path ||
        sheet_path_capacity == 0)
        return -1;

    std::string uuid;
    std::string item_type;
    std::string document;
    std::string sheet;
    if (editor_frame == 101 && index == 0) {
        uuid = "selection-symbol-001";
        item_type = "SCH_SYMBOL";
        document = "schematic-root-001";
        sheet = "/root/1";
    } else if (editor_frame == 101 && index == 1) {
        uuid = "selection-text-002";
        item_type = "SCH_TEXT";
        document = "schematic-root-001";
        sheet = "/root/1";
    } else if (editor_frame == 202 && index == 0) {
        uuid = "selection-track-001";
        item_type = "PCB_TRACK";
        document = "board-root-001";
        sheet.clear();
    } else {
        return -1;
    }

    // Validate every output before writing any buffer, matching the C ABI's
    // all-or-nothing identity copy contract.
    if (uuid.size() >= item_uuid_capacity || item_type.size() >= item_class_capacity ||
        document.size() >= document_uuid_capacity || sheet.size() >= sheet_path_capacity)
        return -1;

    const auto copy = [](const std::string& value, char* buffer) {
        std::copy(value.begin(), value.end(), buffer);
        buffer[value.size()] = '\0';
    };
    copy(uuid, item_uuid);
    copy(item_type, item_class);
    copy(document, document_uuid);
    copy(sheet, sheet_path);
    return 1;
}

KUA_Status fake_post_to_gui(KUA_GuiCallback callback, void* data)
{
    const int attempt = g_dispatch_attempts.fetch_add(1, std::memory_order_relaxed);
    if (attempt == 0 && g_fail_first_dispatch.exchange(false, std::memory_order_acq_rel)) {
        // Keep the first dispatch in flight long enough for a concurrent
        // worker to enqueue. A serialized implementation times out here and
        // then accepts the second call; the unsynchronized implementation
        // lets the second post succeed before the first failure pops the
        // wrong deque element.
        std::unique_lock lock(g_dispatch_mutex);
        (void)g_dispatch_condition.wait_for(lock, std::chrono::milliseconds(150),
                                            [] { return g_dispatch_attempts.load(std::memory_order_relaxed) >= 2; });
        return KUA_STATUS_INTERNAL_ERROR;
    }

    if (g_block_next_dispatch.exchange(false, std::memory_order_acq_rel)) {
        std::unique_lock lock(g_dispatch_mutex);
        g_queued_gui_callbacks.emplace_back(callback, data);
        g_dispatch_waiting = true;
        g_dispatch_condition.notify_all();
        const bool released =
            g_dispatch_condition.wait_for(lock, std::chrono::seconds(2), [] { return g_release_blocked_dispatch; });
        g_dispatch_waiting = false;
        g_release_blocked_dispatch = false;
        return released ? KUA_STATUS_OK : KUA_STATUS_INTERNAL_ERROR;
    }

    {
        std::lock_guard lock(g_dispatch_mutex);
        g_queued_gui_callbacks.emplace_back(callback, data);
    }
    g_dispatch_condition.notify_all();
    return KUA_STATUS_OK;
}

void pump_one_queued_gui_callback()
{
    std::pair<KUA_GuiCallback, void*> queued;
    {
        std::lock_guard lock(g_dispatch_mutex);
        if (g_queued_gui_callbacks.empty())
            throw std::runtime_error("expected a queued KUA GUI callback");
        queued = g_queued_gui_callbacks.front();
        g_queued_gui_callbacks.pop_front();
    }
    if (!queued.first)
        throw std::runtime_error("KUA queued an empty GUI callback");
    queued.first(queued.second);
}

void require(bool condition, const std::string& message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void verify_native_dependency_compatibility()
{
    const py::module_ sys = py::module_::import("sys");
    sys.attr("path").attr("insert")(0, KUA_NATIVE_DEPENDENCY_FIXTURE_DIR);

    // This downstream-style compiled dependency uses multi-phase module
    // initialization, per-interpreter module state, and explicitly opts in to
    // own-GIL subinterpreters. Its state must be independent in each plugin.
    const py::module_ dependency = py::module_::import("kua_native_dependency_fixture");
    require(dependency.attr("next_value")().cast<Py_ssize_t>() == 1,
            "compiled dependency did not start with fresh module state");
    require(dependency.attr("next_value")().cast<Py_ssize_t>() == 2,
            "compiled dependency did not retain state within its interpreter");

    // A native extension that explicitly opts out must be rejected by CPython
    // before plugin code can use it. Do not silently downgrade this to a
    // shared-GIL or process-global import.
    bool incompatible_rejected = false;
    try {
        (void)py::module_::import("kua_incompatible_native_fixture");
    } catch (const py::error_already_set& error) {
        incompatible_rejected = error.matches(PyExc_ImportError);
    }
    require(incompatible_rejected, "CPython accepted a native extension declaring subinterpreter support unavailable");
    const py::dict modules = sys.attr("modules").cast<py::dict>();
    require(!modules.contains("kua_incompatible_native_fixture"),
            "rejected native extension remained registered in the plugin interpreter");
}

void verify_incompatible_target_environment_is_rejected(kua::embedded_python::plugin_runtime& runtime,
                                                        const KUA_HostApi& action_host)
{
    const std::filesystem::path native_module = KUA_ACTION_PLUGIN_PATH;
    const auto archive = native_module.parent_path() / (std::string(kActionModuleName) + ".python.zip");
    auto backup = archive;
    backup += ".kua-environment-backup";
    auto portable = archive;
    portable += ".portable";
    require(std::filesystem::is_regular_file(archive), "Python compatibility probe archive is missing");
    require(!std::filesystem::exists(backup) && !std::filesystem::exists(portable),
            "Python compatibility probe backup path already exists");
    std::filesystem::copy_file(archive, backup);

    try {
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        runtime.with_interpreter(kActionPluginId, [&](py::module_&) {
            py::dict globals;
            globals["archive_path"] = archive.string();
            globals["plugin_id"] = kActionPluginId;
            globals["native_module"] = kActionModuleName;
            py::module_::import("builtins")
                .attr("exec")(R"PY(
import json
import os
import zipfile

temporary_path = archive_path + ".mismatch"
entries = []
found_metadata = False
with zipfile.ZipFile(archive_path, "r") as source:
    for member in source.infolist():
        content = source.read(member.filename)
        if member.filename == "__kua__/plugin.json":
            metadata = json.loads(content.decode("utf-8"))
            assert metadata["format_version"] == 3
            assert metadata["manifest_version"] == 1
            assert metadata["extension_id"] == plugin_id
            assert metadata["native_module"] == native_module
            assert metadata["distribution_name"] == "kua-action-inventory-python"
            assert metadata["distribution_version"] == "0.1.0"
            metadata["target_environment"]["platform_release"] = "kua-incompatible-test-release"
            content = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("utf-8")
            found_metadata = True
        entries.append((member, content))
if not found_metadata:
    raise RuntimeError("Python compatibility probe found no KUA archive metadata")
with zipfile.ZipFile(temporary_path, "w") as target:
    for member, content in entries:
        target.writestr(member, content)
os.replace(temporary_path, archive_path)
with zipfile.ZipFile(archive_path + ".portable", "w") as target:
    for member, content in entries:
        if member.filename == "__kua__/plugin.json":
            metadata["format_version"] = 4
            metadata["target_environment"]["platform_version"] = "another kernel build"
            content = json.dumps(metadata).encode()
        target.writestr(member, content)
)PY",
                              globals);
        });
        runtime.unload_plugin(kActionPluginId);

        bool rejected = false;
        try {
            runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        } catch (const std::runtime_error& error) {
            rejected = std::string(error.what()).find("target environment mismatch for 'platform_release'") !=
                       std::string::npos;
        }
        require(rejected, "runtime did not reject an archive from a mismatched platform release");
        require(runtime.plugin_count() == 0, "mismatched Python archive was registered or activated");

        // The same kernel change is allowed for portable archives. These
        // must still reject a forged extension ID before importing the binding.
        std::filesystem::copy_file(portable, archive, std::filesystem::copy_options::overwrite_existing);
        std::filesystem::remove(portable);
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        runtime.with_interpreter(kActionPluginId, [&](py::module_&) {
            py::dict globals;
            globals["archive_path"] = archive.string();
            py::module_::import("builtins")
                .attr("exec")(R"PY(
import json
import os
import zipfile

temporary_path = archive_path + ".id-mismatch"
entries = []
with zipfile.ZipFile(archive_path, "r") as source:
    for member in source.infolist():
        content = source.read(member.filename)
        if member.filename == "__kua__/plugin.json":
            metadata = json.loads(content.decode("utf-8"))
            metadata["extension_id"] = "org.example.forged-plugin"
            content = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("utf-8")
        entries.append((member, content))
with zipfile.ZipFile(temporary_path, "w") as target:
    for member, content in entries:
        target.writestr(member, content)
os.replace(temporary_path, archive_path)
)PY",
                              globals);
        });
        runtime.unload_plugin(kActionPluginId);

        bool id_rejected = false;
        try {
            runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        } catch (const std::runtime_error& error) {
            id_rejected = std::string(error.what()).find("manifest extension ID does not match the native module") !=
                          std::string::npos;
        }
        require(id_rejected, "runtime did not reject an archive with a forged extension ID");
        require(runtime.plugin_count() == 0, "forged Python archive was registered or activated");

        // A distribution-version mismatch is caught after importing the native
        // binding module but before the Python entry module is imported.
        std::filesystem::copy_file(backup, archive, std::filesystem::copy_options::overwrite_existing);
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        runtime.with_interpreter(kActionPluginId, [&](py::module_&) {
            py::dict globals;
            globals["archive_path"] = archive.string();
            py::module_::import("builtins")
                .attr("exec")(R"PY(
import json
import os
import zipfile

temporary_path = archive_path + ".manifest-mismatch"
entries = []
with zipfile.ZipFile(archive_path, "r") as source:
    for member in source.infolist():
        content = source.read(member.filename)
        if member.filename == "__kua__/plugin.json":
            metadata = json.loads(content.decode("utf-8"))
            metadata["distribution_version"] = "9.9.9"
            content = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("utf-8")
        entries.append((member, content))
with zipfile.ZipFile(temporary_path, "w") as target:
    for member, content in entries:
        target.writestr(member, content)
os.replace(temporary_path, archive_path)
)PY",
                              globals);
        });
        runtime.unload_plugin(kActionPluginId);

        bool distribution_rejected = false;
        try {
            runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        } catch (const std::runtime_error& error) {
            distribution_rejected =
                std::string(error.what()).find("distribution version does not match") != std::string::npos;
        }
        require(distribution_rejected, "runtime did not reject a Python archive from a different distribution version");
        require(runtime.plugin_count() == 0, "mismatched distribution archive was registered or activated");

        // A forged archive entry must be rejected against the entry compiled
        // from the canonical native manifest, before importing the Python entry.
        std::filesystem::copy_file(backup, archive, std::filesystem::copy_options::overwrite_existing);
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        runtime.with_interpreter(kActionPluginId, [&](py::module_&) {
            py::dict globals;
            globals["archive_path"] = archive.string();
            py::module_::import("builtins")
                .attr("exec")(R"PY(
import json
import os
import zipfile

temporary_path = archive_path + ".entry-mismatch"
entries = []
with zipfile.ZipFile(archive_path, "r") as source:
    for member in source.infolist():
        content = source.read(member.filename)
        if member.filename == "__kua__/plugin.json":
            metadata = json.loads(content.decode("utf-8"))
            metadata["python_entry"] = "forged_entry"
            content = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("utf-8")
        entries.append((member, content))
with zipfile.ZipFile(temporary_path, "w") as target:
    for member, content in entries:
        target.writestr(member, content)
os.replace(temporary_path, archive_path)
)PY",
                              globals);
        });
        runtime.unload_plugin(kActionPluginId);

        bool entry_rejected = false;
        try {
            runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        } catch (const std::runtime_error& error) {
            entry_rejected =
                std::string(error.what()).find("Python archive entry does not match the native plugin manifest") !=
                std::string::npos;
        }
        require(entry_rejected, "runtime did not reject an archive with a forged Python entry");
        require(runtime.plugin_count() == 0, "forged Python entry archive was registered or activated");

        // Existing v2 archives lack manifest identity fields but retain the
        // target/API/entry contract. They remain loadable during the transition.
        std::filesystem::copy_file(backup, archive, std::filesystem::copy_options::overwrite_existing);
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        runtime.with_interpreter(kActionPluginId, [&](py::module_&) {
            py::dict globals;
            globals["archive_path"] = archive.string();
            py::module_::import("builtins")
                .attr("exec")(R"PY(
import json
import os
import zipfile

temporary_path = archive_path + ".legacy-v2"
entries = []
with zipfile.ZipFile(archive_path, "r") as source:
    for member in source.infolist():
        content = source.read(member.filename)
        if member.filename == "__kua__/plugin.json":
            metadata = json.loads(content.decode("utf-8"))
            metadata["format_version"] = 2
            for key in ("manifest_version", "extension_id", "native_module",
                        "distribution_name", "distribution_version"):
                metadata.pop(key, None)
            content = json.dumps(metadata, sort_keys=True, separators=(",", ":")).encode("utf-8")
        entries.append((member, content))
with zipfile.ZipFile(temporary_path, "w") as target:
    for member, content in entries:
        target.writestr(member, content)
os.replace(temporary_path, archive_path)
)PY",
                              globals);
        });
        runtime.unload_plugin(kActionPluginId);
        runtime.load_plugin(kActionPluginId, kActionModuleName, native_module, &action_host);
        require(runtime.plugin_count() == 1, "legacy v2 Python archive was not loaded");
        runtime.unload_plugin(kActionPluginId);
    } catch (...) {
        if (runtime.plugin_count())
            runtime.unload_plugin(kActionPluginId);
        std::error_code error;
        std::filesystem::copy_file(backup, archive, std::filesystem::copy_options::overwrite_existing, error);
        std::filesystem::remove(backup, error);
        std::filesystem::remove(portable, error);
        throw;
    }

    std::filesystem::copy_file(backup, archive, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::remove(backup);
}

template <typename Callback> void run_worker(Callback&& callback, std::atomic<int>& failures)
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

int copy_text(const std::string& value, char* out, std::uint32_t capacity)
{
    if (out && capacity > value.size())
        std::copy_n(value.c_str(), value.size() + 1, out);
    return static_cast<int>(value.size());
}

void install_editor_fixture(KUA_EditorApi& editor, KUA_GraphicsApi& graphics)
{
    editor.ui_document_get_identity = [](std::uint64_t frame, char* out, std::uint32_t n) {
        return copy_text(frame == 101 ? "schematic-root-001" : "board-root-001", out, n);
    };
    editor.ui_schematic_get_current_sheet_path = [](std::uint64_t frame, char* out, std::uint32_t n) {
        return frame == 101 ? copy_text("/root/1", out, n) : -1;
    };
    editor.ui_schematic_get_sheet_path_count = [](std::uint64_t frame, const char* root, std::uint32_t* count) {
        *count = 2;
        return frame == 101 && std::string(root) == "schematic-root-001" ? 1 : -1;
    };
    editor.ui_schematic_get_sheet_path_at = [](std::uint64_t, const char*, std::uint32_t index, char* out,
                                               std::uint32_t n) {
        return copy_text(index == 0 ? "/root/1" : "/root/2", out, n);
    };
    editor.ui_document_get_item_class = [](std::uint64_t, const char*, const char*, const char* id, char* out,
                                           std::uint32_t n) {
        return std::string(id) == "absent" ? 0 : copy_text("SCH_SYMBOL", out, n);
    };
    editor.ui_document_get_item_bounds = [](std::uint64_t, const char*, const char* sheet, const char*, int* has,
                                            double* l, double* t, double* r, double* b) {
        *has = 1;
        *l = *t = 0;
        *r = *b = 40;
        return std::string(sheet) == "/root/2" ? 1 : -1;
    };
    editor.ui_document_focus_items = [](std::uint64_t frame, const char*, const char*, const char* const* ids,
                                        std::uint32_t count, double margin) {
        return frame == 101 && count == 2 && std::string(ids[1]) == "selection-text-002" && margin == 0.1 ? 1 : -1;
    };
    editor.ui_document_focus_item = [](std::uint64_t, const char*, const char*, const char*, double margin) {
        return margin == 0.2 ? 0 : -1;
    };
    editor.ui_selection_clear = [](std::uint64_t, const char* root, const char* sheet) {
        return std::string(root) == "schematic-root-001" && std::string(sheet) == "/root/1" ? 1 : -1;
    };
    editor.ui_selection_set_item_selected = [](std::uint64_t frame, const char*, const char* sheet, const char* id,
                                               int) {
        return frame == 101 && std::string(sheet) == "/root/1" && std::string(id) == "selection-symbol-001" ? 1 : -1;
    };
    editor.ui_symbol_editor_open = [](std::uint64_t) { return std::uint64_t{303}; };
    editor.ui_board_get_item_counts = [](std::uint64_t frame, std::uint64_t* f, std::uint64_t* t, std::uint64_t* d,
                                         std::uint64_t* z) {
        *f = 1;
        *t = 2;
        *d = 3;
        *z = 4;
        return frame == 202 ? 1 : -1;
    };
    graphics.ui_canvas_input_subscribe = [](std::uint64_t, KUA_UiCanvasInputCallback callback, void* data) {
        canvas_input = callback;
        canvas_data = data;
        return std::uint64_t{15};
    };
    graphics.ui_canvas_input_unsubscribe = [](std::uint64_t token) {
        canvas_input = nullptr;
        return token == 15 ? 1 : -1;
    };
    graphics.ui_canvas_query_unique_item_candidate =
        [](std::uint64_t frame, double x, double, int, char* id, std::uint32_t ni, char* type, std::uint32_t nt,
           char* root, std::uint32_t nr, char* path, std::uint32_t np, int* layer, int* has, double*, double*, double*,
           double*, std::uint32_t* count) {
            if (x != 1) {
                *count = x == 0 ? 0 : 2;
                return static_cast<int>(*count);
            }
            *count = 1;
            *layer = 4;
            *has = 0;
            return fake_selection_get_item_identity(frame, 0, id, ni, type, nt, root, nr, path, np);
        };
    graphics.ui_view_get_center = [](std::uint64_t frame, double* x, double* y) {
        if (frame != 101)
            return -1;

        *x = 10;
        *y = 20;
        return 1;
    };
    graphics.ui_view_get_scale = [](std::uint64_t, double* scale) {
        *scale = 2;
        return 1;
    };
    graphics.ui_view_get_viewport = [](std::uint64_t, double* l, double* t, double* r, double* b) {
        *l = *t = 0;
        *r = *b = 40;
        return 1;
    };
    graphics.ui_view_to_world = [](std::uint64_t, int absolute, double x, double y, double* u, double* v) {
        *u = x / 2 + absolute;
        *v = y / 2 + absolute;
        return 1;
    };
    graphics.ui_view_to_screen = [](std::uint64_t, int absolute, double u, double v, double* x, double* y) {
        *x = (u - absolute) * 2;
        *y = (v - absolute) * 2;
        return 1;
    };
    graphics.ui_view_set_scale = [](std::uint64_t, double scale) { return scale == 1 ? 1 : -1; };
    graphics.ui_view_set_center = [](std::uint64_t, double x, double y) { return x == 4 && y == 8 ? 1 : -1; };
    graphics.ui_view_fit_bounds = [](std::uint64_t, double, double, double r, double b, double margin) {
        return r == 40 && b == 40 && margin == 0.1 ? 1 : -1;
    };
    graphics.ui_view_refresh = [](std::uint64_t frame) { return frame == 101 || frame == 202 ? 1 : -1; };
    graphics.overlay_create = [](std::uint64_t frame) {
        return frame == 101 || frame == 202 ? std::uint64_t{77} : std::uint64_t{0};
    };
    graphics.overlay_destroy = [](std::uint64_t overlay) { return overlay == 77 ? 1 : -1; };
    graphics.overlay_clear = [](std::uint64_t overlay) { return overlay == 77 ? 1 : -1; };
    graphics.overlay_set_style = [](std::uint64_t overlay, double, double, double, double, double, double, double,
                                    double, double width, std::int32_t, std::int32_t) {
        return overlay == 77 && std::isfinite(width) && width >= 0.0 ? 1 : -1;
    };
    graphics.overlay_line = [](std::uint64_t overlay, double x1, double y1, double x2, double y2) {
        return overlay == 77 && std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2) ? 1
                                                                                                                 : -1;
    };
    graphics.overlay_circle = [](std::uint64_t overlay, double x, double y, double radius) {
        return overlay == 77 && std::isfinite(x) && std::isfinite(y) && std::isfinite(radius) && radius >= 0.0 ? 1 : -1;
    };
    graphics.overlay_rectangle = [](std::uint64_t overlay, double x1, double y1, double x2, double y2) {
        return overlay == 77 && std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2) ? 1
                                                                                                                 : -1;
    };
    graphics.overlay_segment = [](std::uint64_t overlay, double x1, double y1, double x2, double y2, double width) {
        return overlay == 77 && std::isfinite(x1) && std::isfinite(y1) && std::isfinite(x2) && std::isfinite(y2) &&
                       std::isfinite(width) && width >= 0.0
                   ? 1
                   : -1;
    };
    graphics.overlay_arc = [](std::uint64_t overlay, double x, double y, double radius, double start, double end) {
        return overlay == 77 && std::isfinite(x) && std::isfinite(y) && std::isfinite(radius) && radius >= 0.0 &&
                       std::isfinite(start) && std::isfinite(end)
                   ? 1
                   : -1;
    };
    graphics.overlay_polygon = [](std::uint64_t overlay, const double* points, std::uint32_t count) {
        return overlay == 77 && points && count >= 3 && count <= 4096 ? 1 : -1;
    };
    graphics.overlay_polyline = [](std::uint64_t overlay, const double* points, std::uint32_t count) {
        return overlay == 77 && points && count >= 2 && count <= 4096 ? 1 : -1;
    };
    graphics.overlay_bitmap_text = [](std::uint64_t overlay, const char* text, std::int32_t, std::int32_t, double angle,
                                      std::int32_t width, std::int32_t height) {
        return overlay == 77 && text && std::strlen(text) <= 4096 && std::isfinite(angle) && width > 0 && height > 0
                   ? 1
                   : -1;
    };
}

void verify_example_plugins()
{
    g_gui_thread = std::this_thread::get_id();
    g_sdk_string_attribute_cleared = false;

    KUA_CoreApi core_api{};
    core_api.abi_version = KUA_EXTENSION_ABI_V1;
    core_api.host_build_tag = "embedded-python-sdk-fixture";
    core_api.log = &fake_core_log;

    KUA_WindowsApi windows_api{};
    windows_api.ui_window_create = &fake_window_create;
    windows_api.ui_window_show = &fake_window_show;
    windows_api.ui_window_destroy = &fake_window_destroy;
    windows_api.ui_window_set_text = &fake_window_set_text;

    KUA_EditorApi editor_api{};
    editor_api.ui_document_get_path = &fake_document_get_path;
    editor_api.ui_document_is_modified = &fake_document_is_modified;
    editor_api.ui_schematic_read_symbol = [](uint64_t frame, const char* doc, const char* path, const char* id,
                                             KUA_SchematicSymbolVisitor copy, void* data) {
        if (frame != 101 || std::string(doc) != "schematic-root-001" || std::string(path) != "/root/1" ||
            std::string(id) != "selection-symbol-001")
            return -1;
        const KUA_SymbolFieldView fields[] = {{"Rail", "3V3"}, {"Mode", "Auto"}};
        const KUA_SchematicSymbolView view{"/project/top.kicad_sch", "power", "Supply", "X2", fields, 2};
        return copy(&view, data);
    };
    editor_api.ui_selection_get_count = &fake_selection_get_count;
    editor_api.ui_selection_get_item_identity = &fake_selection_get_item_identity;

    editor_api.ui_selection_observe = [](std::uint64_t frame, KUA_UiSelectionEventCallback callback, void* data) {
        const auto index = frame == 202 ? 1 : 0;
        observers[index] = {callback, data};
        return std::uint64_t(1 + index);
    };
    editor_api.ui_selection_unobserve = [](std::uint64_t token) {
        observers[token - 1] = {};
        return 1;
    };
    KUA_DispatchApi dispatch{};
    dispatch.post_to_gui = &fake_post_to_gui;
    KUA_GraphicsApi graphics{};
    install_editor_fixture(editor_api, graphics);
    KUA_HostApi action_host{};
    action_host.graphics = &graphics;
    action_host.dispatch = &dispatch;
    action_host.abi_version = KUA_EXTENSION_ABI_V1;
    action_host.host_build_tag = "embedded-python-sdk-action-host";
    action_host.editor_kind = KUA_EDITOR_SCHEMATIC;
    action_host.core = &core_api;
    action_host.editor = &editor_api;
    action_host.windows = &windows_api;

    auto& windows = windows_api;
    windows.ui_window_get_size = [](std::uint64_t, int* w, int* h) {
        *w = 300;
        *h = 200;
        return 1;
    };
    windows.ui_window_set_focus = [](std::uint64_t window) { return window == 12 ? 1 : -1; };
    KUA_DockingApi docking{};
    docking.ui_aui_get_manager = [](std::uint64_t) { return std::uint64_t{11}; };
    docking.ui_aui_get_pane_count = [](std::uint64_t) { return 1; };
    docking.ui_aui_get_pane_window = [](std::uint64_t, std::uint32_t) { return std::uint64_t{12}; };
    docking.ui_aui_pane_get_caption = [](std::uint64_t, std::uint64_t, char* out, std::uint32_t n) {
        return copy_text("Blocks", out, n);
    };
    docking.ui_aui_pane_show = [](std::uint64_t, std::uint64_t window, int visible) {
        return window == 12 && visible ? 1 : -1;
    };
    docking.ui_aui_save_perspective = [](std::uint64_t manager, char* out, std::uint32_t capacity) {
        return manager == 11 ? copy_text(g_test_perspective, out, capacity) : -1;
    };
    docking.ui_aui_load_perspective = [](std::uint64_t manager, const char* perspective, int update) {
        if (manager != 11 || !perspective)
            return -1;
        g_perspective_load_calls.emplace_back(perspective, update);
        return g_perspective_load_calls.back().first == g_test_perspective ? 1 : 0;
    };
    docking.ui_aui_update = [](std::uint64_t) { return 1; };
    action_host.docking = &docking;
    KUA_MenusApi menus{};
    menus.ui_menu_bar_get = [](std::uint64_t) { return std::uint64_t{5}; };
    menus.ui_menu_bar_get_menu_count = [](std::uint64_t) { return 1; };
    menus.ui_menu_bar_get_menu = [](std::uint64_t, std::uint32_t) { return std::uint64_t{6}; };
    menus.ui_menu_bar_get_label = [](std::uint64_t, std::uint32_t, char* out, std::uint32_t n) {
        copy_text("Tools", out, n);
        return 1;
    };
    menus.ui_menu_get_item_count = [](std::uint64_t) { return 3; };
    action_host.menus = &menus;
    KUA_PropertiesApi properties{};
    properties.ui_properties_get_panel = [](std::uint64_t) { return std::uint64_t{12}; };
    properties.ui_properties_get_grid = [](std::uint64_t) { return std::uint64_t{13}; };
    properties.ui_property_grid_get_string = [](std::uint64_t, const char* name, char* out, std::uint32_t n) {
        if (std::string(name) == "KUA_PYTHON_SDK_TEXT") {
            copy_text("value Ω", out, n);
            return 1;
        }
        const auto count = std::min(n - 1, 350u);
        std::fill_n(out, count, 'a');
        out[count] = 0;
        return 1;
    };
    properties.ui_property_grid_get_bool = [](std::uint64_t, const char* name, int* out) {
        *out = std::string(name) == "KUA_PYTHON_SDK_BOOL" ? 1 : 0;
        return 1;
    };
    properties.ui_property_grid_get_int = [](std::uint64_t, const char* name, std::int64_t* out) {
        *out = std::string(name) == "KUA_PYTHON_SDK_INT" ? 12345 : (1LL << 40);
        return 1;
    };
    properties.ui_property_grid_get_float = [](std::uint64_t, const char* name, double* out) {
        *out = std::string(name) == "KUA_PYTHON_SDK_FLOAT" ? 1.25 : 1.5;
        return 1;
    };
    properties.ui_property_grid_delete = [](std::uint64_t grid, const char* name) {
        return grid == 13 && name && *name ? 1 : -1;
    };
    properties.ui_property_grid_append_category = [](std::uint64_t grid, const char* label, const char* name) {
        return grid == 13 && label && *label && name && *name ? 1 : -1;
    };
    properties.ui_property_grid_append_string_in_category = [](std::uint64_t grid, const char* category,
                                                               const char* label, const char* name, const char* value) {
        return grid == 13 && category && *category && label && *label && name && *name && value ? 1 : -1;
    };
    properties.ui_property_grid_append_bool_in_category = [](std::uint64_t grid, const char* category,
                                                             const char* label, const char* name, std::int32_t) {
        return grid == 13 && category && *category && label && *label && name && *name ? 1 : -1;
    };
    properties.ui_property_grid_append_int_in_category = [](std::uint64_t grid, const char* category, const char* label,
                                                            const char* name, std::int64_t) {
        return grid == 13 && category && *category && label && *label && name && *name ? 1 : -1;
    };
    properties.ui_property_grid_append_float_in_category = [](std::uint64_t grid, const char* category,
                                                              const char* label, const char* name, double) {
        return grid == 13 && category && *category && label && *label && name && *name ? 1 : -1;
    };
    properties.ui_property_grid_set_attribute_string = [](std::uint64_t grid, const char* name, const char* attribute,
                                                          const char* value) {
        return grid == 13 && name && *name && attribute && *attribute && value ? 1 : -1;
    };
    properties.ui_property_grid_get_attribute_string = [](std::uint64_t grid, const char* name, const char* attribute,
                                                          char* out, std::uint32_t n) {
        if (grid != 13 || !name || !attribute || !out || n == 0)
            return -1;
        if (std::string(attribute) == "KUA_SDK_STRING_ATTR" && g_sdk_string_attribute_cleared)
            return 0;
        copy_text("Ω value", out, n);
        return 1;
    };
    properties.ui_property_grid_set_attribute_bool = [](std::uint64_t grid, const char* name, const char* attribute,
                                                        std::int32_t) {
        return grid == 13 && name && *name && attribute && *attribute ? 1 : -1;
    };
    properties.ui_property_grid_get_attribute_bool = [](std::uint64_t grid, const char* name, const char* attribute,
                                                        std::int32_t* out) {
        if (grid != 13 || !name || !attribute || !out)
            return -1;
        *out = 1;
        return 1;
    };
    properties.ui_property_grid_set_attribute_int = [](std::uint64_t grid, const char* name, const char* attribute,
                                                       std::int64_t) {
        return grid == 13 && name && *name && attribute && *attribute ? 1 : -1;
    };
    properties.ui_property_grid_get_attribute_int = [](std::uint64_t grid, const char* name, const char* attribute,
                                                       std::int64_t* out) {
        if (grid != 13 || !name || !attribute || !out)
            return -1;
        *out = 987;
        return 1;
    };
    properties.ui_property_grid_set_attribute_float = [](std::uint64_t grid, const char* name, const char* attribute,
                                                         double) {
        return grid == 13 && name && *name && attribute && *attribute ? 1 : -1;
    };
    properties.ui_property_grid_get_attribute_float = [](std::uint64_t grid, const char* name, const char* attribute,
                                                         double* out) {
        if (grid != 13 || !name || !attribute || !out)
            return -1;
        *out = 2.5;
        return 1;
    };
    properties.ui_property_grid_clear_attribute = [](std::uint64_t grid, const char* name, const char* attribute) {
        if (grid != 13 || !name || !attribute)
            return -1;
        if (std::string(attribute) == "KUA_SDK_STRING_ATTR")
            g_sdk_string_attribute_cleared = true;
        return 1;
    };
    action_host.properties = &properties;

    KUA_HostApi sheet_host{};
    sheet_host.abi_version = KUA_EXTENSION_ABI_V1;
    sheet_host.host_build_tag = "embedded-python-sdk-sheet-host";
    sheet_host.editor_kind = KUA_EDITOR_PCB;
    sheet_host.graphics = &graphics;
    sheet_host.core = &core_api;
    sheet_host.editor = &editor_api;
    sheet_host.windows = &windows_api;

    kua::embedded_python::plugin_runtime runtime;

    verify_incompatible_target_environment_is_rejected(runtime, action_host);
    runtime.load_plugin(kActionPluginId, kActionModuleName, KUA_ACTION_PLUGIN_PATH, &action_host);
    runtime.load_plugin(kSheetPluginId, kSheetModuleName, KUA_SHEET_PLUGIN_PATH, &sheet_host);
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});
    runtime.set_editor_context(kSheetPluginId, KUA_EditorContext{KUA_EDITOR_PCB, 202});

    // Exercise both halves of CPython's native-extension compatibility gate
    // in both independently owned plugin interpreters.
    for (const auto* plugin : {kActionPluginId, kSheetPluginId})
        runtime.with_interpreter(plugin, [](pybind11::module_&) { verify_native_dependency_compatibility(); });

    const auto smoke = [&](const char* id, const char* function) { runtime.call<void>(id, function); };
    smoke(kActionPluginId, "check_editor");
    smoke(kSheetPluginId, "check_editor");
    require(g_perspective_load_calls ==
                std::vector<std::pair<std::string, std::int32_t>>{{g_test_perspective, 0},
                                                                  {"not-the-saved-perspective", 1}},
            "Python editor AUI perspective load did not preserve the UTF-8 payload and update mode");
#ifdef KUA_TEST_BLOCKS
    smoke(kActionPluginId, "check_blocks");
    smoke(kSheetPluginId, "check_no_blocks");
#endif
    const auto previous = observers[0];
    const auto old_input = canvas_input;
    auto* old_data = canvas_data;
    KUA_UiCanvasInputEvent input{};
    input.event_kind = KUA_UI_CANVAS_LEFT_DOWN;
    input.world_x = 1;
    require(old_input && old_input(101, &input, old_data) == 1, "Python failed to consume an explicitly handled input");
    input.event_kind = KUA_UI_CANVAS_POINTER_MOVE;
    require(old_input(101, &input, old_data) == 0, "pointer move was consumed without explicit True");

    previous.callback(101, KUA_UI_SELECTION_CHANGED, 2, previous.data);
    observers[1].callback(202, KUA_UI_SELECTION_CHANGED, 1, observers[1].data);
    smoke(kActionPluginId, "queue_gui");
    runtime.set_editor_context(kActionPluginId, {});
    input.event_kind = KUA_UI_CANVAS_LEFT_DOWN;
    require(!canvas_input && old_input(101, &input, old_data) == 0, "stale canvas callback remained active");
    require(!observers[0].callback, "reset did not revoke selection subscription");
    smoke(kActionPluginId, "check_reset");
    runtime.set_editor_context(kActionPluginId, {KUA_EDITOR_SCHEMATIC, 101});

    previous.callback(101, KUA_UI_SELECTION_CHANGED, 2, previous.data);
    pump_one_queued_gui_callback();
    const auto events = [&](const char* id) { return runtime.call<std::vector<int>>(id, "events"); };
    require(events(kActionPluginId) == std::vector<int>({101, 2, 0, 101}), "stale or misrouted Python callback");
    require(events(kSheetPluginId) == std::vector<int>({202, 1}), "selection crossed plugin boundaries");

    // Explicit Python listeners share the existing editor-session observer,
    // receive copied snapshots, and remain isolated by plugin subinterpreter.
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "first"),
            "first Python selection subscriber did not register");
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "second"),
            "second Python selection subscriber did not register");
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "throws", false, true),
            "throwing Python selection subscriber did not register");
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "self", true),
            "self-removing Python selection subscriber did not register");
    require(runtime.call<bool>(kSheetPluginId, "register_selection_subscription", "sheet"),
            "second plugin selection subscriber did not register");
    require(observers[0].callback && observers[1].callback,
            "Python listeners did not reuse one native selection observer per plugin/editor");

    observers[0].callback(101, KUA_UI_SELECTION_CHANGED, 2, observers[0].data);
    observers[1].callback(202, KUA_UI_SELECTION_CHANGED, 1, observers[1].data);
    const auto action_subscription_events =
        runtime.call<std::vector<std::string>>(kActionPluginId, "selection_subscription_events");
    const auto sheet_subscription_events =
        runtime.call<std::vector<std::string>>(kSheetPluginId, "selection_subscription_events");
    const auto action_snapshot = std::string("selection-symbol-001|SCH_SYMBOL|schematic-root-001|/root/1;"
                                             "selection-text-002|SCH_TEXT|schematic-root-001|/root/1");
    const auto sheet_snapshot = std::string("selection-track-001|PCB_TRACK|board-root-001|");
    require(action_subscription_events ==
                std::vector<std::string>{"first:" + action_snapshot, "second:" + action_snapshot,
                                         "throws:" + action_snapshot, "self:" + action_snapshot},
            "Python subscribers did not receive the exact copied selection snapshot or self-unsubscribe");
    require(sheet_subscription_events == std::vector<std::string>{"sheet:" + sheet_snapshot},
            "selection snapshot was routed into the wrong plugin subinterpreter");
    require(!runtime.call<bool>(kActionPluginId, "selection_subscription_active", "self"),
            "a self-unsubscribed selection callback remained registered");
    require(runtime.call<bool>(kActionPluginId, "selection_subscription_active", "first") &&
                runtime.call<bool>(kActionPluginId, "selection_subscription_active", "second"),
            "manual selection subscriptions became inactive before reset");

    bool subscriber_exception_logged = false;
    {
        std::lock_guard lock(g_log_mutex);
        subscriber_exception_logged = std::any_of(g_log_messages.begin(), g_log_messages.end(), [](const auto& entry) {
            return entry.second.find("expected selection subscription callback exception") != std::string::npos;
        });
    }
    require(subscriber_exception_logged, "Python selection callback exception was not contained and logged");
    require(runtime.call<bool>(kActionPluginId, "unregister_selection_subscription", "first"),
            "manual selection unsubscribe failed");
    require(!runtime.call<bool>(kActionPluginId, "selection_subscription_active", "first"),
            "manual selection unsubscribe left the callback active");
    runtime.call<void>(kActionPluginId, "clear_selection_subscription_events");
    observers[0].callback(101, KUA_UI_SELECTION_CHANGED, 2, observers[0].data);
    require(runtime.call<std::vector<std::string>>(kActionPluginId, "selection_subscription_events") ==
                std::vector<std::string>{"second:" + action_snapshot, "throws:" + action_snapshot},
            "a manually unsubscribed callback fired again or a surviving callback was suppressed");
    require(runtime.call<bool>(kActionPluginId, "unregister_selection_subscription", "second"),
            "second selection unsubscribe failed");
    require(runtime.call<bool>(kActionPluginId, "unregister_selection_subscription", "throws"),
            "throwing selection unsubscribe failed");

    // A failing editor-created hook may already have attached native UI. The
    // runtime must revoke the partially-created session and call reset once
    // more so the extension can dispose of that UI before another context arrives.
    const auto resets_before_failure = runtime.call<std::int32_t>(kActionPluginId, "editor_reset_count");
    runtime.call<void>(kActionPluginId, "fail_next_editor_created");
    bool editor_creation_failed = false;
    try {
        runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 303});
    } catch (const std::runtime_error& error) {
        editor_creation_failed =
            std::string(error.what()).find("expected editor creation failure") != std::string::npos;
    }
    require(editor_creation_failed, "editor-created failure was not propagated to the native caller");
    require(runtime.call<bool>(kActionPluginId, "editor_context_is_missing"),
            "failed editor creation left a published current_editor context");
    require(runtime.call<std::int32_t>(kActionPluginId, "editor_reset_count") == resets_before_failure + 2,
            "editor reset was not called for both the old context and failed creation rollback");
    bool rollback_cleanup_error_logged = false;
    {
        std::lock_guard lock(g_log_mutex);
        rollback_cleanup_error_logged =
            std::any_of(g_log_messages.begin(), g_log_messages.end(), [](const auto& entry) {
                return entry.second.find("expected editor reset cleanup failure") != std::string::npos;
            });
        // Keep the later CoreClient log-forwarding assertion independent of this
        // deliberately injected rollback-cleanup diagnostic.
        g_log_messages.clear();
    }
    require(rollback_cleanup_error_logged, "editor reset cleanup failure was not logged during creation rollback");
    require(!observers[0].callback, "failed editor creation retained its selection observer");
    require(runtime.call<bool>(kActionPluginId, "stale_editor_handler_is_rejected"),
            "failed editor creation retained a callable native-to-Python handler");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});
    require(runtime.call<bool>(kActionPluginId, "editor_context_is_missing") == false,
            "plugin could not create a fresh editor context after rollback");

    // Reset once more, remove the legacy callback hook, and prove that the new
    // SDK subscription API lazily creates the native RAII observer on demand.
    runtime.set_editor_context(kActionPluginId, {});
    runtime.with_interpreter(kActionPluginId, [](pybind11::module_&) {
        py::delattr(py::module_::import(kActionModuleName).attr("plugin"), "on_selection_changed");
    });
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});
    require(!observers[0].callback, "runtime eagerly subscribed without a legacy hook or Python listener");
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "lazy"),
            "lazy Python selection subscription did not register");
    require(observers[0].callback, "Python selection listener did not create its native observer lazily");
    runtime.call<void>(kActionPluginId, "clear_selection_subscription_events");
    observers[0].callback(101, KUA_UI_SELECTION_CHANGED, 2, observers[0].data);
    require(runtime.call<std::vector<std::string>>(kActionPluginId, "selection_subscription_events") ==
                std::vector<std::string>{"lazy:" + action_snapshot},
            "lazy native selection observer did not deliver the copied snapshot");

    // Copy the bound context while its interpreter is active. Keep these
    // native race tests in the linked probe executable: plugin extensions do
    // not import the runtime's private out-of-line implementation symbols.
    const auto editor_context = runtime.with_interpreter(kActionPluginId, [](pybind11::module_&) {
        return pybind11::module_::import("kua").attr("current_editor").cast<kua::python_sdk::EditorContext>();
    });

    runtime.with_interpreter(kActionPluginId, [](pybind11::module_&) {
        py::exec(R"(
import kua
editor = kua.current_editor
symbol = editor.symbol(editor.selection()[0])
assert (symbol.library, symbol.name, symbol.reference) == ("power", "Supply", "X2")
assert dict(symbol.fields) == {"Rail": "3V3", "Mode": "Auto"}
try:
    editor.symbol(editor.selection()[1])
except RuntimeError:
    pass
else:
    raise AssertionError("A text item resolved as a symbol")
)");
    });

    // Force one worker post to fail while a second worker is already trying
    // to queue. The failed post must remove only its own callback, leaving the
    // accepted second post as the one that runs.
    g_dispatch_attempts.store(0, std::memory_order_relaxed);
    g_fail_first_dispatch.store(true, std::memory_order_release);
    std::atomic<int> first_accepted{-1};
    std::atomic<int> second_accepted{-1};
    std::atomic<int> first_invoked{};
    std::atomic<int> second_invoked{};
    std::thread second_poster([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const bool accepted =
            editor_context.post_to_gui([&] { second_invoked.fetch_add(1, std::memory_order_relaxed); });
        second_accepted.store(accepted ? 1 : 0, std::memory_order_release);
    });
    const bool first_result =
        editor_context.post_to_gui([&] { first_invoked.fetch_add(1, std::memory_order_relaxed); });
    first_accepted.store(first_result ? 1 : 0, std::memory_order_release);
    second_poster.join();
    require(first_accepted.load(std::memory_order_acquire) == 0 && second_accepted.load(std::memory_order_acquire) == 1,
            "controlled dispatch should reject the first post and accept the second");
    pump_one_queued_gui_callback();
    require(first_invoked.load(std::memory_order_relaxed) == 0 && second_invoked.load(std::memory_order_relaxed) == 1,
            "a rejected GUI post removed or executed another worker's callback");

    // Destroying a rejected callback may run arbitrary capture destructors.
    // Model a finalizer that re-enters post_to_gui() on a worker. The capture
    // destructor waits for at most two seconds, so the broken lock-scope
    // implementation fails deterministically instead of hanging the CTest.
    auto reentrant_state = std::make_shared<ReentrantPostState>(editor_context);
    auto reentrant_capture = std::make_shared<ReentrantPostCapture>();
    reentrant_capture->state = reentrant_state;
    g_dispatch_attempts.store(0, std::memory_order_relaxed);
    g_fail_first_dispatch.store(true, std::memory_order_release);
    const bool reentrant_outer_accepted = editor_context.post_to_gui([capture = std::move(reentrant_capture)] {});
    if (reentrant_state->worker.joinable())
        reentrant_state->worker.join();

    bool reentrant_completed = false;
    bool reentrant_completed_before_return = false;
    bool reentrant_inner_accepted = false;
    std::exception_ptr reentrant_worker_error;
    {
        std::lock_guard lock(reentrant_state->mutex);
        reentrant_completed = reentrant_state->completed;
        reentrant_completed_before_return = reentrant_state->completed_before_destructor_return;
        reentrant_inner_accepted = reentrant_state->accepted;
        reentrant_worker_error = reentrant_state->worker_error;
    }
    require(!reentrant_outer_accepted, "the controlled outer GUI post should be rejected");
    require(reentrant_completed, "the re-entrant worker did not finish after the outer post returned");
    if (reentrant_worker_error)
        std::rethrow_exception(reentrant_worker_error);
    require(reentrant_completed_before_return,
            "a rejected callback capture was destroyed while pending_mutex was still held");
    require(reentrant_inner_accepted, "the re-entrant GUI post was not accepted after rejection");
    pump_one_queued_gui_callback();
    require(reentrant_state->invoked.load(std::memory_order_relaxed) == 1,
            "the callback posted by the rejected capture's destructor was not delivered exactly once");

    // Keep a worker inside post_to_gui while the editor is reset. Reset must
    // wait for the in-flight host dispatch, revoke the session on the owner
    // thread, and suppress the already-queued host callback afterward.
    {
        std::lock_guard lock(g_dispatch_mutex);
        g_dispatch_waiting = false;
        g_release_blocked_dispatch = false;
    }
    g_block_next_dispatch.store(true, std::memory_order_release);
    std::atomic<int> blocked_accepted{-1};
    std::atomic<int> blocked_invoked{};
    std::thread blocked_poster([&] {
        const bool accepted =
            editor_context.post_to_gui([&] { blocked_invoked.fetch_add(1, std::memory_order_relaxed); });
        blocked_accepted.store(accepted ? 1 : 0, std::memory_order_release);
    });
    {
        std::unique_lock lock(g_dispatch_mutex);
        require(g_dispatch_condition.wait_for(lock, std::chrono::seconds(1), [] { return g_dispatch_waiting; }),
                "worker did not enter the deliberately blocked GUI dispatch");
    }
    std::thread release_dispatch([] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        {
            std::lock_guard lock(g_dispatch_mutex);
            g_release_blocked_dispatch = true;
        }
        g_dispatch_condition.notify_all();
    });
    runtime.set_editor_context(kActionPluginId, {});
    // Pump before joining the posting worker. With the old implementation its
    // temporary strong session reference kept the reset callback active.
    pump_one_queued_gui_callback();
    release_dispatch.join();
    blocked_poster.join();
    require(blocked_accepted.load(std::memory_order_acquire) == 1 &&
                blocked_invoked.load(std::memory_order_relaxed) == 0,
            "an in-flight GUI post executed after its editor context was reset");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});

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

    // The common built-in 'kua' module is initialized separately inside both
    // subinterpreters. The fixture's Python code imports it and exercises only
    // copied values, opaque tokens and narrow C ABI clients.
    const auto action_context =
        runtime.call<std::pair<std::uint32_t, std::uint64_t>>(kActionPluginId, "editor_context");
    const auto sheet_context = runtime.call<std::pair<std::uint32_t, std::uint64_t>>(kSheetPluginId, "editor_context");
    require(action_context == std::make_pair(static_cast<std::uint32_t>(KUA_EDITOR_SCHEMATIC), std::uint64_t{101}),
            "action-inventory Python SDK did not receive a copied typed editor context");
    require(sheet_context == std::make_pair(static_cast<std::uint32_t>(KUA_EDITOR_PCB), std::uint64_t{202}),
            "schematic-sheet-paths Python SDK did not receive its own editor context");

    const auto sdk_docs = runtime.call<std::pair<std::string, std::string>>(kActionPluginId, "sdk_documentation");
    require(sdk_docs.first.find("modified") != std::string::npos && sdk_docs.second.find("UTF-8") != std::string::npos,
            "Doxygen documentation was not carried into the generated Python method docstrings");

    for (const auto* plugin : {kActionPluginId, kSheetPluginId})
        runtime.call<void>(plugin, "generated_surface_parity", std::string(KUA_PYTHON_SDK_STUB_PATH));

    using sdk_window_result =
        std::tuple<bool, bool, std::uint64_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t>;
    const auto action_windows = runtime.call<sdk_window_result>(kActionPluginId, "sdk_window_operations");
    require(action_windows == sdk_window_result{true, true, 1101, 1, 0, 1, 1, -1},
            "action-inventory Python window client returned incorrect handles or operation results");
    require(g_window_parent == 101 && g_window_kind == KUA_UI_WINDOW_PANEL && g_window_id == -1 &&
                g_window_style == 23 && g_window_create_text == "Python-created KUA child" &&
                g_window_set_text == "Updated Python child",
            "action-inventory Python window client did not forward its native construction/text values");

    const auto sheet_windows = runtime.call<sdk_window_result>(kSheetPluginId, "sdk_window_operations");
    require(sheet_windows == sdk_window_result{true, true, 1202, 1, 0, 1, 1, -1},
            "schematic-sheet-paths Python window client returned incorrect handles or operation results");
    require(g_window_parent == 202 && g_window_kind == KUA_UI_WINDOW_PANEL && g_window_id == -1 &&
                g_window_style == 23 && g_window_create_text == "Python-created KUA child" &&
                g_window_set_text == "Updated Python child",
            "schematic-sheet-paths Python window client did not forward its native construction/text values");

    const auto action_versions = runtime.call<std::pair<std::int32_t, std::uint32_t>>(kActionPluginId, "api_versions");
    const auto sheet_versions = runtime.call<std::pair<std::int32_t, std::uint32_t>>(kSheetPluginId, "api_versions");
    require(action_versions == std::make_pair(1, KUA_EXTENSION_ABI_V1),
            "action plugin Python SDK and host ABI versions were not exposed independently");
    require(sheet_versions == std::make_pair(1, KUA_EXTENSION_ABI_V1),
            "sheet plugin Python SDK version leaked or did not match the host ABI");

    const auto action_metadata =
        runtime.call<std::tuple<std::uint32_t, std::string, std::uint32_t>>(kActionPluginId, "host_metadata");
    const auto sheet_metadata =
        runtime.call<std::tuple<std::uint32_t, std::string, std::uint32_t>>(kSheetPluginId, "host_metadata");
    require(action_metadata == std::make_tuple(KUA_EXTENSION_ABI_V1, "embedded-python-sdk-action-host",
                                               static_cast<std::uint32_t>(KUA_EDITOR_SCHEMATIC)),
            "action-inventory host metadata was not copied into its Python facade");
    require(sheet_metadata == std::make_tuple(KUA_EXTENSION_ABI_V1, "embedded-python-sdk-sheet-host",
                                              static_cast<std::uint32_t>(KUA_EDITOR_PCB)),
            "schematic-sheet-paths host metadata leaked from another plugin");

    const auto action_path = runtime.call<std::pair<std::int32_t, std::string>>(kActionPluginId, "document_path");
    const auto sheet_path = runtime.call<std::pair<std::int32_t, std::string>>(kSheetPluginId, "document_path");
    require(action_path ==
                std::make_pair(static_cast<std::int32_t>(std::string("/project/action-\xCE\xA9.kicad_sch").size()),
                               std::string("/project/action-\xCE\xA9.kicad_sch")),
            "action-inventory Python SDK did not copy the UTF-8 document path or preserve its byte length");
    require(sheet_path == std::make_pair(static_cast<std::int32_t>(std::string("/project/board.kicad_pcb").size()),
                                         std::string("/project/board.kicad_pcb")),
            "schematic-sheet-paths Python SDK did not return its own document path");

    require(runtime.call<std::int32_t>(kActionPluginId, "selection_count") == 2,
            "action plugin Python SDK returned an incorrect native selection count");
    require(runtime.call<std::int32_t>(kSheetPluginId, "selection_count") == 1,
            "sheet plugin Python SDK returned an incorrect native selection count");

    using selection_result = kua::python_sdk::SelectionItemResult;
    const auto action_item = runtime.call<selection_result>(kActionPluginId, "selection_item_at", 0);
    require(action_item.status == 1 && action_item.has_item,
            "action plugin did not return a copied selected-item identity");
    require(action_item.item.uuid == "selection-symbol-001" && action_item.item.item_class == "SCH_SYMBOL" &&
                action_item.item.document_uuid == "schematic-root-001" && action_item.item.sheet_path == "/root/1",
            "action plugin selected-item value did not preserve the four UTF-8 identity fields");

    const auto sheet_item = runtime.call<selection_result>(kSheetPluginId, "selection_item_at", 0);
    require(sheet_item.status == 1 && sheet_item.has_item,
            "sheet plugin did not return a copied selected-item identity");
    require(sheet_item.item.uuid == "selection-track-001" && sheet_item.item.item_class == "PCB_TRACK" &&
                sheet_item.item.document_uuid == "board-root-001" && sheet_item.item.sheet_path.empty(),
            "sheet plugin selection identity did not preserve PCB document/sheet semantics");

    const auto invalid_selection = runtime.call<selection_result>(kActionPluginId, "selection_item_at", 99);
    require(invalid_selection.status == -1 && !invalid_selection.has_item,
            "invalid selection index did not preserve the C ABI error without returning a partial value");

    require(runtime.call<std::int32_t>(kActionPluginId, "document_is_modified") == 1,
            "Python editor client did not preserve the modified-state value 1");
    require(runtime.call<std::int32_t>(kSheetPluginId, "document_is_modified") == 0,
            "Python editor client coerced the clean-state value 0");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 999});
    require(!runtime.call<bool>(kActionPluginId, "selection_subscription_active", "lazy"),
            "editor reset left a Python selection subscription active");
    require(runtime.call<bool>(kActionPluginId, "unregister_selection_subscription", "lazy"),
            "reset-invalidated selection handle was not idempotently disposable");
    require(runtime.call<std::int32_t>(kActionPluginId, "document_is_modified") == -1,
            "Python editor client did not preserve the invalid/stale-handle value -1");
    require(runtime.call<std::pair<std::int32_t, std::string>>(kActionPluginId, "document_path").first == -1,
            "Python editor client did not preserve an invalid document-path result");
    runtime.set_editor_context(kActionPluginId, KUA_EditorContext{KUA_EDITOR_SCHEMATIC, 101});
    require(runtime.call<bool>(kActionPluginId, "register_selection_subscription", "worker-reset"),
            "worker-reset selection listener did not register");
    require(observers[0].callback, "worker-reset listener did not attach native selection observation");

    runtime.call<void>(kActionPluginId, "log", 2, "action plugin Python SDK log");
    runtime.call<void>(kSheetPluginId, "log", 3, "sheet plugin Python SDK log");
    {
        std::lock_guard lock(g_log_mutex);
        require(g_log_messages.size() == 2, "Python core client did not forward both log calls");
        require(g_log_messages[0] == std::make_pair(2, std::string("action plugin Python SDK log")),
                "action plugin log message or severity was changed");
        require(g_log_messages[1] == std::make_pair(3, std::string("sheet plugin Python SDK log")),
                "sheet plugin log message or severity was changed");
    }

    require(runtime.call<std::int64_t>(kActionPluginId, "increment") == 1,
            "action plugin Python helper module did not start with a fresh module state");
    require(runtime.call<std::int64_t>(kSheetPluginId, "increment") == 1,
            "sheet plugin imported another interpreter's Python helper module state");
    require(runtime.call<std::int64_t>(kActionPluginId, "increment") == 2,
            "action plugin Python helper module did not preserve its local state");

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
                require(runtime.call<std::int32_t>(kActionPluginId, "document_is_modified") == -1,
                        "Python editor client failed to preserve the host's off-GUI-thread rejection");
                smoke(kActionPluginId, "check_wrong_thread");
                smoke(kActionPluginId, "queue_gui");
                const auto registration_error =
                    runtime.call<std::string>(kActionPluginId, "subscribe_selection_from_wrong_thread");
                if (registration_error.find("GUI thread") == std::string::npos)
                    throw std::runtime_error(
                        "Python selection subscription registration did not reject a worker thread");
                if (!runtime.call<bool>(kActionPluginId, "unregister_selection_subscription", "worker-reset"))
                    throw std::runtime_error("Python selection subscription could not be removed from a worker thread");
                if (runtime.call<bool>(kActionPluginId, "selection_subscription_active", "worker-reset"))
                    throw std::runtime_error("worker-thread selection unsubscribe left the listener active");
                require(runtime.call<std::int32_t>(kActionPluginId, "selection_count") == -1,
                        "Python selection client failed to preserve off-GUI-thread rejection");
                const auto selection = runtime.call<selection_result>(kActionPluginId, "selection_item_at", 0);
                if (selection.status != -1 || selection.has_item)
                    throw std::runtime_error("Python selection identity did not preserve off-GUI-thread rejection");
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
                require(runtime.call<std::int32_t>(kSheetPluginId, "document_is_modified") == -1,
                        "sheet Python editor client failed to preserve off-GUI-thread rejection");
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

    pump_one_queued_gui_callback();
    require(events(kActionPluginId).back() == 12, "worker dispatch failed to activate the owner interpreter on GUI");
    smoke(kActionPluginId, "queue_gui");
    runtime.unload_plugin(kSheetPluginId);
    require(runtime.plugin_count() == 1, "schematic-sheet-paths interpreter did not unload");
    runtime.unload_plugin(kActionPluginId);
    pump_one_queued_gui_callback();
    require(!observers[0].callback && !observers[1].callback, "unload retained a Python observer");
    require(runtime.plugin_count() == 0, "action-inventory interpreter did not unload");

    std::cout << "CPython runtime: " << Py_GetVersion() << '\n';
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

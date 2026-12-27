#include "python_bridge.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#if !defined(_WIN32)
#include <dlfcn.h>
#endif

namespace
{
std::vector<std::string> messages;
KUA_UiSelectionEventCallback changed;
void* observer_data;

void check(bool ok, const char* expression, int line)
{
    if (!ok) {
        std::cerr << "bridge_probe.cpp:" << line << ": failed: " << expression << '\n';
        for (const auto& message : messages)
            std::cerr << "host log: " << message << '\n';
        std::exit(1);
    }
}

#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

int copy(const std::string& text, char* out, std::uint32_t n)
{
    if (out && n > text.size())
        std::copy_n(text.c_str(), text.size() + 1, out);
    return static_cast<int>(text.size());
}
} // namespace

int main()
{
    using namespace kua::proxy_internal;
    KUA_CoreApi core{};
    core.log = [](int, const char* text) { messages.emplace_back(text); };
    KUA_EditorApi editor{};
    editor.ui_document_get_identity = [](std::uint64_t, char* out, std::uint32_t n) { return copy("project", out, n); };
    editor.ui_schematic_get_current_sheet_path = [](std::uint64_t, char* out, std::uint32_t n) {
        return copy("/sheet", out, n);
    };
    editor.ui_selection_get_count = [](std::uint64_t) { return 0; };
    editor.ui_selection_observe = [](std::uint64_t, KUA_UiSelectionEventCallback callback, void* data) {
        changed = callback;
        observer_data = data;
        return std::uint64_t{7};
    };
    editor.ui_selection_unobserve = [](std::uint64_t token) {
        changed = nullptr;
        return token == 7 ? 1 : -1;
    };
    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    host.editor = &editor;
    host.editor_kind = KUA_EDITOR_SCHEMATIC;

    NativeModule module(KUA_BLOCK_PLUGIN_PATH);
    if (!module) {
        const std::filesystem::path plugin_path(KUA_BLOCK_PLUGIN_PATH);
        const bool plugin_path_exists = std::filesystem::exists(plugin_path);
        std::cerr << "KUA_BLOCK_PLUGIN_PATH=" << plugin_path << " exists=" << plugin_path_exists << '\n';
#if !defined(_WIN32)
        if (const char* error = dlerror())
            std::cerr << "dlopen error: " << error << '\n';
#endif
    }
    CHECK(static_cast<bool>(module));
    auto getter = reinterpret_cast<KUA_GetExtensionApi>(module.symbol("KUA_GetExtension"));
    CHECK(getter != nullptr);
    const auto* api = getter(KUA_EXTENSION_ABI_V1);
    CHECK(api && api->initialize(&host));
    PythonExtension plugin;
    CHECK(plugin.attach(module, KUA_BLOCK_PLUGIN_PATH, &host, api->extension_id));
    CHECK(plugin.instance && plugin.editor && plugin.shutdown);
    const KUA_EditorContext context{KUA_EDITOR_SCHEMATIC, 101};
    plugin.editor(plugin.instance, &context);
    CHECK(changed != nullptr);
    const auto primary = observer_data;
    const KUA_EditorContext symbol{KUA_EDITOR_SYMBOL_EDITOR, 303};
    plugin.editor(plugin.instance, &symbol);
    CHECK(changed && observer_data == primary);
    changed(101, KUA_UI_SELECTION_CHANGED, 0, observer_data);
    plugin.editor(plugin.instance, nullptr);
    CHECK(!changed);
    plugin.shutdown(plugin.instance);
    CHECK(messages == std::vector<std::string>{"Block selection ready project/sheet symbols 0",
                                               "Block selection ready project/sheet symbols 0",
                                               "Block selection stopped"});
}

#include "module_loader.h"

#include <kicad_unstable_api/extension_api.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace
{
[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}

void check(bool condition, const std::string& message)
{
    if (!condition)
        fail(message);
}

template <typename Function> Function lookup(kua::proxy_internal::NativeModule& module, const char* name)
{
    return reinterpret_cast<Function>(module.symbol(name));
}

using Counter = std::uint32_t (*)();
} // namespace

int main(int argc, char** argv)
{
    check(argc == 2, "expected the Rust cdylib path");

    kua::proxy_internal::NativeModule module(argv[1]);
    check(static_cast<bool>(module), "Rust cdylib did not load");

    const auto get_extension = lookup<KUA_GetExtensionApi>(module, "KUA_GetExtension");
    check(get_extension != nullptr, "Rust KUA_GetExtension symbol was not exported");
    check(get_extension(999u) == nullptr, "unsupported ABI version should be rejected");

    const KUA_ExtensionApi* extension = get_extension(KUA_EXTENSION_ABI_V1);
    check(extension != nullptr, "Rust extension did not return its descriptor");
    check(extension->abi_version == KUA_EXTENSION_ABI_V1, "extension ABI version mismatch");
    check(extension->struct_size == sizeof(KUA_ExtensionApi), "Rust descriptor layout does not match the C ABI");
    check(extension->extension_id != nullptr, "extension identifier is null");
    check(std::strcmp(extension->extension_id, "org.example.kua-rust-extension-poc") == 0,
          "extension identifier mismatch");
    check(extension->initialize != nullptr, "required initialize callback is missing");
    check(extension->on_editor_window_created != nullptr, "editor-ready callback is missing");
    check(extension->on_editor_reset != nullptr, "editor-reset callback is missing");
    check(extension->shutdown != nullptr, "shutdown callback is missing");

    check(extension->initialize(nullptr) == 0, "null host table should reject initialization");

    KUA_HostApi host{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.struct_size = static_cast<std::uint32_t>(sizeof(KUA_HostApi));
    host.abi_version = 999u;
    check(extension->initialize(&host) == 0, "mismatched host ABI version should reject initialization");
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.struct_size = static_cast<std::uint32_t>(sizeof(std::uint32_t));
    check(extension->initialize(&host) == 0, "undersized host table should reject initialization");
    host.struct_size = static_cast<std::uint32_t>(sizeof(KUA_HostApi));
    check(extension->initialize(&host) == 1, "valid host table should initialize the Rust extension");

    KUA_EditorContext context{};
    context.struct_size = static_cast<std::uint32_t>(sizeof(KUA_EditorContext));
    extension->on_editor_window_created(&context);

    // The first reset intentionally panics inside Rust. The callback catches
    // the unwind, so the second callback must still execute normally.
    extension->on_editor_reset(UINT32_MAX);
    extension->on_editor_reset(KUA_EDITOR_SCHEMATIC);

    const auto editor_created_count = lookup<Counter>(module, "kua_rust_poc_editor_window_created_count");
    const auto editor_reset_count = lookup<Counter>(module, "kua_rust_poc_editor_reset_count");
    const auto panic_was_contained = lookup<Counter>(module, "kua_rust_poc_panic_was_contained");
    const auto shutdown_count = lookup<Counter>(module, "kua_rust_poc_shutdown_count");
    check(editor_created_count != nullptr && editor_reset_count != nullptr && panic_was_contained != nullptr &&
              shutdown_count != nullptr,
          "Rust lifecycle diagnostics were not exported");
    check(editor_created_count() == 1, "Rust editor-ready callback was not invoked exactly once");
    check(editor_reset_count() == 2, "Rust editor-reset callback did not continue after a contained panic");
    check(panic_was_contained() == 1, "Rust panic escaped its callback containment boundary");

    extension->shutdown();
    check(shutdown_count() == 1, "Rust shutdown callback did not run exactly once");

    std::cout << "PASS: Rust cdylib loading, C ABI descriptor layout, ABI negotiation, lifecycle callbacks, "
                 "panic containment and shutdown.\n";
    return 0;
}

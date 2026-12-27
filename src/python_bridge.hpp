#pragma once

// Private bridge to the optional, process-wide embedding library. Ordinary
// KIFACEs and native-only extensions have no Python link dependency.
#include "callback_guard.h"
#include "module_loader.h"

#include <kicad_unstable_api/extension_api.h>

namespace kua::proxy_internal
{
struct PythonExtension
{
    void* instance{};
    void (*editor)(void*, const KUA_EditorContext*){};
    void (*shutdown)(void*){};

    // No Python objects, C++ standard-library types or native GUI pointers
    // are passed across the library boundary.
    using Attach = int (*)(const KUA_HostApi*, const char*, const char*, std::uint32_t, PythonExtension*);

    bool attach(const NativeModule& module, const std::filesystem::path& path, const KUA_HostApi* host, const char* id)
    {
        const auto version = reinterpret_cast<std::uint32_t (*)()>(module.symbol("KUA_PythonABI"));
        if (!version)
            return true;
        if (!id || !*id)
            return false;
        const auto library = path.parent_path() / ("kua_python_host" + path.extension().string());
        NativeModule runtime(library);
        const auto start = reinterpret_cast<Attach>(runtime.symbol("KUA_AttachPythonV1"));
        if (!start)
            return false;
        // Python may retain code pointers from an attempted import even on failure.
        (void)runtime.release();
        const auto filename = path.u8string();
        return detail::invoke_extension_callback(
                   "KUA_AttachPythonV1", start, host, id, reinterpret_cast<const char*>(filename.c_str()),
                   detail::invoke_extension_callback("KUA_PythonABI", version), this) == 1;
    }
};
} // namespace kua::proxy_internal

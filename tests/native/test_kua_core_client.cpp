#include <kicad_unstable_api/core_client.hpp>

#include <cstdint>
#include <cstring>

namespace
{
std::int32_t g_level{};
const char* g_message{};
std::uint32_t g_log_calls{};

void fake_log(std::int32_t level, const char* message)
{
    ++g_log_calls;
    g_level = level;
    g_message = message;
}
} // namespace

int main()
{
    using kua::core_client;
    using kua::editor_kind;

    core_client null_client(nullptr);
    if (null_client.available() || !null_client.host_build_tag().empty() ||
        null_client.editor() != editor_kind::unknown)
        return 1;
    null_client.log(3, "ignored");
    if (g_log_calls != 0)
        return 2;

    KUA_HostApi host{};
    core_client missing_core(&host);
    if (missing_core.available() || missing_core.editor() != editor_kind::unknown)
        return 3;

    KUA_CoreApi core{};
    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.core = &core;
    core.abi_version = 0;
    core_client wrong_core_version(&host);
    if (wrong_core_version.available())
        return 4;

    core.abi_version = KUA_EXTENSION_ABI_V1;
    core.host_build_tag = "kicad-nightly-test-build";
    core.editor_kind = KUA_EDITOR_SCHEMATIC;
    core_client client(&host);
    if (!client.available() || client.host_build_tag() != "kicad-nightly-test-build" ||
        client.editor() != editor_kind::schematic)
        return 5;

    core.editor_kind = KUA_EDITOR_PCB;
    if (client.editor() != editor_kind::pcb)
        return 6;
    core.editor_kind = KUA_EDITOR_SYMBOL_EDITOR;
    if (client.editor() != editor_kind::symbol_editor)
        return 7;
    core.editor_kind = KUA_EDITOR_UNKNOWN;
    if (client.editor() != editor_kind::unknown)
        return 8;
    core.editor_kind = 99;
    if (client.editor() != editor_kind::unknown)
        return 9;

    // An absent callback and a null message are harmless no-ops.
    client.log(2, "not delivered");
    if (g_log_calls != 0)
        return 10;

    core.log = fake_log;
    const char* diagnostic = "core client diagnostic";
    client.log(7, diagnostic);
    if (g_log_calls != 1 || g_level != 7 || g_message != diagnostic ||
        std::strcmp(g_message, "core client diagnostic") != 0)
        return 11;

    client.log(4, nullptr);
    if (g_log_calls != 1)
        return 12;

    host.abi_version = 0;
    core_client wrong_host_version(&host);
    if (wrong_host_version.available() || wrong_host_version.editor() != editor_kind::unknown)
        return 13;
    wrong_host_version.log(1, "ignored");
    if (g_log_calls != 1)
        return 14;

    return 0;
}

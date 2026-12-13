#include <kicad_unstable_api/plugin_metadata.h>

#include <cstring>

static int32_t initialize(const KUA_HostApi* host)
{
    return host != nullptr && host->abi_version == KUA_EXTENSION_ABI_V1;
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, nullptr, nullptr, nullptr);

int main()
{
    const KUA_ExtensionApi* api = KUA_GetExtension(KUA_EXTENSION_ABI_V1);
    KUA_HostApi host{};

    host.abi_version = KUA_EXTENSION_ABI_V1;

    if (api == nullptr || std::strcmp(api->extension_id, "org.example.test-plugin") != 0)
        return 1;
    if (api->initialize == nullptr || api->initialize(&host) == 0)
        return 2;
    if (api->on_editor_window_created != nullptr || api->on_editor_reset != nullptr ||
        api->shutdown != nullptr)
        return 3;
    if (KUA_GetExtension(999u) != nullptr)
        return 4;

    return 0;
}

#include <kicad_unstable_api/plugin_metadata.h>

#include <string.h>

static void on_editor_window_created(const KUA_EditorContext* context)
{
    (void) context;
}

KUA_DEFINE_PLUGIN(on_editor_window_created, 0, 0);

int main(void)
{
    const KUA_ExtensionApi* api = KUA_GetExtension(KUA_EXTENSION_ABI_V1);
    KUA_HostApi host = { 0 };

    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.struct_size = (uint32_t) sizeof(host);

    if (api == 0 || strcmp(api->extension_id, "org.example.test-plugin") != 0)
        return 1;
    if (api->struct_size != sizeof(KUA_ExtensionApi) || api->initialize == 0)
        return 2;
    if (api->initialize(&host) == 0 || api->on_editor_window_created == 0)
        return 3;
    if (KUA_GetExtension(999u) != 0)
        return 4;

    return 0;
}

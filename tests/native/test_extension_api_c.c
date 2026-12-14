#include "kicad_unstable_api/extension_api.h"

#include <stddef.h>
#include <stdint.h>

_Static_assert(KUA_EXTENSION_ABI_V1 == 1u, "Unexpected extension ABI version");
_Static_assert(sizeof(((KUA_HostApi*) 0)->abi_version) == sizeof(uint32_t),
               "ABI version must be fixed-width");
_Static_assert(offsetof(KUA_HostApi, abi_version) == 0,
               "Root descriptor must begin with abi_version");
_Static_assert(offsetof(KUA_HostApi, core) > offsetof(KUA_HostApi, editor_kind),
               "Capability pointers must follow root metadata");
_Static_assert(offsetof(KUA_EditorContext, editor_window) > offsetof(KUA_EditorContext, editor_kind),
               "Editor context must expose the kind before the KUA handle");
_Static_assert(sizeof(((KUA_EditorContext*) 0)->editor_window) == sizeof(uint64_t),
               "Editor context must use an opaque KUA handle");
_Static_assert(sizeof(KUA_CoreApi) >= sizeof(void (*)(int32_t, const char*)),
               "Core capability must contain its logging callback");
_Static_assert(sizeof(KUA_GraphicsApi) >= sizeof(void*),
               "Graphics capability must have a fixed C function-table layout");
_Static_assert(sizeof(KUA_WindowsApi) >= sizeof(void*),
               "Windows capability must have a fixed C function-table layout");

static int g_log_called;
static int g_post_called;

static void test_log(int32_t level, const char* message)
{
    if (level == 3 && message != NULL)
        g_log_called = 1;
}

static void test_gui_callback(void* user_data)
{
    if (user_data == (void*)(uintptr_t)0x1234)
        g_post_called = 1;
}

static int32_t test_initialize(const KUA_HostApi* host)
{
    return host != NULL && host->abi_version == KUA_EXTENSION_ABI_V1 &&
                   host->core != NULL && host->core->log != NULL
               ? 1
               : 0;
}

int main(void)
{
    KUA_CoreApi core = {0};
    KUA_DispatchApi dispatch = {0};
    KUA_HostApi host = {0};
    KUA_EditorContext editor = {0};
    KUA_ExtensionApi extension = {0};

    core.log = test_log;
    dispatch.post_to_gui = NULL;

    host.abi_version = KUA_EXTENSION_ABI_V1;
    host.host_build_tag = "c-abi-test";
    host.editor_kind = KUA_EDITOR_SCHEMATIC;
    host.core = &core;
    host.dispatch = &dispatch;

    editor.editor_kind = KUA_EDITOR_SCHEMATIC;
    editor.editor_window = UINT64_C(0x1020304050607080);

    extension.abi_version = KUA_EXTENSION_ABI_V1;
    extension.extension_id = "org.example.c-abi-test";
    extension.initialize = test_initialize;

    if (extension.initialize(&host) != 1)
        return 1;

    host.core->log(3, "C11 capability-table test");
    if (!g_log_called)
        return 2;

    if (editor.editor_kind != KUA_EDITOR_SCHEMATIC ||
        editor.editor_window != UINT64_C(0x1020304050607080))
        return 3;

    if (host.windows != NULL || host.graphics != NULL)
        return 4; /* NULL means the optional capability is unavailable. */

    if (host.abi_version != KUA_EXTENSION_ABI_V1 ||
        extension.abi_version != KUA_EXTENSION_ABI_V1)
        return 5;

    (void)test_gui_callback;
    (void)g_post_called;
    return 0;
}

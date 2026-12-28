#include "kiface_adapter.h"

#include "kicad_unstable_api/extension_api.h"

#if !defined(KUA_TEST_KIFACE_TYPES)
#include "native_preview_bridge.h"
#endif

#if defined(KUA_TEST_KIFACE_TYPES)
#include "test_kiface_contract.hpp"
#else
#include <kiway.h>
#include <tool/tool_action.h>
#include <wx/string.h>
#include <wx/window.h>
#endif

#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#define KUA_EXPORT __declspec(dllexport)
#else
#define KUA_EXPORT __attribute__((visibility("default")))
#endif

#if !defined(KUA_TEST_KIFACE_TYPES)
namespace
{

const KUA_NativePreviewBridgeV1* nativePreviewBridgeFor(KIFACE* aOriginal)
{
    if (!aOriginal) {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "native-preview-proxy-service|stage=original-kiface-null");
        return nullptr;
    }

    // The loader already retains the exact module. Looking up an object's
    // address fails for heap-allocated interfaces and can reopen the wrong DSO.
    void* getter_address = kua::proxy_internal::original_preview_getter();
    auto getter = reinterpret_cast<KUA_NativePreviewGetter>(getter_address);
    if (!getter) {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "native-preview-proxy-service|stage=getter-null");
        return nullptr;
    }

    const KUA_NativePreviewBridgeV1* bridge = getter();
    if (!bridge) {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "native-preview-proxy-service|stage=bridge-null");
        return nullptr;
    }

    if (bridge->abi_version != KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION ||
        bridge->struct_size < sizeof(KUA_NativePreviewBridgeV1) ||
        (bridge->editor_kind != KUA_EDITOR_SCHEMATIC && bridge->editor_kind != KUA_EDITOR_PCB) ||
        !bridge->supported_kinds || !bridge->create || !bridge->fit || !bridge->refresh || !bridge->get_viewport ||
        !bridge->set_viewport || !bridge->destroy) {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "native-preview-proxy-service|stage=bridge-invalid");
        return nullptr;
    }

    if (kua::proxy_internal::smoke_logging_enabled()) {
        char details[256]{};
        std::snprintf(details, sizeof(details),
                      "native-preview-proxy-service|stage=bridge-ready|original=%p|getter=%p|bridge=%p|"
                      "editor=%u|supported=0x%x|load_pcb_layout=%d",
                      static_cast<void*>(aOriginal), getter_address, static_cast<const void*>(bridge),
                      bridge->editor_kind, bridge->supported_kinds, bridge->load_pcb_layout ? 1 : 0);
        kua::proxy_internal::log_runtime_message(1, details);
    }

    return bridge;
}

} // namespace
#endif

class KIFACE_PROXY final : public KIFACE
{
  public:
    explicit KIFACE_PROXY(KIFACE* original) : m_original(original) {}

    bool OnKifaceStart(PGM_BASE* program, int control_bits, KIWAY* kiway) override
    {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "Proxy OnKifaceStart entered.");

        if (!m_original || !m_original->OnKifaceStart(program, control_bits, kiway)) {
            if (kua::proxy_internal::smoke_logging_enabled())
                kua::proxy_internal::log_runtime_message(3, "Preserved original KIFACE OnKifaceStart failed.");
            return false;
        }

        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "Preserved original KIFACE OnKifaceStart succeeded.");

        kua::proxy_internal::initialize_extensions(program, kiway);
        return true;
    }

    void OnKifaceEnd() override
    {
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1, "Smoke: KIFACE_PROXY::OnKifaceEnd entered.");
        kua::proxy_internal::shutdown_extensions();
        if (kua::proxy_internal::smoke_logging_enabled())
            kua::proxy_internal::log_runtime_message(1,
                                                     "Smoke: KIFACE_PROXY::OnKifaceEnd extension shutdown completed.");
        if (m_original)
            m_original->OnKifaceEnd();
    }

    void Reset() override
    {
        if (m_original)
            m_original->Reset();
        kua::proxy_internal::notify_extensions_reset();
    }

    wxWindow* CreateKiWindow(wxWindow* parent, int class_id, KIWAY* kiway, int control_bits = 0) override
    {
        if (!m_original)
            return nullptr;

        wxWindow* window = m_original->CreateKiWindow(parent, class_id, kiway, control_bits);
        if (window)
            kua::proxy_internal::notify_editor_window_created(window, class_id, m_program, kiway);
        return window;
    }

    void SaveFileAs(const wxString& source_project_base, const wxString& source_project_name,
                    const wxString& target_project_base, const wxString& target_project_name,
                    const wxString& source_file, wxString& errors) override
    {
        if (m_original)
            m_original->SaveFileAs(source_project_base, source_project_name, target_project_base, target_project_name,
                                   source_file, errors);
    }

    void* IfaceOrAddress(int data_id) override
    {
#if !defined(KUA_TEST_KIFACE_TYPES)
        if (data_id == KUA_NATIVE_PREVIEW_BRIDGE_SERVICE_ID) {
            const KUA_NativePreviewBridgeV1* bridge = nativePreviewBridgeFor(m_original);
            if (kua::proxy_internal::smoke_logging_enabled()) {
                char details[160]{};
                std::snprintf(details, sizeof(details), "native-preview-proxy-service|stage=service-request|data_id=%d|bridge=%p",
                              data_id, static_cast<const void*>(bridge));
                kua::proxy_internal::log_runtime_message(1, details);
            }
            return const_cast<KUA_NativePreviewBridgeV1*>(bridge);
        }
#endif
        return m_original ? m_original->IfaceOrAddress(data_id) : nullptr;
    }

    void GetActions(std::vector<TOOL_ACTION*>& actions) const override
    {
        if (m_original)
            m_original->GetActions(actions);
    }

    int HandleJob(JOB* job, REPORTER* reporter, PROGRESS_REPORTER* progress) override
    {
        return m_original ? m_original->HandleJob(job, reporter, progress) : 0;
    }

    bool HandleJobConfig(JOB* job, wxWindow* parent) override
    {
        return m_original ? m_original->HandleJobConfig(job, parent) : false;
    }

    bool HandleApiOpenDocument(const DOCUMENT_SPEC& spec, KICAD_API_SERVER* server, wxString* error) override
    {
        return m_original ? m_original->HandleApiOpenDocument(spec, server, error) : false;
    }

    bool HandleApiCloseDocument(const DOCUMENT_SPEC& spec, KICAD_API_SERVER* server, wxString* error) override
    {
        return m_original ? m_original->HandleApiCloseDocument(spec, server, error) : false;
    }

    void PreloadLibraries(KIWAY* kiway) override
    {
        if (m_original)
            m_original->PreloadLibraries(kiway);
    }

    void CancelPreload(bool block = true) override
    {
        if (m_original)
            m_original->CancelPreload(block);
    }

    void ProjectChanged() override
    {
        if (m_original)
            m_original->ProjectChanged();
    }

    void RegisterLibraryHandlers(KICAD_API_SERVER* server) override
    {
        if (m_original)
            m_original->RegisterLibraryHandlers(server);
    }

    bool LoadAllLibraries() override { return m_original ? m_original->LoadAllLibraries() : false; }

    bool HandleApiRequest(const std::string& request, std::string& response) override
    {
        return m_original ? m_original->HandleApiRequest(request, response) : false;
    }

    void set_program(PGM_BASE* program) { m_program = program; }

  private:
    KIFACE* m_original{};
    PGM_BASE* m_program{};
};

namespace
{
KIFACE_PROXY* g_proxy{};
bool output_ranges_overlap(const void* first, size_t first_size, const void* second, size_t second_size)
{
    const uintptr_t first_start = reinterpret_cast<uintptr_t>(first);
    const uintptr_t second_start = reinterpret_cast<uintptr_t>(second);
    if (first_size > std::numeric_limits<uintptr_t>::max() - first_start ||
        second_size > std::numeric_limits<uintptr_t>::max() - second_start)
        return true;
    const uintptr_t first_end = first_start + first_size;
    const uintptr_t second_end = second_start + second_size;
    return first_start < second_end && second_start < first_end;
}

bool copy_utf8_exact(const std::string& value, char* output, uint32_t capacity)
{
    if (!output || capacity == 0 || value.size() >= capacity)
        return false;
    if (!value.empty())
        std::memcpy(output, value.data(), value.size());
    output[value.size()] = '\0';
    return true;
}

bool collect_unique_kiface_actions(std::vector<const TOOL_ACTION*>& actions)
{
    if (!g_proxy)
        return false;

    std::vector<TOOL_ACTION*> native_actions;
    g_proxy->GetActions(native_actions);

    std::unordered_set<const TOOL_ACTION*> seen;
    actions.reserve(native_actions.size());
    for (const TOOL_ACTION* action : native_actions) {
        if (action && seen.insert(action).second)
            actions.push_back(action);
    }

    return true;
}

} // namespace

namespace kua::proxy_internal
{
int32_t get_kiface_action_count()
{
    try {
        std::vector<const TOOL_ACTION*> actions;
        if (!collect_unique_kiface_actions(actions) ||
            actions.size() > static_cast<size_t>(std::numeric_limits<int32_t>::max()))
            return -1;
        return static_cast<int32_t>(actions.size());
    } catch (...) {
        return -1;
    }
}

int32_t get_kiface_action_descriptor(uint32_t index, KUA_UiActionDescriptor* descriptor, char* action_name,
                                     uint32_t action_name_capacity, char* action_group, uint32_t action_group_capacity)
{
    if (!descriptor || !action_name || action_name_capacity == 0 || !action_group || action_group_capacity == 0)
        return -1;

    const void* outputs[] = {descriptor, action_name, action_group};
    const size_t output_sizes[] = {sizeof(*descriptor), action_name_capacity, action_group_capacity};
    if (output_ranges_overlap(outputs[0], output_sizes[0], outputs[1], output_sizes[1]) ||
        output_ranges_overlap(outputs[0], output_sizes[0], outputs[2], output_sizes[2]) ||
        output_ranges_overlap(outputs[1], output_sizes[1], outputs[2], output_sizes[2]))
        return -1;

    try {
        std::vector<const TOOL_ACTION*> actions;
        if (!collect_unique_kiface_actions(actions))
            return -1;
        if (index >= actions.size())
            return 0;

        const TOOL_ACTION* action = actions[index];
        if (!action)
            return -1;

        const std::string action_name_value = action->GetName();
        if (action_name_value.empty() || action_name_value.find('\0') != std::string::npos)
            return -1;

        std::string action_group_value;
        const auto group = action->GetActionGroup();
        if (group)
            action_group_value = group->GetName();
        if (action_group_value.find('\0') != std::string::npos || action_name_value.size() >= action_name_capacity ||
            action_group_value.size() >= action_group_capacity)
            return -1;

        KUA_UiActionDescriptor snapshot{};
        snapshot.scope = static_cast<uint32_t>(action->GetScope());
        if (action->IsActivation())
            snapshot.flags |= KUA_UI_ACTION_FLAG_ACTIVATION;
        if (action->IsNotification())
            snapshot.flags |= KUA_UI_ACTION_FLAG_NOTIFICATION;
        if (action->CheckToolbarState(TOOLBAR_STATE::HIDDEN))
            snapshot.toolbar_state |= KUA_UI_ACTION_TOOLBAR_HIDDEN;
        if (action->CheckToolbarState(TOOLBAR_STATE::TOGGLE))
            snapshot.toolbar_state |= KUA_UI_ACTION_TOOLBAR_TOGGLE;
        if (action->CheckToolbarState(TOOLBAR_STATE::CANCEL))
            snapshot.toolbar_state |= KUA_UI_ACTION_TOOLBAR_CANCEL;
        snapshot.icon_id = static_cast<uint32_t>(action->GetIcon());
        snapshot.action_id = action->GetId();
        snapshot.ui_id = action->GetUIId();
        snapshot.has_custom_ui_id = action->HasCustomUIId() ? 1 : 0;
        snapshot.default_hotkey = action->GetDefaultHotKey();
        snapshot.default_hotkey_alt = action->GetDefaultHotKeyAlt();
        snapshot.hotkey = action->GetHotKey();
        snapshot.hotkey_alt = action->GetHotKeyAlt();

        copy_utf8_exact(action_name_value, action_name, action_name_capacity);
        copy_utf8_exact(action_group_value, action_group, action_group_capacity);
        *descriptor = snapshot;
        return 1;
    } catch (...) {
        return -1;
    }
}
} // namespace kua::proxy_internal

extern "C" KUA_EXPORT KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program)
{
    if (kua::proxy_internal::smoke_logging_enabled())
        kua::proxy_internal::log_runtime_message(1, "Proxy KIFACE_1 entry point was called.");

    KIFACE* original = kua::proxy_internal::load_original_kiface(version, kiway_version, program);
    if (!original)
        return nullptr;

    if (!g_proxy)
        g_proxy = new KIFACE_PROXY(original);
    g_proxy->set_program(program);
    return g_proxy;
}

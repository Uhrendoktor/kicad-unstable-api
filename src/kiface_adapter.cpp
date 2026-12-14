#include "kiface_adapter.h"

#include "kicad_unstable_api/extension_api.h"

#if defined(KUA_TEST_KIFACE_TYPES)
#include "test_kiface_contract.hpp"
#else
#include <kiway.h>
#include <wx/string.h>
#include <wx/window.h>
#endif

#include <vector>

#if defined(_WIN32)
#define KUA_EXPORT __declspec(dllexport)
#else
#define KUA_EXPORT __attribute__((visibility("default")))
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

#if defined(KUA_TEST_KIFACE_TYPES)
        m_standalone = (control_bits & 1) != 0;
#else
        m_standalone = (control_bits & KFCTL_STANDALONE) != 0;
#endif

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
            kua::proxy_internal::notify_editor_window_created(window, class_id, m_program, kiway, m_standalone);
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

    void* IfaceOrAddress(int data_id) override { return m_original ? m_original->IfaceOrAddress(data_id) : nullptr; }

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

    void set_program(PGM_BASE* program) { m_program = program; }

  private:
    KIFACE* m_original{};
    PGM_BASE* m_program{};
    bool m_standalone{};
};

namespace
{
KIFACE_PROXY* g_proxy{};
} // namespace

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

#include "test_kiface_contract.hpp"
#include "kiface_adapter.h"
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

extern "C" KIFACE* KIFACE_1(int* version, int kiway_version, PGM_BASE* program);
namespace
{
enum Counter
{
    Start,
    End,
    ResetCount,
    CreateWindow,
    SaveAs,
    Address,
    Actions,
    Job,
    JobConfig,
    OpenDocument,
    CloseDocument,
    Preload,
    CancelPreloadCount,
    ProjectChangedCount,
    RegisterLibraries,
    LoadLibraries,
    CounterCount
};
struct State
{
    std::array<int, CounterCount> calls{};
    bool allow_original_load{};
    bool start_succeeds{};
    wxWindow* window_result{};
    int loader_calls{};
    int loaded_kiway_version{};
    PGM_BASE* loaded_program{};
    PGM_BASE* started_program{};
    KIWAY* started_kiway{};
    int start_bits{};
    wxWindow* create_parent{};
    KIWAY* create_kiway{};
    int create_id{};
    int create_bits{};
    std::array<const wxString*, 5> save_args{};
    wxString* save_errors{};
    int address_id{};
    JOB* job{};
    REPORTER* reporter{};
    PROGRESS_REPORTER* progress{};
    wxWindow* config_parent{};
    KICAD_API_SERVER* api_server{};
    wxString* api_error{};
    KIWAY* preload_kiway{};
    bool cancel_block{};
    KICAD_API_SERVER* register_server{};
    int log_count{};
    int last_log_level{};
    std::string last_log_message;
    int initialize_count{};
    PGM_BASE* initialized_program{};
    KIWAY* initialized_kiway{};
    int shutdown_count{};
    int reset_count{};
    int window_count{};
    wxWindow* notified_window{};
    int notified_id{};
    PGM_BASE* notified_program{};
    KIWAY* notified_kiway{};
    bool notified_standalone{};
};
State g;
[[noreturn]] void fail(const std::string& message)
{
    std::cerr << "FAIL: " << message << '\n';
    std::exit(1);
}
void check(bool value, const std::string& message)
{
    if (!value)
        fail(message);
}
class Original final : public KIFACE
{
  public:
    bool OnKifaceStart(PGM_BASE* p, int b, KIWAY* k) override
    {
        ++g.calls[Start];
        g.started_program = p;
        g.start_bits = b;
        g.started_kiway = k;
        return g.start_succeeds;
    }
    void OnKifaceEnd() override { ++g.calls[End]; }
    void Reset() override { ++g.calls[ResetCount]; }
    wxWindow* CreateKiWindow(wxWindow* p, int id, KIWAY* k, int b) override
    {
        ++g.calls[CreateWindow];
        g.create_parent = p;
        g.create_id = id;
        g.create_kiway = k;
        g.create_bits = b;
        return g.window_result;
    }
    void SaveFileAs(const wxString& a, const wxString& b, const wxString& c, const wxString& d, const wxString& e,
                    wxString& err) override
    {
        ++g.calls[SaveAs];
        g.save_args = {&a, &b, &c, &d, &e};
        g.save_errors = &err;
        err.marker = 99;
    }
    void* IfaceOrAddress(int id) override
    {
        ++g.calls[Address];
        g.address_id = id;
        return reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x4567));
    }
    void GetActions(std::vector<TOOL_ACTION*>& a) const override
    {
        ++g.calls[Actions];
        a.push_back(reinterpret_cast<TOOL_ACTION*>(static_cast<std::uintptr_t>(0x89)));
    }
    int HandleJob(JOB* j, REPORTER* r, PROGRESS_REPORTER* p) override
    {
        ++g.calls[Job];
        g.job = j;
        g.reporter = r;
        g.progress = p;
        return 73;
    }
    bool HandleJobConfig(JOB*, wxWindow* p) override
    {
        ++g.calls[JobConfig];
        g.config_parent = p;
        return true;
    }
    bool HandleApiOpenDocument(const DOCUMENT_SPEC&, KICAD_API_SERVER* s, wxString* e) override
    {
        ++g.calls[OpenDocument];
        g.api_server = s;
        g.api_error = e;
        return true;
    }
    bool HandleApiCloseDocument(const DOCUMENT_SPEC&, KICAD_API_SERVER* s, wxString* e) override
    {
        ++g.calls[CloseDocument];
        g.api_server = s;
        g.api_error = e;
        return true;
    }
    void PreloadLibraries(KIWAY* k) override
    {
        ++g.calls[Preload];
        g.preload_kiway = k;
    }
    void CancelPreload(bool b) override
    {
        ++g.calls[CancelPreloadCount];
        g.cancel_block = b;
    }
    void ProjectChanged() override { ++g.calls[ProjectChangedCount]; }
    void RegisterLibraryHandlers(KICAD_API_SERVER* s) override
    {
        ++g.calls[RegisterLibraries];
        g.register_server = s;
    }
    bool LoadAllLibraries() override
    {
        ++g.calls[LoadLibraries];
        return true;
    }
};
Original original;
} // namespace
namespace kua::proxy_internal
{
KIFACE* load_original_kiface(int* v, int k, PGM_BASE* p)
{
    ++g.loader_calls;
    if (v)
        *v = 41;
    g.loaded_kiway_version = k;
    g.loaded_program = p;
    return g.allow_original_load ? &original : nullptr;
}
bool smoke_logging_enabled() { return true; }
void log_runtime_message(int l, const char* m)
{
    ++g.log_count;
    g.last_log_level = l;
    g.last_log_message = m ? m : "";
}
void initialize_extensions(PGM_BASE* p, KIWAY* k)
{
    ++g.initialize_count;
    g.initialized_program = p;
    g.initialized_kiway = k;
}
void shutdown_extensions() { ++g.shutdown_count; }
void notify_extensions_reset() { ++g.reset_count; }
void notify_editor_window_created(wxWindow* w, int id, PGM_BASE* p, KIWAY* k, bool standalone)
{
    ++g.window_count;
    g.notified_window = w;
    g.notified_id = id;
    g.notified_program = p;
    g.notified_kiway = k;
    g.notified_standalone = standalone;
}
} // namespace kua::proxy_internal
int main()
{
    PGM_BASE program;
    KIWAY kiway;
    wxWindow parent, frame;
    wxString pbase{1}, pname{2}, tbase{3}, tname{4}, file{5}, errors{};
    KIFACE::DOCUMENT_SPEC spec{};
    KICAD_API_SERVER server;
    JOB job;
    REPORTER reporter;
    PROGRESS_REPORTER progress;
    int version = 0;
    check(KIFACE_1(&version, 17, &program) == nullptr, "missing original module was not rejected");
    check(g.loader_calls == 1 && g.loaded_kiway_version == 17 && g.loaded_program == &program && version == 41,
          "original loader arguments/result mismatch");
    g.allow_original_load = true;
    KIFACE* iface = KIFACE_1(&version, 23, &program);
    check(iface && version == 41 && g.loader_calls == 2 && g.loaded_kiway_version == 23,
          "adapter factory failed after original load");
    check(!iface->OnKifaceStart(&program, 7, &kiway) && g.calls[Start] == 1 && g.initialize_count == 0,
          "failed native startup was mishandled");
    g.start_succeeds = true;
    check(iface->OnKifaceStart(&program, 9, &kiway), "successful native startup not propagated");
    check(g.calls[Start] == 2 && g.started_program == &program && g.start_bits == 9 && g.started_kiway == &kiway,
          "startup args mismatch");
    check(g.initialize_count == 1 && g.initialized_program == &program && g.initialized_kiway == &kiway,
          "extension initialization hook mismatch");
    g.window_result = &frame;
    check(iface->CreateKiWindow(&parent, 123, &kiway, 5) == &frame, "window result mismatch");
    check(g.create_parent == &parent && g.create_id == 123 && g.create_kiway == &kiway && g.create_bits == 5,
          "window arguments mismatch");
    check(g.window_count == 1 && g.notified_window == &frame && g.notified_id == 123 &&
              g.notified_program == &program && g.notified_kiway == &kiway && g.notified_standalone,
          "window notification mismatch");
    g.window_result = nullptr;
    check(iface->CreateKiWindow(&parent, 124, &kiway, 6) == nullptr && g.window_count == 1,
          "null window triggered notification");
    iface->Reset();
    check(g.calls[ResetCount] == 1 && g.reset_count == 1, "reset forwarding failed");
    iface->SaveFileAs(pbase, pname, tbase, tname, file, errors);
    const std::array<const wxString*, 5> expected = {&pbase, &pname, &tbase, &tname, &file};
    check(g.calls[SaveAs] == 1 && g.save_errors == &errors && errors.marker == 99 && g.save_args == expected,
          "SaveFileAs forwarding failed");
    check(iface->IfaceOrAddress(37) == reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x4567)) &&
              g.calls[Address] == 1 && g.address_id == 37,
          "IfaceOrAddress forwarding failed");
    std::vector<TOOL_ACTION*> actions;
    iface->GetActions(actions);
    check(g.calls[Actions] == 1 && actions.size() == 1, "GetActions forwarding failed");
    check(iface->HandleJob(&job, &reporter, &progress) == 73 && g.calls[Job] == 1 && g.job == &job &&
              g.reporter == &reporter && g.progress == &progress,
          "HandleJob forwarding failed");
    check(iface->HandleJobConfig(&job, &parent) && g.calls[JobConfig] == 1 && g.config_parent == &parent,
          "HandleJobConfig forwarding failed");
    check(iface->HandleApiOpenDocument(spec, &server, &errors) && g.calls[OpenDocument] == 1 &&
              g.api_server == &server && g.api_error == &errors,
          "open-document forwarding failed");
    check(iface->HandleApiCloseDocument(spec, &server, &errors) && g.calls[CloseDocument] == 1 &&
              g.api_server == &server && g.api_error == &errors,
          "close-document forwarding failed");
    iface->PreloadLibraries(&kiway);
    check(g.calls[Preload] == 1 && g.preload_kiway == &kiway, "PreloadLibraries forwarding failed");
    iface->CancelPreload(false);
    check(g.calls[CancelPreloadCount] == 1 && !g.cancel_block, "CancelPreload forwarding failed");
    iface->ProjectChanged();
    check(g.calls[ProjectChangedCount] == 1, "ProjectChanged forwarding failed");
    iface->RegisterLibraryHandlers(&server);
    check(g.calls[RegisterLibraries] == 1 && g.register_server == &server, "RegisterLibraryHandlers forwarding failed");
    check(iface->LoadAllLibraries() && g.calls[LoadLibraries] == 1, "LoadAllLibraries forwarding failed");
    iface->OnKifaceEnd();
    check(g.calls[End] == 1 && g.shutdown_count == 1, "shutdown forwarding failed");
    check(g.log_count >= 4 && g.last_log_level == 1 && g.last_log_message.find("OnKifaceEnd") != std::string::npos,
          "logging hook was not exercised");
    std::cout << "PASS: production KIFACE adapter forwarding, lifecycle hooks and failure propagation.\\n";
    return 0;
}

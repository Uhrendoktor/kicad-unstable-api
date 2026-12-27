// Narrow test-only projection of KiCad's KIFACE interface signatures.
// This is used only to compile the production forwarding adapter unit test.
// It does not emulate the KUA HostApi or any KiCad editor implementation.
#ifndef KUA_TEST_KIFACE_CONTRACT_HPP
#define KUA_TEST_KIFACE_CONTRACT_HPP
#define KFCTL_STANDALONE (1 << 0)
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
class wxWindow
{};
struct wxString
{
    int marker{};
};
class wxApp
{};
class PGM_BASE
{};
class KIWAY
{};
class LIB_ID
{};
class KICAD_API_SERVER
{};
class JOB
{};
class REPORTER
{};
class PROGRESS_REPORTER
{};
enum TOOL_ACTION_SCOPE
{
    AS_CONTEXT = 1,
    AS_ACTIVE = 2,
    AS_GLOBAL = 3
};
enum TOOL_ACTION_FLAGS
{
    AF_NONE = 0,
    AF_ACTIVATE = 1,
    AF_NOTIFY = 2
};
enum class TOOLBAR_STATE
{
    HIDDEN = 0,
    TOGGLE = 1,
    CANCEL = 2
};
enum class BITMAPS : unsigned int
{
    INVALID_BITMAP = 0
};
class TOOL_ACTION_GROUP
{
  public:
    explicit TOOL_ACTION_GROUP(std::string name) : name_(std::move(name)) {}
    const std::string& GetName() const { return name_; }

  private:
    std::string name_;
};
class TOOL_ACTION
{
  public:
    std::string name;
    int scope{AS_CONTEXT};
    int id{-1};
    int ui_id{-1};
    bool custom_ui_id{};
    int default_hotkey{};
    int default_hotkey_alt{};
    int hotkey{};
    int hotkey_alt{};
    uint32_t flags{};
    uint32_t icon{};
    uint32_t toolbar_state{};
    std::optional<TOOL_ACTION_GROUP> group;

    const std::string& GetName() const { return name; }
    int GetDefaultHotKey() const { return default_hotkey; }
    int GetDefaultHotKeyAlt() const { return default_hotkey_alt; }
    int GetHotKey() const { return hotkey; }
    int GetHotKeyAlt() const { return hotkey_alt; }
    int GetId() const { return id; }
    int GetUIId() const { return custom_ui_id ? ui_id : id + 20000; }
    bool HasCustomUIId() const { return custom_ui_id; }
    int GetScope() const { return scope; }
    std::optional<TOOL_ACTION_GROUP> GetActionGroup() const { return group; }
    bool IsActivation() const { return (flags & AF_ACTIVATE) != 0; }
    bool IsNotification() const { return (flags & AF_NOTIFY) != 0; }
    BITMAPS GetIcon() const { return static_cast<BITMAPS>(icon); }
    bool CheckToolbarState(TOOLBAR_STATE state) const
    {
        return (toolbar_state & (1u << static_cast<unsigned>(state))) != 0;
    }
};
struct KIFACE
{
    struct DOCUMENT_SPEC
    {
        enum class KIND
        {
            FILE_KIND,
            LIBID_KIND,
            CREATE_KIND,
            CREATE_LIBID_KIND
        };
        KIND kind = KIND::FILE_KIND;
    };
    virtual ~KIFACE() noexcept = default;
    virtual bool OnKifaceStart(PGM_BASE*, int, KIWAY*) = 0;
    virtual void OnKifaceEnd() = 0;
    virtual void Reset() = 0;
    virtual wxWindow* CreateKiWindow(wxWindow*, int, KIWAY*, int = 0) = 0;
    virtual void SaveFileAs(const wxString&, const wxString&, const wxString&, const wxString&, const wxString&,
                            wxString&)
    {}
    virtual void* IfaceOrAddress(int) = 0;
    virtual void GetActions(std::vector<TOOL_ACTION*>&) const = 0;
    virtual int HandleJob(JOB*, REPORTER*, PROGRESS_REPORTER*) { return 0; }
    virtual bool HandleJobConfig(JOB*, wxWindow*) { return false; }
    virtual bool HandleApiOpenDocument(const DOCUMENT_SPEC&, KICAD_API_SERVER*, wxString*) { return false; }
    virtual bool HandleApiCloseDocument(const DOCUMENT_SPEC&, KICAD_API_SERVER*, wxString*) { return false; }
    virtual void PreloadLibraries(KIWAY*) {}
    virtual void CancelPreload(bool = true) {}
    virtual void ProjectChanged() {}
    virtual void RegisterLibraryHandlers(KICAD_API_SERVER*) {}
    virtual bool LoadAllLibraries() { return false; }
    virtual bool HandleApiRequest(const std::string&, std::string&) { return false; }
};
using KIFACE_GETTER_FUNC = KIFACE*(int*, int, PGM_BASE*);
#endif

#include "selection_observer_api.h"

#include <kicad_unstable_api/extension_api.h>

#include <limits>
#include <unordered_map>

#include <eda_draw_frame.h>
#include <tool/tool_event.h>
#include <tool/tool_base.h>
#include <tool/tool_manager.h>

// KiCad's inline TOOL_EVENT constructors call this non-exported helper. The selection observer
// constructs only TC_MESSAGE events, whose defaults can be initialized locally without importing
// the host library's hidden TOOL_EVENT::init symbol.
void TOOL_EVENT::init()
{
    m_passEvent = m_category == TC_MESSAGE;
    m_hasPosition = false;
    m_forceImmediate = false;
    m_reactivate = false;
}

namespace
{

constexpr const char* kSelectionObserverToolName = "kicad_unstable_api.SelectionObserver";

// KiCad's MakeToolId helper is not exported by the runtime. Native IDs come from a
// nonnegative counter, so reserve the lowest TOOL_ID for this name-addressed BATCH tool.
constexpr TOOL_ID kSelectionObserverToolId = std::numeric_limits<TOOL_ID>::min();

class KuaSelectionObserverTool;
std::unordered_map<uint64_t, KuaSelectionObserverTool*> g_selection_observer_tools_by_frame;

class KuaSelectionObserverTool final : public TOOL_BASE
{
  public:
    KuaSelectionObserverTool(uint64_t editor_frame_handle,
                             kua::proxy_internal::NativeSelectionEventDispatch dispatch_callback)
        : TOOL_BASE(BATCH, kSelectionObserverToolId, kSelectionObserverToolName),
          m_editor_frame_handle(editor_frame_handle), m_dispatch(dispatch_callback)
    {}

    ~KuaSelectionObserverTool() override
    {
        const auto it = g_selection_observer_tools_by_frame.find(m_editor_frame_handle);
        if (it != g_selection_observer_tools_by_frame.end() && it->second == this)
            g_selection_observer_tools_by_frame.erase(it);
    }

    void install_transitions()
    {
        TOOL_MANAGER* manager = GetManager();
        if (!manager)
            return;

        // The EVENTS static objects are not exported by the KiCad runtime. Match their exact
        // message identities locally instead of importing those hidden data symbols.
        install_transition(manager, KUA_UI_SELECTION_POINT_SELECTED,
                           TOOL_EVENT(TC_MESSAGE, TA_ACTION, "common.Interactive.pointSelected"));
        install_transition(manager, KUA_UI_SELECTION_SELECTED,
                           TOOL_EVENT(TC_MESSAGE, TA_ACTION, "common.Interactive.selected"));
        install_transition(manager, KUA_UI_SELECTION_UNSELECTED,
                           TOOL_EVENT(TC_MESSAGE, TA_ACTION, "common.Interactive.unselected"));
        install_transition(manager, KUA_UI_SELECTION_CLEARED,
                           TOOL_EVENT(TC_MESSAGE, TA_ACTION, "common.Interactive.cleared"));
        install_transition(manager, KUA_UI_SELECTION_ITEMS_MODIFIED,
                           TOOL_EVENT(TC_MESSAGE, TA_ACTION, "common.Interactive.modified"));
    }

    void Reset(RESET_REASON) override
    {
        // This passive BATCH tool owns no model/view state; its message transitions remain registered.
    }

  private:
    void install_transition(TOOL_MANAGER* manager, uint32_t event_kind, const TOOL_EVENT_LIST& conditions)
    {
        TOOL_STATE_FUNC handler = [this, event_kind](const TOOL_EVENT&) {
            dispatch(event_kind);
            return 0;
        };
        manager->ScheduleNextState(this, handler, conditions);
    }

    void dispatch(uint32_t event_kind)
    {
        if (m_dispatch)
            m_dispatch(m_editor_frame_handle, event_kind);
    }

    uint64_t m_editor_frame_handle{};
    kua::proxy_internal::NativeSelectionEventDispatch m_dispatch{};
};

} // namespace

namespace kua::proxy_internal
{

bool ensure_native_selection_observer(EDA_DRAW_FRAME* frame, uint64_t editor_frame_handle,
                                      NativeSelectionEventDispatch dispatch)
{
    if (!frame || !editor_frame_handle || !dispatch)
        return false;

    TOOL_MANAGER* manager = frame->GetToolManager();
    if (!manager)
        return false;

    const auto existing = g_selection_observer_tools_by_frame.find(editor_frame_handle);
    if (existing != g_selection_observer_tools_by_frame.end())
        return existing->second != nullptr;

    auto* observer = new KuaSelectionObserverTool(editor_frame_handle, dispatch);
    manager->RegisterTool(observer); // TOOL_MANAGER owns the observer after registration.
    g_selection_observer_tools_by_frame.emplace(editor_frame_handle, observer);

    // RegisterTool creates the manager-owned TOOL_STATE. Install this tool's
    // transitions directly; do not reset existing tools or disturb their state.
    observer->install_transitions();

    return true;
}

} // namespace kua::proxy_internal

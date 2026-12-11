#include "selection_observer_api.h"

#include <actions.h>
#include <eda_draw_frame.h>
#include <tool/tool_event.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>

namespace
{

constexpr const char* kSelectionObserverToolName = "kicad_unstable_api.SelectionObserver";

class KuaSelectionObserverTool final : public TOOL_INTERACTIVE
{
public:
    KuaSelectionObserverTool(uint64_t editor_frame_handle,
                             kua::proxy_internal::NativeSelectionEventDispatch dispatch) :
            TOOL_INTERACTIVE(kSelectionObserverToolName),
            m_editor_frame_handle(editor_frame_handle),
            m_dispatch(dispatch)
    {}

    uint64_t editor_frame_handle() const { return m_editor_frame_handle; }

    void Reset(RESET_REASON) override
    {
        // This tool is a passive message listener and owns no model or view state.
    }

private:
    void setTransitions() override
    {
        Go(&KuaSelectionObserverTool::onPointSelected, EVENTS::PointSelectedEvent);
        Go(&KuaSelectionObserverTool::onSelected, EVENTS::SelectedEvent);
        Go(&KuaSelectionObserverTool::onUnselected, EVENTS::UnselectedEvent);
        Go(&KuaSelectionObserverTool::onCleared, EVENTS::ClearedEvent);
        Go(&KuaSelectionObserverTool::onItemsModified, EVENTS::SelectedItemsModified);
    }

    int onPointSelected(const TOOL_EVENT&)
    {
        dispatch(KUA_UI_SELECTION_POINT_SELECTED);
        return 0;
    }

    int onSelected(const TOOL_EVENT&)
    {
        dispatch(KUA_UI_SELECTION_SELECTED);
        return 0;
    }

    int onUnselected(const TOOL_EVENT&)
    {
        dispatch(KUA_UI_SELECTION_UNSELECTED);
        return 0;
    }

    int onCleared(const TOOL_EVENT&)
    {
        dispatch(KUA_UI_SELECTION_CLEARED);
        return 0;
    }

    int onItemsModified(const TOOL_EVENT&)
    {
        dispatch(KUA_UI_SELECTION_ITEMS_MODIFIED);
        return 0;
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

    if (TOOL_BASE* existing = manager->FindTool(kSelectionObserverToolName))
    {
        const auto* observer = dynamic_cast<const KuaSelectionObserverTool*>(existing);
        return observer && observer->editor_frame_handle() == editor_frame_handle;
    }

    auto* observer = new KuaSelectionObserverTool(editor_frame_handle, dispatch);
    manager->RegisterTool(observer); // TOOL_MANAGER owns the observer after registration.

    // Runtime registration creates a TOOL_STATE but does not populate its
    // transitions. REDRAW rebuilds transition maps without deactivating the
    // currently active selection tool (unlike RUN/MODEL_RELOAD resets).
    manager->ResetTools(TOOL_BASE::REDRAW);

    return manager->FindTool(kSelectionObserverToolName) == observer;
}

} // namespace kua::proxy_internal

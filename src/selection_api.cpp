#include "selection_api.h"

#include "editor_api.h"

#include <eda_draw_frame.h>
#include <tool/actions.h>
#include <tool/tool_interactive.h>
#include <tool/tool_manager.h>
#include <wx/thread.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace kua::proxy_internal
{
namespace
{

constexpr const char* kSelectionObserverToolName = "kicad_unstable_api.SelectionObserver";

struct SelectionObserver
{
    void* frame{};
    uint64_t editor_frame{};
    KUA_UiSelectionEventCallback callback{};
    void* user_data{};
};

class SelectionObserverTool final : public TOOL_INTERACTIVE
{
  public:
    explicit SelectionObserverTool(void* frame)
        : TOOL_INTERACTIVE(kSelectionObserverToolName), m_frame(frame)
    {
    }

    void Reset(RESET_REASON) override {}

  private:
    void setTransitions() override
    {
        Go(&SelectionObserverTool::on_selection_changed, EVENTS::PointSelectedEvent);
        Go(&SelectionObserverTool::on_selection_changed, EVENTS::SelectedEvent);
        Go(&SelectionObserverTool::on_selection_changed, EVENTS::UnselectedEvent);
        Go(&SelectionObserverTool::on_selection_changed, EVENTS::ClearedEvent);
        Go(&SelectionObserverTool::on_selection_modified, EVENTS::SelectedItemsModified);
    }

    int on_selection_changed(const TOOL_EVENT&)
    {
        dispatch_selection_event(m_frame, KUA_UI_SELECTION_CHANGED);
        return 0;
    }

    int on_selection_modified(const TOOL_EVENT&)
    {
        dispatch_selection_event(m_frame, KUA_UI_SELECTION_MODIFIED);
        return 0;
    }

    void* m_frame{};
};

std::unordered_map<uint64_t, SelectionObserver> g_observers;
std::unordered_map<void*, SelectionObserverTool*> g_tools;
uint64_t g_next_observer = 1;

void dispatch_selection_event(void* frame, uint32_t event_kind)
{
    if (!gui_thread_callbacks_enabled())
        return;

    std::vector<uint64_t> tokens;
    tokens.reserve(g_observers.size());

    for (const auto& [token, observer] : g_observers)
    {
        if (observer.frame == frame)
            tokens.push_back(token);
    }

    // Snapshot tokens and re-find each observer after earlier callbacks. A
    // callback may unobserve itself or another listener without invalidating
    // this dispatch pass.
    for (uint64_t token : tokens)
    {
        const auto it = g_observers.find(token);
        if (it == g_observers.end() || it->second.frame != frame || !it->second.callback)
            continue;

        const auto callback = it->second.callback;
        const uint64_t editor_frame = it->second.editor_frame;
        void* user_data = it->second.user_data;
        callback(editor_frame, event_kind, user_data);
    }
}

uint64_t allocate_observer_token()
{
    for (;;)
    {
        const uint64_t token = g_next_observer++;
        if (token != 0 && g_observers.find(token) == g_observers.end())
            return token;
    }
}

bool ensure_selection_observer_tool(void* frame, TOOL_MANAGER* manager)
{
    if (!frame || !manager)
        return false;

    const auto existing = g_tools.find(frame);
    if (existing != g_tools.end())
        return existing->second != nullptr;

    // Tool names are scoped to a TOOL_MANAGER. Do not adopt a tool owned by a
    // different component if a name collision is present.
    if (manager->FindTool(kSelectionObserverToolName))
        return false;

    auto* tool = new SelectionObserverTool(frame);
    manager->RegisterTool(tool);
    g_tools.emplace(frame, tool);
    tool->Activate();
    return true;
}

} // namespace

uint64_t ui_selection_observe(uint64_t editor_frame,
                              KUA_UiSelectionEventCallback callback,
                              void* user_data)
{
    if (!callback || !gui_thread_callbacks_enabled())
        return 0;

    EditorFrameAccess access{};
    if (!resolve_editor_frame_access(editor_frame, &access) || !access.frame)
        return 0;

    auto* draw_frame = static_cast<EDA_DRAW_FRAME*>(access.frame);
    if (!ensure_selection_observer_tool(access.frame, draw_frame->GetToolManager()))
        return 0;

    const uint64_t token = allocate_observer_token();
    g_observers.emplace(token, SelectionObserver{access.frame, editor_frame, callback, user_data});
    return token;
}

int32_t ui_selection_unobserve(uint64_t observer)
{
    if (!wxIsMainThread() || observer == 0)
        return -1;

    const auto it = g_observers.find(observer);
    if (it == g_observers.end())
        return -1;

    g_observers.erase(it);
    return 1;
}

void ui_selection_forget_frame(void* frame)
{
    if (!frame)
        return;

    for (auto it = g_observers.begin(); it != g_observers.end();)
    {
        if (it->second.frame == frame)
            it = g_observers.erase(it);
        else
            ++it;
    }

    // TOOL_MANAGER owns the observer tool and destroys it with its frame.
    // Avoid dereferencing the manager during wxEVT_DESTROY; the manager may
    // already have been destroyed before the window's destroy event is sent.
    g_tools.erase(frame);
}

} // namespace kua::proxy_internal

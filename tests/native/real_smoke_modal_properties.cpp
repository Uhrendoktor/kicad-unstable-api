#include "real_smoke_test_support.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <thread>
#include <vector>

#if defined(KUA_SMOKE_WITH_WX)
#include <wx/utils.h>
#include <footprint.h>
#include <sch_edit_frame.h>
#include <sch_symbol.h>
#endif

namespace kua::smoke
{
#if defined(KUA_SMOKE_WITH_WX)
namespace
{
struct ModalState
{
    const KUA_HostApi* host{};
    uint64_t frame{};
    uint32_t editor{};
    const char* expected_class{};
    uint64_t dialog{};
    uint64_t notebook{};
    uint64_t page{};
    wxWeakRef<wxWindow> dialog_window;
    std::set<wxWindow*> initial_windows;
    bool seen{};
    bool top_level{};
    bool destroyed{};
    bool watchdog{};
    int32_t before{-1};
    int32_t add{-1};
    int32_t after{-1};
    int32_t page_selection{-1};
    int32_t restored{-1};
    bool label{};
};

std::string lower(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

bool notebook_matches(ModalState& s, uint64_t notebook)
{
    const int32_t count = s.host->ui_notebook_get_page_count(notebook);
    if (count < 2)
        return false;
    bool general = false, pin_functions = false, pin_map = false, clearances = false, pad_connections = false;
    for (int32_t i = 0; i < count; ++i) {
        char label[256]{};
        if (s.host->ui_notebook_get_page_text(notebook, static_cast<uint32_t>(i), label, sizeof(label)) <= 0)
            continue;
        const std::string value = lower(label);
        general |= value == "general";
        pin_functions |= value == "pin functions";
        pin_map |= value == "pin map";
        clearances |= value.find("clearance") != std::string::npos;
        pad_connections |= value.find("pad connections") != std::string::npos;
    }
    return general && (s.editor == KUA_EDITOR_SCHEMATIC ? pin_functions && pin_map : clearances && pad_connections);
}

uint64_t find_notebook(ModalState& s, uint64_t parent, unsigned depth, std::set<uint64_t>& visited)
{
    if (!parent || depth > 16 || !visited.insert(parent).second)
        return 0;
    char class_name[128]{};
    if (s.host->ui_window_get_class_name(parent, class_name, sizeof(class_name)) > 0 &&
        std::strstr(class_name, "wxNotebook") && notebook_matches(s, parent))
        return parent;
    uint64_t children[128]{};
    const int32_t count = s.host->ui_window_get_children(parent, children, 128);
    for (int32_t i = 0; i < std::min<int32_t>(count, 128); ++i)
        if (const uint64_t found = find_notebook(s, children[i], depth + 1, visited))
            return found;
    return 0;
}

wxWeakRef<wxWindow> weak_dialog_for_handle(ModalState& s)
{
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
        wxWindow* window = node->GetData();
        if (window && s.host->ui_window_get_handle(window) == s.dialog)
            return wxWeakRef<wxWindow>(window);
    }
    return {};
}

void close_dialog_later(ModalState& s)
{
    wxWeakRef<wxWindow> weak = s.dialog_window;
    if (wxTheApp && weak.get())
        wxTheApp->CallAfter([weak]() mutable {
            if (wxWindow* dialog = weak.get())
                dialog->Close(true);
        });
}

void on_modal_window(uint64_t window, uint32_t kind, void* data)
{
    auto* s = static_cast<ModalState*>(data);
    if (!s || !window)
        return;
    char class_name[128]{};
    if (s->host->ui_window_get_class_name(window, class_name, sizeof(class_name)) <= 0)
        return;
    if (kind == KUA_UI_WINDOW_DESTROYING) {
        if (std::strcmp(class_name, s->expected_class) == 0)
            s->destroyed = true;
        return;
    }
    if (kind != KUA_UI_WINDOW_SHOWN || s->seen || std::strcmp(class_name, s->expected_class) != 0)
        return;

    // SHOWN handles are persistent; DESTROYING handles are callback-scoped.
    s->seen = true;
    s->dialog = window;
    uint64_t top[128]{};
    const int32_t count = s->host->ui_window_get_top_level_windows(s->frame, top, 128);
    for (int32_t i = 0; i < std::min<int32_t>(count, 128); ++i)
        if (top[i] == window)
            s->top_level = true;

    s->dialog_window = weak_dialog_for_handle(*s);
    std::set<uint64_t> visited;
    s->notebook = find_notebook(*s, s->dialog, 0, visited);
    if (s->notebook) {
        s->before = s->host->ui_notebook_get_page_count(s->notebook);
        const int32_t old_selection = s->host->ui_notebook_get_selection(s->notebook);
        s->page = s->host->ui_window_create(s->notebook, KUA_UI_WINDOW_PANEL, -1, "KUA Modal Properties Smoke", 0);
        s->add = s->page ? s->host->ui_notebook_add_page(s->notebook, s->page, "KUA Extension", 1) : -1;
        s->after = s->host->ui_notebook_get_page_count(s->notebook);
        s->page_selection = s->host->ui_notebook_get_selection(s->notebook);
        if (s->add > 0 && s->after == s->before + 1) {
            char label[128]{};
            s->label = s->host->ui_notebook_get_page_text(s->notebook, static_cast<uint32_t>(s->before), label,
                                                          sizeof(label)) > 0 &&
                       std::strcmp(label, "KUA Extension") == 0;
        }
        if (old_selection >= 0) {
            const int32_t set = s->host->ui_notebook_set_selection(s->notebook, old_selection);
            s->restored = set > 0 && s->host->ui_notebook_get_selection(s->notebook) == old_selection ? 1 : -1;
        }
    }
    // DIALOG_SHIM's close handler ends the real quasi-modal loop.
    close_dialog_later(*s);
}

class ModalWatchdog final : public wxTimer
{
  public:
    explicit ModalWatchdog(ModalState& state) : m_state(state) {}
    void Notify() override
    {
        m_state.watchdog = true;
        if (wxWindow* dialog = m_state.dialog_window.get()) {
            dialog->Close(true);
            return;
        }
        for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext()) {
            wxWindow* window = node->GetData();
            if (window && !m_state.initial_windows.count(window) && wxDynamicCast(window, wxDialog)) {
                window->Close(true);
                return;
            }
        }
    }

  private:
    ModalState& m_state;
};

void send_properties_key(wxWindow* canvas)
{
    canvas->SetFocus();
    wxKeyEvent event(wxEVT_CHAR);
    event.m_keyCode = 'E';
    event.m_uniChar = 'E';
    event.SetEventObject(canvas);
    wxPostEvent(canvas, event);
}
} // namespace
#endif

ModalPropertiesSmokeResult run_modal_properties_smoke(SmokeRuntime& runtime_state, const KUA_EditorContext* context,
                                                      uint64_t frame_window)
{
    ModalPropertiesSmokeResult result{};
#if defined(KUA_SMOKE_WITH_WX)
    if (!runtime_state.host || !context || !context->frame || !context->canvas || !frame_window || !wxTheApp)
        return result;

    EDA_DRAW_FRAME* frame = static_cast<EDA_DRAW_FRAME*>(context->frame);
    SELECTION& selection = frame->GetCurrentSelection();
    if (!selection.Empty()) {
        record("modal-properties-failed", context->editor_kind, "editor-selection-not-empty-at-start");
        return result;
    }

    SCH_SCREEN* schematic_screen = nullptr;
    SCH_SYMBOL* smoke_symbol = nullptr;
    BOARD* board = nullptr;
    FOOTPRINT* smoke_footprint = nullptr;
    EDA_ITEM* target = nullptr;

    if (context->editor_kind == KUA_EDITOR_SCHEMATIC) {
        auto* schematic_frame = static_cast<SCH_EDIT_FRAME*>(context->frame);
        schematic_screen = schematic_frame->GetScreen();
        if (schematic_screen) {
            // A default SCH_SYMBOL has the mandatory editable fields but no
            // library part dependency. Append with cache updates disabled.
            smoke_symbol = new SCH_SYMBOL();
            schematic_screen->Append(smoke_symbol, false);
            target = smoke_symbol;
        }
    } else if (context->editor_kind == KUA_EDITOR_PCB) {
        auto* pcb_frame = static_cast<PCB_BASE_FRAME*>(context->frame);
        board = pcb_frame->GetBoard();
        if (board) {
            // A blank native footprint is sufficient for the real Properties
            // dialog and owns no external library data.
            smoke_footprint = new FOOTPRINT(board);
            board->Add(smoke_footprint, ADD_MODE::APPEND);
            target = smoke_footprint;
        }
    }

    result.item_found = target != nullptr;
    if (!target) {
        record("modal-properties-failed", context->editor_kind, "temporary-native-item-create-failed");
        return result;
    }

    auto cleanup_target = [&]() {
        selection.Clear();
        target->ClearFlags(SELECTED);
        selection.SetIsHover(false);
        frame->GetCanvas()->Refresh();
        result.selection_restored = selection.Empty() && !target->IsSelected();

        if (smoke_symbol && schematic_screen) {
            result.target_removed = schematic_screen->Remove(smoke_symbol, false);
            if (result.target_removed) {
                delete smoke_symbol;
                smoke_symbol = nullptr;
            }
        } else if (smoke_footprint && board) {
            const size_t count_before = board->Footprints().size();
            board->Remove(smoke_footprint, REMOVE_MODE::NORMAL);
            result.target_removed = board->Footprints().size() + 1 == count_before;
            if (result.target_removed) {
                delete smoke_footprint;
                smoke_footprint = nullptr;
            }
        }
    };

    selection.Add(target);
    target->SetFlags(SELECTED);
    if (selection.GetSize() != 1 || selection.Front() != target) {
        cleanup_target();
        record("modal-properties-failed", context->editor_kind, "temporary-item-selection-failed");
        return result;
    }

    ModalState state{};
    state.host = runtime_state.host;
    state.frame = frame_window;
    state.editor = context->editor_kind;
    state.expected_class =
        context->editor_kind == KUA_EDITOR_SCHEMATIC ? "DIALOG_SYMBOL_PROPERTIES" : "DIALOG_FOOTPRINT_PROPERTIES";
    for (wxWindowList::compatibility_iterator node = wxTopLevelWindows.GetFirst(); node; node = node->GetNext())
        state.initial_windows.insert(node->GetData());

    const uint64_t observer = state.host->ui_window_observe(frame_window, &on_modal_window, &state);
    result.observer_registered = observer != 0;
    if (observer) {
        ModalWatchdog watchdog(state);
        watchdog.StartOnce(10000);
        send_properties_key(static_cast<wxWindow*>(context->canvas));

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
        while (!state.destroyed && std::chrono::steady_clock::now() < deadline) {
            wxTheApp->Yield(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        watchdog.Stop();
        for (int i = 0; i < 4; ++i) {
            wxYieldIfNeeded();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }

        result.dialog_seen = state.seen;
        result.dialog_class_matched = state.seen;
        result.top_level_dialog_found = state.top_level;
        result.notebook_found = state.notebook != 0;
        result.notebook_identity_matched = result.notebook_found;
        result.page_count_before = state.before;
        result.page_added = state.add;
        result.page_count_after = state.after;
        result.page_selection = state.page_selection;
        result.page_label_matched = state.label;
        result.restored_selection = state.restored;
        result.dialog_destroyed = state.destroyed;
        result.watchdog_fired = state.watchdog;

        char class_name[128]{};
        result.dialog_stale =
            state.dialog ? state.host->ui_window_get_class_name(state.dialog, class_name, sizeof(class_name)) : 0;
        result.notebook_stale =
            state.notebook ? state.host->ui_window_get_class_name(state.notebook, class_name, sizeof(class_name)) : 0;
        result.page_stale =
            state.page ? state.host->ui_window_get_class_name(state.page, class_name, sizeof(class_name)) : 0;
        result.observer_removed = state.host->ui_window_unobserve(observer);
    }

    cleanup_target();

    char details[640]{};
    std::snprintf(details, sizeof(details),
                  "item=%d|observer=%d|dialog=%d|class=%d|top_level=%d|notebook=%d|identity=%d|"
                  "page_count_before=%d|page_added=%d|page_count_after=%d|page_selected=%d|page_label=%d|"
                  "selection_restored=%d|target_removed=%d|dialog_closed=%d|dialog_stale=%d|notebook_stale=%d|"
                  "page_stale=%d|observer_removed=%d|watchdog=%d",
                  result.item_found, result.observer_registered, result.dialog_seen, result.dialog_class_matched,
                  result.top_level_dialog_found, result.notebook_found, result.notebook_identity_matched,
                  result.page_count_before, result.page_added, result.page_count_after,
                  result.page_selection == result.page_count_before, result.page_label_matched,
                  result.selection_restored, result.target_removed ? 1 : 0, result.dialog_destroyed,
                  result.dialog_stale, result.notebook_stale, result.page_stale,
                  result.observer_removed, result.watchdog_fired);

    const bool success = result.item_found && result.observer_registered && result.dialog_seen &&
                         result.top_level_dialog_found && result.notebook_found && result.notebook_identity_matched &&
                         result.page_added > 0 && result.page_count_after == result.page_count_before + 1 &&
                         result.page_selection == result.page_count_before && result.page_label_matched &&
                         result.restored_selection > 0 && result.dialog_destroyed && !result.watchdog_fired &&
                         result.target_removed && result.dialog_stale == -1 && result.notebook_stale == -1 && result.page_stale == -1 &&
                         result.observer_removed > 0 && result.selection_restored;
    record(success ? "modal-properties-ready" : "modal-properties-failed", context->editor_kind, details);
#else
    (void)runtime_state;
    (void)context;
    (void)frame_window;
#endif
    return result;
}
} // namespace kua::smoke

// Only linked into the disposable Eeschema test build. No OS input injection.
#include "native_preview_bridge.h"

#include <base_units.h>
#include <wx/timer.h>
#include <sch_edit_frame.h>
#include <dialogs/dialog_symbol_properties.h>
#include <sch_screen.h>
#include <sch_symbol.h>
#include <sch_pin.h>
#include <lib_symbol.h>
#include <symbol_editor/symbol_edit_frame.h>
#include <tool/actions.h>
#include <tool/tool_manager.h>

extern "C" KUA_NATIVE_PREVIEW_EXPORT int32_t KUA_TestToolStep(wxWindow* window, int32_t step)
{
    if (step == 4) {
        auto* editor = dynamic_cast<SYMBOL_EDIT_FRAME*>(window);
        if (!editor || !editor->GetCurSymbol() || editor->IsContentModified())
            return -1;
        auto pins = editor->GetCurSymbol()->GetPinsByNumber("1");
        if (pins.size() != 1)
            return -1;
        pins.front()->SetPosition(pins.front()->GetPosition() + VECTOR2I(schIUScale.mmToIU(-1.27), 0));
        editor->OnModify();
        return editor->IsContentModified() ? 1 : -1;
    }

    auto* frame = dynamic_cast<SCH_EDIT_FRAME*>(window);
    if (!frame || !frame->GetScreen())
        return -1;
    auto* manager = frame->GetToolManager();
    if (step == 1) {
        manager->RunAction(ACTIONS::cancelInteractive);
        if (!frame->ToolStackIsEmpty())
            manager->RunAction(ACTIONS::cancelInteractive);
    } else if (step == 2) {
        manager->RunAction(ACTIONS::cursorClick);
    } else if (step == 3) {
        manager->RunAction(ACTIONS::undo);
    }
    int32_t count = 0;
    for (auto* item : frame->GetScreen()->Items().OfType(SCH_SYMBOL_T)) {
        if (item) {
            if (step == 5) {
                DIALOG_SYMBOL_PROPERTIES dialog(frame, static_cast<SCH_SYMBOL*>(item));
                // Run the same nested loop as editing a symbol. Allow the
                // consumer to inspect its tab, but bound a missing response.
                wxTimer timeout(&dialog);
                dialog.Bind(wxEVT_TIMER, [&](wxTimerEvent&) { dialog.EndQuasiModal(wxID_CANCEL); }, timeout.GetId());
                timeout.StartOnce(8000);
                dialog.ShowQuasiModal();
                return wxWindow::FindWindowByName("kicad.blocks.symbol-page", &dialog) ? 1 : 0;
            }
            ++count;
        }
    }
    if (step == 3 && count == 1)
        frame->GetScreen()->SetContentModified(false);
    return count;
}

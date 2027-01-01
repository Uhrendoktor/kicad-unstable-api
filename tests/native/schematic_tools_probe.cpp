// Only linked into the disposable Eeschema test build. No OS input injection.
#include "native_preview_bridge.h"

#include <base_units.h>
#include <wx/timer.h>
#include <sch_edit_frame.h>
#include <dialogs/dialog_symbol_properties.h>
#include <sch_screen.h>
#include <sch_symbol.h>
#include <sch_pin.h>
#include <sch_shape.h>
#include <lib_symbol.h>
#include <symbol_editor/symbol_edit_frame.h>
#include <tool/actions.h>
#include <tool/action_manager.h>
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
        // Move the connection one grid step left, keeping its body end attached.
        pins.front()->ChangeLength(pins.front()->GetLength() + schIUScale.mmToIU(1.27));
        // Add native drawing primitives on the same live symbol as the moved
        // pin. Exercise Symbol Editor's serializer and the consumer's publish.
        auto point = [](double x, double y) { return VECTOR2I(schIUScale.mmToIU(x), schIUScale.mmToIU(y)); };
        auto* line = new SCH_SHAPE(SHAPE_T::POLY, LAYER_DEVICE, schIUScale.mmToIU(0.18));
        line->AddPoint(point(-2.54, 3.175));
        line->AddPoint(point(-1.27, 3.175));
        editor->GetCurSymbol()->AddDrawItem(line);
        auto* arc = new SCH_SHAPE(SHAPE_T::ARC, LAYER_DEVICE, schIUScale.mmToIU(0.18));
        arc->SetArcGeometry(point(-1.27, 3.175), point(0, 1.905), point(1.27, 3.175));
        editor->GetCurSymbol()->AddDrawItem(arc);
        editor->OnModify();
        editor->RebuildView();
        return editor->IsContentModified() ? 1 : -1;
    }

    auto* frame = dynamic_cast<SCH_EDIT_FRAME*>(window);
    if (!frame || !frame->GetScreen())
        return -1;
    auto* manager = frame->GetToolManager();
    auto run = [&](const TOOL_ACTION& action) {
        if (auto* found = manager->GetActionManager()->FindAction(action.GetName()))
            manager->RunAction(*found);
    };
    if (step == 1) {
        run(ACTIONS::cancelInteractive);
        if (!frame->ToolStackIsEmpty())
            run(ACTIONS::cancelInteractive);
    } else if (step == 2) {
        run(ACTIONS::cursorClick);
    } else if (step == 3) {
        run(ACTIONS::undo);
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

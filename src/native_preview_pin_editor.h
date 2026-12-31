#pragma once

// Compiled only inside Eeschema. The dialog owns the grid, its cell editors,
// validation and undo. The GAL view owns a copy of the exact embedded symbol.
#include <sch_pin.h>
#include <wx/grid.h>
#include <wx/timer.h>
#include <wx/stattext.h>
#include <algorithm>
#include <limits>

namespace
{
class PinEditorView final : public SYMBOL_PREVIEW_WIDGET
{
    wxWeakRef<wxGrid> grid;
    wxStaticText* status{};
    const bool mapping;
    const int unit, style;

    wxTimer fitTimer{this};
    bool initialFit = true;

    // Hidden notebook pages can size the widget before GTK allocates its
    // drawing surface. Defer the initial fit until the canvas has settled.
    void scheduleFit(wxEvent& event)
    {
        event.Skip();
        if (initialFit && !fitTimer.IsRunning() && m_preview->IsShownOnScreen())
            fitTimer.StartOnce(90);
    }

    void fit(wxTimerEvent&)
    {
        if (!initialFit || !m_preview->IsShownOnScreen())
            return;
        initialFit = false;
        fitOnDrawArea();
        m_preview->ForceRefresh();
    }

    void navigate(wxMouseEvent& event)
    {
        event.Skip();
        if (event.GetEventType() != wxEVT_MOTION || event.Dragging())
            initialFit = false;
    }

    int firstRow() const { return mapping ? 1 : 0; } // row zero holds footprints
    wxString number(int row) const { return grid->GetCellValue(row, mapping ? 1 : 0); }

    int column() const
    {
        if (!mapping)
            return 2; // alternate function
        if (grid->GetNumberCols() <= 3)
            return 1; // no named pad map exists yet
        return std::clamp(grid->GetGridCursorCol(), 3, grid->GetNumberCols() - 1);
    }

    void synchronize()
    {
        if (!grid || !m_previewItem || grid->IsBeingDeleted() || grid->GetNumberCols() < 3)
            return;
        const int col = column();
        const int selected = grid->GetGridCursorRow();
        wxString detail = mapping ? _("Select a pin to assign a pad.") : _("Select a pin to inspect its function.");
        for (int row = firstRow(); row < grid->GetNumberRows(); ++row) {
            const wxString id = number(row);
            const wxString base = grid->GetCellValue(row, mapping ? 2 : 1);
            const auto value = grid->GetCellValue(row, col);
            // A blank pad is KiCad's identity mapping. Keep the original
            // pin text for 1:1 assignments. SCH_PIN converts spaces to '_'.
            const wxString pad = value.empty() ? id : value;
            wxString label = base;
            if (mapping && col >= 3 && pad != id)
                label += wxString::FromUTF8("→") + pad;
            else if (!mapping && !value.empty())
                label = value;
            for (auto* pin : m_previewItem->GetPinsByNumber(id, unit, style)) {
                pin->SetName(label);
                if (row == selected)
                    pin->SetBrightened();
                else
                    pin->ClearBrightened();
            }
            if (row == selected) {
                detail = _("Pin") + " " + id + "  " + (mapping ? base : label);
                if (mapping && col >= 3) {
                    detail += wxString::FromUTF8("   ·   ") + grid->GetColLabelValue(col) + wxString::FromUTF8(" → ") +
                              _("Pad") + " " + pad;
                    if (value.empty())
                        detail += " " + _("(by pin number)");
                }
                if (mapping && col < 3)
                    detail += wxString::FromUTF8("   ·   ") + _("Add a map below to assign pads.");
                else if (grid->IsReadOnly(row, col))
                    detail += wxString::FromUTF8("   ·   ") + _("No alternate function defined.");
                else
                    detail += wxString::FromUTF8("   ·   ") + _("Double-click the pin or press E to edit.");
            }
        }
        status->SetLabelText(detail);
        status->SetToolTip(detail);
        m_preview->GetView()->Update(m_previewItem);
        m_preview->ForceRefresh();
    }

    void changed(wxEvent& event)
    {
        event.Skip();
        // Let KiCad commit, sort or change columns before reading the model.
        CallAfter(&PinEditorView::synchronize);
    }

    int hit(const wxPoint& point) const
    {
        // Use KiCad's pin geometry (including name and number) and allow
        // a small on-screen target around the segment at low zoom. Break
        // ties between overlapping labels by proximity to the segment.
        const auto* view = m_preview->GetView();
        const VECTOR2D p(point.x, point.y);
        const VECTOR2I world(view->ToWorld(p));
        const double tolerance = std::pow(FromDIP(8), 2);
        double best = std::numeric_limits<double>::max();
        int result = -1;
        for (int row = firstRow(); row < grid->GetNumberRows(); ++row) {
            for (auto* pin : m_previewItem->GetPinsByNumber(number(row), unit, style)) {
                if (!pin->IsVisible())
                    continue;
                const VECTOR2D a = view->ToScreen(VECTOR2D(pin->GetPosition()));
                const VECTOR2D b = view->ToScreen(VECTOR2D(pin->GetPinRoot()));
                const auto ab = b - a;
                const auto ap = p - a;
                const double t = std::clamp(ap.Dot(ab) / std::max(1.0, double(ab.Dot(ab))), 0.0, 1.0);
                const auto delta = ap - ab * t;
                const double distance = delta.Dot(delta);
                if (distance < best && (distance < tolerance || pin->HitTest(world))) {
                    result = row;
                    best = distance;
                }
            }
        }
        return result;
    }

    void click(wxMouseEvent& event)
    {
        if (!grid || !m_previewItem || grid->GetNumberCols() < 3) {
            event.Skip();
            return;
        }
        const int row = hit(event.GetPosition());
        if (row < 0) {
            if (event.LeftDClick()) {
                fitOnDrawArea();
                m_preview->ForceRefresh();
            } else {
                event.Skip();
            }
            return;
        }
        m_preview->SetFocus();
        select(row, event.LeftDClick());
    }

    void key(wxKeyEvent& event)
    {
        if (event.HasAnyModifiers() || !grid || grid->GetNumberCols() < 3) {
            event.Skip();
            return;
        }
        const int row = grid->GetGridCursorRow();
        if (event.GetKeyCode() == WXK_HOME) {
            fitOnDrawArea();
            m_preview->ForceRefresh();
        } else if (event.GetKeyCode() == 'E' && row >= firstRow() && row < grid->GetNumberRows()) {
            select(row, true);
        } else {
            event.Skip();
        }
    }

    void select(int row, bool edit)
    {
        const int col = column();
        grid->SetGridCursor(row, col);
        if (grid->GetGridCursorRow() != row || grid->GetGridCursorCol() != col)
            return;
        grid->MakeCellVisible(row, col);
        grid->SelectRow(row);
        synchronize();
        if (edit && !grid->IsReadOnly(row, col)) {
            grid->SetFocus();
            grid->EnableCellEditControl();
        }
    }

  public:
    PinEditorView(wxWindow* parent, KIWAY* kiway, wxGrid* table, bool map, const LIB_SYMBOL& symbol, int u, int s)
        : SYMBOL_PREVIEW_WIDGET(parent, kiway, false, EDA_DRAW_PANEL_GAL::GAL_TYPE_MODERN), grid(table), mapping(map),
          unit(u), style(s)
    {
        SetMinSize(FromDIP(wxSize(180, 130)));
        m_preview->SetName(map ? "kua.pin-map.canvas" : "kua.pin-functions.canvas");
        status = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
        status->SetMinSize(FromDIP(wxSize(140, 22)));
        m_outerSizer->Add(status, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(5));
        DisplayPart(&symbol, unit, style);
        Bind(wxEVT_TIMER, &PinEditorView::fit, this, fitTimer.GetId());
        m_preview->Bind(wxEVT_SIZE, &PinEditorView::scheduleFit, this);
        m_preview->Bind(wxEVT_PAINT, &PinEditorView::scheduleFit, this);
        m_preview->Bind(wxEVT_MOUSEWHEEL, &PinEditorView::navigate, this);
        m_preview->Bind(wxEVT_MAGNIFY, &PinEditorView::navigate, this);
        m_preview->Bind(wxEVT_MOTION, &PinEditorView::navigate, this);
        m_preview->Bind(wxEVT_CHAR_HOOK, &PinEditorView::key, this);
        m_preview->Bind(wxEVT_LEFT_DOWN, &PinEditorView::click, this);
        m_preview->Bind(wxEVT_LEFT_DCLICK, &PinEditorView::click, this);
        table->Bind(wxEVT_GRID_SELECT_CELL, &PinEditorView::changed, this);
        table->Bind(wxEVT_GRID_CELL_CHANGED, &PinEditorView::changed, this);
        table->Bind(wxEVT_GRID_COL_SORT, &PinEditorView::changed, this);
        // Add/remove rebuilds the pad columns without sending a cell edit.
        if (mapping)
            for (auto* control : table->GetParent()->GetChildren())
                control->Bind(wxEVT_BUTTON, &PinEditorView::changed, this);
        CallAfter(&PinEditorView::synchronize);
    }
};

// Expose a dormant slot on each native page. Only an extension explicitly
// showing the slot incurs the cost of a new GAL context. No new ABI fields.
void offerPinView(wxWindow* page, const char* name, KIWAY* kiway, const SCH_SYMBOL* symbol, bool mapping)
{
    if (!page || !page->GetSizer() || !symbol || !symbol->GetLibSymbolRef())
        return;
    wxGrid* grid = nullptr;
    for (auto* child : page->GetChildren()) {
        grid = wxDynamicCast(child, wxGrid);
        if (!grid && mapping) {
            for (auto* control : child->GetChildren()) {
                if ((grid = wxDynamicCast(control, wxGrid)))
                    break;
            }
        }
        if (grid)
            break;
    }
    if (!grid || !grid->IsShown())
        return;
    auto* slot = new wxPanel(page);
    slot->Hide();
    slot->SetName(wxString::FromUTF8(name));
    slot->SetSizer(new wxBoxSizer(wxVERTICAL));
    page->GetSizer()->Insert(0, slot, 1, wxEXPAND | wxALL, page->FromDIP(5));
    const int unit = symbol->GetUnit(), style = symbol->GetBodyStyle();
    auto copy = std::make_shared<LIB_SYMBOL>(*symbol->GetLibSymbolRef());
    slot->Bind(wxEVT_SHOW,
               [slot, table = wxWeakRef<wxGrid>(grid), mapping, kiway, unit, style, copy](wxShowEvent& event) mutable {
                   event.Skip();
                   if (!event.IsShown() || !table || !copy)
                       return;
                   auto definition = std::move(copy);
                   auto* view = new PinEditorView(slot, kiway, table.get(), mapping, *definition, unit, style);
                   slot->GetSizer()->Add(view, 1, wxEXPAND);
                   slot->Layout();
               });
}
} // namespace

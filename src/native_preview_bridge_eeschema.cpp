/*
 * KUA's optional in-module Eeschema preview bridge.
 *
 * This translation unit is injected into eeschema_kiface_objects by the KUA
 * CMake overlay. It deliberately creates KiCad's existing native preview
 * widgets while executing inside the DSO that owns their C++ implementations.
 */
#include "native_preview_bridge.h"

#include <class_draw_panel_gal.h>
#include <design_block.h>
#include <eeschema_helpers.h>
#include <lib_id.h>
#include <lib_symbol.h>
#include <libraries/library_manager.h>
#include <libraries/symbol_library_adapter.h>
#include <project_sch.h>
#include <symbol_editor/symbol_edit_frame.h>
#include <wx/weakref.h>
#include <sch_io/kicad_sexpr/sch_io_kicad_sexpr.h>
#include <project.h>
#include <sch_edit_frame.h>
#include <cstring>
#include <kiway.h>
#include <kiway_mail.h>
#include <tool/action_manager.h>
#include <dialogs/dialog_symbol_properties.h>
#include <tool/actions.h>
#include <wx/menu.h>
#include <sch_field.h>
#include <sch_symbol.h>
#include <tool/tool_manager.h>
#include <tools/sch_actions.h>
#include <tools/sch_selection_tool.h>
#include <limits>
#include <cmath>
#include <sch_item.h>
#include <sch_io/sch_io_mgr.h>
#include <sch_screen.h>
#include <sch_sheet.h>
#include <sch_sheet_path.h>
#include <schematic.h>
#include <settings/settings_manager.h>
#include <widgets/sch_design_block_preview_widget.h>
#include <widgets/symbol_preview_widget.h>
#include <view/view.h>

#include <wx/choice.h>
#include <wx/filename.h>
#include <wx/sizer.h>

#include <cmath>
#include <memory>

#include "native_preview_pin_editor.h"

namespace
{

class KUA_SYMBOL_PREVIEW final : public SYMBOL_PREVIEW_WIDGET
{
  public:
    KUA_SYMBOL_PREVIEW(wxWindow* aParent, KIWAY* aKiway)
        : SYMBOL_PREVIEW_WIDGET(aParent, aKiway, false, EDA_DRAW_PANEL_GAL::GAL_TYPE_MODERN)
    {
        SetMinSize(wxSize(80, 60));
    }

    bool HasContent() const { return m_previewItem != nullptr; }

    bool FitContent()
    {
        if (!m_previewItem)
            return false;

        fitOnDrawArea();
        m_preview->ForceRefresh();
        return true;
    }

    bool RefreshPreview()
    {
        if (!m_preview)
            return false;

        m_preview->ForceRefresh();
        return true;
    }

    KIGFX::VIEW* NativeView() const { return m_preview ? m_preview->GetView() : nullptr; }
};

class KUA_SCHEMATIC_PREVIEW final : public SCH_DESIGN_BLOCK_PREVIEW_WIDGET
{
  public:
    KUA_SCHEMATIC_PREVIEW(wxWindow* aParent, KIWAY* aKiway)
        : SCH_DESIGN_BLOCK_PREVIEW_WIDGET(aParent, EDA_DRAW_PANEL_GAL::GAL_TYPE_MODERN, false), m_kiway(aKiway)
    {
        SetMinSize(wxSize(100, 80));

        m_sheetChoice = new wxChoice(this, wxID_ANY);
        m_outerSizer->Insert(0, m_sheetChoice, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);
        m_sheetChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent& aEvent) { renderSheet(aEvent.GetSelection()); });
        Layout();
    }

    ~KUA_SCHEMATIC_PREVIEW() override
    {
        // The base preview destructor only removes the SCHEMATIC pointer, but
        // this bridge registers individual SCH_ITEM pointers from its screens.
        // Detach them before the base releases the owning SCHEMATIC.
        if (m_preview && m_preview->GetView()) {
            m_preview->GetView()->Clear();
            m_preview->GetView()->MarkDirty();
        }
    }

    void DisplayDesignBlock(DESIGN_BLOCK* aBlock) override
    {
        if (!aBlock || !m_kiway)
            return;

        load(m_kiway->Prj().GetProjectFullName(), aBlock->GetSchematicFile());
    }

    int32_t Load(const char* aProjectPath, const char* aSchematicPath)
    {
        if (!aProjectPath || !aSchematicPath || !aProjectPath[0] || !aSchematicPath[0])
            return -1;

        return load(wxString::FromUTF8(aProjectPath), wxString::FromUTF8(aSchematicPath));
    }

    bool HasContent() const { return m_previewItem && !m_sheetPaths.empty(); }

    bool FitContent()
    {
        if (!HasContent())
            return false;

        fitOnDrawArea();
        m_preview->ForceRefresh();
        return true;
    }

    bool RefreshPreview()
    {
        if (!m_preview)
            return false;

        m_preview->ForceRefresh();
        return true;
    }

    KIGFX::VIEW* NativeView() const { return m_preview ? m_preview->GetView() : nullptr; }

  private:
    int32_t load(const wxString& aProjectPath, const wxString& aSchematicPath)
    {
        if (!m_preview || !m_kiway || aProjectPath.IsEmpty() || aSchematicPath.IsEmpty())
            return -1;

        wxFileName projectFile(aProjectPath);
        projectFile.MakeAbsolute();
        wxFileName schematicFile(aSchematicPath);
        schematicFile.MakeAbsolute();

        if (!schematicFile.FileExists())
            return 0;

        SETTINGS_MANAGER& manager = Pgm().GetSettingsManager();
        PROJECT* project = manager.GetProject(projectFile.GetFullPath());

        // Unregistered library snapshots often have no project file. As in
        // SCH_DESIGN_BLOCK_PREVIEW_WIDGET, force an independent model when
        // there is no loaded project, or when the editor already owns it.
        KIGFX::VIEW* view = m_preview->GetView();

        // Detach the old screen's items while the old SCHEMATIC still owns them.
        view->Clear();
        view->MarkDirty();
        m_sheetPaths.clear();
        if (m_sheetChoice)
            m_sheetChoice->Clear();

        delete m_previewItem;
        m_previewItem = nullptr;

        // EESCHEMA_HELPERS returns the active editor model when asked for the active
        // project unless forceDefaultProject is true. Force an independent model in
        // that case; other already-loaded projects can be passed through directly.
        const bool forceDefaultProject = !project || project == &manager.Prj();

        std::unique_ptr<SCHEMATIC> loaded(EESCHEMA_HELPERS::LoadSchematic(
            schematicFile.GetFullPath(), SCH_IO_MGR::SCH_KICAD, false, forceDefaultProject, project, false));

        if (!loaded) {
            m_preview->ForceRefresh();
            return 0;
        }

        m_previewItem = loaded.release();
        m_sheetPaths = m_previewItem->BuildSheetListSortedByPageNumbers();

        if (m_sheetPaths.empty()) {
            delete m_previewItem;
            m_previewItem = nullptr;
            m_preview->ForceRefresh();
            return 0;
        }

        for (const SCH_SHEET_PATH& sheetPath : m_sheetPaths) {
            const wxString label =
                wxString::Format("Page %s - %s", sheetPath.GetPageNumber(), sheetPath.PathAsString());
            m_sheetChoice->Append(label);
        }

        m_sheetChoice->SetSelection(0);
        renderSheet(0);

        if (!m_preview->IsShownOnScreen())
            m_preview->Show();

        Layout();
        fitOnDrawArea();
        m_preview->ForceRefresh();
        return 1;
    }

    void renderSheet(int aIndex)
    {
        if (!m_preview || !m_previewItem || aIndex < 0 || static_cast<size_t>(aIndex) >= m_sheetPaths.size()) {
            return;
        }

        KIGFX::VIEW* view = m_preview->GetView();
        view->Clear();
        view->MarkDirty();

        m_previewItem->SetCurrentSheet(m_sheetPaths[static_cast<size_t>(aIndex)]);
        m_previewItem->CurrentSheet().UpdateAllScreenReferences();
        SCH_SCREEN* screen = m_previewItem->GetCurrentScreen();

        if (!screen) {
            m_itemBBox = BOX2I();
            m_preview->ForceRefresh();
            return;
        }

        BOX2I bounds;

        for (SCH_ITEM* item : screen->Items()) {
            view->Add(item);

            if (item->Type() == SCH_FIELD_T && !static_cast<const SCH_FIELD*>(item)->IsVisible())
                continue;

            bounds.Merge(item->GetBoundingBox());
        }

        m_itemBBox = bounds;

        if (m_preview->IsShownOnScreen())
            fitOnDrawArea();

        m_preview->ForceRefresh();
    }

    KIWAY* m_kiway = nullptr;
    wxChoice* m_sheetChoice = nullptr;
    SCH_SHEET_LIST m_sheetPaths;
};

KIGFX::VIEW* nativeView(void* aState)
{
    auto* window = static_cast<wxWindow*>(aState);

    if (!window)
        return nullptr;

    if (auto* symbol = dynamic_cast<KUA_SYMBOL_PREVIEW*>(window))
        return symbol->NativeView();

    if (auto* schematic = dynamic_cast<KUA_SCHEMATIC_PREVIEW*>(window))
        return schematic->NativeView();

    return nullptr;
}

bool validViewportInput(const KUA_PreviewViewport* aViewport)
{
    return aViewport && aViewport->struct_size == sizeof(KUA_PreviewViewport) &&
           std::isfinite(aViewport->center_x_iu) && std::isfinite(aViewport->center_y_iu) &&
           std::isfinite(aViewport->scale) && aViewport->scale > 0.0;
}

int32_t createPreview(void* aKiway, void* aParent, uint32_t aKind, const KUA_PreviewOptions* aOptions, void** aStateOut,
                      void** aWindowOut)
{
    if (!aKiway || !aParent || !aStateOut || !aWindowOut)
        return -1;

    if (aOptions && (aOptions->struct_size != sizeof(KUA_PreviewOptions) || aOptions->flags != 0))
        return -1;

    if (aKind != KUA_PREVIEW_SYMBOL && aKind != KUA_PREVIEW_SCHEMATIC)
        return 0;

    auto* parent = static_cast<wxWindow*>(aParent);
    if (parent->IsBeingDeleted())
        return -1;

    try {
        wxWindow* widget = nullptr;

        if (aKind == KUA_PREVIEW_SYMBOL) {
            auto* symbol = new KUA_SYMBOL_PREVIEW(parent, static_cast<KIWAY*>(aKiway));

            if (!symbol->GetCanvas()) {
                symbol->Destroy();
                return -1;
            }

            widget = symbol;
        } else {
            auto* schematic = new KUA_SCHEMATIC_PREVIEW(parent, static_cast<KIWAY*>(aKiway));

            if (!schematic->IsInitialized()) {
                schematic->Destroy();
                return -1;
            }

            widget = schematic;
        }

        widget->Show();
        *aStateOut = widget;
        *aWindowOut = widget;
        return 1;
    } catch (...) {
        return -1;
    }
}

int32_t loadSymbol(void* aState, const char* aNickname, const char* aName, int32_t aUnit, uint32_t aBodyStyle)
{
    auto* widget = dynamic_cast<KUA_SYMBOL_PREVIEW*>(static_cast<wxWindow*>(aState));

    if (!widget || !aNickname || !aName || !aNickname[0] || !aName[0] || aUnit < 1 ||
        (aBodyStyle != KUA_PREVIEW_SYMBOL_BODY_NORMAL && aBodyStyle != KUA_PREVIEW_SYMBOL_BODY_DEMORGAN)) {
        return -1;
    }

    try {
        const int nativeBodyStyle = aBodyStyle == KUA_PREVIEW_SYMBOL_BODY_DEMORGAN ? 2 : 1;
        const wxString library = wxString::FromUTF8(aNickname);
        const wxString name = wxString::FromUTF8(aName);
        const wxFileName file(library);
        if (file.IsAbsolute()) {
            if (file.GetExt() != "kicad_sym")
                return -1;
            if (!file.FileExists())
                return 0;

            // This cache belongs to the reader. DisplayPart copies the selected symbol
            // before the reader is destroyed. No project library table is modified.
            SCH_IO_KICAD_SEXPR reader;
            LIB_SYMBOL* symbol = reader.LoadSymbol(library, name);
            if (!symbol || aUnit > symbol->GetUnitCount())
                return 0;
            widget->DisplayPart(symbol, aUnit, nativeBodyStyle);
            return widget->HasContent() ? 1 : 0;
        }
        const LIB_ID id(library, name);

        if (!id.IsValid())
            return -1;

        widget->DisplaySymbol(id, aUnit, nativeBodyStyle);
        return widget->HasContent() ? 1 : 0;
    } catch (...) {
        return -1;
    }
}

int32_t loadSchematic(void* aState, const char* aProjectPath, const char* aSchematicPath)
{
    auto* widget = dynamic_cast<KUA_SCHEMATIC_PREVIEW*>(static_cast<wxWindow*>(aState));
    return widget ? widget->Load(aProjectPath, aSchematicPath) : -1;
}

int32_t fitPreview(void* aState)
{
    if (!aState)
        return -1;

    auto* window = static_cast<wxWindow*>(aState);

    if (auto* symbol = dynamic_cast<KUA_SYMBOL_PREVIEW*>(window))
        return symbol->FitContent() ? 1 : 0;

    if (auto* schematic = dynamic_cast<KUA_SCHEMATIC_PREVIEW*>(window))
        return schematic->FitContent() ? 1 : 0;

    return -1;
}

int32_t refreshPreview(void* aState)
{
    if (!aState)
        return -1;

    auto* window = static_cast<wxWindow*>(aState);

    if (auto* symbol = dynamic_cast<KUA_SYMBOL_PREVIEW*>(window))
        return symbol->RefreshPreview() ? 1 : -1;

    if (auto* schematic = dynamic_cast<KUA_SCHEMATIC_PREVIEW*>(window))
        return schematic->RefreshPreview() ? 1 : -1;

    return -1;
}

int32_t getViewport(void* aState, KUA_PreviewViewport* aViewport)
{
    if (!aViewport || aViewport->struct_size != sizeof(KUA_PreviewViewport))
        return -1;

    KIGFX::VIEW* view = nativeView(aState);
    if (!view)
        return -1;

    try {
        const VECTOR2D& center = view->GetCenter();
        KUA_PreviewViewport result{};
        result.struct_size = sizeof(result);
        result.center_x_iu = center.x;
        result.center_y_iu = center.y;
        result.scale = view->GetScale();
        *aViewport = result;
        return 1;
    } catch (...) {
        return -1;
    }
}

int32_t setViewport(void* aState, const KUA_PreviewViewport* aViewport)
{
    if (!validViewportInput(aViewport))
        return -1;

    KIGFX::VIEW* view = nativeView(aState);
    if (!view)
        return -1;

    try {
        view->SetCenter(VECTOR2D(aViewport->center_x_iu, aViewport->center_y_iu));
        view->SetScale(aViewport->scale);
        refreshPreview(aState);
        return 1;
    } catch (...) {
        return -1;
    }
}

int32_t destroyPreview(void* aState)
{
    auto* window = static_cast<wxWindow*>(aState);

    if (!window || window->IsBeingDeleted())
        return -1;

    return window->Destroy() ? 1 : -1;
}

const KUA_NativePreviewBridgeV1 s_bridge = {KUA_NATIVE_PREVIEW_BRIDGE_ABI_VERSION,
                                            sizeof(KUA_NativePreviewBridgeV1),
                                            KUA_EDITOR_SCHEMATIC,
                                            KUA_NATIVE_PREVIEW_KIND_BIT(KUA_PREVIEW_SYMBOL) |
                                                KUA_NATIVE_PREVIEW_KIND_BIT(KUA_PREVIEW_SCHEMATIC),
                                            &createPreview,
                                            &loadSymbol,
                                            &loadSchematic,
                                            nullptr,
                                            nullptr,
                                            &fitPreview,
                                            &refreshPreview,
                                            &getViewport,
                                            &setViewport,
                                            &destroyPreview};

} // namespace

extern "C" KUA_NATIVE_PREVIEW_EXPORT const KUA_NativePreviewBridgeV1* KUA_GetNativePreviewBridgeV1()
{
    return &s_bridge;
}

// Use the player's result-bearing loader inside its KIFACE. The generic
// open-player operation and KIWAY mail alone cannot confirm the active item.
extern "C" KUA_NATIVE_PREVIEW_EXPORT int32_t KUA_OpenLibrarySymbolV1(void* aWindow, const char* aLibrary,
                                                                     const char* aName, const char* aFile)
{
    try {
        auto* editor = dynamic_cast<SYMBOL_EDIT_FRAME*>(static_cast<wxWindow*>(aWindow));
        if (!editor || editor->IsBeingDeleted() || !editor->IsEnabled() || !aLibrary || !aName || !aFile)
            return 0;
        const wxString nickname = wxString::FromUTF8(aLibrary);
        const wxString item = wxString::FromUTF8(aName);
        const wxFileName expected(wxString::FromUTF8(aFile));
        if (nickname.empty() || item.empty() || nickname.Contains(":") || item.Contains(":") ||
            !expected.IsAbsolute() || !expected.FileExists())
            return 0;
        const LIB_ID id(nickname, item);
        auto* adapter = PROJECT_SCH::SymbolLibAdapter(&editor->Prj());
        if (!id.IsValid() || !adapter)
            return 0;
        const auto row = adapter->GetRow(nickname);
        if (!row || !expected.SameAs(wxFileName(LIBRARY_MANAGER::GetFullURI(*row, true, &editor->Prj()))))
            return 0;

        wxWeakRef<wxWindow> live(editor);
        auto active = [&] {
            return live && !live->IsBeingDeleted() && !editor->IsSymbolFromSchematic() && editor->GetCurSymbol() &&
                   editor->GetCurSymbol()->GetLibId() == id;
        };
        if (active())
            return 1;
        if (editor->IsContentModified() || editor->HasLibModifications() || !adapter->LoadEnabledLibrary(nickname) ||
            !adapter->LoadSymbol(id) || !live || live->IsBeingDeleted())
            return 0;
        return editor->LoadSymbol(id, 1, 1) && active() ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

namespace
{
bool matchesLibrary(PROJECT& project, const LIB_ID& id, const wxFileName& expected)
{
    if (!id.IsValid() || !expected.IsAbsolute() || !expected.FileExists())
        return false;
    auto* adapter = PROJECT_SCH::SymbolLibAdapter(&project);
    if (!adapter)
        return false;
    const auto row = adapter->GetRow(id.GetUniStringLibNickname());
    return row && expected.SameAs(wxFileName(LIBRARY_MANAGER::GetFullURI(*row, true, &project)));
}

bool ready(SCH_EDIT_FRAME* frame, const std::string& document, const std::string& sheet)
{
    if (!frame || frame->IsBeingDeleted() || !frame->IsEnabled() || !frame->GetScreen() || !frame->GetToolManager() ||
        !frame->GetCanvas() || !frame->ToolStackIsEmpty() || frame->GetToolManager()->IsContextMenuActive())
        return false;
    const auto& current = frame->GetCurrentSheet();
    return !current.empty() && current.at(0) && current.at(0)->m_Uuid.AsStdString() == document &&
           current.PathRef().AsString().ToStdString(wxConvUTF8) == sheet;
}

int32_t placeLibrarySymbol(void* window, const char* root, const char* path, const char* library, const char* name,
                           const char* file)
{
    try {
        auto* frame = dynamic_cast<SCH_EDIT_FRAME*>(static_cast<wxWindow*>(window));
        const std::string document(root), sheet(path);
        const LIB_ID id(wxString::FromUTF8(library), wxString::FromUTF8(name));
        const wxFileName expected(wxString::FromUTF8(file));
        if (!ready(frame, document, sheet) || !matchesLibrary(frame->Prj(), id, expected))
            return 0;
        wxWeakRef<wxWindow> live(frame);
        auto* adapter = PROJECT_SCH::SymbolLibAdapter(&frame->Prj());
        if (!adapter->LoadEnabledLibrary(id.GetUniStringLibNickname()) || !live || !ready(frame, document, sheet))
            return 0;
        const auto* definition = adapter->LoadSymbol(id);
        if (!definition || !live || !ready(frame, document, sheet) || definition->GetLibId() != id ||
            !matchesLibrary(frame->Prj(), id, expected))
            return 0;

        auto symbol = std::make_unique<SCH_SYMBOL>(*definition, id, &frame->GetCurrentSheet(), 1, 1, VECTOR2I(0, 0),
                                                   &frame->Schematic());
        frame->GetCanvas()->SetFocus();
        if (!live || !ready(frame, document, sheet))
            return 0;
        auto* manager = frame->GetToolManager();
        auto* selection = dynamic_cast<SCH_SELECTION_TOOL*>(manager->FindTool("common.InteractiveSelection"));
        auto* place = manager->GetActionManager()->FindAction(SCH_ACTIONS::placeSymbol.GetName());
        if (!selection || !place)
            return 0;

        // Synchronous dispatch primes PlaceSymbol and yields at Wait(). The
        // native tool now owns the transient item, including Escape cleanup.
        // Never enqueue a raw symbol for a later document or sheet.
        auto* candidate = symbol.release();
        manager->RunAction(*place, SCH_ACTIONS::PLACE_SYMBOL_PARAMS{candidate, true, false});
        if (!live || frame->IsBeingDeleted() || selection->GetSelection().GetSize() != 1 ||
            selection->GetSelection().Front() != candidate)
            return 0;
        return 1;
    } catch (...) {
        return 0;
    }
}

int32_t selectSymbolAt(void* window, const char* root, const char* path, double x, double y)
{
    try {
        auto* frame = dynamic_cast<SCH_EDIT_FRAME*>(static_cast<wxWindow*>(window));
        const std::string document(root), sheet(path);
        if (!ready(frame, document, sheet) || !std::isfinite(x) || !std::isfinite(y) ||
            std::abs(x) > std::numeric_limits<int>::max() || std::abs(y) > std::numeric_limits<int>::max())
            return -1;
        auto* selection =
            dynamic_cast<SCH_SELECTION_TOOL*>(frame->GetToolManager()->FindTool("common.InteractiveSelection"));
        if (!selection)
            return -1;
        bool cancelled = false;
        EDA_ITEM* selected = nullptr;
        wxWeakRef<wxWindow> live(frame);
        const VECTOR2I point(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
        bool hit = selection->SelectPoint(point, {SCH_SYMBOL_T}, &selected, &cancelled);
        if (cancelled || !live || !ready(frame, document, sheet))
            return -1;
        if (!hit)
            return 0;
        return selected && selection->GetSelection().GetSize() == 1 && selection->GetSelection().Front() == selected &&
                       selected->Type() == SCH_SYMBOL_T
                   ? 1
                   : -1;
    } catch (...) {
        return -1;
    }
}

int32_t manageSymbol(void* window, const char* library, const char* name, const char* file, int32_t operation)
{
    try {
        auto* editor = dynamic_cast<SYMBOL_EDIT_FRAME*>(static_cast<wxWindow*>(window));
        wxWeakRef<wxWindow> live(editor);
        LIB_ID id(wxString::FromUTF8(library), wxString::FromUTF8(name));
        const wxFileName expected(wxString::FromUTF8(file));
        auto active = [&] {
            return live && !editor->IsBeingDeleted() && editor->IsEnabled() && editor->ToolStackIsEmpty() &&
                   !editor->IsSymbolFromSchematic() && editor->GetCurSymbol() &&
                   editor->GetCurSymbol()->GetLibId() == id && matchesLibrary(editor->Prj(), id, expected);
        };
        if (!active())
            return 0;
        if (operation == KUA_SYMBOL_SAVE_LIBRARY) {
            if (!editor->SaveLibraryHeadless(id.GetUniStringLibNickname()))
                return 0;
        } else if (operation == KUA_SYMBOL_REVERT) {
            editor->Revert(id, true);
        } else if (operation != KUA_SYMBOL_QUERY) {
            return 0;
        }
        if (!active())
            return 0;
        return editor->IsContentModified() ? 2 : 1;
    } catch (...) {
        return 0;
    }
}
} // namespace

namespace
{
void* propertiesBook(void* window, char* uuid, uint32_t capacity)
{
    // Called during wxEVT_SHOW. Inspect the dialog's bound item, never
    // the selection or a translated caption. Keep no KiCad model pointer.
    DIALOG_SYMBOL_PROPERTIES* dialog = nullptr;
    for (auto* top : wxTopLevelWindows) {
        auto* candidate = dynamic_cast<DIALOG_SYMBOL_PROPERTIES*>(top);
        if (!candidate || candidate->IsBeingDeleted() || !candidate->IsShown() || candidate->GetParent() != window)
            continue;
        if (dialog)
            return nullptr;
        dialog = candidate;
    }
    if (!dialog || !dialog->m_symbol || !dialog->m_notebook1 || !uuid)
        return nullptr;
    const auto id = dialog->m_symbol->m_Uuid.AsStdString();
    if (id.empty() || capacity <= id.size())
        return nullptr;
    auto* kiway = &dialog->GetParent()->Kiway();
    if (!wxWindow::FindWindowByName("kua.pin-functions", dialog))
        offerPinView(dialog->m_pinTablePage, "kua.pin-functions", kiway, dialog->m_symbol, false);
    if (!wxWindow::FindWindowByName("kua.pin-map", dialog))
        offerPinView(dialog->m_pinMapPage, "kua.pin-map", kiway, dialog->m_symbol, true);
    std::memcpy(uuid, id.c_str(), id.size() + 1);
    return dialog->m_notebook1;
}

void* libraryPreferences(void* window, int32_t manager, int32_t* anchor)
{
    auto* frame = dynamic_cast<SCH_EDIT_FRAME*>(static_cast<wxWindow*>(window));
    if (!frame || frame->IsBeingDeleted() || !anchor)
        return nullptr;
    wxFrame* target = manager ? frame->Kiway().GetTop() : frame;
    if (!target || (manager && target == frame) || target->IsBeingDeleted())
        return nullptr;
    auto* bar = target->GetMenuBar();
    auto* action = frame->GetToolManager()->GetActionManager()->FindAction(ACTIONS::showDesignBlockLibTable.GetName());
    if (!action)
        return nullptr;
    *anchor = action->GetUIId();
    if (!bar || *anchor <= 0 || !bar->FindItem(*anchor))
        return nullptr;
    return static_cast<wxWindow*>(bar);
}
} // namespace

extern "C" KUA_NATIVE_PREVIEW_EXPORT const KUA_SchematicBridgeV2* KUA_GetSchematicBridgeV2()
{
    static const KUA_SchematicBridgeV2 bridge{&placeLibrarySymbol, &selectSymbolAt, &manageSymbol, &propertiesBook,
                                              &libraryPreferences};
    return &bridge;
}

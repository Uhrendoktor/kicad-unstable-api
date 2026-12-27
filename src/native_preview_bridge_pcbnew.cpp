/*
 * KUA's optional in-module PCBNew preview bridge.
 *
 * The canvas is KiCad's existing FOOTPRINT_PREVIEW_PANEL/PCB_DRAW_PANEL_GAL,
 * constructed inside the DSO that owns its implementation. PCB snapshots are
 * loaded into an independently owned BOARD; the active editor board is never
 * borrowed or attached to this view.
 */
#include "native_preview_bridge.h"

#include <base_units.h>
#include <board.h>
#include <board_loader.h>
#include <footprint_preview_panel.h>
#include <footprint.h>
#include <ki_exception.h>
#include <project.h>
#include <kiway.h>
#include <lib_id.h>
#include <pcb_draw_panel_gal.h>
#include <pcb_io/pcb_io_mgr.h>
#include <settings/settings_manager.h>
#include <units_provider.h>
#include <view/view.h>

#include <wx/filename.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include <cmath>
#include <memory>

namespace
{

PROJECT* resolveProject(KIWAY* aKiway, const char* aProjectPath)
{
    if (!aKiway || !aProjectPath || !aProjectPath[0])
        return nullptr;

    wxFileName projectFile(wxString::FromUTF8(aProjectPath));
    projectFile.MakeAbsolute();

    SETTINGS_MANAGER& manager = Pgm().GetSettingsManager();
    if (PROJECT* project = manager.GetProject(projectFile.GetFullPath()))
        return project;

    PROJECT& kiwayProject = aKiway->Prj();
    wxFileName currentProject(kiwayProject.GetProjectFullName());
    currentProject.MakeAbsolute();

    if (currentProject.SameAs(projectFile))
        return &kiwayProject;

    // A standalone editor document may be open in KiCad's empty/default project.
    // Reuse that project model only when the caller's derived project file is absent;
    // never fall back to an unrelated non-null project.
    if (!projectFile.FileExists() && kiwayProject.IsNullProject())
        return &kiwayProject;

    return nullptr;
}

bool validViewportInput(const KUA_PreviewViewport* aViewport)
{
    return aViewport && aViewport->struct_size == sizeof(KUA_PreviewViewport) &&
           std::isfinite(aViewport->center_x_iu) && std::isfinite(aViewport->center_y_iu) &&
           std::isfinite(aViewport->scale) && aViewport->scale > 0.0;
}

class KUA_PCB_NATIVE_PREVIEW final : public wxPanel
{
  public:
    KUA_PCB_NATIVE_PREVIEW(wxWindow* aParent, KIWAY* aKiway)
        : wxPanel(aParent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL), m_kiway(aKiway)
    {
        if (!m_kiway)
            return;

        UNITS_PROVIDER unitsProvider(pcbIUScale, EDA_UNITS::MM);
        m_canvas = FOOTPRINT_PREVIEW_PANEL::New(m_kiway, this, &unitsProvider);

        if (!m_canvas)
            return;

        auto* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(m_canvas, 1, wxEXPAND);
        SetSizer(sizer);
        SetMinSize(wxSize(100, 80));
        Layout();
    }

    ~KUA_PCB_NATIVE_PREVIEW() override
    {
        // The GAL view contains pointers into m_board. Remove all of them before
        // releasing the model; the child canvas is then destroyed by wxWidgets.
        if (m_canvas && m_canvas->GetView())
            m_canvas->GetView()->Clear();

        m_board.reset();
    }

    bool IsInitialized() const { return m_canvas && m_canvas->GetView() && m_canvas->GetGAL(); }

    int32_t LoadFootprint(const char* aNickname, const char* aName)
    {
        if (!IsInitialized() || !aNickname || !aName || !aNickname[0] || !aName[0])
            return -1;

        m_canvas->ClearViewAndData();
        m_board.reset();

        try {
            const LIB_ID id(wxString::FromUTF8(aNickname), wxString::FromUTF8(aName));

            if (!id.IsValid())
                return -1;

            return m_canvas->DisplayFootprint(id) ? 1 : 0;
        } catch (...) {
            return -1;
        }
    }

    int32_t LoadBoard(const char* aProjectPath, const char* aBoardPath)
    {
        if (!IsInitialized() || !aProjectPath || !aBoardPath || !aProjectPath[0] || !aBoardPath[0])
            return -1;

        wxFileName boardFile(wxString::FromUTF8(aBoardPath));
        boardFile.MakeAbsolute();

        if (!boardFile.FileExists())
            return 0;

        PROJECT* project = resolveProject(m_kiway, aProjectPath);
        if (!project)
            return 0;

        // Detach every old BOARD_ITEM before the previous BOARD is released.
        m_canvas->ClearViewAndData();
        m_board.reset();

        try {
            BOARD_LOADER::OPTIONS options;
            std::unique_ptr<BOARD> loaded =
                BOARD_LOADER::Load(boardFile.GetFullPath(), PCB_IO_MGR::KICAD_SEXP, project, options);

            if (!loaded)
                return 0;

            m_board = std::move(loaded);

            // Use Pcbnew's own panel setup path so board layers, pads, footprints,
            // zone geometry, outlines and interactive input are handled natively.
            m_canvas->SyncLayersVisibility(m_board.get());
            m_canvas->DisplayBoard(m_board.get());
            Fit();
            return 1;
        } catch (const IO_ERROR&) {
            m_canvas->GetView()->Clear();
            m_board.reset();
            return 0;
        } catch (...) {
            m_canvas->GetView()->Clear();
            m_board.reset();
            return -1;
        }
    }

    int32_t Fit()
    {
        if (!IsInitialized())
            return -1;

        BOX2I bounds;

        if (m_board)
            bounds = m_board->GetBoundingBox();
        else if (FOOTPRINT* footprint = m_canvas->GetCurrentFootprint())
            bounds = footprint->GetBoundingBox(footprint->TextOnly());
        else
            return 0;

        if (bounds.GetWidth() <= 0 || bounds.GetHeight() <= 0)
            return 0;

        KIGFX::VIEW* view = m_canvas->GetView();
        view->SetViewport(BOX2D(bounds.GetOrigin(), bounds.GetSize()));
        view->SetScale(view->GetScale() * 0.7);
        m_canvas->ForceRefresh();
        return 1;
    }

    int32_t RefreshPreview()
    {
        if (!IsInitialized())
            return -1;

        m_canvas->RefreshAll();
        return 1;
    }

    KIGFX::VIEW* NativeView() const { return m_canvas ? m_canvas->GetView() : nullptr; }

  private:
    KIWAY* m_kiway = nullptr;
    FOOTPRINT_PREVIEW_PANEL* m_canvas = nullptr;
    std::unique_ptr<BOARD> m_board;
};

int32_t createPreview(void* aKiway, void* aParent, uint32_t aKind, const KUA_PreviewOptions* aOptions, void** aStateOut,
                      void** aWindowOut)
{
    if (!aKiway || !aParent || !aStateOut || !aWindowOut)
        return -1;

    if (aOptions && (aOptions->struct_size != sizeof(KUA_PreviewOptions) || aOptions->flags != 0))
        return -1;

    if (aKind != KUA_PREVIEW_FOOTPRINT && aKind != KUA_PREVIEW_PCB_LAYOUT)
        return 0;

    auto* parent = static_cast<wxWindow*>(aParent);
    if (parent->IsBeingDeleted())
        return -1;

    try {
        auto* widget = new KUA_PCB_NATIVE_PREVIEW(parent, static_cast<KIWAY*>(aKiway));

        if (!widget->IsInitialized()) {
            widget->Destroy();
            return -1;
        }

        widget->Show();
        *aStateOut = widget;
        *aWindowOut = widget;
        return 1;
    } catch (...) {
        return -1;
    }
}

int32_t loadFootprint(void* aState, const char* aNickname, const char* aName)
{
    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    return widget ? widget->LoadFootprint(aNickname, aName) : -1;
}

int32_t loadPcbLayout(void* aState, const char* aProjectPath, const char* aBoardPath)
{
    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    return widget ? widget->LoadBoard(aProjectPath, aBoardPath) : -1;
}

int32_t fitPreview(void* aState)
{
    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    return widget ? widget->Fit() : -1;
}

int32_t refreshPreview(void* aState)
{
    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    return widget ? widget->RefreshPreview() : -1;
}

int32_t getViewport(void* aState, KUA_PreviewViewport* aViewport)
{
    if (!aViewport || aViewport->struct_size != sizeof(KUA_PreviewViewport))
        return -1;

    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    KIGFX::VIEW* view = widget ? widget->NativeView() : nullptr;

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

    auto* widget = dynamic_cast<KUA_PCB_NATIVE_PREVIEW*>(static_cast<wxWindow*>(aState));
    KIGFX::VIEW* view = widget ? widget->NativeView() : nullptr;

    if (!view)
        return -1;

    try {
        view->SetCenter(VECTOR2D(aViewport->center_x_iu, aViewport->center_y_iu));
        view->SetScale(aViewport->scale);
        widget->RefreshPreview();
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
                                            KUA_EDITOR_PCB,
                                            KUA_NATIVE_PREVIEW_KIND_BIT(KUA_PREVIEW_FOOTPRINT) |
                                                KUA_NATIVE_PREVIEW_KIND_BIT(KUA_PREVIEW_PCB_LAYOUT),
                                            &createPreview,
                                            nullptr,
                                            nullptr,
                                            &loadFootprint,
                                            &loadPcbLayout,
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

# Native preview renderer and ownership boundary

**Status:** pinned-source audit and integration proposal; no KUA preview-context API or renderer is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** #31, section 2 — independent native symbol, schematic and PCB preview surfaces.

## Decision

KiCad already renders native previews, but the widgets and renderer implementations are not a general extension SDK:

- Eeschema's `SYMBOL_PREVIEW_WIDGET`, `SCH_PREVIEW_PANEL` and `SCH_VIEW` are unexported implementation classes compiled into the Eeschema KIFACE.
- PCBNew's concrete `FOOTPRINT_PREVIEW_PANEL`, `PCB_DRAW_PANEL_GAL`, `PCB_VIEW` and the `FOOTPRINT_PREVIEW_WIDGET` wrapper are also implementation classes. The common footprint preview header does contain one explicitly exported C++ interface, `FOOTPRINT_PREVIEW_PANEL_BASE`, but its methods expose KiCad and wxWidgets C++ types and native pointers.
- `KIGFX::VIEW` and `EDA_DRAW_PANEL_GAL` are public headers but are not marked with an export annotation in the audited declarations. A public header alone is not proof that its constructor, vtable or out-of-line methods are linkable from an independently loaded KUA module.

KUA should **not** link directly to these widget classes or expose their pointers through `KUA_HostApi`. The safe direction is a KiCad-owned preview service/factory that creates, owns and destroys the native renderer inside the appropriate KIFACE, with KUA exposing only opaque preview handles and copied values over its versioned C ABI.

This is a source-backed boundary decision, not a claim that preview rendering is implemented.

## 1. Pinned KiCad source audit

### Eeschema symbol preview

`SYMBOL_PREVIEW_WIDGET` is declared as a plain `wxPanel` subclass, without `APIEXPORT` or `KICOMMON_API`. It accepts a borrowed `KIWAY*`, exposes `DisplaySymbol(const LIB_ID&, ...)` and `DisplayPart(const LIB_SYMBOL*, ...)`, and returns an `EDA_DRAW_PANEL_GAL*` from `GetCanvas()`. The constructor and implementation are in `eeschema/widgets/symbol_preview_widget.cpp`; CMake lists that source under `EESCHEMA_WIDGETS`, which is incorporated into the Eeschema KIFACE object target.

The implementation does create an independent preview canvas and view:

- The widget owns a child `SCH_PREVIEW_PANEL`.
- `SCH_PREVIEW_PANEL` creates a standalone `KIGFX::SCH_VIEW(nullptr)`, attaches it to its own GAL and constructs a `KIGFX::SCH_PAINTER`.
- The widget loads a symbol through `PROJECT_SCH::SymbolLibAdapter(&m_kiway->Prj())->LoadSymbol(LIB_ID)`, flattens it into an owned `LIB_SYMBOL` copy, and adds that copy to the preview view.
- It applies Eeschema render settings/theme and uses the preview symbol's own bounding box to fit and center the independent view.

This is useful implementation precedent: a preview should own a separate model copy, painter, view and GAL canvas rather than reusing the active editor's view. It is not safe for KUA to instantiate directly: `SYMBOL_PREVIEW_WIDGET`, `SCH_PREVIEW_PANEL`, `SCH_VIEW`, `EDA_DRAW_PANEL_GAL` and `KIGFX::VIEW` are not declared as exported extension interfaces, and the widget is compiled into the Eeschema KIFACE.

The related `SCH_DESIGN_BLOCK_PREVIEW_WIDGET` and `PCB_DESIGN_BLOCK_PREVIEW_WIDGET` are also internal KIFACE widgets. The former uses the same `SCH_PREVIEW_PANEL` rendering stack and loads a schematic from a `DESIGN_BLOCK` file; the latter owns a `BOARD` loaded from a design-block file and renders it through a `PCB_DRAW_PANEL_GAL`/PCB view. They demonstrate native schematic-fragment and PCB design-block previews, but they are tied to the design-block model and are not general loaders for arbitrary multi-sheet schematics or PCB layouts.

### PCB footprint preview

The footprint implementation has a slightly different boundary:

- `FOOTPRINT_PREVIEW_WIDGET` is a plain `wxPanel` subclass in `include/widgets/footprint_preview_widget.h`; it is not marked for export.
- `FOOTPRINT_PREVIEW_PANEL_BASE` is marked `APIEXPORT`. Its static `Create(wxWindow*, KIWAY&)` factory asks the PCB KIFACE to create `FRAME_FOOTPRINT_PREVIEW` and casts the returned window to the base interface.
- The concrete `FOOTPRINT_PREVIEW_PANEL` lives in `pcbnew/footprint_preview_panel.h/.cpp`. It derives from `PCB_DRAW_PANEL_GAL`, `KIWAY_HOLDER` and `FOOTPRINT_PREVIEW_PANEL_BASE`, and is compiled into the PCBNew KIFACE.

The concrete panel is deliberately isolated from the active board: its constructor creates a separate `BOARD` marked `BOARD_USE::FPHOLDER`; footprint rendering adds preview-owned footprint instances to that dummy board and the panel's own view. `DisplayFootprint(LIB_ID)` loads from the current project's footprint library adapter, then fits and refreshes the preview canvas. The implementation uses the PCB painter and the project's display/grid settings. This is a credible upstream backend for a native footprint preview, but it does not expose a general full-board preview loader.

The exported base is only a narrow, build-specific C++ interface, not a stable plug-in contract. Its virtual methods include `std::map<wxString, wxString>`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID const&`, and return raw `EDA_DRAW_PANEL_GAL*` and `BOARD*` pointers, as well as native `KIGFX::COLOR4D` references. The factory accepts `KIWAY&`. Those types carry KiCad/wxWidgets ABI, allocator, lifetime and version coupling across the module boundary. Even though the class is explicitly annotated for export, KUA must not forward those object layouts or pointers to separately built extensions. Any internal use would first require exact-binary export verification and a same-build adapter owned by KiCad.

### Renderer and build visibility

The audited KiCad top-level CMake configuration sets C++ visibility to `hidden` and hides inline visibility; explicit export annotations are therefore significant. `APIEXPORT` expands to `__declspec(dllexport)` on Windows and default ELF visibility on GCC/Clang. This makes the footprint base an intentional exported surface, but it does not make its C++ signatures version-independent.

The main renderer building blocks are also native C++ implementation types:

| Component | Source observation | KUA reuse decision |
|---|---|---|
| `SYMBOL_PREVIEW_WIDGET` | Unannotated `wxPanel`; Eeschema-specific settings, KIWAY and symbol-library adapter. | Do not link or construct from KUA. Reuse its behavior inside an upstream Eeschema-owned factory. |
| `SCH_PREVIEW_PANEL` / `SCH_VIEW` | Unannotated Eeschema canvas/view classes; the preview panel creates its own GAL, view and painter. | Internal renderer backend only. |
| `FOOTPRINT_PREVIEW_WIDGET` | Unannotated common wrapper; owns a PCB-KIFACE preview panel and status UI. | Do not construct across the KUA module boundary. |
| `FOOTPRINT_PREVIEW_PANEL_BASE` | Explicitly `APIEXPORT` abstract class and KIWAY factory; methods expose C++ standard-library, wxWidgets and KiCad types. | Useful upstream implementation seam, not a KUA C ABI. Exact packaged export still needs platform verification. |
| `FOOTPRINT_PREVIEW_PANEL` | Concrete PCB KIFACE class with an isolated FPHOLDER board and its own GAL view/painter. | Keep construction, ownership and destruction in PCBNew. |
| `EDA_DRAW_PANEL_GAL`, `KIGFX::VIEW`, `SCH_VIEW`, `PCB_VIEW` | Public headers but no export annotation on the audited class declarations. | Do not call as dynamically linked KUA implementation classes. |

The pinned source references below allow the conclusions to be rechecked against the exact editor revision.

## 2. Recommended upstream preview service

KiCad should own the preview registry, native windows, renderer backends and model snapshots. KUA should expose a small C-facing value API that forwards to that service. The service should be available from each owning KIFACE, so Eeschema constructs schematic/symbol preview renderers and PCBNew constructs footprint/board renderers.

### Preview identity and lifetime

A preview is not an editor and must not borrow the editor's GAL view. Create a distinct opaque preview-context handle, associated with its parent KUA window and owning KIFACE. The preview service owns:

- its child wxWindow/panel;
- a private native model snapshot or preview-owned model objects;
- the GAL canvas, renderer/painter, view and render settings;
- resize, refresh and destruction handling.

Destroying the preview, parent window, owning editor/KIFACE or extension invalidates the handle and releases its model, painter, GAL and view on the GUI thread. A preview must not retain an editor canvas, a live `EDA_DRAW_FRAME*`, a `KIWAY*` or extension-owned model pointer beyond a documented callback.

### Typed loads

Use typed, bounded load requests and return success/error plus a copied identity snapshot:

1. **Symbol:** library nickname + item name (or a canonical `LIB_ID` string), optional unit/body-style selection. Load through KiCad's symbol-library service, flatten/copy the symbol and render the copy in an isolated `SCH_VIEW`.
2. **Footprint:** library nickname + item name. Load through KiCad's footprint-library service into an isolated preview-owned board/view, following the existing FPHOLDER pattern.
3. **Schematic:** load an immutable schematic/sheet-tree snapshot or a file into a preview-owned `SCHEMATIC` / `SCH_SCREEN` graph. Preserve the root sheet and hierarchy; never borrow the active editor's mutable screen graph.
4. **PCB:** load a board snapshot or file into a preview-owned `BOARD` and PCB view. Do not reparent the active board or reuse its live item pointers.

The C ABI should carry fixed-width scalars and UTF-8 strings with explicit capacities, not `LIB_SYMBOL*`, `FOOTPRINT*`, `BOARD*`, `SCH_SCREEN*`, `VIEW*`, `GAL*` or `wxWindow*`. A KUA handle identifies the host-owned preview object; all renderer and model pointers stay inside KiCad.

### Independent view operations

Expose preview-scoped operations for fit-to-content, scale, center/pan, viewport query and refresh. Reuse the scalar semantics already established by `ui_view_get_viewport`, `ui_view_set_scale`, `ui_view_set_center` and `ui_view_fit_bounds`, but route them to the preview's own view. Handle resize by resizing the GAL before recomputing fit, as the footprint preview does with a deferred fit after its size event.

Preview theme and render settings should be copied/derived at creation time. Changing the preview camera, visibility or loaded content must not change the active document, selection, editor view, undo stack, modified flag or project state.

## 3. Suggested delivery sequence

1. **Symbol preview first.** Add a KiCad-owned factory that embeds the existing Eeschema symbol-preview rendering behavior in a caller-supplied parent window and returns an opaque preview handle. Expose symbol load by value `LIB_ID`, unit/body style, fit, view query/set and refresh.
2. **Footprint preview second.** Wrap the existing PCB `FRAME_FOOTPRINT_PREVIEW` implementation behind the same preview-context contract. Do not expose `FOOTPRINT_PREVIEW_PANEL_BASE*`, `BOARD*` or `EDA_DRAW_PANEL_GAL*` through KUA.
3. **Schematic and PCB document previews.** Add separate in-memory snapshot/import paths for multi-sheet schematics and complete boards. Keep these out of the first library-symbol preview milestone; they have additional hierarchy, project-library and board-connectivity requirements.
4. **Ownership/lifecycle.** Tie handles to parent window generation and editor/KIFACE lifecycle, invalidate pending loads on destroy, and reject stale/foreign handles.

An initial C API shape could be `ui_preview_create(parent, kind)`, `ui_preview_load_symbol(handle, lib_id, unit, body_style)`, `ui_preview_load_footprint(handle, lib_id)`, typed schematic/board load methods, `ui_preview_get_viewport`, `ui_preview_set_view`, `ui_preview_fit`, `ui_preview_refresh` and `ui_preview_destroy`. These names are illustrative; the ownership and isolation contract matters more than the spelling.

## 4. Acceptance tests

- Render a real library symbol and footprint into plugin-owned parent panels in live Eeschema/PCB Editor.
- Resize the parent repeatedly and verify fit/viewport updates without stale GAL access.
- Load a second item into the same preview and prove old preview-owned model objects are released before replacement.
- Open two independent previews and prove their cameras, theme settings and content are independent.
- While previewing, capture the active document UUID/path/modified flag, selection snapshot, active editor viewport and undo state; verify all remain unchanged.
- Verify malformed/unknown library IDs, failed file loads, invalid preview kinds and undersized result buffers fail without mutating preview or editor state.
- Destroy the preview explicitly, destroy its parent window, close the editor and shut down KIFACE; verify stale handles fail and no callback touches a destroyed panel.
- Run the exact-source live smoke for the renderer backend that owns the preview, plus the Ubuntu/Windows/macOS C ABI and adapter matrix. A header-only or synthetic renderer test is not sufficient.

## Pinned source references

All paths below refer to KiCad source mirror revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

- [Global hidden C++ visibility](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)
- [`APIEXPORT` platform definitions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/import_export.h#L26-L35)
- [Eeschema `SYMBOL_PREVIEW_WIDGET` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.h#L36-L70)
- [Eeschema symbol preview construction, fit and symbol loading](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.cpp#L38-L130) and [symbol copy/load/render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/symbol_preview_widget.cpp#L167-L260)
- [`SCH_PREVIEW_PANEL` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_preview_panel.h#L37-L54) and [standalone SCH_VIEW/GAL/painter construction](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_preview_panel.cpp#L33-L70)
- [`SCH_VIEW` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_view.h#L94-L124)
- [Schematic design-block preview widget](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/sch_design_block_preview_widget.h#L38-L78) and [design-block schematic load/render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/widgets/sch_design_block_preview_widget.cpp#L193-L227)
- [Eeschema preview widget source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L344-L360) and [Eeschema KIFACE object target](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L701-L710)
- [Footprint wrapper and exported base declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/widgets/footprint_preview_widget.h#L41-L164)
- [Footprint wrapper and KIWAY KIFACE factory](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/footprint_preview_widget.cpp#L29-L39) and [factory/dynamic cast](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/footprint_preview_widget.cpp#L146-L160)
- [Common footprint widget source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/CMakeLists.txt#L767-L789)
- [Concrete PCB footprint preview panel](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.h#L49-L80), [dummy-board/own-view rendering and fit](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.cpp#L50-L164), and [library load/refresh path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_preview_panel.cpp#L187-L214)
- [PCB footprint preview source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/CMakeLists.txt#L566-L570)
- [PCB design-block preview widget](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/widgets/pcb_design_block_preview_widget.h#L38-L80) and [board-from-design-block render path](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/widgets/pcb_design_block_preview_widget.cpp#L164-L222)
- [Unannotated native GAL canvas base](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/class_draw_panel_gal.h#L76-L112) and [VIEW operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h#L217-L293)
- [Unannotated PCB view](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/pcb_view.h#L31-L54)


## Candidate-source re-verification (2026-12-25)

The renderer/export boundary above was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/widgets/symbol_preview_widget.h#L36-L70) remains an unannotated `wxPanel` subclass compiled into Eeschema. [`SCH_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_preview_panel.h#L37-L61) remains an unannotated `EDA_DRAW_PANEL_GAL` subclass.
- [`FOOTPRINT_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/footprint_preview_widget.h#L41-L110) remains unannotated. The lower-level [`FOOTPRINT_PREVIEW_PANEL_BASE`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/widgets/footprint_preview_widget.h#L115-L161) remains explicitly `APIEXPORT`, but its methods still expose `wxString`, `std::map`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID`, and raw `EDA_DRAW_PANEL_GAL*` / `BOARD*` values. It remains an internal same-build seam, not a stable C ABI for independently built extensions.
- The concrete [`FOOTPRINT_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/footprint_preview_panel.h#L49-L73) remains owned by PCBNew, and the Eeschema preview implementations remain in KIFACE-specific source lists. Top-level hidden C++ visibility remains enabled ([`CMakeLists.txt`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/CMakeLists.txt#L297-L298)).

No candidate-source change creates a KUA-safe preview-context factory. The required upstream design remains a KiCad-owned per-KIFACE preview factory returning an opaque token and copied values, with renderer/model/GAL/window pointers kept inside the owning editor. This remains a source audit, not a preview API implementation.


## 5. Latest upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are separate evidence sets:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This is a source-only audit of upstream master, not evidence that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary.

### 5.1 Footprint preview has a reusable exported KIFACE factory

The latest source retains a more concrete footprint-preview seam than a generic renderer proposal might suggest. `FOOTPRINT_PREVIEW_PANEL_BASE` is explicitly `APIEXPORT` and exposes a static `Create(wxWindow* parent, KIWAY&)` factory ([public base and methods](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/widgets/footprint_preview_widget.h)). The factory asks the PCB KIFACE to `CreateKiWindow(..., FRAME_FOOTPRINT_PREVIEW, ...)` and dynamically casts the returned wxWindow to the exported base ([cross-KIFACE factory implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/widgets/footprint_preview_widget.cpp)). PCBNew handles that frame ID by creating `FOOTPRINT_PREVIEW_PANEL::New` ([KIFACE window factory](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcbnew.cpp)); the concrete panel is a wx/GAL panel with an independently owned dummy board and view ([panel declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/footprint_preview_panel.h), [render/load/fit implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/footprint_preview_panel.cpp)).

In particular, `DisplayFootprint(const LIB_ID&)` loads the selected nickname/item through the current project's configured footprint-library adapter, renders it into the preview-owned board/view, and fits the viewport; resize handling performs a deferred refit after GAL resize. This is a genuine existing native factory for a **configured-library footprint preview**, not merely an internal panel class with no cross-KIFACE creation path.

However, `FOOTPRINT_PREVIEW_PANEL_BASE` is still a native C++ interface, not a KUA C ABI. Its virtual surface includes `wxString`, `std::map`, `std::shared_ptr<FOOTPRINT>`, `LIB_ID`, and raw `EDA_DRAW_PANEL_GAL*` / `BOARD*` values. A KUA adapter must not pass those types or pointers to extensions. A narrow host-side candidate is to call the exported factory inside the exact-build KUA host, restrict native calls to `DisplayFootprint(LIB_ID)`, `RefreshAll()` and copied scalar/color values, retain the native object only in a host-owned opaque preview record, and expose its child window only through the existing borrowed-wx-window contract. Never expose `GetCanvas()`, `GetBoard()`, `DisplayFootprints(shared_ptr<FOOTPRINT>)` or the base-class pointer through the C ABI.

This is a **candidate native-to-KUA mapping**, not an implemented KUA preview capability. Before adopting it, prove the exact symbols and RTTI/dynamic-cast path against the pinned production KIFACE binaries, test missing-PCB-KIFACE and failed-library-load behavior, and run resize/parent-destroy/editor-close/KIFACE-shutdown smoke in Eeschema and PCB Editor. The panel depends on the active project and configured footprint library table; it is not an arbitrary plugin-provider renderer.

### 5.2 Symbol and schematic preview remain Eeschema-internal

The Eeschema `SYMBOL_PREVIEW_WIDGET` remains an unannotated implementation class compiled into the Eeschema module ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/widgets/symbol_preview_widget.h), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/widgets/symbol_preview_widget.cpp)). It constructs the unannotated `SCH_PREVIEW_PANEL`, owns an internal schematic GAL view/painter, copies a library symbol and fits it to the preview. The `SCH_PREVIEW_PANEL` constructor itself creates an empty `SCH_VIEW(nullptr)` and renderer; it is not a document-load or exported preview-context API ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_preview_panel.h), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_preview_panel.cpp)). The current Eeschema `CreateKiWindow` switch has no matching symbol-preview factory; it does expose `FRAME_SCH_VIEWER`, but that creates a full viewer frame rather than an embeddable preview-context handle with an in-memory content-load contract. Schematic and symbol preview therefore still need a KiCad-owned exported/frame-scoped preview factory with explicit content-copy and lifetime semantics.

### 5.3 Updated delivery order

The source evidence suggests refining the proposed sequence:

1. **Footprint preview first:** validate the existing `FOOTPRINT_PREVIEW_PANEL_BASE::Create` cross-KIFACE seam in the exact KUA host and expose only a KUA handle, `LIB_ID`-based load, refresh and borrowed child window. If the binary/lifetime tests fail, request an explicit KiCad-owned C-compatible/frame service instead.
2. **Symbol preview next:** request a KiCad-owned Eeschema KIFACE factory; do not link the extension to `SYMBOL_PREVIEW_WIDGET` or `SCH_PREVIEW_PANEL`.
3. **Schematic and full-board previews later:** add native snapshot/import paths and independently owned views only after the simple library-preview contexts pass all document/selection/undo isolation and cleanup tests.

No preview C ABI, runtime behavior, source pin or root checklist item changes in this audit.


## 6. Current KiCad master re-verification (2026-12-25)

The previous section 5 audit ended at source mirror commit **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. The current master tip is now [**d51e9b12d9b4faa595033c7013ee7b1300b05f2f**](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f). The accepted production pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**; this is an upstream-source review only.

- The current tip is **69 commits / 191 changed files** beyond the accepted production pin.
- The delta from the prior audited tip **0ddb26684c89ade26b0667bcb0920ddc01bd20d7** to current master is **three commits / 33 changed files**: [**f1071ac5732b8f95982ed0d2360ede483bc5fa6c**](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c), “pcbnew: remove a tuning pattern when its last track is deleted”; [**e3efa3e925e51ac46897204142e0c7146b124539**](https://github.com/KiCad/kicad-source-mirror/commit/e3efa3e925e51ac46897204142e0c7146b124539), “resolve text variables everywhere a field's URL is opened”; and [**d51e9b12d9b4faa595033c7013ee7b1300b05f2f**](https://github.com/KiCad/kicad-source-mirror/commit/d51e9b12d9b4faa595033c7013ee7b1300b05f2f), “pcbnew: remove a microvia stack when its last via is deleted”.
- The first commit changes PCB commit/generator cleanup, global deletion and its QA test. The second changes field URL resolution in dialog/property UI paths. The third changes only `pcbnew/generators/pcb_via_stack.h`, declaring that a microvia-stack generator requires members. **None of these three commits changes a preview widget, preview panel, preview renderer, KIFACE preview factory or preview-specific CMake source list.** No preview-related path appears in the 33-file delta.

### 6.1 Footprint preview factory remains the only exported native preview seam

The current declarations and implementations were checked directly at **d51e9b**. The only commit after `e3efa3e` changes `pcbnew/generators/pcb_via_stack.h`, so these preview declarations, implementations and CMake paths are unchanged:

- [FOOTPRINT_PREVIEW_PANEL_BASE](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/include/widgets/footprint_preview_widget.h) remains explicitly **APIEXPORT** and exposes **Create(wxWindow*, KIWAY&)**, **DisplayFootprint(const LIB_ID&)**, **RefreshAll()**, **GetCanvas()** and **GetBoard()**.
- [FOOTPRINT_PREVIEW_PANEL_BASE::Create](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/common/widgets/footprint_preview_widget.cpp) asks **KIWAY::KiFACE(KIWAY::FACE_PCB)** to create **FRAME_FOOTPRINT_PREVIEW** and then **dynamic_cast**s the returned wxWindow to the exported base.
- The concrete [FOOTPRINT_PREVIEW_PANEL](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/pcbnew/footprint_preview_panel.h) remains owned by PCBNew. Its [constructor and library-load implementation](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/pcbnew/footprint_preview_panel.cpp) use a preview-owned dummy BOARD and separate view; **DisplayFootprint(LIB_ID)** loads through the current project's configured footprint-library adapter and refreshes/fits the private preview.

This confirms a real configured-project footprint-preview seam exists. It does **not** make the C++ base an extension ABI: its virtual surface still exposes wxString, std::map, std::shared_ptr<FOOTPRINT>, LIB_ID, EDA_DRAW_PANEL_GAL*, BOARD* and color references. An acceptable KUA adapter would have to remain inside the exact-build host, keep the base and all native pointers in a host-owned opaque record, and expose only a KUA preview handle, bounded UTF-8 LIB_ID load, copied scalar/color values, refresh and an existing borrowed child-window handle. It must not forward the base pointer or its C++ values to separately built extensions. Exact packaged symbol/RTTI availability and all failure/parent-destruction/editor-close/KIFACE-shutdown cases still require live validation before implementation.

### 6.2 Symbol and schematic preview remain internal to Eeschema

- [SYMBOL_PREVIEW_WIDGET](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/widgets/symbol_preview_widget.h) remains an unannotated wxPanel subclass. Its [implementation](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/widgets/symbol_preview_widget.cpp) creates its own SCH_PREVIEW_PANEL, copies/loads a symbol through the project library adapter and fits it to the independent canvas, but exposes native C++ pointers and is compiled into Eeschema.
- [SCH_PREVIEW_PANEL](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/sch_preview_panel.h) remains an unannotated EDA_DRAW_PANEL_GAL subclass.
- Eeschema's [CreateKiWindow switch](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/eeschema/eeschema.cpp) exposes FRAME_SCH_VIEWER, which constructs a full SYMBOL_VIEWER_FRAME; it does not add a reusable embeddable symbol-preview factory or preview-context handle.

KiCad global C++ visibility remains hidden ([top-level CMake](https://github.com/KiCad/kicad-source-mirror/blob/d51e9b12d9b4faa595033c7013ee7b1300b05f2f/CMakeLists.txt)); explicit APIEXPORT declarations therefore remain material. The footprint preview base is an exported same-build C++ seam, not a version-independent KUA contract. Symbol/schematic previews still need a KiCad-owned Eeschema factory/service.

### 6.3 Updated disposition

The current-master delta does not alter the previous recommendation:

1. Validate the existing exported footprint-preview factory in the exact KUA host first, without forwarding its C++ interface or pointers through the C ABI.
2. Request a KiCad-owned Eeschema preview factory for library symbols.
3. Defer arbitrary schematic and full-board preview contexts until independently owned model snapshots, renderers and teardown paths are available.

No preview C ABI, runtime behavior, source pin or root #3 / consumer #31 acceptance checkbox changes in this re-verification. It does not claim that KUA has built or live-tested KiCad master **d51e9b**.

## 7. Latest KiCad master re-verification — Windows 3D file preview is a separate path (b720909, 2026-12-26)

Section 6 audited the EDA preview factories through KiCad source mirror master **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. Current upstream master is **b720909b6cf1e733af35e37b4d6fc0b513bb8731**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The source compare from d51e9b to b720909 contains **10 commits / 22 changed paths**. Two changed paths contain “preview” or affect 3D preview/rendering; neither adds or changes an Eeschema symbol/schematic preview widget or the PCB footprint preview factory:

### 7.1 Windows 3D model file-preview handler

Commit [e50cb19](https://github.com/KiCad/kicad-source-mirror/commit/e50cb19c08df241172a390c76ebb6fcd1e47866f) changes only the lighting setup in [`KICAD_3D_PREVIEW_HANDLER::InitializeOpenCascadeComponents()`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp#L405-L430): it replaces the default headlight with directional key/fill lights and ambient lighting so off-axis faces are distinguishable.

This class is the Windows shell `IPreviewHandler` for opening a **3D model file** in a host-provided native `HWND`. Its `LoadAndDisplay3DContent()` creates the OpenCascade window/view and asynchronously imports a model file path. The changed code is therefore a platform file-preview integration and its private 3D rendering setup. It is not a factory for an Eeschema library-symbol preview, schematic preview context or PCB editor footprint-preview panel; it exposes no KUA extension callback, opaque preview handle or C ABI.

### 7.2 Board 3D-rendering plug correction

Commit [6215791](https://github.com/KiCad/kicad-source-mirror/commit/6215791ea05a7bbf2da45a9db92dd4daa6943b4f) changes [`RENDER_3D_OPENGL::backfillPostMachine()`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/3d-viewer/3d_rendering/opengl/create_scene.cpp#L461-L470). It skips generating a hole plug when `plugR <= holeOuterR`, avoiding a coincident shell/Z-fighting case for holes without post-machining. This is board 3D scene construction, not a 2D GAL preview widget or a new preview-context API.

### 7.3 EDA preview factories remain at the section 6 boundary

The remaining changed paths in the d51e9b → b720909 delta cover the PCB collision-query API, DRC exclusion-marker restoration, PCB Calculator and toolbar behavior. None changes:

- [`FOOTPRINT_PREVIEW_PANEL_BASE`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/include/widgets/footprint_preview_widget.h#L115-L163) or its [PCB `CreateKiWindow` factory implementation](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/widgets/footprint_preview_widget.cpp#L146-L161). It remains the only explicitly exported EDA footprint-preview C++ seam, and it remains same-build C++ with native types—not a C extension ABI.
- Eeschema [`SYMBOL_PREVIEW_WIDGET`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/widgets/symbol_preview_widget.h), which remains an unannotated wxPanel subclass compiled into Eeschema.
- [`SCH_PREVIEW_PANEL`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/sch_preview_panel.h), which remains an unannotated GAL panel rather than an exported preview factory.

The Windows COM preview handler and board 3D scene renderer must not be used as evidence that KiCad now exports a reusable EDA preview provider. The section 6 disposition is unchanged: KUA may first validate the existing footprint preview base inside the exact-build host behind an opaque handle; symbol/schematic previews still require an Eeschema-owned factory; arbitrary schematic and full-board preview contexts remain deferred.

This is source-only re-verification against KiCad master `b720909`. It changes no KUA preview ABI/runtime, accepted production pin or root #3 / consumer #31 acceptance checkbox, and does not claim that KUA has built or live-tested that upstream revision.


## 8. Current KiCad master re-verification — `1ed62b5` (2026-12-26)

The previous preview audit ended at KiCad source-mirror master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream master is
[`1ed62b5336bb1915348f6e3bf1c2b564a0921b46`](https://github.com/KiCad/kicad-source-mirror/tree/1ed62b5336bb1915348f6e3bf1c2b564a0921b46).
The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison from `b720909` to `1ed62b5`](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46)
contains **18 commits / 37 changed paths**. The Eeschema changes include
group-aware move/rotate/mirror and connectivity cleanup in the native edit
tools, sheet-pin/no-connect matching, PADS/Target 3001 import fixes, and a
CLI-job change that loads project symbol libraries before applying variants.
The latter is an export-job library-loading correction; it is not a preview
factory, preview-context API, or provider registration route.

**None of the 37 changed paths touches the EDA preview path**:
`include/widgets/footprint_preview_widget.h`,
`common/widgets/footprint_preview_widget.cpp`,
`pcbnew/footprint_preview_panel.h/.cpp`,
`eeschema/widgets/symbol_preview_widget.h/.cpp`,
`eeschema/sch_preview_panel.h/.cpp`, the Eeschema/PCB `CreateKiWindow`
factories, or their relevant CMake source lists. The earlier `b720909`
review of the Windows 3D file-preview handler and board 3D scene lighting
therefore remains a separate integration path and is not evidence of a new
embeddable EDA preview service in this later delta.

### 8.1 Disposition unchanged

- The exported `FOOTPRINT_PREVIEW_PANEL_BASE::Create(wxWindow*, KIWAY&)`
  remains a same-build C++ seam whose virtual methods expose wxWidgets,
  STL and KiCad-native types. It may be called only inside the exact-build
  KUA host and retained behind a host-owned opaque preview record; those
  C++ objects and pointers must not cross the C ABI.
- Symbol/schematic preview still requires an Eeschema-owned factory or
  service with copied-content, independent-view, GUI-thread and teardown
  contracts. The unannotated internal widgets are not extension APIs.
- Exact-build symbol/RTTI availability, failed library loads, borrowed-child
  lifetime, resize, parent destruction, editor close and KIFACE shutdown
  still require live validation before adopting even the footprint path.

This is source-only re-verification against KiCad master `1ed62b5`. It adds
no KUA preview operation or runtime behavior, changes no accepted source pin,
and changes no root #3 / consumer #31 acceptance status.

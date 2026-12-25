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

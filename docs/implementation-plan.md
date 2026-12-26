# Native extension implementation plan

This document records the architecture, use-case requirements and original implementation plan for the native extension prototype. It is a roadmap and design record, not the live implementation checklist: several early delivery steps below have since landed, and the original sequence is retained for context rather than as a claim about current work order. For current capability status and per-operation evidence, use the [API capability catalogue](api-capability-catalog.md) and [native validation history](native-validation-history.md); for current cross-cutting acceptance gaps, use the [native integration gates](native-integration-gates.md). The project-specific scenarios remain intended acceptance requirements, not a statement that every scenario is implemented.

## Design rule

The target is a capability-oriented binding layer over existing KiCad and wxWidgets behavior. The current prototype exposes native calls through a versioned, in-process C ABI (`KUA_HostApi`) consumed by native extension modules loaded into KiCad. All extension callback entry points use a common no-throw guard so exceptions cannot unwind through KiCad/wxWidgets; initialization errors reject the extension and PropertyGrid pre-change errors veto the edit. The public C header carries Doxygen comments on every host function and extension lifecycle callback, plus all public ABI structs/fields, callback typedefs, enum types and enum values. Each public host operation has Doxygen parameter and return documentation. The Python unit suite's API documentation inventory checks those contracts across all 188 capability operations and verifies that the API reference function index covers each operation exactly once; this documentation inventory is not a CTest target. Separate native CTests cover successful callbacks, standard/non-standard exceptions, null function pointers and the zero fallback; a structure test checks that each production callback site is guarded. The exact-source KiCad job also compiles every guarded production translation unit and exercises lifecycle/menu/window/PropertyGrid callbacks through the live editor smoke where the fixture binds them. The per-build KUA host adapter maps those calls to KiCad native methods/events, validates opaque handles and dispatches GUI operations on the editor thread. Extension-side C++ uses the KUA C++ SDK for KUA operations and wxWidgets directly for UI; it does not include KiCad internal headers. The developer contract is documented in [`docs/api/README.md`](api/README.md), with a function-by-function reference in [`docs/api/reference.md`](api/reference.md). PropertyGrid value and structure operations use shared typed/attribute/category/insertion helpers in `src/property_grid_api.cpp`; native event binding and dispatch are isolated in `src/property_grid_event_api.cpp`. UI handles, menu bindings, PropertyGrid bindings and window-observer tokens share one collision-safe nonzero token allocator in `kiface_proxy.cpp`, which checks every live registry before reuse. A structure regression test requires all five token-producing call sites to use that allocator and prevents direct counter increments elsewhere. The allocator returns only a nonzero token absent from all live registries, so handles and callback tokens cannot alias each other while active, including after unsigned counter wrap.

The extension runtime in `src/extension_runtime.cpp` owns original-KIFACE acquisition, extension discovery, ABI validation, startup, reset/window notifications and reverse-order shutdown. The UI proxy retains editor-frame registration, UI-handle ownership, overlay teardown and the host API table implementation. A structural CTest guards this boundary and keeps the new runtime translation unit below 400 lines. The guard also checks that original-KIFACE acquisition, extension discovery, ABI validation and lifecycle callback definitions stay out of the UI proxy, and the exact-source build includes the runtime TU. The pinned-source build compiles this translation unit alongside the production proxy, while the live-editor smoke exercises extension startup, editor-window notification, reset and shutdown. OS-specific dynamic-library operations are isolated behind a move-only `NativeModule` owner in `src/module_loader.cpp`. Candidate modules rejected for a missing entry point, incompatible descriptor or failed initialization are unloaded immediately. Successfully initialized extensions and the preserved KiCad KIFACE are retained until process teardown, since native code and RTTI references may outlive the extension shutdown callback. The loader is tested as a production translation unit using a separately built native test module on each supported host OS. The cross-platform fast test matrix loads a dedicated native test module to verify path resolution, exported-symbol lookup, move-only ownership transfer, explicit release and cleanup; the pinned KiCad job also compiles this loader into both production proxies. The loader test module also writes a destructor marker, proving that rejected candidates and explicit resets actually execute the OS unload path.

The C ABI is not an IPC/RPC transport. The repository does not yet implement an external server/client, socket or message transport, or typed wire conversion for out-of-process Python/Rust clients. That transport is a separate future layer and must not be described as already implemented. Plugins retain their own UI composition, workflows, data models, metadata, persistence and business logic.

```text
KiCad process
  -> KIWAY loads _eeschema / _pcbnew
    -> KIFACE proxy loads the preserved original module
    -> proxy forwards the complete KIFACE interface
    -> native host discovers extensions and attaches to editor windows
       -> per-build KiCad adapter (C++ / wxWidgets / GAL / tools)
       -> KUA_HostApi (in-process C ABI)
       -> native extension modules: Blocks | JLCPCB | Clippy

Future boundary (not implemented)
  external Python/Rust clients
    -> IPC/RPC transport + typed wire conversion
    -> in-process KUA native bridge
```

Keep KiCad C++ integration inside the per-build KUA host adapter. Extension modules use the C ABI by default for KiCad functionality, especially high-churn/internal APIs. Direct KiCad dependencies are exceptional and require a documented, exported, low-churn public API plus deliberate exact-build coupling. C++ extensions may use wxWidgets directly for plugin-owned UI through the documented borrowed-parent path, provided they match the wxWidgets binary configuration loaded by KiCad; KUA must not wrap wxWidgets. Expose curated capability-oriented KUA operations and opaque handles through the C ABI; design any future external transport as a separate boundary.

## Native KiCad behavior required by the three projects

| Native behavior | Binding required in KUA | Blocks caller | JLCPCB caller | Clippy caller |
|---|---|---|---|---|
| Editor lifecycle | Start/end/reset, frame-created/closed, active document and project change | Required | Required | Required |
| Document identity | Editor kind, project/document ID, schematic sheet path or board UUID | Hierarchical block instance identity | Resolve symbol instances across sheets | Diagnostic scope and stable targets |
| Selection | Observe/query/select by KiCad UUID plus sheet path | Select block instances and interface pins | Select linked components | Select finding targets and related items |
| Navigation | Focus editor, sheet/board, zoom-to-object, cross-probe | Open implementation/sheet | Find catalogue-linked component | Navigate finding and related geometry |
| GAL overlays | Transient view-owned graphics, z-order, visibility, update/remove | Block boundaries, pin/interface previews | Optional component/catalogue hints | Primary diagnostic rendering |
| Input/tool routing | Passive observation, hover, selective event consumption, keyboard focus | Placement affordances | Optional inline add/replace affordances | Hover explanations and clickable fix markers |
| Native placement | Create object, start interactive move, snap, commit/cancel | Place facade and PCB layout | Add part at cursor | Proposed move/geometry fixes |
| Transactions | Undoable schematic/board commits and rollback | Instance changes and placement | Add/update catalogue fields | Apply fixes as one transaction |
| Docking | wxAuiManager GetManager/AddPane/DetachPane/Update/perspective | Plugin-owned panes | Plugin-owned panes | Plugin-owned panes |
| Native menus | wxMenuBar/wxMenu insertion and command events | Plugin menu entries | Plugin menu entries | Plugin menu entries |
| Properties | wxPropertyGrid rows and wxNotebook pages in existing dialogs | Plugin-owned rows/pages | Plugin-owned rows/pages | Plugin-owned rows/pages |
| Windows | wxWindow/wxDialog/wxFrame create and parent | Plugin-owned windows | Plugin-owned windows | Plugin-owned windows |
| Preview | Reusable symbol/footprint/3D preview surfaces | Facade and implementation preview | Symbol, footprint, STEP/3D | Geometry and fix preview |
| Project settings | Project-local configuration and metadata persistence | Block catalogs and profiles | Supplier configuration | Rule profile and component intent |
| Background work | Thread-safe dispatch to Python/Rust; GUI calls return to main thread | Library sync/build | Pricing/stock/catalogue queries | Lint/ERC/DRC and fix planning |

## Capability groupings in the original implementation plan

The in-process native extension ABI exposes these groups using versioned structs, fixed-width scalars, UTF-8 strings, opaque handles and function pointers. Never pass KiCad or wxWidgets C++ objects by value across the boundary. Any future out-of-process IPC/RPC API needs its own wire-safe schema and conversion layer; native pointers and ABI structs must not cross that transport.

### 1. Host and editor context
- Host provenance metadata: KiCad version/source revision when available, platform, architecture, KUA ABI and wxWidgets build identity. KiCad build details are diagnostic provenance, not a C++ ABI compatibility requirement for extension modules; only the wxWidgets/compiler-runtime identity gates the optional direct wxWidgets interop path.
- Editor context: schematic or PCB, frame handle, document handle, active sheet path / board ID, project path.
- Lifecycle events: editor attached/detached, document changed, selection changed, reset, shutdown.
- GUI dispatch: post callback to the wx main thread; no extension may call wxWidgets or GAL from its worker thread.

### 2. Object model and selection
- Enumerate/query supported objects with typed handles and stable KiCad UUIDs.
- Schematic identity is (document, sheet-instance path, item UUID), not UUID alone.
- PCB identity is (board/document, item UUID); footprint reference and pad number are additional semantic selectors, not primary identity.
- Selection snapshots include object kind, reference/value, position, orientation, bounding box and parent/related handles where available.
- Subscribe to selection changes and request select/focus/zoom operations.

### 3. Transient overlay service
- Create/update/remove overlay groups that belong to the editor view, never the schematic/board document.
- Primitives: point, line, polyline, rectangle, rounded rectangle, circle, arc, polygon, text and object outline.
- Coordinate spaces: schematic/board millimetres and view/screen coordinates; conversions must be performed by the active KiCad view.
- Attributes: severity/style, z-order, visibility, document scope, expiry and owning extension ID.
- Modes: display-only/pass-through; passive with independent hover testing; interactive hit targets.
- Overlay update is batched and invalidated on zoom/pan/selection/document change.
- The extension host owns VIEW_OVERLAY lifetimes and calls VIEW::Remove before releasing them. MakeOverlay already adds the overlay to the view; do not add it twice.
- Eeschema and PCB need separate layer/display-only verification.

### 3a. Implemented GAL overlay slice
- The C ABI exposes overlay operations through the fixed Graphics capability table; ABI v1 selects its complete layout and callers check the table/function pointers before use.
- Geometry uses KiCad world coordinates (internal units), not pixels. Unit conversion helpers are a future capability.
- All overlay operations are GUI-thread-only; extensions marshal calls through `post_to_gui`.
- The host owns `VIEW_OVERLAY` shared pointers, calls `VIEW::Remove` before releasing them, and refreshes the canvas after mutations.
- The host removes per-frame overlays on the primary frame close event and remaining overlays before KIFACE shutdown. These native rendering and close-ordering guarantees are exercised by the pinned real KiCad live-editor smoke; the cross-platform unit test is limited to KIFACE forwarding.

### 4. Interaction and tool service
- Register native tool actions and event observers per editor.
- Passive observers must not consume pointer or keyboard events.
- Hover mode performs hit testing against KUA geometry, shows a native tooltip, and lets the normal KiCad event continue.
- Interactive mode consumes only events whose hit target belongs to the active extension; it can request keyboard focus and route Enter/Escape.
- Expose cursor position, current grid/snap state, selection and current tool state.
- Never use global OS hooks or synthesize mouse/keyboard events.

### 5. Native placement and transaction service
- Schematic: create symbol in a SCH_COMMIT, set selection/reference point, hand the commit to SCH_ACTIONS::move using TOOL_MANAGER::PostAPIAction. Existing move tool owns cursor, grid/magnetic snapping, confirm, Escape and undo.
- PCB: use the editor's native interactive-move path (the IPC Board.interactive_move operation is a reference implementation); wrap model edits in BOARD_COMMIT.
- Expose begin/preview/commit/cancel, with one undo item and explicit failure results.
- Fix proposals must include document fingerprint, object UUIDs, precondition hashes and expected post-edit validation. Re-resolve UUIDs immediately before applying.

### 6. Native wxWidgets bindings: windows, menus, notebooks and AUI
- Bind wxWindow/wxDialog/wxFrame create, parent/owner, child traversal, visibility, focus, geometry, events and wxSizer composition.
- Bind wxMenuBar/wxMenu Append/Insert/Remove/Enable/Check and native event callbacks.
- Bind wxAuiManager::GetManager/AddPane/InsertPane/DetachPane/Update and perspective methods; each plugin creates/configures its own panes.
- Bind wxNotebook AddPage/InsertPage/RemovePage/DeletePage and child class inspection.
- The modal Symbol Properties and Footprint Properties dialogs already contain wxNotebook controls; plugins can append their own pages.
- Bind EDA_DRAW_FRAME::GetPropertiesPanel, PROPERTIES_PANEL::GetPropertyGrid and wxPropertyGrid methods for the persistent side panel.
- KUA does not create a shared workspace, page registry, menu manager, property-provider registry or common inspector. Plugins own their UI controls and state.

### 7. Native property/object bindings
- Expose existing KiCad symbol/footprint field accessors, wxPropertyGrid operations and native notebook methods.
- Expose native SCH_COMMIT/BOARD_COMMIT operations and object updates.
- Preserve unrelated user fields and library identity through existing native update APIs.
- Blocks/JLCPCB/Clippy define their own metadata schemas, interpretation, storage and conflict policy.

## Project-specific acceptance scenarios

These are downstream-consumer acceptance tests: KUA supplies the native calls, while each project implements its own pages, workflows and business logic in its own repository. They are not KUA feature implementations.

### kicad-blocks
1. Open the plugin-owned Functional Block Library window/page using native wxWindow/AUI/notebook bindings.
2. Search/select a block and show facade plus implementation preview.
3. Place a facade using the native Eeschema move tool; verify cursor-following, grid/magnetic snap, confirm, Escape rollback and one-step undo.
4. Change instance profile/variant/typed parameters through a contextual provider; verify a single undoable update.
5. Open the implementation sheet and navigate/select the corresponding instance.
6. Apply a PCB layout through the PCB editor's native move/transaction path.
7. Verify plugin-owned UI remains correct across selection changes, project switches and multiple open editor frames.

### kicad-jlcpcb-interface
1. Show the plugin-owned project catalogue/stock/cost UI.
2. Select a schematic symbol and display the plugin-owned supplier/MPN/LCSC page, using native selection and properties bindings.
3. Update catalogue fields without changing library identity, graphics, pin map or unrelated fields.
4. Add a component and hand it to native cursor-attached placement; verify snapping, Escape and undo.
5. Preview symbol, footprint and STEP/3D data in plugin-owned notebook tabs; preview must not mutate the design.
6. Select a catalogue row and navigate to the exact symbol instance including sheet path.

### kicad-clippy
1. Render transient diagnostics for point, line, box, polygon, arc and object UUID targets; confirm no design file change.
2. Pan/zoom and confirm overlay geometry remains registered to document coordinates.
3. Passive overlay: click/select underlying KiCad objects normally.
4. Hover overlay: show explanation without consuming normal selection.
5. Interactive marker: click opens the plugin-owned finding/fix window/page; keyboard focus and Escape work.
6. Navigate to primary and related objects across hierarchical sheets and PCB.
7. Edit component intent in the plugin-owned property page and persist metadata.
8. Preview a fix, apply through SCH_COMMIT/BOARD_COMMIT, undo it, and rerun lint/ERC/DRC to verify.
9. Close/reopen the project and verify overlays are reconstructed from diagnostics, not serialized into the schematic or board.

## Loader and install verification

### Current automated harness
- The production `KIFACE_PROXY` forwarding adapter compiled against a narrow test-only projection of the KiCad KIFACE interface; the test projection defines signatures only and does not implement a KUA HostApi.
- Every KIFACE virtual slot is invoked against a recording original module, including argument/result forwarding, failed original startup propagation and lifecycle notification hooks.
- The public extension C ABI header is compiled as C and its append-only field layout is checked by compile-time assertions.
- Python installer transaction tests cover backup preservation, hash verification, idempotency, refusal on unexpected modifications and deferred install after host exit.

This unit layer verifies the forwarding adapter and installation logic. It does not build a fake editor or pretend to validate native API calls; the complete proxy and all API modules are compiled and exercised by the real KiCad job.

### Production-header compile and live-editor probe

- The `real-kicad-linux` CI job configures the pinned KiCad source revision in a Debian 13 (Trixie) environment using the upstream build dependency set. It does not build all of KiCad.
- `tools/build_real_kicad_proxy.py` selects the `eeschema/eeschema.cpp` and `pcbnew/pcbnew.cpp` entries from the exact build's `compile_commands.json`, reuses their C++20 compiler flags, generated-header paths, wxWidgets settings and target include/definition sets, and compiles all production proxy translation units as two Linux KIFACE modules.
- The builder first requires KiCad's `gal` target and links the resulting `common/gal/libkigal.so` into each proxy, with a build-tree-relative `$ORIGIN/../common/gal` RUNPATH. This is required because the KiCad launcher itself links `kicommon` and wxWidgets but not `gal`, and it loads the proxy with eager resolution before the proxy can open the preserved original KIFACE. The previous proxy had unresolved `KIGFX::VIEW` / `VIEW_OVERLAY` references and no `DT_NEEDED` on `libkigal`, so its entry point could not run.
- The builder verifies `KIFACE_1` export and the `libkigal` `DT_NEEDED`/RUNPATH entries with `nm` and `readelf`.
- The module's `host_build_tag` is set to the KiCad source commit used for compilation. This is provenance metadata, not an independently verified runtime compatibility gate.
- `tests/native/test_real_smoke_extension.cpp` is a probe extension for a live editor. It records initialization, requires non-null editor frame/canvas/view handles, creates a GAL overlay, sets style, and submits line, circle and rectangle geometry.
- `tools/smoke_real_kicad.py` can run that probe against matching Linux Eeschema and PCB Editor binaries under X11/Xvfb. It installs both proxies reversibly, verifies the callbacks for each editor, terminates the test processes, and restores the original KIFACE modules.
- An initial run timed out before Eeschema's extension initialization callback; the reversible runner restored both original KIFACE modules. A subsequent pinned run [48652965868](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48652965868) passed the complete Eeschema and PCB Editor smoke.
- The runner records proxy entry, preserved-original loading, extension search path, wxWidgets trace output and `strace` file-open diagnostics; the successful run retains the production proxies and diagnostic bundle as a seven-day artifact [real-kicad-linux-proxies-and-diagnostics](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48652965868/artifacts/16457978633).
- Both editors emitted `initialize`, `window`, `overlay-ready` and `native-ui-ready`. The final event validates document/view/selection, native windows and controls, notebook/sizer operations, AUI panes, menus and Properties-grid operations including changing-event callbacks. Each editor exited normally through KiCad `OnExit`/`OnKifaceEnd`, and the runner restored both original KIFACE modules. Pixel-level rendering and mouse-event pass-through remain unverified.


### Required platform test matrix

| Test | Windows | macOS | Linux |
|---|---|---|---|
| Build proxy with official KiCad headers/toolchain | Manual/integration runner | Required (arm64 + x86_64 if shipped) | CI (pinned source/header compile) |
| KIFACE adapter forwarding unit test | CI | CI | CI |
| Public extension C ABI compile/layout test | CI | CI | CI |
| Install/restore hash-verified fake modules | CI | CI | CI |
| Real KiCad Eeschema launch and close | Manual/integration runner | Manual/integration runner | CI passed (run 48652965868) |
| Real KiCad PCB Editor launch and close | Manual/integration runner | Manual/integration runner | CI passed (run 48652965868) |
| GAL create/style/primitive API calls | GUI test | GUI test | CI passed (run 48652965868) |
| Pixel-level GAL rendering and mouse pass-through | GUI test | GUI test | GUI test |
| Native placement/snap/undo/cancel | GUI test | GUI test | GUI test |
| AUI workspace + provider switching | GUI test | GUI test | GUI test |
| Package permissions and recovery | Program Files + user install | /Applications bundle | deb/rpm + AppImage/Flatpak |
| Signature/loader policy | Verify actual vendor build | Gatekeeper, quarantine, ad-hoc signature | ELF/RPATH/package policy |

### Remaining production safeguards

- Build the production proxy against the exact headers, compiler, architecture and KIFACE binaries used by each supported KiCad installation.
- Add an independently verified runtime build/ABI compatibility gate; host_build_tag alone is provenance metadata.
- Privilege elevation is not implemented. Require explicit, platform-native authorization before modifying protected installation directories.
- macOS bundle signing/quarantine behavior and Windows vendor KIFACE signature-verification behavior still need validation against official builds.
- Linux package-managed, AppImage and Flatpak installation behavior needs explicit detection and recovery policy. Immutable package images are not supported by the current in-place installer.
- Keep the original KIFACE beside the proxy, verify hashes, and retain backups until a verified recovery path exists.

## Current gaps in the prototype

1. **Production platform coverage:** The full production proxy and live-editor smoke are validated on the pinned Linux build. Windows and macOS still need production-header builds, installed-module loading tests, and vendor signing-policy validation.
2. **Runtime compatibility:** The proxy reports the KiCad source commit used to build it, but does not independently compare that provenance to the running editor. Unknown or mismatched builds are not yet rejected by a verified compatibility gate.
3. **Extension runtime policy:** The runtime discovers native extensions from a shared directory, but does not yet provide dependency ordering, capability negotiation, per-extension enable/disable state, or an isolation boundary.
4. **Native editing workflows:** Document/view/selection and several native UI bindings are implemented. Native tool/action dispatch, schematic interactive move handoff, transactional model edits, and broader object-model access remain incomplete.
5. **Transport boundary:** The public ABI is in-process only. No external IPC/RPC service, socket transport, or typed cross-process conversion layer is implemented.
6. **Rendering/input proof:** The live-editor smoke verifies API calls and graceful shutdown. Pixel-level overlay rendering and full input pass-through need separate validation.
7. **Desktop coverage:** Sway is the only Wayland compositor with a live end-to-end integration test in this repository. Hyprland and wdotool paths have mocked IPC/CLI coverage only. Windows/macOS production runtime behavior remains a separate validation gate.
8. **Packaging:** The Python bootstrap and detached worker exist, but there is no privileged installer UX or package-manager integration. The repository does not include a downstream IPC add-on.

## Original delivery order (planning snapshot)

**P0 — compatibility and recovery**
1. Add a verified KiCad source/build fingerprint and runtime compatibility gate.
2. Validate real install, restore, rollback and recovery behavior on supported Windows and macOS KiCad builds.
3. Define safe behavior for protected directories, signed bundles, and immutable Linux packages.

**P1 — native editing**
4. Establish a supported KiCad-owned route for tool/action dispatch and undoable commit handoff.
5. Implement and live-test native schematic move, snapping, confirm, cancel and undo.
6. Continue document-scoped object queries and native selection semantics without exposing KiCad pointers.

**P2 — broader runtime**
7. Add extension dependency ordering, capability negotiation and per-extension lifecycle controls only when concrete plugin requirements justify them.
8. Expand the supported KiCad release/compiler/platform matrix.
9. Keep any future external transport separately versioned and pointer-free.

**P3 — production UX**
10. Add platform-native privilege authorization, installation diagnostics and recovery UX.
11. Complete per-compositor and per-platform runtime validation.

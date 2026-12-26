# Native document operations, project state and analysis dispatch boundary

**Status:** pinned-source audit and upstream integration proposal. This document does not add a KUA C ABI or change the native C++ implementation.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400) for the original common KIAPI handler inventory. The current production live-editor workflow now pins accepted source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); the newer KIFACE request seam is re-audited below against that pin.  
**Scope:** issue #3 document/object, project settings, library and transaction/analysis operations; issue #31 Symbol Editor load/save and document operations.

## Executive summary

KiCad already implements much of the behavior these roadmap bullets ask KUA to expose. The native KIAPI has typed editor handlers for document create/update/delete, begin/end commit, schematic netlist retrieval, ERC/DRC tasks, and Symbol Editor open/save/revert operations. These handlers already perform document validation, busy checks, native transaction ownership, library permission checks, async task scheduling and command-specific error reporting.

The accepted KiCad production source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23) includes `KIFACE::HandleApiRequest` and `KIWAY::ProcessApiRequest`, and the merged KUA production adapter forwards the virtual to the original editor KIFACE. This is a real synchronous in-process KIFACE-to-KIFACE hook, but it is **not** a generic route to the socket server's registered handler set. Eeschema and PCB Editor still forward only a small private cross-face request subset, select their primary editor frame or one headless document handler, do not marshal to the GUI thread, and do not route to the live Symbol Editor. The paired production run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) accepts the pinned build/load/live-smoke/lifecycle path; it did not invoke this internal request route. The source-level call-path audit is in [`docs/native-kiface-api-request-boundary.md`](native-kiface-api-request-boundary.md).

The missing boundary is not another implementation of `SCH_COMMIT`, `BOARD_COMMIT`, ERC, DRC or symbol/footprint IO inside KUA. The concrete editor handlers and per-editor library adapters remain compiled into the Eeschema/PCB KIFACE modules. The forwarded virtual provides a limited internal request seam, not a public extension service that selects an arbitrary live frame and dispatches to its registered KIAPI handlers. A KiCad-owned in-process frame/document dispatch service remains the upstream dependency.
**Recommended next integration:** add a KiCad-owned, in-process, frame/document-scoped dispatch service which routes value-only, typed requests into the already-registered native editor KIAPI handlers on the owning GUI thread and returns value-only responses. KUA can then wrap a small, versioned subset in its C ABI. Do not expose a generic raw protobuf tunnel, make a local API socket the implicit extension boundary, or pass raw native C++ objects across the ABI.

## 1. What is already public, and what is not

### 1.1 Exported common foundations

The pinned source contains several useful common interfaces:

- [`SETTINGS_MANAGER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/settings/settings_manager.h#L47-L60) is exported from kicommon. It can load/unload projects, enumerate open projects and retrieve the loaded common settings. It is the project manager, not a safe C ABI for exposing arbitrary settings object graphs.
- [`PROJECT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project.h#L62-L85) is exported. Its header explicitly says the neutral program top is not linked to subsidiary DSOs and therefore functions on that interface must be virtual. `GetProjectFile()` and `GetLocalSettings()` are virtual project-owned accessors.
- [`PROJECT_FILE`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/project_file.h#L94-L125) is exported and owns persistent project settings. Its public data includes schematic ERC/schematic settings, optional board design settings, net settings and component-class settings. Those values do not all have the same lifetime: schematic settings are managed by SCHEMATIC, and board settings may be null until PCB Editor loads a board.
- [`NET_SETTINGS`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/net_settings.h#L52-L120) is exported and exposes netclass/assignment state through C++ containers and shared pointers. Exporting the class does not make those C++ containers a stable extension ABI.
- [`LIBRARY_MANAGER` and `LIBRARY_MANAGER_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h#L105-L157) are exported common classes. The base adapter exposes library-table metadata such as global/project tables, rows, nicknames and descriptions. [`LIBRARY_TABLE` and `LIBRARY_TABLE_ROW`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_table.h#L85-L100) are also exported value/configuration models.
- [`API_HANDLER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler.h#L58-L82), [`KICAD_API_SERVER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_server.h#L55-L83) and [`KICAD_API_CLIENT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_client.h#L34-L56) are exported common API infrastructure.

These are useful native foundations. They do not expose a blanket safe C interface to project settings, libraries, handlers, document transactions or analysis task objects.

### 1.2 Editor implementations remain KIFACE-private

The following concrete types are not declared with the common shared-library export annotation:

- `API_HANDLER_EDITOR` in `include/api/api_handler_editor.h`;
- `API_HANDLER_SCH` in `eeschema/api/api_handler_sch.h`;
- `API_HANDLER_PCB` in `pcbnew/api/api_handler_pcb.h`;
- `API_HANDLER_SYMBOL` in `eeschema/api/api_handler_symbol.h`;
- `SCH_COMMIT` and `BOARD_COMMIT`;
- `SYMBOL_LIBRARY_ADAPTER` and `FOOTPRINT_LIBRARY_ADAPTER`.

Their implementation sources are part of the Eeschema or PCB Editor KIFACE source lists, rather than a common exported library: [Eeschema CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L545-L565) and [PCB Editor CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/CMakeLists.txt#L502-L522). A matching header declaration is not evidence that an extension can dynamically link an out-of-line editor implementation symbol.

### 1.3 Why the exported API server is not itself a generic in-process bridge

`KICAD_API_SERVER` publicly exposes `RegisterHandler(API_HANDLER*)` and `DeregisterHandler(API_HANDLER*)`. It documents that handlers are non-owned and must be deregistered before destruction. Internally, the server stores a private set of handler pointers and dispatches incoming socket requests to them. The server constructor auto-starts only when the user's `api.enable_server` preference is enabled.

`API_HANDLER::Handle(ApiRequest&)` is public on the exported base class, but an extension does not receive the private `API_HANDLER_SCH`, `API_HANDLER_PCB` or `API_HANDLER_SYMBOL` object associated with the target editor frame. `KICAD_API_CLIENT` can send a request through the local IPC socket, but that is still IPC and depends on the API server being enabled and running. It is not a deterministic in-process C ABI service.

The later `KIFACE::HandleApiRequest` hook described in [the source addendum](native-kiface-api-request-boundary.md) is a limited cross-face route, but it does not dispatch through this registry and does not select an arbitrary frame or Symbol Editor. A general extension boundary still needs to be added by KiCad: provide an in-process dispatch service which targets the registered handler for a specified live frame/document, marshals work to the owning GUI thread, and returns a copied value response. It must not expose the handler pointer or native object to the extension.

### 1.4 `KIFACE::HandleApiRequest` is not a general KIAPI dispatch bridge

The accepted KiCad source pin `984d9ebb915cfca766b15527c391174a8afaab23` includes a virtual `KIFACE::HandleApiRequest(const std::string&, std::string&)`. KUA's merged production adapter forwards that virtual to the original editor KIFACE ([`src/kiface_adapter.cpp`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_adapter.cpp#L143-L145)). The method is a synchronous cross-KIFACE seam; it does **not** dispatch to the generic `KICAD_API_SERVER::m_handlers` registry, and it does not provide the frame-scoped KIAPI service described above.

The source call path at the accepted pin is:

1. `KIFACE::HandleApiRequest` has a default implementation returning `false` ([`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h)).
2. `KIWAY::ProcessApiRequest(FACE_T, request, response)` resolves the target KIFACE with `KiFACE(aFace)` and directly invokes that virtual ([`common/kiway.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/kiway.cpp)). This call is synchronous; it does not queue or marshal to the GUI thread.
3. Eeschema's KIFACE implementation targets the live primary `FRAME_SCH` player, or falls back to one headless schematic `m_openHandler` if no primary frame exists ([`eeschema/eeschema.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp)). It does not route to `FRAME_SCH_SYMBOL_EDITOR` or the separate `m_openSymbolHandler`.
4. PCBNew similarly targets the primary `FRAME_PCB_EDITOR` or one headless board handler ([`pcbnew/pcbnew.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/pcbnew.cpp)).
5. The primary frame forwards to its frame-owned `m_apiHandler->HandleInternalApiRequest` ([Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp), [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/pcb_edit_frame.cpp)).
6. Those frame-owned internal handlers unpack only the following request types:
   - [Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp): `kiapi.internal.GenerateNetlistRequest`.
   - [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp): `kiapi.internal.GenerateNetlistRequest` and `kiapi.internal.RelinkFootprintsRequest`.

   The request definitions are in [`api/proto/internal/annotation.proto`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/annotation.proto). The file labels these as private cross-editor messages that do not follow API stability guarantees.

7. This is separate from the generic socket-server path. Its request callback queues a wx command event to the main thread ([`common/api/api_server.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp)); the main-thread parser then dispatches through the server's registered `m_handlers` in the same source file. `KIWAY::ProcessApiRequest` does not call that registry.

**Design consequence:** forwarding the KIFACE virtual through the KUA production adapter proves the slot is preserved across the proxy. The accepted paired runtime run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) confirms the matching production modules build/load and the two editors pass the general smoke/lifecycle checks, but that run does not send a `ProcessApiRequest` payload. It therefore does not prove that the private route is functionally exercised, generic KIAPI handler dispatch is reachable, the call is GUI-thread-safe, or a Symbol Editor handler is selected. Do not expose a public raw `ui_kicad_api_request(bytes)` tunnel on this basis.

For a KUA wrapper, KiCad still needs a distinct in-process service that targets an explicit live frame/player (including the Symbol Editor where supported), routes only to an allow-listed native handler on the owning GUI thread, preserves handler response/status semantics, and defines reentrancy, lifetime and shutdown behavior. If a call is made from another thread, the service must marshal it to the GUI thread with a bounded lifetime rather than relying on the caller to guess the requirement. KUA should expose only narrow typed C DTO operations above that service.

## 2. Existing native operations to reuse

### 2.1 Document mutation already uses native transactions

The common `API_HANDLER_EDITOR` registers `BeginCommit`, `EndCommit`, `CreateItems`, `UpdateItems` and `DeleteItems`. Its implementation validates the document header and busy state, creates a concrete editor commit, stores it in a per-client map, returns an opaque commit KIID, and stages item mutations inside that owned commit. On `CMA_COMMIT` it checks the ID, pushes the native commit and removes the active-client entry; on `CMA_DROP` it reverts the commit and removes the entry.

See [`API_HANDLER_EDITOR`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler_editor.h#L43-L114), [begin/end implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L37-L190) and [the KIAPI command definitions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L135-L190).

The concrete commit classes remain editor-private:

- [`SCH_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_commit.h#L53-L75) stages schematic items and owns schematic-specific connectivity/undo behavior. Its header warns that staged edits invalidate the connectivity facade until the commit ends in Push/Revert or the caller explicitly recalculates.
- [`BOARD_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/board_commit.h#L44-L72) stages board items and owns PCB-specific undo/commit behavior.

KUA should reuse this transaction engine through the editor handler. It should not construct either commit class itself, retain a `COMMIT*`, or let callers sequence native Stage/Push/Revert calls. The service should issue a KUA-owned transaction token bound to the extension owner, frame handle, document identity and document generation. It should automatically drop an outstanding transaction on extension unload, editor close or document switch.

The existing KIAPI client-name key is not a sufficient KUA lifetime owner by itself: multiple plugins must not accidentally share one transaction identity. A KiCad-owned bridge should scope the underlying API client identity/token to the KUA extension owner and frame.

### 2.2 Document/object reads and schematic hierarchy are already typed, but not yet wrapped by KUA

The same editor KIAPI surface already contains value-based read requests, so the document/object roadmap is not starting from zero:

- **Eeschema `GetItems`:** validates the schematic `ItemHeader` and busy state, accepts a type allowlist (defaulting to the supported schematic types), and can filter to one supplied sheet-instance path. Without a sheet filter it walks the schematic hierarchy and serializes supported items. Symbols and sheet symbols use specialized packers so their value representation can include schematic instance context.
- **Eeschema `GetItemsById`:** resolves requested KIIDs either inside the supplied sheet path or across the loaded hierarchy, and returns typed value payloads. Missing/unsupported IDs are rejected when none of the requested IDs resolve.
- **PCB Editor `GetItems`:** accepts a board-item type filter (defaulting to its supported allowlist) and enumerates board collections. The API does not claim every internal object type; for example, the board-context handler currently leaves 3D bodies unsupported.
- **PCB `GetItemsById`:** resolves board item KIIDs and serializes the matching board values; an empty/unresolved set is a bad request.
- **Schematic hierarchy:** `GetSchematicHierarchy` validates the schematic document and returns value-based top-level `SheetInstance` entries. `GetSchematicNetlist` is a separate connectivity result; neither operation changes the active sheet in the editor.

The common KIAPI schema defines `GetItems`, `GetItemsById` and `GetItemsResponse`: the response carries an overall `ItemRequestStatus` and repeated `google.protobuf.Any` values. The schema explicitly notes that an `IRS_OK` response can contain no retrieved items. That means an eventual KUA wrapper must preserve the difference between a valid empty query and an invalid/unhandled query, rather than treating an empty `Any` list as proof of failure.

This provides a source-backed basis for the #3 document/object bullet, but it does **not** make KUA's object/field/hierarchy API complete. The current KUA C ABI exposes narrow operations such as item class/identity/bounds/focus and active sheet path; it does not yet expose broad `GetItems` / `GetItemsById` snapshots or a hierarchy DTO. Nor does KIAPI's generic item response promise a uniform get/set-field schema for every native object. The first KUA layer should map a bounded set of supported KIAPI value messages into explicit C DTOs, preserve document UUID + schematic sheet-instance path or PCB board identity, and reject unsupported object types clearly. Keep protobuf `Any`, item pointers and native C++ containers inside the host.

Explicit sheet switching remains a separate operation: enumerating items across hierarchy or returning sheet-instance values is not proof that the active Eeschema sheet changed, and must not silently mutate the editor's active path.

Pinned implementations: [Eeschema item enumeration and ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L676-L858), [PCB item enumeration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L500-L610), [PCB ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L782-L818), [common item query messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L252-L300), [schematic hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2074-L2115) and [hierarchy response message](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L29-L44).

#### Existing Eeschema path-based navigation action

The pinned Eeschema source already registers a native action for an explicit full sheet path; the missing piece is a safe frame-scoped KUA request bridge, not a new navigation implementation:

- `SCH_ACTIONS::changeSheet` is registered as `eeschema.NavigateTool.changeSheet`, with the UI description “Change to provided sheet's contents in the schematic editor”: [sch_actions.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_actions.cpp#L1646-L1651).
- The public `SCH_NAVIGATE_TOOL::ChangeSheet(TOOL_EVENT)` handler reads the event's exact `SCH_SHEET_PATH*` parameter and delegates to private `changeSheet(const SCH_SHEET_PATH&)`: [sch_navigate_tool.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.h#L34-L95), [sch_navigate_tool.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L236-L244).
- The native helper cancels interactive editing, clears selection, saves the old screen zoom, pushes the target path into navigation history, clears focus, changes the current sheet and reloads the destination screen: [sch_navigate_tool.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322). `DisplayCurrentSheet()` also clears selection, resets tools, refreshes sheet references/dangling ends and redraws: [sch_edit_frame.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L2578-L2600).

A KiCad-owned Eeschema frame service can therefore validate the supplied full path against the active root schematic and native sheet-instance hierarchy, construct a service-owned `SCH_SHEET_PATH`, then call the existing typed overload `TOOL_MANAGER::RunAction(SCH_ACTIONS::changeSheet, &path)` synchronously. The pinned `RunAction(const TOOL_ACTION&, T)` overload is explicitly immediate and requires an exact parameter-type match: [tool_manager.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L162-L180). This keeps the raw `SCH_SHEET_PATH*` inside the host and alive throughout the event handler; do not use deferred `PostAction` with a pointer to a local path. The bridge should report the resulting current full path and reject invalid, stale, foreign-document or non-canonical paths before dispatch.

Prefer this native action over calling `SCH_EDIT_FRAME::SetCurrentSheet()` directly when a user-visible navigation request is intended: the action maintains history and applies the editor's cancel-interactive/selection/focus/zoom lifecycle. Its side effects are intentional. Navigation acceptance should require the requested path and the documented selection/tool reset/history/zoom behavior; it must not reuse the non-mutating postconditions of #143's read-only item lookup.

No KUA sheet-navigation operation is implemented by this source audit. The upstream frame-scoped typed request bridge remains required; the existing internal action is the operation to call once that bridge validates the full path and editor identity.

### 2.3 Native item HitTest and PCB InteractiveMoveItems already exist, but their scope is narrower than KUA needs

Two existing KIAPI operations are relevant to the #3/#31 tool and canvas bullets:

- **`HitTest` is an item-specific geometry query.** The inherited `API_HANDLER_EDITOR` handler validates an `ItemHeader` and document, checks the editor busy state, resolves the supplied item KIID, converts the point/tolerance from nanometers to the editor's IU scale, and calls that single `EDA_ITEM::HitTest()`. It returns `HTR_HIT` or `HTR_NO_HIT`. This is useful after a candidate item identity is already known; it does not find candidates from a canvas point, enumerate the spatial `VIEW::Query()` results, filter hidden items or choose the topmost item by native draw order. It therefore does not close the GAL hit-test gap described in [the native GAL hit-test audit](native-gal-hit-test-proposal.md).
- **PCB Editor has a typed interactive-move request.** `API_HANDLER_BOARD::handleInteractiveMoveItems()` validates the board document and busy state, resolves the supplied item KIIDs, builds the native PCB selection, sets the selection reference point, then calls `PostAPIAction(PCB_ACTIONS::move, commit)` using the active client commit. The `InteractiveMoveItems` schema explicitly says the native move tool owns the active commit: user confirmation pushes it; cancellation rolls it back. The command returns an `Empty` result and delegates cursor/snap/confirm/Escape/undo behavior to the native PCB tool. This is a reusable native KIAPI route, not a KUA C ABI and not a safe reason to call `TOOL_MANAGER` or pass `COMMIT*` through an extension.
- **No matching Eeschema request is registered in the pinned KIAPI surface.** Eeschema has the native `SCH_ACTIONS::move` tool and its normal tool/commit flows, but `API_HANDLER_SCH` does not register a symmetric `InteractiveMoveItems` request. The KUA design should use a KiCad-owned editor dispatch/commit service for the schematic path rather than pretend that PCB's request applies to both editors.

KUA therefore has two distinct remaining tasks: map the existing one-item `HitTest` and PCB `InteractiveMoveItems` value requests through an in-process dispatch seam where useful, and keep the GAL candidate/hover/topmost hit-test helper and the Eeschema move/commit handoff as separate upstream requirements.

Pinned implementations: [common editor HitTest handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L338-L390), [HitTest request/response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L422-L444), [PCB InteractiveMoveItems handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L1318-L1359) and [its commit-ownership contract](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/board/board_commands.proto#L675-L696).

### 2.4 Netlist, ERC and DRC already have typed native requests

- Eeschema registers [`GetSchematicNetlist`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L180-L190). Its request is project/schematic-scoped and returns a value response containing schematic net data. See [the protobuf request/response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L35-L62).
- Eeschema registers `StartErcTask` and `GetErcTaskResult`. Start validates the document, checks the busy state and returns an asynchronous task token; result polling returns busy while the task is running, an error for failed/cancelled/unknown tasks, and typed violations when complete. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_tasks.cpp#L197-L272) and [ERC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_tasks.proto#L30-L76).
- PCB Editor registers `StartDrcTask` and `GetDrcTaskResult`. The start request includes `report_all_track_errors`, `test_schematic_parity` and `require_zones_filled`; it returns a token and the result handler has equivalent running/failed/completed semantics. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb_tasks.cpp#L583-L672) and [DRC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/board/board_tasks.proto#L42-L92).

The KUA bridge should preserve async task tokens and status semantics instead of blocking the GUI thread until analysis completes. It should return copied results/violations and owner-scoped task handles, and cancel/revoke them safely on unload or editor shutdown where the underlying scheduler supports cancellation.

### 2.5 Project settings: access exists, but it is not a generic extension schema

`SETTINGS_MANAGER` and `PROJECT` provide exported project lifetime/access. `PROJECT_FILE` exposes project-owned settings including `m_ErcSettings`, `m_SchematicSettings`, `m_BoardSettings` and `m_NetSettings`. The source comments state that schematic settings are lifecycle-managed by SCHEMATIC and that `m_BoardSettings` may be null until PCB Editor loads a board. `NET_SETTINGS` has exported C++ methods for reading/writing netclass maps and assignments.

There are also already-registered, typed common KIAPI operations for a bounded subset of project state. `API_HANDLER_COMMON` registers `GetNetClasses` / `SetNetClasses`, `GetNetClassAssignments` / `SetNetClassAssignments`, and `GetTextVariables` / `SetTextVariables`. The netclass setters validate values and request a net-settings refresh; the text-variable setter validates the project and reports a project-save failure. The common handler also delegates `OpenDocument`, `CreateDocument`, `CloseDocument` and `CloseAllDocuments` through callbacks supplied by the active KiCad mode; these commands can return `AS_UNIMPLEMENTED` when the callback is not available. On the editor side, `API_HANDLER_EDITOR` exposes title-block and modified-state operations, while Eeschema/PCB handlers supply their own page-settings operations.

This means that selected project settings and document lifecycle commands already have KIAPI request/response contracts. KUA still lacks a native in-process route and copied C DTO wrappers for them. The available commands are deliberately specific; they do not expose every nested project setting or turn the settings object graph into a generic extension schema.

The extension ABI must not expose `PROJECT_FILE*`, `SCHEMATIC_SETTINGS*`, `BOARD_DESIGN_SETTINGS*`, `NET_SETTINGS*`, shared pointers, raw parameter objects or arbitrary JSON-settings keys. Those objects have different ownership/lifetime rules and can change across KiCad versions.

A first settings slice should be explicit and typed: select a documented subset of settings, return copied scalar/string/list snapshots, and expose narrowly scoped setters which validate the owning project and persist through the native settings owner. Do not promise a generic get/set path for every `NESTED_SETTINGS` member. Board-only settings must return a clear unavailable/not-loaded result when no board settings object exists.

### 2.6 Library metadata and library content are different boundaries

The common exported `LIBRARY_MANAGER_ADAPTER` can enumerate nicknames and access library-table metadata: global/project tables, rows, descriptions, enabled state and table URIs. The exported `LIBRARY_TABLE`/row classes represent configuration entries, not the library contents.

KiCad also registers a common `API_HANDLER_LIBRARIES` base (with KIFACE-specific symbol/footprint subclasses) which already provides these KIAPI operations:

- `GetLibraryItems` enumerates item names for a selected library type/scope and nickname.
- `GetLibraryStatuses` returns enabled library rows plus per-library status information, including load/writable state where available.
- `ReloadLibrary` validates a library type/scope/nickname and requests reload; its command status confirms that the reload request was accepted, while the actual library state is observed through status queries.
- `GetItemsFromLibrary` validates the requested project path and library adapter, groups value `LibraryIdentifier` requests by nickname, loads the requested library entries and returns serialized item values in `GetItemsResponse` (`google.protobuf.Any`). It rejects an unopened project, unsupported library adapter, empty item request or a set where none of the requested items can be found.

`API_HANDLER_SCH_LIBRARIES` supplies the symbol adapter and serializes symbol definitions (flattening derived symbols for clients); `API_HANDLER_FP_LIBRARIES` supplies the footprint adapter and serializes footprint definitions. The common base also handles design-block library content. These handlers already cover useful library browsing and content-read operations, but they are not exported KUA C interfaces and their `Any` payloads still need mapping into explicit, versioned C DTOs. The table-row C++ models alone should not be mistaken for an end-to-end KUA library API.

The concrete symbol/footprint adapters live in their respective editor KIFACE modules:

- [`SYMBOL_LIBRARY_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/libraries/symbol_library_adapter.h#L52-L150) loads and saves `LIB_SYMBOL` objects. `SaveSymbol` transfers a `unique_ptr` into the library manager and has a `SAVE_OK`/`SAVE_SKIPPED` result plus IO errors.
- [`FOOTPRINT_LIBRARY_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_library_adapter.h#L42-L180) loads and saves `FOOTPRINT` objects, with explicit UUID-preservation rules for library/editor versus board placement, overwrite/skip outcomes and read-only checks.

The C ABI should carry a value `LIB_ID` (library nickname + item name) and copied item fields, never a `LIB_SYMBOL*`, `FOOTPRINT*`, adapter pointer or ownership-bearing smart pointer. Keep metadata operations (list libraries, get a row, query URI/description), content reads (`GetItemsFromLibrary`) and content mutations (load into an editor, save, save-copy, revert/delete) separate because they have different side effects and failure cases. Content save must report read-only, missing library/item, conflict/skip and IO failures distinctly.

The Symbol Editor has the response-bearing `API_HANDLER_SYMBOL` commands described below. The Footprint Editor has a parallel `API_HANDLER_FOOTPRINT`: `OpenLibraryItem`, `SaveDocument`, `SaveCopyOfDocument`, `RevertDocument` and `GetItems`. Its open command returns an error when the requested footprint cannot be loaded or raises an IO error; save/save-copy return errors when validation or persistence fails. These are native editor commands, but they still need the same KUA in-process dispatcher and document-identity snapshot. The library-table CRUD surface should not be inferred solely from the presence of the C++ `LIBRARY_TABLE` classes.

### 2.7 Symbol Editor load/save already has a response-bearing KIAPI handler

An important distinction from the legacy `MAIL_SCH_EDIT_LIBID` path: the Symbol Editor also constructs and registers an internal `API_HANDLER_SYMBOL` on `KICAD_API_SERVER`. It registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`.

The pinned `OpenLibraryItem` handler checks the document type, unpacks and validates the requested `LIB_ID`, calls `SYMBOL_EDITOR_CONTEXT::LoadSymbol()` and returns an error response if loading fails. `SaveDocument` validates the current Symbol Editor document and busy state, calls `SYMBOL_EDITOR_CONTEXT::SaveSymbol()`, and returns an error if the symbol has no library or the save fails (including read-only library cases). `SaveCopyOfDocument` and `RevertDocument` are also explicit request handlers.

See [`API_HANDLER_SYMBOL`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284), [`SYMBOL_EDITOR_CONTEXT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130) and [the `OpenLibraryItem` request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52).

This is already a response-bearing native API path, so the KUA design should reuse it. The remaining blocker is that `API_HANDLER_SYMBOL` is an editor-KIFACE implementation class and the current `KICAD_API_SERVER` exposes socket dispatch, not a public in-process dispatch method to an extension. The legacy `MAIL_SCH_EDIT_LIBID` receiver still discards `LoadSymbol()`'s bool; it must not be used as if it returned load confirmation. The existing KIAPI handler removes the need to change that legacy mail path for the first KUA load/save bridge. The PCB Footprint Editor has a parallel `API_HANDLER_FOOTPRINT` with result-bearing open/save/save-copy/revert handlers; the same frame-scoped dispatch requirement applies there.

## 3. Recommended in-process dispatch boundary

Add a KiCad-owned service associated with a live primary editor frame (and a Symbol Editor player where applicable). It should invoke the native registered handler for that frame, or route a narrow typed operation to the equivalent frame context. It should not return the handler pointer to KUA.

A viable service contract needs these properties:

1. **Frame/document scope:** every request carries a KUA opaque frame handle plus document identity/generation. The host resolves the owning KIWAY/editor service and rejects stale, non-primary, mismatched-project or closed-document handles.
2. **GUI-thread dispatch:** native editor handlers and wxWidgets operations execute on the owning frame's GUI thread. Background ERC/DRC tasks keep their native scheduler behavior and return task tokens rather than blocking.
3. **Value-only request/response:** protobuf/Any and KiCad C++ types remain inside the host. The extension sees the KUA versioned C ABI, fixed-width values, UTF-8 buffers and copied result structs only.
4. **Existing semantics:** preserve document validation, busy checks, commit/undo behavior, library permissions, native preferences, task errors and command-specific return statuses. A wrapper must not reimplement these rules in KUA.
5. **Explicit ownership:** commit and task tokens are owned by extension + frame + document generation; extension unload or frame/document close drops or revokes the associated tokens. No raw native commit/task/library/document pointer crosses the ABI.
6. **No preference-dependent IPC:** do not make a KUA in-process binding depend on `api.enable_server` or a local socket. A socket client remains useful for external KIAPI clients, but it is not the in-process extension service.

Implementation options for KiCad are a public in-process dispatch entry point on the API server with explicit frame/document targeting, or a KIFACE/editor-owned virtual service which forwards to the existing frame-bound handler. The API server currently has a private handler set and no public direct-dispatch function; whichever option is chosen must preserve multiple editor/player contexts and avoid choosing an arbitrary handler by message type alone.

## 4. Suggested KUA slices after the upstream seam exists

| Slice | Value-only KUA shape | Required result semantics |
|---|---|---|
| Document item CRUD | existing typed item DTOs + document/sheet identity + operation token | per-item create/update/delete status; invalid type, missing identity and transaction failure are explicit |
| Native transaction | `begin(document) -> token`, `stage(token, op, DTO)`, `end(token, commit/drop, message)` | one native undo group; drop reverts; push commits; stale/wrong-owner tokens rejected |
| Project settings | explicit typed get/set snapshots for selected settings groups | distinguish missing project, settings not loaded, invalid value and save failure |
| Library metadata | enumerate libraries and return copied row metadata by type/scope | nickname/URI/description/enabled state; no library row pointers |
| Library content | load/save/delete by `LIB_ID` and copied item DTOs | not-found, read-only, validation, overwrite/skip, parse and IO outcomes |
| Schematic netlist | project/document-scoped request with optional item-type filter | immutable copied net/sheet/item response; no SCH object pointers |
| ERC/DRC tasks | start + poll + cancel/query with owner-scoped task handle | busy/running/completed/failed/cancelled states and copied violations |
| Symbol Editor | open/reuse player, `OpenLibraryItem`, `SaveDocument`, `SaveCopyOfDocument`, `RevertDocument` | load identity confirmation and per-command save/revert errors; document lifecycle notifications remain separate |

Do not bundle these into a generic `call_native_api(method, json)` escape hatch. Each C ABI operation should have a bounded schema, explicit ownership and documented return values.

## 5. Acceptance tests before closing the related issue bullets

### Transactions and documents

- Run CRUD and multi-operation sequences in both Eeschema and PCB Editor inside a single native commit; confirm one undo restores the entire operation and redo reapplies it.
- Drop a commit and verify no item or document-modified state changes; commit another and verify modified state and undo history.
- Reject duplicate BeginCommit, wrong/stale commit token, extension-owner mismatch, frame mismatch, document/sheet mismatch, busy editor and editor/frame shutdown with no partial mutation.
- Exercise root-sheet and hierarchical-sheet identities separately; exercise root BOARD and child board item identities.

### Project and libraries

- Query project settings before/after a project switch; reject stale project handles and board settings that are not loaded.
- Enumerate global and project library tables and return copied metadata only.
- Load an existing symbol and footprint by `LIB_ID`; test missing nickname/item, malformed ID, read-only library, overwrite=false/skip, save failure and stable identity after reload.
- Verify library metadata edits and content edits report their distinct persistence outcomes.

### Analysis jobs and Symbol Editor

- Fetch schematic netlist from a real multi-sheet design and verify stable copied sheet-instance paths.
- Start ERC and DRC, poll running/completed/failed states, check error results and revoke/cancel outstanding task handles when supported at teardown.
- Open a specific Symbol Editor library item through the existing KIAPI handler and verify the loaded identity; verify invalid/missing ID errors.
- Save writable and read-only symbols, save a new copy, revert changes, and distinguish command success from later document-saved/changed notifications.
- Repeat with two project/KIWAY contexts and confirm no frame, project, commit, task or library handle crosses contexts.

## Explicit status

- Existing native KIAPI operations: **present in KiCad** for typed document item reads/ID lookup, schematic hierarchy and netlist, per-item geometry HitTest, PCB InteractiveMoveItems, document CRUD/commit, selected project settings, library names/status/content reads, ERC/DRC and Symbol/Footprint Editor open/save/revert.
- Native behavior not yet represented by a KUA wrapper: broad item/hierarchy DTOs, project settings/text variables, library browsing/content reads, PCB interactive move, and single-item HitTest.
- Remaining native gaps: a GAL-wide candidate/hover/topmost hit-test service; a symmetric Eeschema interactive-move KIAPI operation; and a frame/document-scoped in-process dispatch route to the existing editor-owned handlers.
- Native transaction/analysis ownership and lifecycle wrappers: **not implemented**; the typed KIAPI handlers own their current tokens/commits and KUA still needs an extension-owner/document-generation scope.
- No implementation checklist item is marked complete by this source audit.
- This is a source-boundary/design audit only. It does not mark any implementation checkbox in #3 or #31 complete.

## Pinned source references

- [Settings manager](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/settings/settings_manager.h#L47-L60)
- [Common project settings/document handler registration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_common.cpp#L48-L80)
- [Project netclass and assignment handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_common.cpp#L110-L365)
- [Project text-variable and document lifecycle handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_common.cpp#L545-L680)
- [Library handler registration and operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L46-L65)
- [Library names/status/reload/content reads](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_libraries.cpp#L81-L525)
- [Symbol library KIAPI adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_libraries.cpp#L35-L80)
- [Footprint library KIAPI adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_fp_libraries.cpp#L35-L80)
- [Footprint Editor open/save/save-copy/revert handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_footprint.cpp#L158-L319)
- [PCB item and board bounding-box handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L1109-L1170)
- [Eeschema item enumeration and ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L676-L858)
- [PCB item enumeration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L500-L610)
- [PCB item ID lookup](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L782-L818)
- [Common GetItems/GetItemsById value messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L252-L300)
- [Schematic hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2074-L2115)
- [Schematic hierarchy value response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L29-L44)
- [Project interface and virtual project accessors](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project.h#L62-L85)
- [Project file and project-owned settings](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/project_file.h#L94-L260)
- [Net settings](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/net_settings.h#L52-L120)
- [Library manager/adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h#L105-L157)
- [Symbol library adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/libraries/symbol_library_adapter.h#L52-L150)
- [Footprint library adapter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/footprint_library_adapter.h#L42-L180)
- [Library tables](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_table.h#L85-L100)
- [API handler base](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler.h#L58-L82)
- [API server and handler registration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_server.h#L55-L83)
- [Editor transaction handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L37-L190)
- [Schematic netlist handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L180-L190)
- [ERC task handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_tasks.cpp#L197-L272)
- [DRC task handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb_tasks.cpp#L583-L672)
- [Symbol Editor handler registration and operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284)
- [Symbol Editor API context](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130)
- [OpenLibraryItem request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52)


## Accepted-source re-verification (2026-12-25)

The command inventory and dispatch boundary above were rechecked against the accepted production KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now used by main and the exact-source live-editor workflow after PR #149 merged. The shared/common handler, editor base handler, Eeschema, PCB Editor, Symbol Editor and task-handler registration lists were compared with the original audited source `b7066f886375b186ca8fa469de3a6382f6bba400`.

### Registered handler inventory remains broader than the in-process KIFACE route

The native handler registry still provides these categories:

- **Common/project:** version/path queries; get/set net classes and assignments; text-variable operations; plugin-settings path; document open/create/close operations; task-status polling. See [`API_HANDLER_COMMON` registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_common.cpp#L48-L82).
- **Common editor/document:** begin/end commit; create/update/delete items; item-specific hit test; modified-state query; title-block get/set. See [`API_HANDLER_EDITOR`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_editor.cpp#L32-L47).
- **Eeschema:** open/save/copy/revert documents, get items/by ID, selection and focus operations, schematic hierarchy/netlist, page settings, export jobs, variants, symbol placement and asynchronous ERC tasks. See [`API_HANDLER_SCH`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L139-L210) and [ERC task handlers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch_tasks.cpp#L197-L272).
- **PCB Editor:** document/item operations, board design/custom rules, embedded files, board origin/layers, nets and connectivity, zone refill, netlist import, page/plot/appearance settings, variants, export jobs and asynchronous DRC tasks. See [`API_HANDLER_PCB`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L131-L240) and [DRC task handlers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb_tasks.cpp#L586-L617).
- **Symbol Editor:** open library item, list/open document state, save/save-copy/revert, and item/by-ID queries. See [`API_HANDLER_SYMBOL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L60-L80).

Two cross-editor annotation commands are now additionally registered compared with the older source audit: Eeschema's `UpdateSchematicFromBoard` and PCB Editor's `UpdateBoardFromSchematic` ([Eeschema registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L184-L190), [PCB registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L162-L166)). These extend the registered KIAPI surface but do not change the KIFACE request hook's own narrow allow-list.

### The KIFACE internal route remains a strict subset

At this candidate revision, [Eeschema's `HandleInternalApiRequest`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L214-L273) still parses only `GenerateNetlistRequest`. [PCB Editor's counterpart](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L252-L353) still accepts only `GenerateNetlistRequest` and `RelinkFootprintsRequest`. The two new back-annotation registrations above, the generic common/editor registrations, the ERC/DRC task handlers and the separate Symbol Editor handler are not routed by these internal methods.

This confirms the distinction remains material for root issue #3: KiCad has substantial typed native behavior, but the currently forwarded KIFACE virtual does not dispatch to the generic per-frame handler registry. KUA's exact production build/live smoke is accepted on this pin, but the internal request call itself has not been functionally exercised by KUA. A KiCad-owned in-process frame/document dispatch service—with explicit editor/player selection, GUI-thread marshaling, busy/reentrancy and shutdown semantics, and copied response DTOs—remains the upstream dependency. This addendum is source audit only; it does not mark a document, transaction, library, analysis or dispatch API as implemented.


## Latest KiCad master delta re-verification — PCB commit semantics (2026-12-25)

The KiCad source mirror advanced one commit beyond the preceding master audit: [f1071ac5732b8f95982ed0d2360ede483bc5fa6c](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c), parent [0ddb26684c89ade26b0667bcb0920ddc01bd20d7](https://github.com/KiCad/kicad-source-mirror/commit/0ddb26684c89ade26b0667bcb0920ddc01bd20d7). The complete GitHub compare reports exactly six changed files, all in PCB generator/commit handling and its QA tests: pcbnew/board_commit.cpp, pcbnew/dialogs/dialog_global_deletion.cpp, pcbnew/generators/pcb_tuning_pattern.cpp, pcbnew/generators/pcb_tuning_pattern.h, pcbnew/pcb_generator.h, and qa/tests/pcbnew/test_board_commit.cpp ([compare](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c)).

### What changed inside the native PCB transaction

BOARD_COMMIT::Push() now checks board generators in the PCB board-editor path. A generator is collected for removal when it requires member items, has no remaining items, and is not currently in edit mode. The commit removes it from the active selection when needed, removes it from the board and records the removal in the same commit ([board_commit.cpp, BOARD_COMMIT::Push](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/pcbnew/board_commit.cpp#L769-L794)). The earlier one-off empty-tuning-pattern removal in the global-deletion dialog is removed; the invariant is now enforced at the native commit boundary rather than only in that command path.

Two QA cases make the new behavior explicit: [EmptiedTuningPatternIsRemoved](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/qa/tests/pcbnew/test_board_commit.cpp#L443-L465) verifies that removing the last member and pushing a commit removes the generator; [PartiallyEmptiedTuningPatternIsKept](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/qa/tests/pcbnew/test_board_commit.cpp#L467-L489) verifies that a generator with a remaining member stays on the board.

### KUA integration consequence

This is meaningful evidence about native commit semantics, not an extension-facing transaction API. The commit changes no KIFACE dispatch hook, exported editor service, common KIAPI handler registration or KUA ABI. BOARD_COMMIT remains an editor-owned implementation detail; its Push() also performs native selection/board bookkeeping that a KUA-side imitation would not reproduce. The existing requirement therefore remains unchanged: a KiCad-owned, frame/document-scoped in-process service must select the owning PCB editor, run the native transaction on the correct editor/tool context, and return a bounded value result. KUA must not construct BOARD_COMMIT, stage native item pointers or reimplement generator cleanup.

This source-only re-verification does not close the root #3 document/commit gate and is not live-editor acceptance evidence. It narrows the upstream contract: a future service must preserve the native BOARD_COMMIT::Push() lifecycle (including generator cleanup and selection effects) rather than exposing the commit class directly.

## Latest KiCad master delta — field URL resolution (2026-12-25)

The latest KiCad source mirror is [`e3efa3e925e51ac46897204142e0c7146b124539`](https://github.com/KiCad/kicad-source-mirror/commit/e3efa3e925e51ac46897204142e0c7146b124539), parent [`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c). The upstream compare contains 26 changed files, all in field, grid, properties-panel and URL-opening UI code ([compare](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...e3efa3e925e51ac46897204142e0c7146b124539)). It does not change a KIAPI protobuf schema, editor API-handler registration, `KIFACE::HandleApiRequest`, or the KIFACE internal request allow-list.

### UI URL-opening semantics

The change separates the stored field text from the URI used to launch an associated document:

- Eeschema adds `SCH_FIELD::ResolveUri()`. It resolves the supplied text against the schematic's current sheet path and applies `FinalizeTextVarExpansion(..., FOR_URI)` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/sch_field.cpp#L348-L360)).
- PCB adds `PCB_FIELD::ResolveText(..., FOR_URI)`, using the board's current variant when no explicit variant is supplied ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/pcb_field.cpp#L192-L237)).
- The shared fields table resolves a cell URI with `FIELDS_TABLE_DATA_MODEL_BASE::GetResolvedValue()` when opening the datasheet ([resolver](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/dialogs/dialog_fields_table.cpp#L799-L811)); the Eeschema and PCB Properties panels resolve the selected symbol/footprint datasheet field before opening it ([Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/widgets/sch_properties_panel.cpp#L232-L247), [PCB](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/widgets/pcb_properties_panel.cpp#L502-L517)).
- Footprint documentation URL lookup now uses `GetShownText(FOR_URI)` rather than the raw text getter ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/generate_footprint_info.cpp#L50-L62)).

This is a **presentation/action-layer correction**: when a user opens a datasheet or footprint documentation link, the URL is expanded with the applicable schematic sheet path or PCB variant first. It is not a new general field-query API and does not widen the in-process dispatch route to the native KIAPI handlers.

### KUA field-value boundary

Keep two representations distinct:

- A raw built-in-field snapshot returns the stored `EDA_TEXT::GetText()` value. It must not silently apply sheet-instance substitutions, board variants, `GetShownText()`, or `FOR_URI` finalization.
- A URI-opening operation intentionally requests the resolved URI for the current editor context. That is a different behavior and would need an explicit KUA contract for context, missing variables and resolution failures.

Accordingly, the new upstream resolver does not invalidate a raw stored-value contract, nor does it mean KUA now exposes resolved field text. No KUA ABI, handler-dispatch or native transaction implementation is added here, and no root #3 / consumer #31 implementation checkbox is changed. This is source-only re-verification, not live-editor acceptance evidence.

## PCB commit boundary unchanged by the latest master field-URL delta (2026-12-25)

The previous PCB-specific transaction audit is pinned to KiCad source mirror `f1071ac5732b8f95982ed0d2360ede483bc5fa6c`, where `BOARD_COMMIT::Push()` became responsible for removing empty member-dependent board generators as part of the native transaction. The exact upstream comparison from that revision to current master `e3efa3e925e51ac46897204142e0c7146b124539` is one commit and 26 changed files.

All 26 paths are in field text, fields tables, property-grid editors, properties panels and URL-opening UI. The delta does **not** include `pcbnew/board_commit.cpp`, `qa/tests/pcbnew/test_board_commit.cpp`, a KIFACE interface or an API handler/registry file. Therefore the latest master does not alter the `BOARD_COMMIT::Push()` generator-cleanup behavior or the two native QA cases recorded in the preceding PCB transaction audit.

The integration boundary remains the same: `BOARD_COMMIT` is an editor-owned C++ implementation detail, and its push path includes native board and selection bookkeeping. A KUA extension still needs a KiCad-owned in-process frame/document transaction service; it must not construct `BOARD_COMMIT`, stage native item pointers or reimplement generator cleanup.

This check is source-only. The accepted production pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; it does not claim that KUA has built or live-tested `e3efa3e`, add a KUA transaction API, or change any root/consumer acceptance checkbox.
## Latest PCB generator-membership re-verification — d51e9b (2026-12-25)

The previous transaction audit covered KiCad master **f1071ac5732b8f95982ed0d2360ede483bc5fa6c**. Current master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. The production/runtime pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from f1071ac to d51e9b is one new commit and one changed path: `pcbnew/generators/pcb_via_stack.h`. It changes `PCB_VIA_STACK` to override `RequiresMembers()` and return true. The generic cleanup in `BOARD_COMMIT::Push()` is unchanged from the earlier tuning-pattern fix: after applying a commit it removes generators that require members but have no members left (unless they are in edit mode), and updates selection bookkeeping as part of removal.

This means the existing native transaction cleanup now also covers a PCB via-stack generator whose final member via is deleted. It does not add a new transaction API, expose `BOARD_COMMIT` across a module boundary, or alter the documented need for a KiCad-owned in-process frame/document transaction service.

The change does not touch the KIAPI board command schema, `API_HANDLER_BOARD`, `KIWAY`, or KUA ABI/runtime. This is source-only re-verification at upstream master d51e9b, not an exact-source KUA build or live-editor test of that revision; root #3 and consumer #31 transaction/commit acceptance remain open.

## Latest PCB transaction / commit-boundary re-verification — b720909 (2026-12-25)

The accepted KUA production/runtime pin remains 984d9ebb915cfca766b15527c391174a8afaab23. The current KiCad source-mirror master is b720909b6cf1e733af35e37b4d6fc0b513bb8731. The [upstream compare from the preceding transaction audit at d51e9b1](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731) contains **10 commits / 22 changed paths**.

This delta adds the typed PCB CheckItemCollisions board-API operation and its DRC/model-geometry path, changes PCB connected-item / DRC R-tree support, fixes DRC exclusion-marker restoration in pcbnew/pcb_marker.cpp, and updates PCB calculator, toolbar and 3D-preview behavior. It does **not** change pcbnew/board_commit.cpp, qa/tests/pcbnew/test_board_commit.cpp, or pcbnew/generators/pcb_via_stack.h. In particular, it does not change the native BOARD_COMMIT::Push() generator cleanup introduced at f1071ac or the PCB_VIA_STACK::RequiresMembers() override verified at d51e9b1. The native board-commit QA cases for empty and partially emptied member-dependent generators remain unchanged.

### Collision query remains separate from the transaction service

The new CheckItemCollisions request is dispatched by the process-wide board API-server handler and performs a DRC/model geometry query; it is not a BOARD_COMMIT operation, a PCB KIFACE in-process transaction endpoint or a value API for staging/committing extension-owned facade objects. The pcbnew/api, DRC-provider and marker changes do not add an editor/document transaction service or alter the commit/push boundary.

### KUA integration consequence

The upstream transaction boundary remains unchanged: BOARD_COMMIT owns native board and selection bookkeeping, including removal of member-dependent generators whose members are deleted. The extension still needs a KiCad-owned, frame/document-scoped in-process service that performs the native transaction on the owning editor/tool context and returns bounded values. KUA must not construct BOARD_COMMIT, retain native board/item pointers, stage native objects directly or duplicate the generator-cleanup/selection state machine.

This is source-only re-verification. It does not claim that KUA has built or live-tested KiCad master b720909; the accepted production pin remains 984d9ebb. It adds no KUA API or runtime behavior and changes no root #3 or consumer #31 acceptance checkbox. PCB commit/undo and native move handoff requirements remain open.

## Current KiCad master move/commit-boundary re-verification — `1ed62b5` (2026-12-26)
The preceding PCB transaction/commit-boundary audit ended at KiCad master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current `KiCad/kicad-source-mirror` master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](`https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46`) contains **18 commits / 37 changed paths**. The most relevant changes for interactive schematic move/transform are:

- `eeschema/tools/sch_edit_tool.cpp` adds file-local helpers that flatten selected groups, collect sheet-pin no-connects and choose grid-aware transform centers. Group, sheet and connectable-item rotate/mirror handling changes, but these helpers are not exported as a service.
- `eeschema/tools/sch_move_tool.cpp` temporarily marks group members while discovering drag attachments, restores their previous selection/endpoint flags, and preserves the cursor reference point when a group starts moving without mouse warp. It also avoids treating a wire inside a moving group as a fixed attachment.
- `eeschema/tools/sch_line_wire_bus_tool.cpp` traverses group members when trimming overlapping wires and adding junctions, using per-item connection-point bounds.
- `eeschema/bus-wire-junction.cpp` adjusts endpoint splitting and transient segment deletion.
- `eeschema/sch_sheet.cpp` requires an exact position match when associating sheet pins and no-connect markers.

These changes refine KiCad's existing native tool/commit path and are material to how group transforms preserve selection, connectivity and grid semantics. They do **not** create an extension entry point. None of the 37 changed paths includes `eeschema/sch_commit.cpp`, `eeschema/sch_commit.h`, `pcbnew/board_commit.cpp`, `pcbnew/board_commit.h`, `include/tool/tool_manager.h`, `common/tool/tool_manager.cpp`, `common/kiway.cpp`, `include/kiway.h`, or `include/kiface_base.h`. The native commit APIs and module boundary remain as previously audited.

The `common/local_history.cpp` / `include/local_history.h` changes in this interval improve Git-backed history snapshot/registration/error behavior. They are separate from interactive `SCH_COMMIT` / `BOARD_COMMIT` undo transactions and do not supply a KUA document transaction bridge.

**Conclusion unchanged:** KUA still needs a KiCad-owned, frame/document-scoped in-process service for item staging, native move handoff, commit/push/revert and undo semantics. KUA must not construct `SCH_COMMIT` or `BOARD_COMMIT`, retain native model pointers across calls, or emulate KiCad's interaction state machine. This is source-only re-verification; it adds no KUA API/runtime behavior, changes no acceptance checkbox, and does not claim a production build/live-editor test against `1ed62b5`.

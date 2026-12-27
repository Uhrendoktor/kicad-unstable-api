# Native integration boundaries and source audits

This volume groups related source audits and integration proposals to keep the maintainer documentation navigable. Each section retains its own source baseline, evidence, limitations and acceptance criteria. The presence of an audit here does not mean the proposed capability is implemented or accepted.

## Contents

- [KIFACE internal API-request hook: exact boundary and KUA rules](#kiface-internal-api-request-boundary)
- [Native action discovery, dispatch and commit boundary](#native-action-discovery-dispatch-and-commit-boundary)
- [Native document operations, project state and analysis dispatch boundary](#native-document-operations-project-state-and-analysis-dispatch-boundary)
- [Native Eeschema sheet navigation and active-path switching](#native-eeschema-sheet-navigation-and-active-path-switching)
- [Native cross-probe and net-highlight boundary](#native-cross-probe-and-net-highlight-boundary)
- [Native Symbol Editor lifecycle integration](#native-symbol-editor-lifecycle-integration)
- [Selection observer lifecycle: close-begin, veto and shutdown](#selection-observer-lifecycle-close-begin-veto-and-shutdown)

---

<a id="kiface-internal-api-request-boundary"></a>

## KIFACE internal API-request hook: exact boundary and KUA rules

**Status:** current-source audit and integration guidance only. The production KUA adapter forwards the KiCad virtual, but KUA does not expose a generic KIAPI request C ABI or claim that this private internal route has been functionally exercised.
**Audited source:** accepted KiCad production source mirror commit [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23).
**Runtime context:** PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) merged the current production source pin and the KUA KIFACE adapter forwarding slot. Exact-source run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed matching wxWidgets 3.4 package/runtime checks, both production proxy builds, paired Eeschema/PCB live smoke, diagnostics and graceful KIFACE shutdown. That acceptance validates the production module/build/lifecycle path; it does **not** show a call through `KIWAY::ProcessApiRequest` or prove that this private cross-face request route is a general extension API.

**Current-source re-verification (2026-12-25):** The call path below was rechecked directly against the accepted source pin. The virtual call, primary-frame/headless fallback, internal request allow-lists, lack of GUI-thread marshalling, and absence of live Symbol Editor routing remain as described. The production adapter forwarding is visible in [`src/kiface_adapter.cpp`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_adapter.cpp). This runtime/build acceptance does not upgrade the internal route into a KUA capability or prove that any `HandleApiRequest` payload was exercised.

### Executive summary

The new virtual is a real synchronous KIFACE-to-KIFACE route. It does **not** invoke the general `KICAD_API_SERVER::m_handlers` registry, and it is not a replacement for a frame/document-scoped extension dispatch service.

On the audited source revision:

- `KIFACE::HandleApiRequest` defaults to returning false.
- `KIWAY::ProcessApiRequest(face, request, response)` resolves the selected KIFACE and directly calls that virtual.
- Eeschema routes to its primary `FRAME_SCH` player, or falls back to one headless schematic-document handler.
- PCB Editor routes to its primary `FRAME_PCB_EDITOR` player, or falls back to one headless board handler.
- The current internal handler allow-lists are very small: Eeschema accepts only `GenerateNetlistRequest`; PCB Editor accepts `GenerateNetlistRequest` and `RelinkFootprintsRequest`.
- The live Symbol Editor handler is not selected by this route. Eeschema's separate `m_openSymbolHandler` is registered with a `KICAD_API_SERVER`, but `IFACE::HandleApiRequest` falls back only to `m_openHandler`.
- The path is synchronous and does not queue to or assert the GUI thread. The socket server has a separate server-thread-to-wx-main-thread queue and a separate handler registry.

**Decision:** do not expose a generic `ui_kicad_api_request(bytes)` operation. A future KUA wrapper may use the hook only for individually allow-listed, exact-build operations after a GUI-thread and live-frame gate, with a typed KUA C contract and copied bounded outputs. For general document, project, library, analysis and Symbol Editor commands, KiCad still needs a first-class in-process frame-scoped dispatch service.

### 1. Exact call path

All links below are pinned to the audited KiCad source commit above.

1. The KIFACE interface declares a default-false virtual:
   [`include/kiway.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h).

2. `KIWAY::ProcessApiRequest` selects `KiFACE(aFace)` and directly invokes `kiface->HandleApiRequest(aRequest, aResponse)`:
   [`common/kiway.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/kiway.cpp).
   This is a synchronous virtual call, not a request posted to the wx event loop.

3. Eeschema's KIFACE implementation first asks KIWAY for the primary `FRAME_SCH` player. If present, it calls that frame's `HandleApiRequest`; otherwise it falls back to `m_openHandler`, the headless schematic-document handler:
   [`eeschema/eeschema.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp).

4. PCBNew does the equivalent for the primary `FRAME_PCB_EDITOR` player or its single headless board handler:
   [`pcbnew/pcbnew.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/pcbnew.cpp).

5. The frame methods only forward to their own `m_apiHandler->HandleInternalApiRequest`:
   [Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp) · [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/pcb_edit_frame.cpp).

6. Those frame-owned internal handlers unpack only the following request types:
   - [Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp): `kiapi.internal.GenerateNetlistRequest`.
   - [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp): `kiapi.internal.GenerateNetlistRequest` and `kiapi.internal.RelinkFootprintsRequest`.

   The request definitions are in [`api/proto/internal/annotation.proto`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/annotation.proto). The file explicitly labels these as private cross-editor messages that do not follow API stability guarantees.

### 2. This is not the socket server's handler registry

The generic API server has a different execution path:

1. Its socket/server-thread callback checks readiness and queues a wx command event:
   [`common/api/api_server.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp).
2. The wx event is handled on the main thread and calls `handleApiRequestString`.
3. That method parses the envelope and iterates its own private `m_handlers` set, calling `API_HANDLER::Handle`:
   [`common/api/api_server.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp).

`KIWAY::ProcessApiRequest` does not call `KICAD_API_SERVER::handleApiRequestString`, does not iterate `m_handlers`, and does not inherit the socket server's queue-to-main-thread behavior. Exported `KICAD_API_SERVER` / `API_HANDLER` types and the existence of this registry do not make the registry available through the KIFACE virtual.

The serialized envelope is protobuf `ApiRequest` with a `google.protobuf.Any` message and an `ApiResponse` with status plus an optional `Any` response:
[`api/proto/common/envelope.proto`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/common/envelope.proto).
The envelope has no explicit request-protocol version field. The internal annotation messages are explicitly unstable. Do not pass an arbitrary protobuf `Any` supplied by an extension through this hook.

### 3. Routing, thread, lifetime and result semantics

#### Frame/document scope

The call selects a KIFACE face, not an arbitrary frame handle. Eeschema and PCB then select the KIWAY primary frame of their face or one headless open-document handler. There is no request parameter for selecting among multiple editor frames or projects. This is not a complete document-identity or per-window routing contract.

Eeschema stores a separate `m_openSymbolHandler` for headless Symbol Editor/library requests, but its `HandleApiRequest` fallback calls only `m_openHandler`. It never selects `FRAME_SCH_SYMBOL_EDITOR` or dispatches to the Symbol Editor handler. Consequently this path does not expose Symbol Editor `OpenLibraryItem`, `SaveDocument` or `RevertDocument`.

#### Threading and blocking

`KIWAY::ProcessApiRequest`, both KIFACE overrides and both frame forwarding methods call synchronously. They do not enqueue a work item, marshal to the GUI thread, check the caller thread or provide a cancellation token. The generic socket server's `QueueEvent` path is the counterexample: its header explicitly documents that the request event is processed on the main thread.

Any KUA use of this synchronous route must therefore be gated to the owning GUI thread before entering KiCad. It must also reject stale/foreign editor handles and prevent reentrant use where the native handler contract does not permit it. A timeout value in an `ApiStatusCode` enum is not an implemented timeout mechanism for this call path. The current hook provides no asynchronous completion, cancellation or in-flight shutdown coordination.

#### Handled versus succeeded

The outer `bool` means that the target KIFACE/internal handler accepted and handled the serialized request. It is not the operation's success value. The internal handlers can return true after writing an error response such as a document-validation or busy status. A caller must parse `ApiResponse.status.status` and any typed response message; it must not treat a true outer return as `AS_OK`.

Malformed or unsupported payloads can return false. A recognized request may return true with `AS_BAD_REQUEST`, `AS_BUSY` or another non-success status in the serialized response.

#### Tool/action execution is a separate boundary

The current KIFACE request seam does not provide generic native action execution. The pinned KiCad tool framework has two distinct layers:

- `ACTION_MANAGER` registers and indexes `TOOL_ACTION` objects, exposes action metadata/lookups and hotkey/UI-condition operations. It does not expose a general named action-execution API. See [action_manager.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/action_manager.h#L110-L218).
- `TOOL_MANAGER` owns the event/tool execution path. Its public `RunAction` and `PostAction` methods accept a `TOOL_ACTION` or name and wrap optional parameters in `ki::any`; the receiving action must read the exact matching parameter type. The internal `doRunAction` overloads are private. `PostAPIAction` is commit-oriented and its own TODO warns that ordinary user events can interleave with API actions and tangle commit lifetimes. See [tool_manager.h public methods](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L146-L303) and [private dispatch helpers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L572-L580).
- The editor frame owns that manager through `TOOLS_HOLDER::GetToolManager()`; `EDA_BASE_FRAME` inherits `TOOLS_HOLDER`. See [tools_holder.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tools_holder.h#L41-L53) and [eda_base_frame.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/eda_base_frame.h#L143-L145).

The native return values are not a suitable extension completion contract either. In the name-based `TOOL_MANAGER::doRunAction` overload, KiCad returns false when `FindAction()` cannot resolve the name, but after a name match it calls the typed overload and discards that overload's bool before returning true. The typed overload itself returns true immediately during shutdown, false when the event is blocked, the immediate `processEvent` result for synchronous execution, and leaves its result false for deferred posting; `PostEvent` can also silently drop a blocked event. The public `PostAction(const TOOL_ACTION&)` overload is void. See [tool_manager.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L298-L407) and [tool_manager.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L230-L284). Thus a name-based bool is effectively an action-name lookup/acceptance signal, not proof the event was queued, processed or completed. A future host service needs its own explicit lifecycle/result record rather than forwarding these booleans.

This creates a concrete KiCad-side implementation seam: the existing KIFACE implementations already obtain the primary `SCH_EDIT_FRAME` / `PCB_EDIT_FRAME` and forward `HandleApiRequest` to that frame. A future KiCad-owned frame service can resolve a typed request there and invoke the frame's `TOOL_MANAGER` itself. The current KIFACE method remains face-scoped, string-based and synchronous; it does not carry an explicit frame identity or perform GUI-thread marshaling. Do not infer a multi-project, thread or shutdown guarantee from the existing primary-frame lookup.

A safe action-dispatch service should therefore:

1. Accept a versioned typed request DTO containing an explicit action identifier and one of a closed set of parameter variants. It must not accept arbitrary protobuf `Any`, arbitrary action names, or caller-defined C++ type names.
2. Resolve an explicit allowlist of action IDs and exact parameter schemas inside the owning editor frame; reject unknown actions or mismatched payload variants before calling `RunAction` / `PostAction`.
3. Validate the frame/document identity, live editor state, GUI thread, busy/modal/reentrancy state and shutdown lifetime before dispatch.
4. Distinguish `recognized`, `queued/dispatched`, and `completed` outcomes. A `PostAction` return is not proof that the operation completed or succeeded; return a bounded typed result/error record after the handler's actual outcome is known.
5. Define immediate versus queued execution and commit/event ordering. Do not expose `TOOL_MANAGER*`, `TOOL_ACTION*`, `ki::any`, `COMMIT*` or native tool pointers through the KUA C ABI.
6. Keep toolbar/control state changes inside the KiCad-owned frame service; action registry metadata alone is not a toolbar API.

This is an upstream integration proposal, not an implemented KUA capability. Until KiCad provides and validates this contract, root issue #3's typed action execution and toolbar bridge remain open.

### 4. Integration choices

#### Option A — narrowly wrap only an existing internal request

This is viable only where an extension has a concrete need for one of the currently accepted request types. The host should expose a named KUA operation, not a raw byte tunnel. For example, a read-only schematic netlist operation could:

- take a live KUA editor-frame handle and use the owning document identity already validated by the host;
- construct the private `GenerateNetlistRequest` internally for the exact KiCad build;
- invoke the retained original Eeschema KIFACE virtual only on the owning GUI thread;
- decode the response status separately from the outer handled bool;
- copy the netlist into a caller-owned bounded UTF-8 buffer with unchanged outputs on insufficient capacity.

The C ABI remains versioned and stable even though the internal protobuf message is not. The host must treat the KiCad message as a per-build implementation detail and must not expose its type URL, protobuf serialization or internal package as the extension contract.

Do not expose `RelinkFootprintsRequest` by default: it mutates board state and is a substantially higher-risk first operation.

#### Option B — add a real KiCad-owned frame-scoped in-process service

This is the preferred route for the broader document, library, project, ERC/DRC and Symbol Editor scope. KiCad should provide a virtual/exported service which accepts a typed allow-listed operation plus an opaque frame/document identity, resolves the correct live editor handler, and owns GUI-thread scheduling, busy/reentrancy checks, cancellation and shutdown behavior. It should route the live Symbol Editor explicitly and return copied `ApiResponse`-equivalent values without exposing `API_HANDLER*` or native document pointers.

The KUA C ABI should then add named operations in small groups. It should not become a generic KIAPI forwarding tunnel.

### 5. First bounded slice and falsifiable acceptance

The smallest useful candidate on the existing hook is a netlist retrieval operation for the active schematic, backed internally by `GenerateNetlistRequest`. The native handler validates the document and busy/commit state, then calls `GenerateSchematicNetlist`, which rebuilds the in-memory connectivity cache before formatting the netlist ([source](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_sch_annotation.cpp)). The proposed C ABI can promise not to commit or mark the document modified; it should not describe the native implementation as a pure const read because it refreshes derived connectivity. This candidate is not implemented by KUA and must be rejected if the native handler's document/GUI-thread assumptions cannot be met through the host's current editor handle.

Required live-editor proof in Eeschema:

1. Open a fixture containing a known schematic hierarchy, placed symbols and multiple named nets.
2. Call the proposed named KUA operation on the owning GUI thread with the active editor-frame handle.
3. Require the outer handled bool and `ApiResponse.status.status == AS_OK`; unpack `GenerateNetlistResponse` and verify the expected references, net names and connectivity.
4. Verify that the operation does not change the document modified state, active sheet path, selection or viewport.
5. Verify invalid/stale/foreign handles, wrong-thread calls, undersized output buffers and malformed internal responses leave all caller outputs unchanged.
6. Close/reset the editor and repeat the call; it must reject the stale handle without calling the original KIFACE.
7. Build both production proxies. Execute this Eeschema-only operation in Eeschema; in PCB Editor verify it returns the documented editor-inapplicable result without changing outputs. Require normal KIFACE shutdown in both editors.

**Falsifier:** if a valid active Eeschema document request reaches the primary KIFACE but the internal handler returns false or a non-`AS_OK` status for a fixture that the native netlist command can process, this hook is not a viable first slice for that request. Do not compensate by bypassing document validation or calling the private handler directly.

Symbol Editor save/open/revert, arbitrary document mutations, project settings, libraries, ERC/DRC, generic task scheduling and native tool/commit dispatch remain unavailable through this hook as currently implemented. They need the upstream service in Option B or another independently proven safe interface.

### 6. Explicit status

- The `KIFACE::HandleApiRequest` forwarding slot is present in the accepted KiCad source pin and KUA's merged production adapter. Exact-source run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) validates the paired production modules, live editors, diagnostics and graceful shutdown; it did not send a request through `KIWAY::ProcessApiRequest`.
- The slot is not the general KIAPI registry, does not select an arbitrary live frame, and is not a GUI-thread dispatcher. Only a small internal cross-face allow-list is reachable through Eeschema/PCB today.
- No KUA C ABI wrapper or functional live request test is claimed. The frame-owned typed action-dispatch bridge described above is not implemented.
- The generic frame/document/Symbol Editor service and the typed action/toolbar dispatch contract remain upstream KiCad dependencies.


### 7. Additional upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are different evidence sets:

- **Accepted production pin:** `984d9ebb915cfca766b15527c391174a8afaab23`, used by the KUA exact-source build/runtime evidence described above.
- **Latest upstream source checked for this addendum:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits after the accepted pin (163 files changed in the comparison).

This is a **source-only re-verification of upstream master**, not a claim that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary until KUA deliberately updates its source pin and reruns the exact-source gate.

#### 7.1 The newer typed editor handlers do not widen the KIFACE hook

The newer source has substantially more typed KIAPI handlers registered by editor handlers. For example, the Eeschema handler registers commands for document save/revert, item lookup, selection, hierarchy, ERC tasks, cross-probe, highlighting and variants ([Eeschema handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L132-L213)). PCB's handler registers document, board, selection, net, design-rule, export and related commands ([PCB handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L128-L250)); its base board handler also registers `RunAction` and `InteractiveMoveItems` ([board handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L65-L100)).

Those registrations belong to the separate `KICAD_API_SERVER` handler registry. They do **not** make those commands callable through `KIFACE::HandleApiRequest`:

- `KIWAY::ProcessApiRequest` still synchronously selects the KIFACE for a face and calls its `HandleApiRequest` virtual ([KIWAY route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L860-L870)); the virtual remains default-false ([KIFACE declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/kiway.h#L320-L324)).
- Eeschema and PCB still forward that call to their primary editor frame, or a headless document handler ([Eeschema KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558), [PCB KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcbnew.cpp#L1097-L1110)). The frame methods forward only to `m_apiHandler->HandleInternalApiRequest` ([Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_edit_frame.cpp#L1455-L1462), [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcb_edit_frame.cpp#L2482-L2489)).
- The Eeschema internal handler still unpacks only `GenerateNetlistRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L214-L273)). Its constructor's broader registrations are not consulted by this method.
- PCB's internal handler still has the explicit “only two requests” implementation: `GenerateNetlistRequest` and `RelinkFootprintsRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L252-L350)). Its broader editor/board registrations are separate.

The socket API path remains different: the API event is queued to the wx event loop, and `handleApiRequestString` processes the request using the server's handler registry ([API-server event and registry path](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_server.cpp#L254-L365)). `KIWAY::ProcessApiRequest` does not call that registry or inherit its queue-to-main-thread behavior. Thus the newer commands are evidence that native operations exist, not evidence that KUA can reach them in-process through the current KIFACE hook.

#### 7.2 Symbol Editor routing remains absent from this hook

The current Eeschema `IFACE::HandleApiRequest` still selects the primary `FRAME_SCH` player and otherwise falls back to `m_openHandler`; it does not select `m_openSymbolHandler` ([current Eeschema route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558), [distinct Symbol Editor/document handler members](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L770-L780)). Therefore the additional typed registrations do not make Symbol Editor open/save/revert reachable through this KIFACE request hook.

#### 7.3 New hierarchy and focus APIs support exact paths, but not standalone navigation through the KIFACE hook

The upstream changes add `SCH_HIERARCHY::PathKey`, `SheetRefs` and `Scan` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.cpp#L64-L118), [declarations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.h#L28-L48)). This is a filesystem/text scan of referenced schematic filenames into a set of normalized file paths; it is useful for project-tree discovery but does not itself identify a live `SCH_SHEET_PATH` instance. Separately, the typed API-server command `GetSchematicHierarchy` returns `SheetInstance.path` for each live hierarchy instance ([command/response types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/schematic/schematic_commands.proto#L29-L39), [path packing](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L2374-L2445)). The wire `SheetPath` contains the canonical ordered KIID path, with the root sheet first ([`SheetPath` and `DocumentSpecifier`](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/types/base_types.proto#L110-L151)).

There is also a typed API-server `FocusOnItems` operation. Its `DocumentSpecifier.sheet_path` selects a sheet placement and its item list identifies items to frame ([request definition](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L417-L430)). The Eeschema handler unpacks that path, resolves it with `GetSheetPathByKIIDPath`, validates that all supplied items exist on that specific sheet, calls `SCH_ACTIONS::changeSheet` for the resolved path, and then zoom-fits the items ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L1253-L1285), [path-aware resolver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_sch_utils.cpp#L702-L752)). The native tests verify that an explicit path pins the placement and rejects an item not present on that sheet ([resolver tests](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/qa/tests/eeschema/test_sch_api_proto.cpp#L535-L580)).

This provides a native exact-path focus-and-navigate operation **when at least one valid item on the target sheet is supplied**. It is not a standalone navigate-to-sheet request: the handler rejects an empty item list and deliberately changes the viewport by fitting the item bounds. It also remains on the separate API-server handler registry, so it is not callable through the narrow `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest` path described in this audit.

The native `MAIL_SCH_NAVIGATE_TO_SHEET` receiver is unchanged in the relevant respect: it interprets the payload as a filename, scans the live hierarchy and navigates to the first path whose last screen has that filename ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L730-L755)). Repeated instances that share one screen therefore remain ambiguous. The newer extraction of `ChangeSheetFile` from the GUI ([helper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L329-L400), [frame wrapper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L635-L646)) supports a reusable sheet-file-change operation; it is not a full-`KIID_PATH` navigation entry point.

#### 7.4 Updated disposition

The upstream-master recheck does not change the KUA capability or acceptance status:

- There are now broader, typed native editor operations on the socket API handler path, including hierarchy, focus-on-items, selection, highlight/cross-probe and interactive action handlers. They remain inaccessible through the current `KIWAY::ProcessApiRequest` → `KIFACE::HandleApiRequest` → `HandleInternalApiRequest` path except for the narrow allow-lists stated above.
- A KiCad-owned in-process frame/document service is still required to expose those handlers safely to KUA. It must specify target-frame identity, GUI-thread scheduling, busy/reentrancy and shutdown behavior, typed request/response values, and Symbol Editor routing.
- KiCad master now has an exact-path `FocusOnItems` API-server operation: it resolves a full `KIID_PATH`, changes to that sheet instance and zoom-fits supplied items. It is not a standalone navigation command (a non-empty item list is required), and it is not exposed through the current KIFACE internal hook. A dedicated KUA `navigate_to_sheet` operation still needs a frame-scoped in-process route; the filename-based mail event remains ambiguous for repeated instances.
- This addendum is source audit only. It adds no KUA operation, does not alter the accepted production source pin, and does not change any root checklist item.

---

<a id="native-action-discovery-dispatch-and-commit-boundary"></a>

## Native action discovery, dispatch and commit boundary

**Status:** pinned-source audit and integration proposal. This document does not claim that KUA currently enumerates or dispatches KiCad actions through its C ABI.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** parent issue #3, “Menus and actions”; child issue #31, section 5, native tool dispatch and undoable move/commit handoff.

### Executive summary

The native tool API is not one uniform boundary:

1. **Read-only action descriptor snapshots are implemented.** `KIFACE::GetActions()` is the KiCad-owned virtual discovery seam. The production KUA KIFACE forwarding adapter forwards it to the original editor KIFACE, and `KIFACE_BASE::GetActions()` appends the process-local action list. Merged [PR #94](https://github.com/Uhrendoktor/kicad-unstable-api/pull/94) exposes `ui_action_get_count` and `ui_action_get_descriptor`, copying scope, action-group name, action/UI IDs, activation/notification flags, toolbar state, icon ID and hotkeys into caller-owned storage. Exact current-pin Eeschema/PCB smoke in [run #51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) also reported `action_descriptor=1` in both editors.
2. **Stable in-process KUA action execution is still blocked at the binary boundary.** Direct `TOOL_MANAGER::PostAPIAction()`, `RunAction()`, `PostAction()` and `ProcessEvent()` calls do not provide a usable exported call path from the separately loaded KUA module. Current upstream master adds a low-level `RunAction` command through the board-family API-server handler registry shared by PCB and footprint editors; its schema warns that TOOL_ACTION names are not a stable API. Do not treat that separate transport handler as a KUA extension ABI or infer safety from a public header declaration.
3. **Undoable interactive operations need a KiCad-owned commit bridge.** `PostAPIAction()` itself contains a TODO warning that user events can interleave between API actions and tangle commits, leading to bad-pointer crashes. A `COMMIT*` must not cross the C ABI, and KUA must not stage native model pointers or emulate KiCad's move/snap/undo machinery.

The recommended sequence is to implement read-only action descriptor snapshots through the existing virtual KIFACE boundary first, then obtain a small exported/virtual KiCad action-dispatch service with explicit parameter schemas. Treat interactive move and commit handoff as a separate document-scoped service.

### 1. Source audit

All KiCad source links in this section refer to revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

#### 1.1 KIFACE exposes a virtual action-list hook

[`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L255-L260) declares:

```cpp
virtual void GetActions( std::vector<TOOL_ACTION*>& aActions ) const = 0;
```

The interface comment describes this as appending the KIFACE's registered actions.

[`include/kiface_base.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiface_base.h#L115-L119) supplies the common implementation:

```cpp
void GetActions( std::vector<TOOL_ACTION*>& aActions ) const override
{
    for( TOOL_ACTION* action : ACTION_MANAGER::GetActionList() )
        aActions.push_back( action );
}
```

[`include/tool/action_manager.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/action_manager.h#L189-L199) defines `GetActionList()` inline. It returns a process-local static list to which `TOOL_ACTION` instances add themselves during construction.

KUA's [production `KIFACE_PROXY` adapter](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_adapter.cpp#L80-L96) already forwards `GetActions(std::vector<TOOL_ACTION*>&)` to the preserved original KIFACE. The original interface and its module are retained by [`extension_runtime.cpp`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/extension_runtime.cpp#L20-L72). This is a more promising enumeration seam than directly querying an `ACTION_MANAGER` instance.

The action list is borrowed native state. A KUA wrapper must enumerate and copy it synchronously on the GUI thread; it must not return `TOOL_ACTION*`, retain a descriptor pointer, or cache a native pointer between calls. The original KIFACE module must remain loaded for the entire call.

#### 1.2 A limited set of TOOL_ACTION metadata getters is inline

[`include/tool/tool_action.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_action.h#L328-L378) implements these getters inline:

- `GetName()` — stable action name string; the documented convention is `app.tool.actionName`.
- `GetDefaultHotKey()` and `GetDefaultHotKeyAlt()`.
- `GetHotKey()` and `GetHotKeyAlt()`.
- `GetId()` and `GetUIId()`.
- `HasCustomUIId()`.

[`IsActivation()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_action.h#L440-L456) and `IsNotification()` are also inline flag accessors.

These inline snapshot fields are now exposed by the fixed-layout `KUA_UiActionDescriptor`:

| Snapshot field | Native source | Notes |
| --- | --- | --- |
| action name | `GetName()` | Copy the complete UTF-8 name; do not retain its `std::string` reference. |
| optional action-group name | `GetActionGroup()` and `TOOL_ACTION_GROUP::GetName()` | The optional group is copied by value; an action with no group returns an empty string. |
| scope | `GetScope()` | Copied into the KUA scope enum; it is descriptive metadata, not a visibility/enabled-state guarantee. |
| action ID | `GetId()` | The header says this ID is valid only after registration; a negative ID remains negative and must not be converted into a fabricated value. |
| UI command ID / explicit-ID flag | `GetUIId()`, `HasCustomUIId()` | The UI ID is derived from the explicit ID or the base offset plus action ID. |
| default/current primary and alternate hotkeys | `GetDefaultHotKey()`, `GetDefaultHotKeyAlt()`, `GetHotKey()`, `GetHotKeyAlt()` | Integer key codes, not translated display strings. Current hotkeys can change after configuration. |
| activation/notification flags | `IsActivation()`, `IsNotification()` | Returned as documented KUA flag bits, not KiCad's private `m_flags` layout. |
| toolbar-state flags | `CheckToolbarState( HIDDEN / TOGGLE / CANCEL )` | Copied into KUA toolbar-state bits; this is descriptor metadata, not toolbar mutation. |
| icon ID | `GetIcon()` | Copied as a numeric `BITMAPS` identifier; zero means no assigned icon. |

The merged implementation deliberately omits non-inline translated menu labels, `GetMenuItem()`, `GetTooltip()`, `GetButtonTooltip()`, `GetDescription()` and `GetToolName()`; it also omits arbitrary `ki::any` parameters, native pointers and action invocation. The non-inline `ACTION_MANAGER::GetActions()` and `FindAction()` methods are not called from KUA. The optional group name is safe to copy because both `GetActionGroup()` and `TOOL_ACTION_GROUP::GetName()` are inline in the pinned header.

This is a per-build C++ boundary, not a stable third-party KiCad ABI. Production compilation must use the same source/generated headers and binary package as the editor being loaded.

#### 1.3 TOOL_MANAGER action dispatch is not a usable direct module call

[`include/tool/tool_manager.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_manager.h#L276-L285) declares inline `PostAPIAction()`:

```cpp
bool PostAPIAction( const TOOL_ACTION& aAction, COMMIT* aCommit )
{
    ki::any a;
    return doRunAction( aAction, false, a, aCommit, true );
}
```

The call immediately reaches `TOOL_MANAGER::doRunAction()`, whose implementation is in [`common/tool/tool_manager.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/tool/tool_manager.cpp#L336-L357). The string overload also resolves an action through `ACTION_MANAGER::FindAction()` before invoking the same dispatch implementation ([source](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/tool/tool_manager.cpp#L297-L314)).

The inline `TOOLS_HOLDER::GetToolManager()` accessor ([header](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tools_holder.h#L46-L53)) can expose a borrowed manager pointer inside the exact-build KUA proxy, but it does not make the manager's non-inline methods callable from the separately loaded proxy. Do not call `PostAPIAction()` merely because its wrapper body is inline: the generated module still has to resolve the called `doRunAction()` symbol.

The pinned source therefore supports **discovery**, but does not establish a safe direct KUA-to-TOOL_MANAGER dispatch path. Do not substitute any of the following without a KiCad-owned bridge and real-editor validation:

- Calling hidden `TOOL_MANAGER` or `ACTION_MANAGER` methods through guessed function pointers or private object layout.
- Referring to static `SCH_ACTIONS::move` / PCB action objects from another module and assuming those variables are exported.
- Calling `TOOL_ACTION::MakeEvent()` and trying to deliver the result through an unverified synthetic wx command event.
- Treating a `wxEVT_MENU` event as a supported general-purpose action-dispatch API. The native `TOOL_DISPATCHER` has special handling for menu and keyboard events; a plugin-generated event has not been proven equivalent to a native user action.

The old direct ACTION_MANAGER metadata approach in [PR #30](https://github.com/Uhrendoktor/kicad-unstable-api/pull/30) was closed unmerged because the pinned editor module did not export the required methods. The KIFACE virtual enumeration hook is a distinct, narrower route; it does not remove the dispatch limitation.

A later KiCad revision also adds `KIFACE::HandleApiRequest`, but its current internal handlers accept only schematic/PCB netlist generation and PCB footprint relinking. It does not invoke `ACTION_MANAGER` or `TOOL_MANAGER`, does not provide typed action parameters, and does not make action execution safe from the separately loaded KUA module. See [the exact request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary); the native action/commit service described below remains an upstream requirement.

#### 1.4 COMMIT cannot be passed through as an opaque-looking pointer

The inline `PostAPIAction()` body includes this explicit TODO:

> we need a way to guarantee that user events can't be processed in between API actions. Otherwise the COMMITs will get tangled up and we'll crash on bad pointers.

A `COMMIT` stages native `EDA_ITEM` pointers and document-specific model state. Turning that pointer into `void*` or an integer token does not solve ownership, document identity, undo-stack ordering, or cancellation. A commit handle must be owned and resolved entirely inside the native editor context, and all staged objects must be resolved from copied item identity immediately before native use.

### 2. Implemented C ABI slice: read-only action descriptor snapshots

The first action-discovery slice is already part of ABI v1 through merged [PR #94](https://github.com/Uhrendoktor/kicad-unstable-api/pull/94), which added two append-only `KUA_EditorApi` callbacks:

```c
int32_t (*ui_action_get_count)(uint64_t editor_frame);

int32_t (*ui_action_get_descriptor)(
    uint64_t editor_frame,
    uint32_t index,
    KUA_UiActionDescriptor* descriptor,
    char* action_name, uint32_t action_name_capacity,
    char* action_group, uint32_t action_group_capacity);
```

The fixed descriptor contains scope, action flags, toolbar-state flags, icon ID, action ID, UI ID, custom-UI-ID state, default/current primary and alternate hotkeys, plus reserved zero fields. The name and optional group name are returned as complete copied UTF-8 strings. The implementation and normative result semantics are in [`extension_api.h`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h); `examples/c/action-inventory/action_inventory.c` demonstrates the public contract and is built by the platform matrix.

The implemented boundary is intentionally narrow:

- Accept only a live primary Eeschema or PCB editor-frame handle, on the owning GUI thread while callbacks are enabled.
- Enumerate the preserved original KIFACE's virtual `GetActions()` list. Ignore null descriptors and deduplicate repeated descriptor pointers within each synchronous call, preserving first-occurrence order. The index is ephemeral and is not a persistent action identifier.
- Copy supported inline descriptor data and the action/group names into caller-owned outputs. Do not return or retain a native descriptor, manager, frame, tool or commit pointer.
- Validate the complete output argument set, disallow overlapping descriptor/string ranges and require capacity for each complete UTF-8 string. A bad descriptor/buffer/capacity/frame/thread returns `-1` with no output modified; an index beyond the current filtered list returns `0`; successful descriptor copy returns `1`. The count call returns the number of unique descriptors (zero is valid) or `-1` on error.
- Do not claim that a descriptor is currently enabled, visible, context-appropriate or executable in the active tool state. Do not expose translated menu labels, tooltips, arbitrary `ki::any` parameters, action execution or toolbar mutation.

Exact-source validation on the accepted KiCad source `984d9ebb915cfca766b15527c391174a8afaab23` / wxWidgets 3.4 runtime is available in [run #51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557): both live editors reported nonzero action counts, `action_descriptor=1` and `action_invalids=1`, alongside complete diagnostics and graceful KIFACE shutdown. The same run compiled both production proxies and passed the platform ABI/installer matrix. Historical first implementation acceptance is recorded in [PR #94](https://github.com/Uhrendoktor/kicad-unstable-api/pull/94).

This provides extensions with a copied native action catalogue. It does **not** make action invocation possible and does not complete the parent issue's dispatch/toolbar requirements.

### 3. KiCad-owned action-dispatch service required next

The next boundary should be implemented in KiCad, where it can call its own hidden manager methods and validate the active frame. Suitable shapes include a new virtual KIFACE service or another KiCad-exported editor service that accepts the owning native frame and an action name. It should:

1. Validate that the requested frame belongs to the current KIFACE/face and has a live tool manager.
2. Resolve the name against that frame's registered action manager; do not trust a numeric ID supplied by the extension as the authority.
3. Expose a first set of **parameterless** command/activation actions, with a documented result distinguishing unknown, unavailable/disabled, rejected and queued/started outcomes.
4. Invoke the native tool-manager path from the editor's GUI thread and preserve its normal mouse position, action state, event ordering, cancellation and cleanup behavior.
5. Reject notification-only actions unless the KiCad service explicitly supports them. Do not invoke arbitrary notifications merely because they appear in the descriptor list.
6. Add typed parameter schemas for specific actions only when their semantics are audited. Do not pass an untyped `ki::any`, borrowed C++ object, arbitrary pointer or guessed byte blob across the extension boundary.
7. Keep action discovery independent from action invocation. An action can be discoverable but not appropriate to run in the current selection/tool/document state.

A native `TOOL_DISPATCHER` input adapter is still needed for operations whose semantics depend on physical pointer/key interaction. It should subscribe/translate native input rather than synthesize operating-system mouse or keyboard events. A command dispatcher and an interactive-input adapter are different capabilities.

### 4. Separate document-scoped commit and move service

Do not combine general action discovery with interactive placement. The Blocks placement use case needs a dedicated native transaction service.

A safe future service should create an opaque commit token tied to the exact editor frame and root document identity, then support operations such as:

- Begin a commit after validating a live primary editor and its current document UUID.
- Stage a native add/modify/remove using copied item UUID, runtime class, root document UUID and (for Eeschema) an unambiguous sheet-instance path. Resolve the native model object inside KiCad at stage time; do not accept native pointers.
- Invoke the native Eeschema move tool using the inserted facade, selected/reference item and native `SCH_COMMIT` only after a KiCad-owned adapter has validated how the move action consumes its input.
- PCB already has a typed KIAPI `InteractiveMoveItems` request on the board API-server handler path; it delegates to the existing `PCB_ACTIONS::move` tool and uses the handler's client-owned commit. Reusing this transaction from KUA requires a KiCad-owned in-process frame service or equivalent typed bridge to the native handler; KUA cannot call `API_HANDLER_BOARD` directly or pass a `COMMIT*` across its C ABI. The native move tool pushes on confirmation and rolls back on cancellation. Eeschema has no matching KIAPI move request in the current-master audit.
- Push once on confirmation, revert on Escape/cancel, and make the operation appear as one native undo step.
- Reject stale tokens, changed document identity, frame close/reset, mismatched sheet paths and reentrant/concurrent commits.
- Invalidate and release all outstanding commit tokens before document/frame teardown and KIFACE shutdown.

This is not a proposal to expose `SCH_COMMIT*` or `BOARD_COMMIT*` as C handles. The KUA token is only an identifier for state owned and executed entirely within the native host.

### 5. Acceptance tests

#### Action snapshot

- Run in a real Eeschema frame and a real PCB Editor frame after the native tool manager is initialized.
- Verify that the returned action count is nonzero and includes editor-specific action names; copy each action name and scalar metadata, and compare selected entries against the same native descriptors within the live smoke fixture.
- Verify name-buffer sizing, zero/undersized capacity, null output pointers, invalid frame, stale frame, off-GUI-thread and invalid index behavior. Invalid calls must leave all outputs unchanged.
- Verify no KUA API or extension can obtain or retain `TOOL_ACTION*`, `ACTION_MANAGER*` or `TOOL_MANAGER*` pointers.
- Verify editor reset/close and KIFACE shutdown reject subsequent calls cleanly.

#### Dispatch and transaction (future KiCad service)

- Exercise a parameterless action in each editor and compare it with the native menu/hotkey path.
- Verify unknown names, disabled actions, unsupported parameter types and wrong-editor actions are rejected without changing selection/document state.
- Exercise interactive start, pointer follow, native snapping, confirm, Escape rollback and cancellation.
- Verify one undo restores the complete operation; redo reapplies it; a second editor/document cannot consume the first editor's commit token.
- Attempt document change, frame close, reset, extension unload and reentrant action delivery during an active transaction. The native bridge must cancel/reject safely with no dangling items or callbacks.

Run the exact-source production KIFACE build and live Eeschema/PCB smoke, plus the Ubuntu/Windows/macOS adapter and C ABI checks. Discovery passing does not count as dispatch or commit acceptance.

### Pinned source references

- [KIFACE virtual action list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L255-L260)
- [KIFACE_BASE implementation of GetActions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiface_base.h#L115-L119)
- [Static ACTION_MANAGER action list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/action_manager.h#L189-L199)
- [Inline TOOL_ACTION name and hotkey getters](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_action.h#L328-L354)
- [Inline TOOL_ACTION IDs and custom UI-ID flag](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_action.h#L357-L383)
- [Inline activation/notification flags](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_action.h#L440-L456)
- [Inline TOOL_MANAGER::PostAPIAction and commit-ordering TODO](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_manager.h#L276-L285)
- [Non-inline doRunAction implementations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/tool/tool_manager.cpp#L297-L357)
- [Non-inline ACTION_MANAGER::GetActions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/tool/action_manager.cpp#L316-L320)
- [Inline TOOLS_HOLDER manager access](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tools_holder.h#L46-L53)
- [KUA production KIFACE GetActions forwarding](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_adapter.cpp#L80-L96)
- [KUA original KIFACE/module lifetime](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/extension_runtime.cpp#L20-L90)
- [Prior direct ACTION_MANAGER metadata attempt](https://github.com/Uhrendoktor/kicad-unstable-api/pull/30)

### Explicit status

- Action descriptors: **implemented and exact-source validated** through `ui_action_get_count` / `ui_action_get_descriptor`; see PR #94, the [C11 action inventory example](https://github.com/Uhrendoktor/kicad-unstable-api/tree/main/examples/c/action-inventory), and current pinned run #51764848557.
- KUA in-process action execution: **not implemented**. Current upstream master additionally registers a low-level, unstable `RunAction` command on the separate board-family API-server handler path (PCB and footprint editors, not Eeschema; not on the KIFACE internal route); the request schema explicitly warns that TOOL_ACTION names are not an API and may change or disappear. `PostAPIAction()` remains an inline wrapper around the non-exported `doRunAction()` implementation and carries KiCad's explicit commit/event-ordering TODO.
- Toolbar lookup/mutation: **not implemented**; copied action descriptor toolbar flags and icon IDs do not expose live toolbar objects or mutation.
- PCB interactive move: **native KIAPI request exists** (`InteractiveMoveItems`) on the board-family API-server handler path and owns the native move/commit flow, but KUA has no in-process wrapper. The command transfers ownership of the client's active commit to the move tool, which pushes on confirmation or rolls back on cancellation. Eeschema move/commit handoff still requires a KiCad-owned document-scoped service.


### Candidate-source re-verification (2026-12-25)

The action boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- `KIFACE::GetActions()` remains a virtual descriptor-discovery seam ([`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h#L261-L262)); `KIFACE_BASE::GetActions()` still appends `ACTION_MANAGER::GetActionList()` ([`include/kiface_base.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiface_base.h#L115-L119)). This does not grant extension ownership of `TOOL_ACTION*` or `ACTION_MANAGER*`; copy only the metadata that is safe to read at the exact pinned boundary.
- `TOOL_MANAGER::PostAPIAction()` remains inline but calls `doRunAction()` ([`include/tool/tool_manager.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L279-L285)). The implementation remains in `common/tool/tool_manager.cpp` ([string-action overload](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L298-L314), [typed-action overload](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L337-L357)), not an exported KIFACE dispatch service for a separately loaded KUA module.
- The new `KIFACE::HandleApiRequest()` / `KIWAY::ProcessApiRequest()` virtual route does not call `ACTION_MANAGER` or `TOOL_MANAGER`; it does not add parameter schemas, action invocation or transaction ownership. It therefore does not change the dispatch conclusion above.

This re-verification is source-level only. A KiCad-owned action-dispatch service and separate document-scoped interactive move/commit service remain required; no action execution capability is claimed in KUA.

The current KUA implementation demonstrates the descriptor-discovery slice only: on the exact current pin, the paired Eeschema/PCB smoke reports action counts 465/685 and `action_descriptor=1` in both editors. This does not imply ACTION_MANAGER-backed enabled-state queries, dispatch, toolbar discovery/mutation or native commit transactions.


### 7. Latest upstream-master re-verification (2026-12-25)

The production evidence and latest upstream source remain separate:

- **Accepted production pin used for KUA exact-source runtime validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This addendum is a source-only audit of upstream master. It is not evidence that KUA has built or live-tested that newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

#### 7.1 Board-family API-server action execution exists, but is deliberately not a stable action API

The latest source registers `RunAction` in `API_HANDLER_BOARD`, which is shared by both PCB and footprint editors ([registration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L65-L101), [base-class documentation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.h#L45-L56), [PCB inheritance](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.h#L54-L64), [footprint inheritance](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_footprint.h#L33-L38)). The `RunAction` schema explicitly warns that TOOL_ACTIONs are “specifically not an API”, action names may change or disappear, and the command is for low-level prototyping only ([schema and warning](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L124-L143)). The shared board handler checks for a live frame and busy state, then calls `toolManager()->RunAction( action, true )` and returns `RAS_OK` or `RAS_INVALID` ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L773-L791)).

This is a native board-family API-server command, not a KUA extension ABI or a promise of stable action identifiers/parameter schemas. The current Eeschema `API_HANDLER_SCH` registrations do not register `RunAction`; do not generalize this board-family handler to Eeschema or Symbol Editor. More importantly, this does not widen `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest`: the narrow in-process request hook still reaches only the internal allow-lists recorded in [the KIFACE boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary).

#### 7.2 PCB interactive move is a first-party board API-server command with explicit commit transfer semantics

The latest board command schema documents `InteractiveMoveItems` and states that it takes ownership of an active commit: the move tool pushes the commit when the user confirms the move, or rolls it back if the user cancels ([schema and ownership note](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/board/board_commands.proto#L692-L700)). `API_HANDLER_BOARD` registers the request ([registration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L92-L101)). Its handler requires an interactive frame, validates the board and busy state, resolves the requested item KIIDs, selects those items, obtains the current commit for the API client, and posts the native PCB move action with that commit ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L1340-L1380)).

This confirms that KiCad owns a typed PCB interactive-move transaction on the API-server path. It does **not** make a `COMMIT*` safe to expose across the KUA C ABI, nor does it provide an in-process extension route. The native `TOOL_MANAGER::PostAPIAction` still carries an explicit warning that interleaved user events can tangle commits and cause bad-pointer crashes ([current source comment](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/tool/tool_manager.h#L279-L290)). KUA must not call this method through an unexported implementation, borrow the server's client-owned commit, or reproduce its raw model-pointer flow.

#### 7.3 The handler registry is separate from the KIFACE internal request hook

The `RunAction` and `InteractiveMoveItems` registrations live in the normal `API_HANDLER_BOARD::m_handlers` map. Requests on the native API-server path are queued as wx events before `handleApiRequestString` dispatches through the registry ([event queue and registry dispatch](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_server.cpp#L254-L365)). `KIWAY::ProcessApiRequest` synchronously calls the target KIFACE's `HandleApiRequest` virtual ([in-process route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L860-L895)); the editor frame forwards to `HandleInternalApiRequest`, which does not consult the general handler registry. Eeschema and PCB internal allow-lists remain the limited ones documented in [the boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary).

Therefore the latest master changes the source-level description, not the KUA capability disposition:

- A low-level, unstable action-by-name command exists for board/footprint API-server clients, not Eeschema.
- A typed native PCB interactive move exists and correctly coordinates a client-owned commit on the board API-server path.
- Neither operation is registered on Eeschema's corresponding API-handler path or callable through the current KIFACE internal hook.
- KUA still needs a KiCad-owned, frame-scoped in-process dispatch/transaction service (or a deliberately designed transport binding) before exposing stable action execution or interactive move through its C ABI.

No KUA ABI, runtime behavior, fixtures, workflows, accepted source pin or root checklist item changes in this audit.

### 8. Current KiCad master re-verification — d51e9b (2026-12-25)

The previous source audit was pinned at **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. Current KiCad master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**; the accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from 0ddb266 to d51e9b is **three commits / 33 changed paths**:

- **f1071ac5732b8f95982ed0d2360ede483bc5fa6c** — removes orphaned tuning-pattern generators after their last member track is deleted; includes `pcbnew/board_commit.cpp`, generator/deletion code and the native board-commit QA test.
- **e3efa3e925e51ac46897204142e0c7146b124539** — resolves field text variables when opening datasheet/document URLs; changes field/property presentation paths.
- **d51e9b12d9b4faa595033c7013ee7b1300b05f2f** — marks PCB via-stack generators as requiring members.

The latter two changes do not touch action or move dispatch. Across the complete delta, the API command schemas, board/Eeschema API handlers, API-server dispatch, `KIWAY::ProcessApiRequest`, `TOOL_MANAGER` dispatch interface and Eeschema in-process request hook remain outside the changed path set.

#### 8.1 Existing board API-server dispatch remains separate from KUA

The current source still has the same division documented in section 7:

- Board/footprint API-server clients can invoke the low-level, explicitly unstable `RunAction` operation. It dispatches a named `TOOL_ACTION`; the schema warns that tool-action names are not a stable API contract.
- The typed `InteractiveMoveItems` board request still transfers ownership of its client commit to KiCad's move tool, which pushes on confirm or rolls back on cancel.
- The handlers remain registered in the normal board `API_HANDLER_BOARD` registry, while Eeschema's corresponding `API_HANDLER_SCH` handler set does not add a general action/move route.
- The in-process `KIFACE::HandleApiRequest` / `HandleInternalApiRequest` route remains distinct from the native API-server handler registry. `KIWAY::ProcessApiRequest` does not turn the socket-server registry into a general in-process extension service.

The latest source delta does not make the API-server commands a KUA extension API, export a safe `TOOL_MANAGER` bridge, or define a stable cross-editor action identifier/parameter contract.

#### 8.2 PCB transaction cleanup now explicitly covers member-dependent via stacks

The upstream transaction change is relevant to the commit boundary even though it does not add an extension dispatch route:

- `BOARD_COMMIT::Push()` retains the generic orphan-generator cleanup introduced by the earlier tuning-pattern fix: after the transaction applies its board changes, it removes generators for which `RequiresMembers()` is true and `GetItems()` is empty, subject to the generator not being in edit mode. The cleanup also updates native selection bookkeeping before removing the generator.
- Current `PCB_VIA_STACK` overrides `RequiresMembers()` to return true. Therefore deleting its final member via allows the same native commit cleanup to remove the now-orphaned via-stack generator.
- The latest `d51e9b` commit changes `pcbnew/generators/pcb_via_stack.h`; it does not change `pcbnew/board_commit.cpp` or the previously audited transaction algorithm.

This strengthens the reason not to expose or recreate `BOARD_COMMIT` from KUA. A future KUA transaction service must execute inside the owning editor/document and delegate push/revert/selection/generator cleanup to the native transaction implementation.

#### 8.3 Disposition

The current-master delta changes no KUA implementation boundary:

- Stable native action dispatch still needs a KiCad-owned, frame-scoped in-process service.
- Interactive move must retain native tool-manager semantics and editor-owned commit lifetime; raw commit pointers must not cross the C ABI.
- The new via-stack generator membership flag is consumed by native `BOARD_COMMIT::Push()`; it is not an invitation for KUA to implement a parallel cleanup path.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested KiCad master `d51e9b`.

### 9. Current KiCad master re-verification — PCB collision query API (c00f0ef, 2026-12-25)

The previous action/transaction audit ended at KiCad master **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. Current upstream source mirror master is **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from d51e9b to c00f0ef contains **five commits / 14 changed paths**:

- **776397ea8a85881c78ad2e02636e4bfade6c2fea** — adds the `CheckItemCollisions` request/response messages.
- **f4ce614a22e72311445df9dec15b0745fb252a7e** — adds the PCB handler and collision geometry implementation.
- **6af0d3630391f012a7826250661031a7ce2c1b43** — adds whole-board collision queries.
- **a9cc35604fa936c86be66c167831edb26044a42e** — avoids creating new board nets while deserializing proposed candidates.
- **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6** — rejects non-geometric item types and handles further collision-query edge cases.

The changed paths are limited to the board protobuf, PCB API handler/utility, DRC geometry/R-tree, PCB CMake registration and API tests. This is a new **PCB geometric collision-query capability on KiCad's native board API-server path**, not a generic action dispatcher or a new KUA extension entry point.

#### 9.1 Typed request and result contract

The new `CheckItemCollisions` protobuf command (`Since: 11.0`) carries a board document specifier and a batch of independent queries. Each query contains a `CollisionItem` source plus:

- an existing board item KIID or a proposed item packed in `google.protobuf.Any`; an optional container KIID supports proposed child items such as a pad inside a footprint;
- optional non-negative clearance in nanometers;
- at least one board layer;
- an optional list of target KIIDs. An empty list means all eligible existing board geometry; otherwise only the explicit targets are tested.

Each query returns its own status and collision list, preserving request order even when one query fails. A collision record contains the other item's KIID, optional parent-footprint KIID, board layer, actual geometric distance (excluding the requested clearance), and a geometric position. Whole-board results are grouped by requested layer order and sorted by item UUID within each layer; explicit-target results preserve the requested target order. Proposed candidates are each tested against existing board items, not against one another.

#### 9.2 Implementation is DRC/model geometry, not rendered visibility

The handler resolves existing KIID references or deserializes proposed values into detached `BOARD_ITEM` candidates. It validates types using `DRC_PROVIDER::IsGeometryItem()`, enumerates whole-board geometry through `DRC_PROVIDER::ForEachGeometryItem()`, and computes effective shapes through `GetEffectiveShape()` using a `DRC_RTREE` spatial index. Compound/subshape matches are collapsed so the result reports the minimum actual distance and corresponding position for each target.

This deliberately answers a model-geometry question. The request has no cursor/screen point, view handle, viewport or GAL layer-item query input. The returned distance/position describe shape collision geometry, not the topmost object at a mouse location. The narrow `PCB_FIELD::IsVisible()` check used to reject invisible text fields as explicit targets is a model-level field flag; it is not the private per-view `VIEW_ITEM_DATA::HIDDEN` state or a general rendered-visibility/occlusion predicate. No painter-order key is returned.

The upstream API tests cover existing and proposed tracks, footprint courtyards, batch error isolation, whole-board traversal, layer filtering, independent proposed candidates, minimum compound-shape distance, non-mutation for proposed candidates/new nets, non-geometric rejection and invisible-field filtering. These tests validate the upstream API-server implementation; they are not KUA extension live-load evidence.

#### 9.3 Registered on the board API server, absent from the in-process allow-list

`API_HANDLER_BOARD` registers `CheckItemCollisions` in its normal typed handler map ([registration](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_board.cpp#L64-L111)); the implementation lives in [`api_handler_board_collisions.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_board_collisions.cpp). The `PCB_EDIT_FRAME` constructs and registers its `API_HANDLER_PCB` with `Pgm().GetApiServer()` ([frame registration](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/pcb_edit_frame.cpp#L562-L570)).

This route remains separate from the KIFACE in-process hook. `PCB_EDIT_FRAME::HandleApiRequest()` forwards to `API_HANDLER_PCB::HandleInternalApiRequest()`; the latter explicitly unpacks only `GenerateNetlistRequest` and `RelinkFootprintsRequest`, then returns false for other request types ([internal allow-list](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_pcb.cpp#L252-L353)). `CheckItemCollisions` is registered in the API-server handler map, not in this internal allow-list.

The new command therefore cannot be treated as a KUA extension call or as evidence that the KIFACE request boundary has become a general dispatcher. KUA would still require an upstream-owned, frame-scoped in-process service or a deliberately designed transport binding before consuming it through its C ABI.

#### 9.4 Disposition

- The new board command is useful typed DRC/model geometry functionality and may provide a native collision primitive for future board-side services.
- It does not expose a generic `TOOL_MANAGER` action/toolbar dispatch service, a native interactive-move transaction handoff through KUA, or an ABI-safe `BOARD_COMMIT` operation.
- It does not provide point-based GAL picking, per-item rendered visibility, viewport clipping or actual painter-order/topmost identity.
- It does not change KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state.

This is source-only re-verification against KiCad master `c00f0ef`; it does not claim that KUA has built or live-tested that upstream revision.


### 10. Latest KiCad master delta — DRC exclusion marker restoration (b720909, 2026-12-25)

The collision-query source audit above is pinned to KiCad master **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6**. Current source-mirror master has advanced to **b720909b6cf1e733af35e37b4d6fc0b513bb8731**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from c00f0ef to b720909 contains **five commits / nine changed paths**:

- **6215791ea05a7bbf2da45a9db92dd4daa6943b4f** — skips 3D viewer plugs for holes without machining.
- **e50cb19c08df241172a390c76ebb6fcd1e47866f** — adjusts Windows 3D preview lighting for off-axis cameras.
- **2fd7535767fbf92ee744cee4e6a85a2977c9a635** — keeps the through-hole size summary visible in PCB Calculator.
- **21e3c0d73faa2f6171da53b145def60017f4b3e6** — removes Barcode from the default PCB editor right toolbar.
- **b720909b6cf1e733af35e37b4d6fc0b513bb8731** — preserves every associated item UUID when restoring a DRC exclusion marker.

#### 10.1 DRC exclusion fix

The DRC-related change modifies only `pcbnew/pcb_marker.cpp` and adds `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp` coverage. Previously, `PCB_MARKER::FromProto()` read the first four item identifiers through four fixed accessors; the current implementation iterates all repeated `DrcMarker.items` and passes the complete vector to `DRC_ITEM::SetItems()`.

The regression test constructs an unconnected-item DRC marker with more than four associated item UUIDs and verifies the marker survives exclusion serialization/restoration with all item associations intact. This is a DRC marker/exclusion persistence correction, not a change to the collision-query shape index or API route.

#### 10.2 Collision and dispatch boundary unchanged

None of the nine changed upstream paths includes:

- `api/proto/board/board_commands.proto` or `pcbnew/api/api_handler_board_collisions.cpp`;
- `pcbnew/api/api_handler_board.cpp`, `pcbnew/api/api_handler_pcb.cpp` or `pcbnew/pcb_edit_frame.cpp`;
- `pcbnew/drc/drc_provider.cpp` or `pcbnew/drc/drc_rtree.h`;
- `common/view/view.cpp`, GAL renderer/draw-priority code or editor point-selection collectors.

Thus the `CheckItemCollisions` request/result contract and its registration on the typed `API_HANDLER_BOARD` / `KICAD_API_SERVER` route remain as described in section 9. The PCB in-process `API_HANDLER_PCB::HandleInternalApiRequest()` allow-list remains limited to `GenerateNetlistRequest` and `RelinkFootprintsRequest`; the collision request is not an in-process KUA service. No cursor-point, viewport, hidden-view-state or painter-order/topmost result has been introduced.

This is source-only re-verification of KiCad master `b720909`. It changes no KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested that upstream revision.


### 11. Current KiCad master re-verification — d51e9b to b720909 (2026-12-26)

The previous action/transaction re-verification ended at KiCad master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The current `KiCad/kicad-source-mirror` master is `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact upstream comparison is [d51e9b...b720909](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731): **ten commits / 22 changed paths**. The commits add PCB collision-query messages and handler/edge-case coverage, update 3D preview rendering, adjust PCB Calculator layout, remove Barcode from the default PCB right toolbar, and preserve all item UUIDs when restoring DRC exclusion markers.

#### 11.1 The new board handler is a typed collision query, not action dispatch

The only changed action-dispatch-adjacent source file is `pcbnew/api/api_handler_board.cpp`. Its change registers `CheckItemCollisions` with `handleCheckItemCollisions` in the normal board API-server handler map. The implementation is the new `pcbnew/api/api_handler_board_collisions.cpp`; it performs typed PCB geometry queries. This is not a general action dispatcher and does not add a KUA extension entry point.

The change does **not** touch `pcbnew/api/api_handler_pcb.cpp`, where the PCB KIFACE internal request allow-list remains limited to `GenerateNetlistRequest` and `RelinkFootprintsRequest`. It also does not change `common/kiway.cpp` or the KIFACE in-process request hook. The new collision command therefore remains on the native board API-server path and is not in the KIFACE in-process allow-list.

#### 11.2 The toolbar change is only a default-layout edit

The sole toolbar-source change is in `pcbnew/toolbars_pcb_editor.cpp`: `PCB_EDIT_TOOLBAR_SETTINGS::DefaultToolbarConfiguration()` no longer appends `PCB_ACTIONS::placeBarcode` to the default right toolbar. This is a default configuration edit, not a toolbar-mutation service. It does not add a toolbar-mutation API for extensions and does not establish programmatic toolbar ownership or update semantics.

#### 11.3 Dispatch and transaction implementation files are unchanged

None of the 22 changed paths includes `include/tool/tool_manager.h`, `common/tool/tool_manager.cpp`, `include/kiway.h`, `include/kiface_base.h`, `common/kiway.cpp`, `common/api/api_server.cpp`, `pcbnew/api/api_handler_pcb.cpp`, `eeschema/api/api_handler_sch.cpp`, `pcbnew/board_commit.cpp`, or `eeschema/sch_commit.cpp`. The inline `TOOL_MANAGER::PostAPIAction()` boundary and its non-exported `doRunAction()` implementation are unchanged. The native `RunAction` and `InteractiveMoveItems` requests remain distinct board-family API-server operations; this delta does not add a frame-scoped in-process dispatch bridge, stable cross-editor action parameters, or a native commit service for KUA.

The Barcode default-toolbar change and the `CheckItemCollisions` handler registration do not alter the earlier conclusion: action discovery is implemented, but stable action execution, toolbar mutation, Eeschema move/commit handoff, and ABI-safe native transaction ownership still require a KiCad-owned in-process service.

This is source-only re-verification against KiCad master `b720909`. It changes no KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested KiCad master `b720909`.


### Current KiCad master delta re-audit — 2026-12-26

KiCad master advanced 23 commits and 45 changed paths from the prior reviewed source head `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` to `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`. The Eeschema changes relevant to move/commit behavior are implementation-level corrections:

- `eeschema/tools/sch_edit_tool.cpp` adds private helpers to flatten selected groups, collect sheet-pin no-connects and choose grid-aware transform centers. Rotate/mirror behavior for groups, sheets and connectable members changes; no new KIFACE or extension service is declared.
- `eeschema/tools/sch_move_tool.cpp` temporarily marks group members while collecting drag attachments, restores their prior selection/endpoint flags, and avoids treating a wire inside a moving group as a fixed attachment. It also updates the reference point when a group starts moving without mouse warp.
- `eeschema/tools/sch_line_wire_bus_tool.cpp` factors group-member collection and uses per-item connection-point bounds when trimming overlapping wires and adding junctions.
- `eeschema/bus-wire-junction.cpp` avoids splitting at an existing endpoint and deletes a transient segment when the commit no longer owns it.
- `eeschema/tools/sch_selection_tool.cpp` avoids exiting group edit when a dragged item is selected.
- `eeschema/sch_sheet.cpp` tightens the sheet-pin/no-connect overlap query to require an exact position match.

These changes use the existing internal `SCH_COMMIT` and `TOOL_MANAGER` machinery. The interval does not change `eeschema/sch_commit.h`, `eeschema/sch_commit.cpp`, `include/tool/tool_manager.h`, `common/tool/tool_manager.cpp`, `include/kiway.h`, `include/kiface_base.h`, `common/kiway.cpp`, or the KIFACE/API-server request handlers. The added helpers are file-local; they do not expose a stable action dispatcher, a frame-scoped move/commit service, or a new C/KIFACE extension entry point.

The separate `common/local_history.cpp` changes in this interval improve background snapshot failure handling, lost-HEAD detection, project-path handling and notifications. That Git-backed autosave/history behavior is not the interactive schematic `SCH_COMMIT` undo/redo handoff and does not provide an extension transaction API.

**Conclusion unchanged:** action descriptor discovery remains implemented, but stable in-process action execution and undoable interactive move/commit handoff still require a KiCad-owned service with explicit stable parameters and document/frame lifetime rules. This is a source-only master re-audit, not production-pin or live-editor validation; it adds no KUA capability and changes no root #3 / consumer #31 acceptance state.

---

<a id="native-document-operations-project-state-and-analysis-dispatch-boundary"></a>

## Native document operations, project state and analysis dispatch boundary

**Status:** pinned-source audit and upstream integration proposal. This document does not add a KUA C ABI or change the native C++ implementation.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400) for the original common KIAPI handler inventory. The current production live-editor workflow now pins accepted source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); the newer KIFACE request seam is re-audited below against that pin.  
**Scope:** issue #3 document/object, project settings, library and transaction/analysis operations; issue #31 Symbol Editor load/save and document operations.

### Executive summary

KiCad already implements much of the behavior these roadmap bullets ask KUA to expose. The native KIAPI has typed editor handlers for document create/update/delete, begin/end commit, schematic netlist retrieval, ERC/DRC tasks, and Symbol Editor open/save/revert operations. These handlers already perform document validation, busy checks, native transaction ownership, library permission checks, async task scheduling and command-specific error reporting.

The accepted KiCad production source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23) includes `KIFACE::HandleApiRequest` and `KIWAY::ProcessApiRequest`, and the merged KUA production adapter forwards the virtual to the original editor KIFACE. This is a real synchronous in-process KIFACE-to-KIFACE hook, but it is **not** a generic route to the socket server's registered handler set. Eeschema and PCB Editor still forward only a small private cross-face request subset, select their primary editor frame or one headless document handler, do not marshal to the GUI thread, and do not route to the live Symbol Editor. The paired production run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) accepts the pinned build/load/live-smoke/lifecycle path; it did not invoke this internal request route. The source-level call-path audit is in [`docs/native-integration-boundaries.md#kiface-internal-api-request-boundary`](native-integration-boundaries.md#kiface-internal-api-request-boundary).

The missing boundary is not another implementation of `SCH_COMMIT`, `BOARD_COMMIT`, ERC, DRC or symbol/footprint IO inside KUA. The concrete editor handlers and per-editor library adapters remain compiled into the Eeschema/PCB KIFACE modules. The forwarded virtual provides a limited internal request seam, not a public extension service that selects an arbitrary live frame and dispatches to its registered KIAPI handlers. A KiCad-owned in-process frame/document dispatch service remains the upstream dependency.
**Recommended next integration:** add a KiCad-owned, in-process, frame/document-scoped dispatch service which routes value-only, typed requests into the already-registered native editor KIAPI handlers on the owning GUI thread and returns value-only responses. KUA can then wrap a small, versioned subset in its C ABI. Do not expose a generic raw protobuf tunnel, make a local API socket the implicit extension boundary, or pass raw native C++ objects across the ABI.

### 1. What is already public, and what is not

#### 1.1 Exported common foundations

The pinned source contains several useful common interfaces:

- [`SETTINGS_MANAGER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/settings/settings_manager.h#L47-L60) is exported from kicommon. It can load/unload projects, enumerate open projects and retrieve the loaded common settings. It is the project manager, not a safe C ABI for exposing arbitrary settings object graphs.
- [`PROJECT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project.h#L62-L85) is exported. Its header explicitly says the neutral program top is not linked to subsidiary DSOs and therefore functions on that interface must be virtual. `GetProjectFile()` and `GetLocalSettings()` are virtual project-owned accessors.
- [`PROJECT_FILE`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/project_file.h#L94-L125) is exported and owns persistent project settings. Its public data includes schematic ERC/schematic settings, optional board design settings, net settings and component-class settings. Those values do not all have the same lifetime: schematic settings are managed by SCHEMATIC, and board settings may be null until PCB Editor loads a board.
- [`NET_SETTINGS`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/project/net_settings.h#L52-L120) is exported and exposes netclass/assignment state through C++ containers and shared pointers. Exporting the class does not make those C++ containers a stable extension ABI.
- [`LIBRARY_MANAGER` and `LIBRARY_MANAGER_ADAPTER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_manager.h#L105-L157) are exported common classes. The base adapter exposes library-table metadata such as global/project tables, rows, nicknames and descriptions. [`LIBRARY_TABLE` and `LIBRARY_TABLE_ROW`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/libraries/library_table.h#L85-L100) are also exported value/configuration models.
- [`API_HANDLER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler.h#L58-L82), [`KICAD_API_SERVER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_server.h#L55-L83) and [`KICAD_API_CLIENT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_client.h#L34-L56) are exported common API infrastructure.

These are useful native foundations. They do not expose a blanket safe C interface to project settings, libraries, handlers, document transactions or analysis task objects.

#### 1.2 Editor implementations remain KIFACE-private

The following concrete types are not declared with the common shared-library export annotation:

- `API_HANDLER_EDITOR` in `include/api/api_handler_editor.h`;
- `API_HANDLER_SCH` in `eeschema/api/api_handler_sch.h`;
- `API_HANDLER_PCB` in `pcbnew/api/api_handler_pcb.h`;
- `API_HANDLER_SYMBOL` in `eeschema/api/api_handler_symbol.h`;
- `SCH_COMMIT` and `BOARD_COMMIT`;
- `SYMBOL_LIBRARY_ADAPTER` and `FOOTPRINT_LIBRARY_ADAPTER`.

Their implementation sources are part of the Eeschema or PCB Editor KIFACE source lists, rather than a common exported library: [Eeschema CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/CMakeLists.txt#L545-L565) and [PCB Editor CMake source list](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/CMakeLists.txt#L502-L522). A matching header declaration is not evidence that an extension can dynamically link an out-of-line editor implementation symbol.

#### 1.3 Why the exported API server is not itself a generic in-process bridge

`KICAD_API_SERVER` publicly exposes `RegisterHandler(API_HANDLER*)` and `DeregisterHandler(API_HANDLER*)`. It documents that handlers are non-owned and must be deregistered before destruction. Internally, the server stores a private set of handler pointers and dispatches incoming socket requests to them. The server constructor auto-starts only when the user's `api.enable_server` preference is enabled.

`API_HANDLER::Handle(ApiRequest&)` is public on the exported base class, but an extension does not receive the private `API_HANDLER_SCH`, `API_HANDLER_PCB` or `API_HANDLER_SYMBOL` object associated with the target editor frame. `KICAD_API_CLIENT` can send a request through the local IPC socket, but that is still IPC and depends on the API server being enabled and running. It is not a deterministic in-process C ABI service.

The later `KIFACE::HandleApiRequest` hook described in [the source addendum](native-integration-boundaries.md#kiface-internal-api-request-boundary) is a limited cross-face route, but it does not dispatch through this registry and does not select an arbitrary frame or Symbol Editor. A general extension boundary still needs to be added by KiCad: provide an in-process dispatch service which targets the registered handler for a specified live frame/document, marshals work to the owning GUI thread, and returns a copied value response. It must not expose the handler pointer or native object to the extension.

#### 1.4 `KIFACE::HandleApiRequest` is not a general KIAPI dispatch bridge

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

### 2. Existing native operations to reuse

#### 2.1 Document mutation already uses native transactions

The common `API_HANDLER_EDITOR` registers `BeginCommit`, `EndCommit`, `CreateItems`, `UpdateItems` and `DeleteItems`. Its implementation validates the document header and busy state, creates a concrete editor commit, stores it in a per-client map, returns an opaque commit KIID, and stages item mutations inside that owned commit. On `CMA_COMMIT` it checks the ID, pushes the native commit and removes the active-client entry; on `CMA_DROP` it reverts the commit and removes the entry.

See [`API_HANDLER_EDITOR`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_handler_editor.h#L43-L114), [begin/end implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L37-L190) and [the KIAPI command definitions](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L135-L190).

The concrete commit classes remain editor-private:

- [`SCH_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_commit.h#L53-L75) stages schematic items and owns schematic-specific connectivity/undo behavior. Its header warns that staged edits invalidate the connectivity facade until the commit ends in Push/Revert or the caller explicitly recalculates.
- [`BOARD_COMMIT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/board_commit.h#L44-L72) stages board items and owns PCB-specific undo/commit behavior.

KUA should reuse this transaction engine through the editor handler. It should not construct either commit class itself, retain a `COMMIT*`, or let callers sequence native Stage/Push/Revert calls. The service should issue a KUA-owned transaction token bound to the extension owner, frame handle, document identity and document generation. It should automatically drop an outstanding transaction on extension unload, editor close or document switch.

The existing KIAPI client-name key is not a sufficient KUA lifetime owner by itself: multiple plugins must not accidentally share one transaction identity. A KiCad-owned bridge should scope the underlying API client identity/token to the KUA extension owner and frame.

#### 2.2 Document/object reads and schematic hierarchy are already typed, but not yet wrapped by KUA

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

##### Existing Eeschema path-based navigation action

The pinned Eeschema source already registers a native action for an explicit full sheet path; the missing piece is a safe frame-scoped KUA request bridge, not a new navigation implementation:

- `SCH_ACTIONS::changeSheet` is registered as `eeschema.NavigateTool.changeSheet`, with the UI description “Change to provided sheet's contents in the schematic editor”: [sch_actions.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_actions.cpp#L1646-L1651).
- The public `SCH_NAVIGATE_TOOL::ChangeSheet(TOOL_EVENT)` handler reads the event's exact `SCH_SHEET_PATH*` parameter and delegates to private `changeSheet(const SCH_SHEET_PATH&)`: [sch_navigate_tool.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.h#L34-L95), [sch_navigate_tool.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L236-L244).
- The native helper cancels interactive editing, clears selection, saves the old screen zoom, pushes the target path into navigation history, clears focus, changes the current sheet and reloads the destination screen: [sch_navigate_tool.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322). `DisplayCurrentSheet()` also clears selection, resets tools, refreshes sheet references/dangling ends and redraws: [sch_edit_frame.cpp](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L2578-L2600).

A KiCad-owned Eeschema frame service can therefore validate the supplied full path against the active root schematic and native sheet-instance hierarchy, construct a service-owned `SCH_SHEET_PATH`, then call the existing typed overload `TOOL_MANAGER::RunAction(SCH_ACTIONS::changeSheet, &path)` synchronously. The pinned `RunAction(const TOOL_ACTION&, T)` overload is explicitly immediate and requires an exact parameter-type match: [tool_manager.h](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L162-L180). This keeps the raw `SCH_SHEET_PATH*` inside the host and alive throughout the event handler; do not use deferred `PostAction` with a pointer to a local path. The bridge should report the resulting current full path and reject invalid, stale, foreign-document or non-canonical paths before dispatch.

Prefer this native action over calling `SCH_EDIT_FRAME::SetCurrentSheet()` directly when a user-visible navigation request is intended: the action maintains history and applies the editor's cancel-interactive/selection/focus/zoom lifecycle. Its side effects are intentional. Navigation acceptance should require the requested path and the documented selection/tool reset/history/zoom behavior; it must not reuse the non-mutating postconditions of #143's read-only item lookup.

No KUA sheet-navigation operation is implemented by this source audit. The upstream frame-scoped typed request bridge remains required; the existing internal action is the operation to call once that bridge validates the full path and editor identity.

#### 2.3 Native item HitTest and PCB InteractiveMoveItems already exist, but their scope is narrower than KUA needs

Two existing KIAPI operations are relevant to the #3/#31 tool and canvas bullets:

- **`HitTest` is an item-specific geometry query.** The inherited `API_HANDLER_EDITOR` handler validates an `ItemHeader` and document, checks the editor busy state, resolves the supplied item KIID, converts the point/tolerance from nanometers to the editor's IU scale, and calls that single `EDA_ITEM::HitTest()`. It returns `HTR_HIT` or `HTR_NO_HIT`. This is useful after a candidate item identity is already known; it does not find candidates from a canvas point, enumerate the spatial `VIEW::Query()` results, filter hidden items or choose the topmost item by native draw order. It therefore does not close the GAL hit-test gap described in [the native GAL hit-test audit](native-ui-platform-audits.md#native-gal-item-hit-test-and-hover-contract).
- **PCB Editor has a typed interactive-move request.** `API_HANDLER_BOARD::handleInteractiveMoveItems()` validates the board document and busy state, resolves the supplied item KIIDs, builds the native PCB selection, sets the selection reference point, then calls `PostAPIAction(PCB_ACTIONS::move, commit)` using the active client commit. The `InteractiveMoveItems` schema explicitly says the native move tool owns the active commit: user confirmation pushes it; cancellation rolls it back. The command returns an `Empty` result and delegates cursor/snap/confirm/Escape/undo behavior to the native PCB tool. This is a reusable native KIAPI route, not a KUA C ABI and not a safe reason to call `TOOL_MANAGER` or pass `COMMIT*` through an extension.
- **No matching Eeschema request is registered in the pinned KIAPI surface.** Eeschema has the native `SCH_ACTIONS::move` tool and its normal tool/commit flows, but `API_HANDLER_SCH` does not register a symmetric `InteractiveMoveItems` request. The KUA design should use a KiCad-owned editor dispatch/commit service for the schematic path rather than pretend that PCB's request applies to both editors.

KUA therefore has two distinct remaining tasks: map the existing one-item `HitTest` and PCB `InteractiveMoveItems` value requests through an in-process dispatch seam where useful, and keep the GAL candidate/hover/topmost hit-test helper and the Eeschema move/commit handoff as separate upstream requirements.

Pinned implementations: [common editor HitTest handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_handler_editor.cpp#L338-L390), [HitTest request/response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L422-L444), [PCB InteractiveMoveItems handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_board.cpp#L1318-L1359) and [its commit-ownership contract](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/board/board_commands.proto#L675-L696).

#### 2.4 Netlist, ERC and DRC already have typed native requests

- Eeschema registers [`GetSchematicNetlist`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L180-L190). Its request is project/schematic-scoped and returns a value response containing schematic net data. See [the protobuf request/response](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_commands.proto#L35-L62).
- Eeschema registers `StartErcTask` and `GetErcTaskResult`. Start validates the document, checks the busy state and returns an asynchronous task token; result polling returns busy while the task is running, an error for failed/cancelled/unknown tasks, and typed violations when complete. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch_tasks.cpp#L197-L272) and [ERC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/schematic/schematic_tasks.proto#L30-L76).
- PCB Editor registers `StartDrcTask` and `GetDrcTaskResult`. The start request includes `report_all_track_errors`, `test_schematic_parity` and `require_zones_filled`; it returns a token and the result handler has equivalent running/failed/completed semantics. See [the handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb_tasks.cpp#L583-L672) and [DRC task messages](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/board/board_tasks.proto#L42-L92).

The KUA bridge should preserve async task tokens and status semantics instead of blocking the GUI thread until analysis completes. It should return copied results/violations and owner-scoped task handles, and cancel/revoke them safely on unload or editor shutdown where the underlying scheduler supports cancellation.

#### 2.5 Project settings: access exists, but it is not a generic extension schema

`SETTINGS_MANAGER` and `PROJECT` provide exported project lifetime/access. `PROJECT_FILE` exposes project-owned settings including `m_ErcSettings`, `m_SchematicSettings`, `m_BoardSettings` and `m_NetSettings`. The source comments state that schematic settings are lifecycle-managed by SCHEMATIC and that `m_BoardSettings` may be null until PCB Editor loads a board. `NET_SETTINGS` has exported C++ methods for reading/writing netclass maps and assignments.

There are also already-registered, typed common KIAPI operations for a bounded subset of project state. `API_HANDLER_COMMON` registers `GetNetClasses` / `SetNetClasses`, `GetNetClassAssignments` / `SetNetClassAssignments`, and `GetTextVariables` / `SetTextVariables`. The netclass setters validate values and request a net-settings refresh; the text-variable setter validates the project and reports a project-save failure. The common handler also delegates `OpenDocument`, `CreateDocument`, `CloseDocument` and `CloseAllDocuments` through callbacks supplied by the active KiCad mode; these commands can return `AS_UNIMPLEMENTED` when the callback is not available. On the editor side, `API_HANDLER_EDITOR` exposes title-block and modified-state operations, while Eeschema/PCB handlers supply their own page-settings operations.

This means that selected project settings and document lifecycle commands already have KIAPI request/response contracts. KUA still lacks a native in-process route and copied C DTO wrappers for them. The available commands are deliberately specific; they do not expose every nested project setting or turn the settings object graph into a generic extension schema.

The extension ABI must not expose `PROJECT_FILE*`, `SCHEMATIC_SETTINGS*`, `BOARD_DESIGN_SETTINGS*`, `NET_SETTINGS*`, shared pointers, raw parameter objects or arbitrary JSON-settings keys. Those objects have different ownership/lifetime rules and can change across KiCad versions.

A first settings slice should be explicit and typed: select a documented subset of settings, return copied scalar/string/list snapshots, and expose narrowly scoped setters which validate the owning project and persist through the native settings owner. Do not promise a generic get/set path for every `NESTED_SETTINGS` member. Board-only settings must return a clear unavailable/not-loaded result when no board settings object exists.

#### 2.6 Library metadata and library content are different boundaries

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

#### 2.7 Symbol Editor load/save already has a response-bearing KIAPI handler

An important distinction from the legacy `MAIL_SCH_EDIT_LIBID` path: the Symbol Editor also constructs and registers an internal `API_HANDLER_SYMBOL` on `KICAD_API_SERVER`. It registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`.

The pinned `OpenLibraryItem` handler checks the document type, unpacks and validates the requested `LIB_ID`, calls `SYMBOL_EDITOR_CONTEXT::LoadSymbol()` and returns an error response if loading fails. `SaveDocument` validates the current Symbol Editor document and busy state, calls `SYMBOL_EDITOR_CONTEXT::SaveSymbol()`, and returns an error if the symbol has no library or the save fails (including read-only library cases). `SaveCopyOfDocument` and `RevertDocument` are also explicit request handlers.

See [`API_HANDLER_SYMBOL`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284), [`SYMBOL_EDITOR_CONTEXT`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130) and [the `OpenLibraryItem` request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52).

This is already a response-bearing native API path, so the KUA design should reuse it. The remaining blocker is that `API_HANDLER_SYMBOL` is an editor-KIFACE implementation class and the current `KICAD_API_SERVER` exposes socket dispatch, not a public in-process dispatch method to an extension. The legacy `MAIL_SCH_EDIT_LIBID` receiver still discards `LoadSymbol()`'s bool; it must not be used as if it returned load confirmation. The existing KIAPI handler removes the need to change that legacy mail path for the first KUA load/save bridge. The PCB Footprint Editor has a parallel `API_HANDLER_FOOTPRINT` with result-bearing open/save/save-copy/revert handlers; the same frame-scoped dispatch requirement applies there.

### 3. Recommended in-process dispatch boundary

Add a KiCad-owned service associated with a live primary editor frame (and a Symbol Editor player where applicable). It should invoke the native registered handler for that frame, or route a narrow typed operation to the equivalent frame context. It should not return the handler pointer to KUA.

A viable service contract needs these properties:

1. **Frame/document scope:** every request carries a KUA opaque frame handle plus document identity/generation. The host resolves the owning KIWAY/editor service and rejects stale, non-primary, mismatched-project or closed-document handles.
2. **GUI-thread dispatch:** native editor handlers and wxWidgets operations execute on the owning frame's GUI thread. Background ERC/DRC tasks keep their native scheduler behavior and return task tokens rather than blocking.
3. **Value-only request/response:** protobuf/Any and KiCad C++ types remain inside the host. The extension sees the KUA versioned C ABI, fixed-width values, UTF-8 buffers and copied result structs only.
4. **Existing semantics:** preserve document validation, busy checks, commit/undo behavior, library permissions, native preferences, task errors and command-specific return statuses. A wrapper must not reimplement these rules in KUA.
5. **Explicit ownership:** commit and task tokens are owned by extension + frame + document generation; extension unload or frame/document close drops or revokes the associated tokens. No raw native commit/task/library/document pointer crosses the ABI.
6. **No preference-dependent IPC:** do not make a KUA in-process binding depend on `api.enable_server` or a local socket. A socket client remains useful for external KIAPI clients, but it is not the in-process extension service.

Implementation options for KiCad are a public in-process dispatch entry point on the API server with explicit frame/document targeting, or a KIFACE/editor-owned virtual service which forwards to the existing frame-bound handler. The API server currently has a private handler set and no public direct-dispatch function; whichever option is chosen must preserve multiple editor/player contexts and avoid choosing an arbitrary handler by message type alone.

### 4. Suggested KUA slices after the upstream seam exists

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

### 5. Acceptance tests before closing the related issue bullets

#### Transactions and documents

- Run CRUD and multi-operation sequences in both Eeschema and PCB Editor inside a single native commit; confirm one undo restores the entire operation and redo reapplies it.
- Drop a commit and verify no item or document-modified state changes; commit another and verify modified state and undo history.
- Reject duplicate BeginCommit, wrong/stale commit token, extension-owner mismatch, frame mismatch, document/sheet mismatch, busy editor and editor/frame shutdown with no partial mutation.
- Exercise root-sheet and hierarchical-sheet identities separately; exercise root BOARD and child board item identities.

#### Project and libraries

- Query project settings before/after a project switch; reject stale project handles and board settings that are not loaded.
- Enumerate global and project library tables and return copied metadata only.
- Load an existing symbol and footprint by `LIB_ID`; test missing nickname/item, malformed ID, read-only library, overwrite=false/skip, save failure and stable identity after reload.
- Verify library metadata edits and content edits report their distinct persistence outcomes.

#### Analysis jobs and Symbol Editor

- Fetch schematic netlist from a real multi-sheet design and verify stable copied sheet-instance paths.
- Start ERC and DRC, poll running/completed/failed states, check error results and revoke/cancel outstanding task handles when supported at teardown.
- Open a specific Symbol Editor library item through the existing KIAPI handler and verify the loaded identity; verify invalid/missing ID errors.
- Save writable and read-only symbols, save a new copy, revert changes, and distinguish command success from later document-saved/changed notifications.
- Repeat with two project/KIWAY contexts and confirm no frame, project, commit, task or library handle crosses contexts.

### Explicit status

- Existing native KIAPI operations: **present in KiCad** for typed document item reads/ID lookup, schematic hierarchy and netlist, per-item geometry HitTest, PCB InteractiveMoveItems, document CRUD/commit, selected project settings, library names/status/content reads, ERC/DRC and Symbol/Footprint Editor open/save/revert.
- Native behavior not yet represented by a KUA wrapper: broad item/hierarchy DTOs, project settings/text variables, library browsing/content reads, PCB interactive move, and single-item HitTest.
- Remaining native gaps: a GAL-wide candidate/hover/topmost hit-test service; a symmetric Eeschema interactive-move KIAPI operation; and a frame/document-scoped in-process dispatch route to the existing editor-owned handlers.
- Native transaction/analysis ownership and lifecycle wrappers: **not implemented**; the typed KIAPI handlers own their current tokens/commits and KUA still needs an extension-owner/document-generation scope.
- No implementation checklist item is marked complete by this source audit.
- This is a source-boundary/design audit only. It does not mark any implementation checkbox in #3 or #31 complete.

### Pinned source references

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


### Accepted-source re-verification (2026-12-25)

The command inventory and dispatch boundary above were rechecked against the accepted production KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now used by main and the exact-source live-editor workflow after PR #149 merged. The shared/common handler, editor base handler, Eeschema, PCB Editor, Symbol Editor and task-handler registration lists were compared with the original audited source `b7066f886375b186ca8fa469de3a6382f6bba400`.

#### Registered handler inventory remains broader than the in-process KIFACE route

The native handler registry still provides these categories:

- **Common/project:** version/path queries; get/set net classes and assignments; text-variable operations; plugin-settings path; document open/create/close operations; task-status polling. See [`API_HANDLER_COMMON` registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_common.cpp#L48-L82).
- **Common editor/document:** begin/end commit; create/update/delete items; item-specific hit test; modified-state query; title-block get/set. See [`API_HANDLER_EDITOR`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_handler_editor.cpp#L32-L47).
- **Eeschema:** open/save/copy/revert documents, get items/by ID, selection and focus operations, schematic hierarchy/netlist, page settings, export jobs, variants, symbol placement and asynchronous ERC tasks. See [`API_HANDLER_SCH`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L139-L210) and [ERC task handlers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch_tasks.cpp#L197-L272).
- **PCB Editor:** document/item operations, board design/custom rules, embedded files, board origin/layers, nets and connectivity, zone refill, netlist import, page/plot/appearance settings, variants, export jobs and asynchronous DRC tasks. See [`API_HANDLER_PCB`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L131-L240) and [DRC task handlers](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb_tasks.cpp#L586-L617).
- **Symbol Editor:** open library item, list/open document state, save/save-copy/revert, and item/by-ID queries. See [`API_HANDLER_SYMBOL`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L60-L80).

Two cross-editor annotation commands are now additionally registered compared with the older source audit: Eeschema's `UpdateSchematicFromBoard` and PCB Editor's `UpdateBoardFromSchematic` ([Eeschema registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L184-L190), [PCB registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L162-L166)). These extend the registered KIAPI surface but do not change the KIFACE request hook's own narrow allow-list.

#### The KIFACE internal route remains a strict subset

At this candidate revision, [Eeschema's `HandleInternalApiRequest`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_sch.cpp#L214-L273) still parses only `GenerateNetlistRequest`. [PCB Editor's counterpart](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/api/api_handler_pcb.cpp#L252-L353) still accepts only `GenerateNetlistRequest` and `RelinkFootprintsRequest`. The two new back-annotation registrations above, the generic common/editor registrations, the ERC/DRC task handlers and the separate Symbol Editor handler are not routed by these internal methods.

This confirms the distinction remains material for root issue #3: KiCad has substantial typed native behavior, but the currently forwarded KIFACE virtual does not dispatch to the generic per-frame handler registry. KUA's exact production build/live smoke is accepted on this pin, but the internal request call itself has not been functionally exercised by KUA. A KiCad-owned in-process frame/document dispatch service—with explicit editor/player selection, GUI-thread marshaling, busy/reentrancy and shutdown semantics, and copied response DTOs—remains the upstream dependency. This addendum is source audit only; it does not mark a document, transaction, library, analysis or dispatch API as implemented.


### Latest KiCad master delta re-verification — PCB commit semantics (2026-12-25)

The KiCad source mirror advanced one commit beyond the preceding master audit: [f1071ac5732b8f95982ed0d2360ede483bc5fa6c](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c), parent [0ddb26684c89ade26b0667bcb0920ddc01bd20d7](https://github.com/KiCad/kicad-source-mirror/commit/0ddb26684c89ade26b0667bcb0920ddc01bd20d7). The complete GitHub compare reports exactly six changed files, all in PCB generator/commit handling and its QA tests: pcbnew/board_commit.cpp, pcbnew/dialogs/dialog_global_deletion.cpp, pcbnew/generators/pcb_tuning_pattern.cpp, pcbnew/generators/pcb_tuning_pattern.h, pcbnew/pcb_generator.h, and qa/tests/pcbnew/test_board_commit.cpp ([compare](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c)).

#### What changed inside the native PCB transaction

BOARD_COMMIT::Push() now checks board generators in the PCB board-editor path. A generator is collected for removal when it requires member items, has no remaining items, and is not currently in edit mode. The commit removes it from the active selection when needed, removes it from the board and records the removal in the same commit ([board_commit.cpp, BOARD_COMMIT::Push](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/pcbnew/board_commit.cpp#L769-L794)). The earlier one-off empty-tuning-pattern removal in the global-deletion dialog is removed; the invariant is now enforced at the native commit boundary rather than only in that command path.

Two QA cases make the new behavior explicit: [EmptiedTuningPatternIsRemoved](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/qa/tests/pcbnew/test_board_commit.cpp#L443-L465) verifies that removing the last member and pushing a commit removes the generator; [PartiallyEmptiedTuningPatternIsKept](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/qa/tests/pcbnew/test_board_commit.cpp#L467-L489) verifies that a generator with a remaining member stays on the board.

#### KUA integration consequence

This is meaningful evidence about native commit semantics, not an extension-facing transaction API. The commit changes no KIFACE dispatch hook, exported editor service, common KIAPI handler registration or KUA ABI. BOARD_COMMIT remains an editor-owned implementation detail; its Push() also performs native selection/board bookkeeping that a KUA-side imitation would not reproduce. The existing requirement therefore remains unchanged: a KiCad-owned, frame/document-scoped in-process service must select the owning PCB editor, run the native transaction on the correct editor/tool context, and return a bounded value result. KUA must not construct BOARD_COMMIT, stage native item pointers or reimplement generator cleanup.

This source-only re-verification does not close the root #3 document/commit gate and is not live-editor acceptance evidence. It narrows the upstream contract: a future service must preserve the native BOARD_COMMIT::Push() lifecycle (including generator cleanup and selection effects) rather than exposing the commit class directly.

### Latest KiCad master delta — field URL resolution (2026-12-25)

The latest KiCad source mirror is [`e3efa3e925e51ac46897204142e0c7146b124539`](https://github.com/KiCad/kicad-source-mirror/commit/e3efa3e925e51ac46897204142e0c7146b124539), parent [`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c). The upstream compare contains 26 changed files, all in field, grid, properties-panel and URL-opening UI code ([compare](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...e3efa3e925e51ac46897204142e0c7146b124539)). It does not change a KIAPI protobuf schema, editor API-handler registration, `KIFACE::HandleApiRequest`, or the KIFACE internal request allow-list.

#### UI URL-opening semantics

The change separates the stored field text from the URI used to launch an associated document:

- Eeschema adds `SCH_FIELD::ResolveUri()`. It resolves the supplied text against the schematic's current sheet path and applies `FinalizeTextVarExpansion(..., FOR_URI)` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/sch_field.cpp#L348-L360)).
- PCB adds `PCB_FIELD::ResolveText(..., FOR_URI)`, using the board's current variant when no explicit variant is supplied ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/pcb_field.cpp#L192-L237)).
- The shared fields table resolves a cell URI with `FIELDS_TABLE_DATA_MODEL_BASE::GetResolvedValue()` when opening the datasheet ([resolver](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/dialogs/dialog_fields_table.cpp#L799-L811)); the Eeschema and PCB Properties panels resolve the selected symbol/footprint datasheet field before opening it ([Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/widgets/sch_properties_panel.cpp#L232-L247), [PCB](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/widgets/pcb_properties_panel.cpp#L502-L517)).
- Footprint documentation URL lookup now uses `GetShownText(FOR_URI)` rather than the raw text getter ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/pcbnew/generate_footprint_info.cpp#L50-L62)).

This is a **presentation/action-layer correction**: when a user opens a datasheet or footprint documentation link, the URL is expanded with the applicable schematic sheet path or PCB variant first. It is not a new general field-query API and does not widen the in-process dispatch route to the native KIAPI handlers.

#### KUA field-value boundary

Keep two representations distinct:

- A raw built-in-field snapshot returns the stored `EDA_TEXT::GetText()` value. It must not silently apply sheet-instance substitutions, board variants, `GetShownText()`, or `FOR_URI` finalization.
- A URI-opening operation intentionally requests the resolved URI for the current editor context. That is a different behavior and would need an explicit KUA contract for context, missing variables and resolution failures.

Accordingly, the new upstream resolver does not invalidate a raw stored-value contract, nor does it mean KUA now exposes resolved field text. No KUA ABI, handler-dispatch or native transaction implementation is added here, and no root #3 / consumer #31 implementation checkbox is changed. This is source-only re-verification, not live-editor acceptance evidence.

### PCB commit boundary unchanged by the latest master field-URL delta (2026-12-25)

The previous PCB-specific transaction audit is pinned to KiCad source mirror `f1071ac5732b8f95982ed0d2360ede483bc5fa6c`, where `BOARD_COMMIT::Push()` became responsible for removing empty member-dependent board generators as part of the native transaction. The exact upstream comparison from that revision to current master `e3efa3e925e51ac46897204142e0c7146b124539` is one commit and 26 changed files.

All 26 paths are in field text, fields tables, property-grid editors, properties panels and URL-opening UI. The delta does **not** include `pcbnew/board_commit.cpp`, `qa/tests/pcbnew/test_board_commit.cpp`, a KIFACE interface or an API handler/registry file. Therefore the latest master does not alter the `BOARD_COMMIT::Push()` generator-cleanup behavior or the two native QA cases recorded in the preceding PCB transaction audit.

The integration boundary remains the same: `BOARD_COMMIT` is an editor-owned C++ implementation detail, and its push path includes native board and selection bookkeeping. A KUA extension still needs a KiCad-owned in-process frame/document transaction service; it must not construct `BOARD_COMMIT`, stage native item pointers or reimplement generator cleanup.

This check is source-only. The accepted production pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; it does not claim that KUA has built or live-tested `e3efa3e`, add a KUA transaction API, or change any root/consumer acceptance checkbox.
### Latest PCB generator-membership re-verification — d51e9b (2026-12-25)

The previous transaction audit covered KiCad master **f1071ac5732b8f95982ed0d2360ede483bc5fa6c**. Current master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. The production/runtime pin used by KUA exact-source validation remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from f1071ac to d51e9b is one new commit and one changed path: `pcbnew/generators/pcb_via_stack.h`. It changes `PCB_VIA_STACK` to override `RequiresMembers()` and return true. The generic cleanup in `BOARD_COMMIT::Push()` is unchanged from the earlier tuning-pattern fix: after applying a commit it removes generators that require members but have no members left (unless they are in edit mode), and updates selection bookkeeping as part of removal.

This means the existing native transaction cleanup now also covers a PCB via-stack generator whose final member via is deleted. It does not add a new transaction API, expose `BOARD_COMMIT` across a module boundary, or alter the documented need for a KiCad-owned in-process frame/document transaction service.

The change does not touch the KIAPI board command schema, `API_HANDLER_BOARD`, `KIWAY`, or KUA ABI/runtime. This is source-only re-verification at upstream master d51e9b, not an exact-source KUA build or live-editor test of that revision; root #3 and consumer #31 transaction/commit acceptance remain open.

### Latest PCB transaction / commit-boundary re-verification — b720909 (2026-12-25)

The accepted KUA production/runtime pin remains 984d9ebb915cfca766b15527c391174a8afaab23. The current KiCad source-mirror master is b720909b6cf1e733af35e37b4d6fc0b513bb8731. The [upstream compare from the preceding transaction audit at d51e9b1](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731) contains **10 commits / 22 changed paths**.

This delta adds the typed PCB CheckItemCollisions board-API operation and its DRC/model-geometry path, changes PCB connected-item / DRC R-tree support, fixes DRC exclusion-marker restoration in pcbnew/pcb_marker.cpp, and updates PCB calculator, toolbar and 3D-preview behavior. It does **not** change pcbnew/board_commit.cpp, qa/tests/pcbnew/test_board_commit.cpp, or pcbnew/generators/pcb_via_stack.h. In particular, it does not change the native BOARD_COMMIT::Push() generator cleanup introduced at f1071ac or the PCB_VIA_STACK::RequiresMembers() override verified at d51e9b1. The native board-commit QA cases for empty and partially emptied member-dependent generators remain unchanged.

#### Collision query remains separate from the transaction service

The new CheckItemCollisions request is dispatched by the process-wide board API-server handler and performs a DRC/model geometry query; it is not a BOARD_COMMIT operation, a PCB KIFACE in-process transaction endpoint or a value API for staging/committing extension-owned facade objects. The pcbnew/api, DRC-provider and marker changes do not add an editor/document transaction service or alter the commit/push boundary.

#### KUA integration consequence

The upstream transaction boundary remains unchanged: BOARD_COMMIT owns native board and selection bookkeeping, including removal of member-dependent generators whose members are deleted. The extension still needs a KiCad-owned, frame/document-scoped in-process service that performs the native transaction on the owning editor/tool context and returns bounded values. KUA must not construct BOARD_COMMIT, retain native board/item pointers, stage native objects directly or duplicate the generator-cleanup/selection state machine.

This is source-only re-verification. It does not claim that KUA has built or live-tested KiCad master b720909; the accepted production pin remains 984d9ebb. It adds no KUA API or runtime behavior and changes no root #3 or consumer #31 acceptance checkbox. PCB commit/undo and native move handoff requirements remain open.

### Current KiCad master move/commit-boundary re-verification — `1ed62b5` (2026-12-26)
The preceding PCB transaction/commit-boundary audit ended at KiCad master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current `KiCad/kicad-source-mirror` master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46) contains **18 commits / 37 changed paths**. The most relevant changes for interactive schematic move/transform are:

- `eeschema/tools/sch_edit_tool.cpp` adds file-local helpers that flatten selected groups, collect sheet-pin no-connects and choose grid-aware transform centers. Group, sheet and connectable-item rotate/mirror handling changes, but these helpers are not exported as a service.
- `eeschema/tools/sch_move_tool.cpp` temporarily marks group members while discovering drag attachments, restores their previous selection/endpoint flags, and preserves the cursor reference point when a group starts moving without mouse warp. It also avoids treating a wire inside a moving group as a fixed attachment.
- `eeschema/tools/sch_line_wire_bus_tool.cpp` traverses group members when trimming overlapping wires and adding junctions, using per-item connection-point bounds.
- `eeschema/bus-wire-junction.cpp` adjusts endpoint splitting and transient segment deletion.
- `eeschema/sch_sheet.cpp` requires an exact position match when associating sheet pins and no-connect markers.

These changes refine KiCad's existing native tool/commit path and are material to how group transforms preserve selection, connectivity and grid semantics. They do **not** create an extension entry point. None of the 37 changed paths includes `eeschema/sch_commit.cpp`, `eeschema/sch_commit.h`, `pcbnew/board_commit.cpp`, `pcbnew/board_commit.h`, `include/tool/tool_manager.h`, `common/tool/tool_manager.cpp`, `common/kiway.cpp`, `include/kiway.h`, or `include/kiface_base.h`. The native commit APIs and module boundary remain as previously audited.

The `common/local_history.cpp` / `include/local_history.h` changes in this interval improve Git-backed history snapshot/registration/error behavior. They are separate from interactive `SCH_COMMIT` / `BOARD_COMMIT` undo transactions and do not supply a KUA document transaction bridge.

**Conclusion unchanged:** KUA still needs a KiCad-owned, frame/document-scoped in-process service for item staging, native move handoff, commit/push/revert and undo semantics. KUA must not construct `SCH_COMMIT` or `BOARD_COMMIT`, retain native model pointers across calls, or emulate KiCad's interaction state machine. This is source-only re-verification; it adds no KUA API/runtime behavior, changes no acceptance checkbox, and does not claim a production build/live-editor test against `1ed62b5`.

---

<a id="native-eeschema-sheet-navigation-and-active-path-switching"></a>

## Native Eeschema sheet navigation and active-path switching

**Status:** source audit and upstream integration proposal. This document does not claim that KUA currently switches the active Eeschema sheet.  
**Original source-audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400). The current production live-editor workflow now pins accepted KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), and the KIFACE request/navigation boundary was rechecked against that source below.  
**Scope:** issue #31, section 4 — explicit navigation to other Eeschema sheet paths.

### Executive summary

KUA can read the current full `SCH_SHEET_PATH` as a copied KIID path and can focus one or multiple items only when they belong to the currently active sheet instance. A correct sheet switch is not just changing `SCHEMATIC::CurrentSheet()`: KiCad must cancel interactive tools, clear selection, save the outgoing screen's zoom, update the active page/path, replace the visible screen, reset tools for the new model, refresh symbol/sheet references, and refresh the GAL display. Native navigation also maintains Back/Forward history.

The pinned source identifies the correct native sequence in `SCH_NAVIGATE_TOOL::changeSheet()`, which delegates to `SCH_EDIT_FRAME::SetCurrentSheet()` and `DisplayCurrentSheet()`. Those operations and the path-construction helpers are Eeschema C++ implementation APIs, not a C/KIFACE extension service that KUA can safely assume is exported to a separately loaded module. In particular, `SCH_SHEET_PATH` construction and `push_back()` are out-of-line, while `SCHEMATIC::Hierarchy()` and `SCH_SHEET_LIST::GetSheetPathByKIIDPath()` are also out-of-line.

The safe implementation therefore needs a KiCad-owned, per-build navigation bridge that accepts a copied `KIID_PATH`, resolves it to a real `SCH_SHEET_PATH` inside Eeschema, and performs the complete native navigation transaction. KUA can then expose a small document-scoped C function that accepts only the root document UUID and the target path string. Do not write to `SCHEMATIC::CurrentSheet()` directly and stop there, and do not synthesize private TOOL_MANAGER or wx menu events from KUA.

#### Accepted-source re-verification (2026-12-25)

The navigation boundary was rechecked against accepted KiCad production source commit [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now used by main after PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) merged.

The accepted source still exposes only the filename-based mail operation for this scenario:
- [`MAIL_SCH_NAVIGATE_TO_SHEET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/mail_type.h#L58) is explicitly documented as navigation by filename.
- [Project Manager sender](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/kicad/kicad_manager_frame.cpp#L1944-L1948) puts `fullFileName` in the mail payload.
- [Eeschema receiver](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/cross-probing.cpp#L730-L748) interprets that payload as a filename, scans `m_schematic->Hierarchy()`, and chooses the first path whose last screen has that filename. If two sheet instances share the same screen/file, this request cannot select the second instance deterministically.
- The receiver does invoke the native [`SCH_ACTIONS::changeSheet` action](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322), which cancels interactive work, clears selection, preserves outgoing zoom, updates navigation history and delegates to the frame's display transition. The missing behavior is exact path identity at the receiving boundary, not the native screen-change transaction.
- The [`KIFACE::HandleApiRequest` virtual](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h#L320-L324) does not add a sheet-navigation request; the accepted Eeschema internal handler allow-list remains the narrow one described in [the request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary).


##### Exact native transition sequence in accepted source 984d9ebb

The accepted source also clarifies which frame method is, and is not, the complete navigation transaction:

- [SCH_NAVIGATE_TOOL::changeSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322) runs cancelInteractive and selectionClear, saves the outgoing screen's current zoom, pushes the target path into navigation history, clears focus, assigns the target through SCHEMATIC::SetCurrentSheet(), and calls SCH_EDIT_FRAME::DisplayCurrentSheet().
- [SCH_EDIT_FRAME::DisplayCurrentSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L2578-L2607) cancels/clears again, installs the target screen on the frame, updates sheet numbering, resets tools with TOOL_BASE::MODEL_RELOAD, updates sheet/symbol references, retests dangling ends and refreshes the operating-point display. The rest of the method refreshes selection-tool visibility/highlighting and the canvas.
- [SCH_EDIT_FRAME::SetCurrentSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L1193-L1210) is a narrower method: when the path differs it clears focus, assigns the path, updates sheet numbering and calls GetCanvas()->DisplaySheet(). It does not save zoom, update Back/Forward history, cancel the active tool, clear selection or reset tools. It is not a substitute for the navigation action.

#### Safe use of the existing native action requires a synchronous path pointer

The accepted source exposes a useful implementation detail for the KiCad-side bridge. The native cross-probing code already dispatches the full resolved path through the navigation action:

- [`SCH_NAVIGATE_TOOL::ChangeSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L236-L244) reads its event parameter as `SCH_SHEET_PATH*` and immediately calls the private `changeSheet(*path)`.
- [`SCH_EDITOR_CONTROL::FindSymbolAndItem()`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/cross-probing.cpp#L64-L151) invokes `RunAction<SCH_SHEET_PATH*>(SCH_ACTIONS::changeSheet, sheetWithSymbolFound)` with a path owned by its live hierarchy result.
- [`TOOL_MANAGER::RunAction(const TOOL_ACTION&, T)`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L162-L180) stores the exact typed parameter in `ki::any` and calls the immediate dispatcher. [The dispatcher](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L337-L407) invokes `processEvent(event)` synchronously when `aNow` is true; only the deferred branch calls `PostEvent(event)`.

This means a KiCad-owned Eeschema bridge can resolve a full path into a local `std::optional<SCH_SHEET_PATH>`, then pass the address of that live value to the same native action synchronously:

```cpp
std::optional<SCH_SHEET_PATH> target = hierarchy.GetSheetPathByKIIDPath(targetPath);
if (!target)
    return SHEET_NAVIGATION_RESULT::NOT_FOUND;

if (frame->GetCurrentSheet().Path() == targetPath)
    return SHEET_NAVIGATION_RESULT::ALREADY_CURRENT;

frame->GetToolManager()->RunAction<SCH_SHEET_PATH*>(SCH_ACTIONS::changeSheet, &*target);

if (frame->GetCurrentSheet().Path() != targetPath)
    return SHEET_NAVIGATION_RESULT::DISPATCH_FAILED;

return SHEET_NAVIGATION_RESULT::CHANGED;
```

This is an implementation sketch for code compiled inside the Eeschema module, not code KUA may call directly. The `SCH_SHEET_PATH*` is a borrowed event parameter: it must remain alive through the synchronous `RunAction` call. Do **not** substitute `PostAction`, a deferred action, or a queued `PostEvent`; those can outlive the local path object. Do not rely on the RunAction bool alone as proof of navigation: the bridge must read back the active full path after dispatch, because the bool is an event-handling result rather than the typed `SHEET_NAVIGATION_RESULT` contract proposed for KUA. The bridge must also enforce the owning GUI thread and reject stale/closing frames before reaching the tool manager.

This distinction matters to the bridge contract: resolve the caller's full KIID path inside Eeschema, then invoke the existing native SCH_ACTIONS::changeSheet route (or a KiCad-owned helper that preserves the same sequence). Calling the frame setter alone, or assigning SCHEMATIC::CurrentSheet() directly, would leave part of the native transition semantics behind.

Thus the accepted production revision does not remove the upstream requirement. KiCad should accept a canonical full `KIID_PATH` (or equivalent value-only path descriptor), resolve it inside Eeschema with `SCH_SHEET_LIST::GetSheetPathByKIIDPath()`, and then invoke the existing native `SCH_ACTIONS::changeSheet` path. Extending the current filename-only mail command without preserving instance identity, or exposing `SCH_SHEET_PATH*` across the KIFACE boundary, would not meet the requirement.

PR #149's exact-source production run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) has since passed the matched KiCad/wxWidgets 3.4 build, both production proxies, paired Eeschema/PCB smoke, diagnostics and graceful KIFACE shutdown. That run did not submit a full-path navigation request and therefore does not implement or functionally validate this capability. Path-only sheet switching remains unavailable pending a KiCad-owned GUI-thread bridge that accepts and resolves a full `KIID_PATH` and invokes the native navigation transaction.

### 1. KIID path identity is an instance path, not a file path

The pinned [`SCH_SHEET_PATH` documentation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L192-L228) describes a hierarchical path as a sequence of sheet-instance UUIDs:

```
/ROOT_SHEET_UUID/SHEET_UUID/SUB_SHEET_UUID/...
```

A path identifies a particular sheet instance. It is not the sheet filename and must not be reduced to the child screen's identity: a reused schematic file can appear at multiple places in a project hierarchy, and those instances can share one `SCH_SCREEN` while having distinct `SCH_SHEET_PATH` values.

KUA's current `ui_schematic_get_current_sheet_path()` returns the active path from `SCHEMATIC::CurrentSheet().PathRef().AsString()`. The existing item identity, selection mutation and focus APIs also validate against this exact active KIID path. That is the appropriate identity to keep using for explicit navigation.

The parser `KIID_PATH(const wxString&)` and `KIID_PATH::AsString()` are exported from `kicommon` in the pinned source ([`include/kiid.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiid.h#L173-L213)). Parsing a path string is therefore distinct from resolving that path to Eeschema-owned sheet objects.

### 2. Native switching sequence

#### `SCHEMATIC::SetCurrentSheet()` is only a state setter

[`SCHEMATIC::SetCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L399-L409) is inline and assigns the supplied path to the schematic's current-path state. That assignment alone does not display the new screen, cancel an active tool, clear native selection, update all references, or maintain navigation history. It is not a suitable complete public navigation operation.

#### The editor frame has the native display operations

[`SCH_EDIT_FRAME::SetCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L1154-L1170) clears focus, writes the current path, updates the sheet-number metadata and calls the schematic canvas's `DisplaySheet()` with the target screen. Its declaration is in [`sch_edit_frame.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.h#L476-L493).

[`SCH_EDIT_FRAME::DisplayCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L2512-L2565) performs the broader transition: cancel interactive operation, clear selection, update the active screen on the frame, update sheet numbering, reset tools with `MODEL_RELOAD`, update sheet/symbol instance references, retest dangling ends and refresh the operating-point display and selection-tool state. The remaining implementation refreshes item visibility and the displayed canvas state.

#### The navigation tool adds history and zoom preservation

[`SCH_NAVIGATE_TOOL::changeSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/tools/sch_navigate_tool.cpp#L309-L322) is the authoritative full sequence used by native sheet navigation. It cancels interactive work and selection, stores the current screen's last zoom level, pushes the target path into navigation history, clears focus, sets the current path and calls `DisplayCurrentSheet()`.

A KUA wrapper that calls only `SCHEMATIC::SetCurrentSheet()` would leave the frame showing the wrong screen. A wrapper that calls only `SCH_EDIT_FRAME::SetCurrentSheet()` would omit the native tool reset, selection cleanup, reference refresh and Back/Forward history behavior. A correct bridge should reuse this navigation tool behavior or a KiCad-owned helper that deliberately preserves its semantics.

### 3. Why the current KUA module must not implement this by direct calls

The exact-source audit finds no exported C entry point or existing KIFACE virtual hook that accepts a KIID path and performs an Eeschema navigation operation.

The missing operations sit behind the Eeschema module boundary:

- `SCH_EDIT_FRAME::SetCurrentSheet()` and `DisplayCurrentSheet()` are ordinary out-of-line frame methods, not a KUA/KIFACE C ABI.
- `SCH_SHEET_PATH` has an out-of-line default constructor and `push_back(SCH_SHEET*)`; callers cannot assume that a separately loaded KUA proxy can construct and mutate paths by linking against arbitrary Eeschema internals ([header](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L254-L310)).
- `SCHEMATIC::Hierarchy()` and `SCH_SHEET_LIST::GetSheetPathByKIIDPath()` are out-of-line Eeschema functions ([`schematic.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L182-L206), [`sch_sheet_path.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L637-L717)).
- `SCH_NAVIGATE_TOOL::changeSheet()` is an Eeschema tool implementation, not a callable extension entry point.

Public header declarations and successful compilation against those headers are not proof that the symbols are exported from the editor module. The KUA proxy should not bind to mangled Eeschema implementation symbols, infer private object layouts, retain `SCH_SHEET*` pointers, or construct synthetic `TOOL_EVENT` / `wxCommandEvent` messages in an attempt to reach the private navigation tool.

The safe dependency is a KiCad-owned service that performs path resolution and native switching inside the module that owns the Eeschema frame and its tools.

### 4. Recommended KiCad-owned bridge

Add one per-build Eeschema navigation operation to a supported KIFACE/editor service. A suitable conceptual contract is:

```cpp
// KiCad-side C++ interface sketch; not a current KUA function.
enum class SHEET_NAVIGATION_RESULT
{
    CHANGED,
    ALREADY_CURRENT,
    NOT_FOUND,
    INVALID_CONTEXT,
    DISPATCH_FAILED
};

virtual SHEET_NAVIGATION_RESULT NavigateToSheetPath(
        EDA_BASE_FRAME* aEditorFrame,
        const KIID_PATH& aTargetPath ) = 0;
```

The implementation inside Eeschema should:

1. Verify the frame belongs to the active Eeschema KIFACE and that its schematic, current screen and tool manager are live.
2. Build or query the current `SCH_SHEET_LIST` inside Eeschema, then resolve the complete `KIID_PATH` with `GetSheetPathByKIIDPath()`. Do not match by filename or final sheet UUID alone.
3. Reject an empty, malformed, wrong-root or nonexistent path without changing editor state.
4. Return `ALREADY_CURRENT` without disturbing selection/tools if the target path is already current.
5. For a real transition, reuse `SCH_NAVIGATE_TOOL::changeSheet()` semantics: cancel the active interaction, clear selection, preserve the outgoing screen's zoom, update navigation history, set the path, display the sheet, reset model-dependent tools and update native reference/dangling state.
6. Return only a small status value and the resulting copied path; never return a borrowed `SCH_SHEET_PATH*`, `SCH_SHEET*`, `SCH_SCREEN*`, frame or tool pointer.
7. Run synchronously on the GUI thread. If the bridge needs to queue the transition, it must return an explicit queued status and deliver completion through a lifecycle-safe callback rather than reporting the new path before it is active.

The exact method can be an appended KIFACE virtual function or an explicitly exported Eeschema service. If a virtual is added, append it to the per-build interface and provide a matching `KIFACE_BASE` implementation so the proxy can forward it to the original KIFACE. This is a versioned per-build interface change, not a stable third-party KiCad ABI.

### 5. Recommended append-only KUA C ABI

After the native bridge exists, add:

```c
int32_t (*ui_schematic_set_current_sheet_path)(
    uint64_t editor_frame,
    const char* document_uuid,
    const char* target_sheet_path);
```

Proposed semantics:

- Accept a live primary Eeschema editor-frame handle only. PCB Editor and Symbol Editor return `-1`.
- Require the matching root schematic UUID from `ui_document_get_identity()`.
- Parse a canonical full KIID path. The path must include the root sheet UUID and identify one exact existing sheet instance. Shared-screen instances remain distinct because the complete UUID chain is compared.
- Return `1` for `CHANGED` or `ALREADY_CURRENT`; return `0` for a syntactically valid path that does not resolve in this document; return `-1` for malformed/empty path, mismatched document, invalid handle, unavailable/closing editor or off-GUI-thread call.
- On `1`, `ui_schematic_get_current_sheet_path()` must return the target path. No item or native object pointer is returned.
- Switching uses native KiCad behavior, including interactive cancellation, selection clearing and Back/Forward history. This API does not modify the schematic content or its modified flag.
- A subsequent `ui_selection_get_item_identity()`, `ui_document_focus_item()` or `ui_document_focus_items()` call must be scoped to the new active path. An item UUID that exists only on another sheet remains unresolved until that path is activated.
- Do not silently switch sheets as a side effect of selection mutation or focus. Those operations remain explicitly active-sheet-scoped.

### 6. Exact-source acceptance tests

Add a small hierarchical schematic fixture with at least two child sheet instances, preferably two instances that share one child screen, plus one nested sheet. The test must use their real KIID paths, not fabricated path strings.

In a live Eeschema session verify:

- Read the starting root path, switch to child instance A, read back its exact path, then switch to child instance B that shares the same screen and prove the UUID paths remain distinct.
- Switch to a nested sheet, return to root, and exercise the native navigation Back/Forward behavior after API transitions.
- On a real transition, an active interactive tool is cancelled, selection is cleared, the outgoing screen zoom is preserved using native behavior, the new screen/page-number/reference state is current and the GAL canvas displays the target sheet.
- Repeating the current path is idempotent and does not unnecessarily clear selection or cancel tools.
- Reject wrong-root paths, unknown child UUIDs, truncated/nonnormalized paths, an empty path, wrong document UUID, stale/closing frame and PCB/Symbol Editor handles without partially changing the current path or camera.
- Navigate to a shared-screen instance and verify path-sensitive symbol references/instance values resolve against that instance rather than another sheet using the same screen.
- The operation leaves the schematic modified flag unchanged and returns to a safe state on extension unload, frame close and KIFACE shutdown.

Run the exact-source production KIFACE build and live Eeschema/PCB smoke, plus the Ubuntu/Windows/macOS adapter and C ABI checks. A successful declaration/adapter test alone does not complete this capability.

### Pinned source references

The source references in the original audit list below refer to `b7066f886375b186ca8fa469de3a6382f6bba400`. The accepted-source re-verification and synchronous action-parameter lifetime section above are pinned to `984d9ebb915cfca766b15527c391174a8afaab23`.

- [KIID path representation and parsing](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiid.h#L173-L213)
- [Schematic hierarchy and current-path getter/setter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L182-L206) and [current-path setter](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L399-L409)
- [SCH_SHEET_PATH construction and append operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L254-L310)
- [SCH_SHEET_LIST hierarchy path resolution](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L637-L717)
- [SCH_EDIT_FRAME sheet setter and display declarations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.h#L476-L493)
- [SCH_EDIT_FRAME::SetCurrentSheet implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L1154-L1170)
- [SCH_EDIT_FRAME::DisplayCurrentSheet implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L2512-L2565)
- [Native SCH_NAVIGATE_TOOL changeSheet sequence](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/tools/sch_navigate_tool.cpp#L309-L322)
- [KUA's current read-only active sheet path implementation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/editor_api.cpp)
- [KUA's current single- and multi-item active-sheet scope](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/editor_api.cpp)


### 7. Latest upstream-master re-verification (2026-12-25)

The production evidence and latest upstream source are separate:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest upstream source audited here:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond that accepted pin.

This addendum is a source-only audit of upstream master. It does not claim that KUA has built or live-tested the newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

#### 7.1 Upstream now has an exact-path focus-and-navigate API operation

The latest source adds a typed hierarchy query and a path-aware focus command on the KIAPI server handler path:

- `GetSchematicHierarchy` returns nested `SheetInstance` values containing a `path` field. The handler builds each path with `PackSheetPath` while recursively traversing the live `SCH_SHEET_PATH` hierarchy ([request/response types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/schematic/schematic_commands.proto#L29-L39), [path packing and hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L2374-L2445)).
- The wire `SheetPath` is a canonical ordered KIID path (root first); `DocumentSpecifier.sheet_path` identifies that child-sheet instance ([base types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/types/base_types.proto#L110-L151)).
- `FocusOnItems` accepts a `DocumentSpecifier` and one or more item KIIDs. Its schema explicitly says that, for schematics, a document with a sheet path focuses that sheet's placement of the items ([request schema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L417-L430)).
- The Eeschema handler unpacks the requested path, resolves it with `GetSheetPathByKIIDPath`, and verifies that the supplied items resolve on that exact sheet instance. If the target differs from the current sheet, it invokes the native `SCH_ACTIONS::changeSheet` action with the resolved `SCH_SHEET_PATH`; it then zoom-fits the supplied items ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L1253-L1285), [resolver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_sch_utils.cpp#L702-L752)). Native tests verify that an explicit path selects the correct instance and rejects items belonging to another sheet ([tests](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/qa/tests/eeschema/test_sch_api_proto.cpp#L535-L580)).

This is genuine exact-instance switching when a caller supplies at least one valid item on the target sheet. It is **not** a standalone navigation operation: an empty item list is rejected, and the handler deliberately changes the viewport by fitting the item bounds. It can serve as a path-aware focus/navigation capability when those semantics are acceptable, but it does not replace a path-only `navigate_to_sheet` API.

#### 7.2 Why this still does not complete the KUA binding

`GetSchematicHierarchy` and `FocusOnItems` are registered on the separate `KICAD_API_SERVER` handler registry. They are not handled by the narrow in-process route `KIWAY::ProcessApiRequest` → `KIFACE::HandleApiRequest` → `API_HANDLER_SCH::HandleInternalApiRequest`; that route still accepts only `GenerateNetlistRequest` for Eeschema ([request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary), [current internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L214-L273)). The socket/server registry path queues its requests through the wx event loop, whereas `KIWAY::ProcessApiRequest` is synchronous and does not inherit that marshalling. Treating a local API socket as the implicit KUA extension ABI is not the proposed solution.

Separately, `SCH_HIERARCHY::SheetRefs/Scan` is a filesystem/text scan of sheet filenames into normalized file paths, useful for project-tree discovery but not an active-instance navigation API ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.cpp#L64-L118)). The existing `MAIL_SCH_NAVIGATE_TO_SHEET` receiver still matches a filename and selects the first live hierarchy path with that screen ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L730-L755)); it remains ambiguous for repeated instances sharing one screen. The extracted `ChangeSheetFile` helper changes a sheet's backing file and is not a navigation entry point ([helper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L329-L400)).

#### 7.3 Updated implementation choice

Keep the proposed path-only KUA API and its lifecycle/visual acceptance tests. KiCad can implement it by reusing the proven frame-owned `SCH_ACTIONS::changeSheet` path after resolving the copied, full KIID path on the owning Eeschema frame and GUI thread. If a separate KUA focus operation is desired, the current `FocusOnItems` schema and resolver are a useful native precedent, but its non-empty-item and zoom-fit semantics must be preserved explicitly rather than hidden behind a name that promises only navigation.

No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes in this audit.


### 8. Latest upstream-master re-verification — `f1071ac` (2026-12-25)

The production evidence and latest upstream source remain separate:

- **Accepted production source pin:** [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), still the source revision used by KUA's exact-source/runtime validation.
- **Latest upstream source audited here:** [`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/tree/f1071ac5732b8f95982ed0d2360ede483bc5fa6c).
- This master is one commit beyond the previous audit pin [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7). The complete [upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c) contains one commit and six changed paths, all under `pcbnew/` or `qa/tests/pcbnew/`. None of the schematic hierarchy, API schema, Eeschema handler, KIWAY or sheet-navigation receiver files discussed below changed in that interval.

This is source-only re-verification. It does not claim that KUA has built the complete production proxy, loaded an extension or run Eeschema/PCB smoke against `f1071ac`.

#### 8.1 Exact-path focus exists, but it is not path-only navigation

The upstream KIAPI server still offers useful exact-instance primitives:

- `GetSchematicHierarchy` is defined in [`schematic_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/schematic/schematic_commands.proto#L29-L39). Its nested [`SheetInstance`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/schematic/schematic_types.proto#L693-L701) contains a `SheetPath`. That path is a canonical ordered KIID path (root first) as specified by [`base_types.proto`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/common/types/base_types.proto#L110-L151).
- `FocusOnItems` accepts a `DocumentSpecifier` with an optional schematic `sheet_path` plus one or more item KIIDs. Its schema says that it focuses the specified sheet's placement and zoom-fits the items; all schematic items must belong to one sheet ([request schema](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/common/commands/editor_commands.proto#L417-L430)).
- The Eeschema handler resolves the supplied path and invokes native `SCH_ACTIONS::changeSheet` when the resolved target differs from the current sheet, then calls `ZoomFitBox` for the item bounds ([handler](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L1253-L1280)). The resolver uses `GetSheetPathByKIIDPath`, resolves each item on that explicit `SCH_SHEET_PATH`, rejects missing items, and builds the bounding box ([resolver](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_sch_utils.cpp#L702-L752)). The hierarchy handler recursively packs live sheet instances and their paths ([handler](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L2422-L2453)).

This is genuine exact-instance switching **when at least one valid item on that target sheet is supplied**. It is not a standalone navigation operation: [`ResolveFocusItems`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_sch_utils.cpp#L702-L715) rejects an empty item list, and the handler deliberately changes the viewport by fitting item bounds. It is therefore a path-aware focus operation, not a path-only `navigate_to_sheet` command.

#### 8.2 The exact-path KIAPI handlers are still outside the in-process request hook

The full `GetSchematicHierarchy` and `FocusOnItems` handlers are registered on `API_HANDLER_SCH` ([registrations](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L168-L190)). The separate in-process `HandleInternalApiRequest` entry point still unpacks only `GenerateNetlistRequest` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L214-L273)). `KIWAY::ProcessApiRequest` simply forwards to `KIFACE::HandleApiRequest` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/common/kiway.cpp#L860-L864)); it does not dispatch the request into the general `API_HANDLER` registry. The API server's typed handler registry and the in-process KIFACE hook remain distinct routes.

Calling the local KIAPI socket/server from an extension is not an implicit replacement for a KUA host operation. It would create a separate transport, lifecycle, authentication and GUI-thread marshalling contract instead of exposing the owning live Eeschema frame through the existing in-process boundary.

#### 8.3 Legacy mail navigation is still filename-first

`MAIL_SCH_NAVIGATE_TO_SHEET` still treats its payload as a filename, walks the live hierarchy and selects the first `SCH_SHEET_PATH` whose last screen has that filename ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/cross-probing.cpp#L730-L755)). Repeated instances sharing the same `SCH_SCREEN` remain ambiguous. The receiver does use native `SCH_ACTIONS::changeSheet` after choosing a path, but the filename lookup cannot identify which repeated instance was intended.

`KIWAY::ExpressMail` dispatches synchronously with `ProcessEvent` by default and queues only when `aFromOtherThread` is true ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/common/kiway.cpp#L545-L554)). That threading choice does not add a full KIID path to the legacy mail payload or remove the first-filename-match ambiguity.

#### 8.4 KUA remains read-only for sheet paths; the upstream bridge is still required

The current KUA ABI exposes `ui_schematic_get_sheet_path_count` and `ui_schematic_get_sheet_path_at` as read-only snapshots. Their implementation reconstructs the active schematic's distinct full paths and copies them out; neither operation changes the active sheet ([header](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h#L1063-L1093), [implementation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/editor_api.cpp#L881-L910)). There is no KUA path setter or navigation function in the current capability table.

The required KiCad-owned service remains a GUI-thread, frame-owned operation that accepts a root document identity plus a full canonical KIID path, resolves that path against the same live schematic hierarchy, and invokes native `SCH_ACTIONS::changeSheet` with the exact resolved `SCH_SHEET_PATH`. It should return an explicit success/invalid-document/invalid-path/thread result without relying on filename matching. Empty-sheet navigation must be supported independently of `FocusOnItems` and must not silently zoom-fit or alter selection.

The acceptance proof remains a paired live Eeschema test which switches between repeated instances sharing one screen (including nested paths), verifies the active full KIID path, rejects malformed/stale/cross-document paths, preserves selection/document-modified state, and survives frame close, extension unload and KIFACE shutdown. Windows/macOS production-proxy validation is also required.

No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes in this audit.


### 9. Latest upstream-master re-verification — `d51e9b1` (2026-12-25)

The navigation boundary was rechecked after the preceding `f1071ac` audit. The accepted KUA production/runtime source pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); the latest KiCad source-mirror master is [`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f).

The [complete upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...d51e9b12d9b4faa595033c7013ee7b1300b05f2f) contains two commits and 27 changed paths. The Eeschema paths touched in that interval are limited to library/symbol field tables, `SCH_FIELD`, the fields grid, and the schematic Properties panel. The interval does **not** change the navigation/dispatch files that establish the boundary above: `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`.

Therefore the `f1071ac` findings remain current at upstream master `d51e9b1`: KIAPI exact-path focus still belongs to the separate API-server registry; the in-process Eeschema KIFACE hook still lacks a path-only navigation operation; and legacy mail remains filename-first. A KiCad-owned, frame-scoped, GUI-thread service that accepts a full canonical KIID path and invokes the native `SCH_ACTIONS::changeSheet` transaction remains the required upstream integration point.

This is source-only re-verification. It does not change the accepted production pin, add a KUA navigation API, provide live-editor evidence, or close the root/consumer navigation acceptance gate.


### 10. Latest upstream-master re-verification — `b720909` (2026-12-25)

The production/runtime evidence and latest upstream source remain separate:

- **Accepted KUA production source pin:** [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23).
- **Latest KiCad source-mirror master:** [`b720909b6cf1e733af35e37b4d6fc0b513bb8731`](https://github.com/KiCad/kicad-source-mirror/tree/b720909b6cf1e733af35e37b4d6fc0b513bb8731).
- The complete [upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731) from the preceding navigation audit at `d51e9b1` contains **10 commits / 22 changed paths**.

The ten upstream commits are:

- `776397ea8a85881c78ad2e02636e4bfade6c2fea` — adds the typed PCB `CheckItemCollisions` messages.
- `f4ce614a22e72311445df9dec15b0745fb252a7e` — implements the PCB collision-query handler.
- `6af0d3630391f012a7826250661031a7ce2c1b43` — adds whole-board collision queries.
- `a9cc35604fa936c86be66c167831edb26044a42e` — prevents creation of new board nets when deserializing proposed candidates.
- `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` — filters non-geometric collision candidates and handles query edge cases.
- `6215791ea05a7bbf2da45a9db92dd4daa6943b4f` — changes 3D-viewer treatment of unmachined holes.
- `e50cb19c08df241172a390c76ebb6fcd1e47866f` — changes Windows 3D preview lighting.
- `2fd7535767fbf92ee744cee4e6a85a2977c9a635` — adjusts the PCB Calculator through-hole size summary.
- `21e3c0d73faa2f6171da53b145def60017f4b3e6` — removes Barcode from the default PCB editor right toolbar.
- `b720909b6cf1e733af35e37b4d6fc0b513bb8731` — fixes DRC exclusion-marker restoration to preserve every associated item UUID.

#### 10.1 Changed-path boundary

The 22 changed paths are confined to:

- PCB API schema, handlers and tests: `api/proto/board/board_commands.proto`, `pcbnew/api/api_handler_board.cpp`, `pcbnew/api/api_handler_board.h`, `pcbnew/api/api_handler_board_collisions.cpp`, `pcbnew/api/api_pcb_utils.cpp`, `pcbnew/api/api_pcb_utils.h`, `qa/tests/api/CMakeLists.txt`, and `qa/tests/api/test_api_collision.cpp`.
- PCB geometry, connectivity and DRC: `pcbnew/board_connected_item.cpp`, `pcbnew/board_connected_item.h`, `pcbnew/drc/drc_provider.cpp`, `pcbnew/drc/drc_provider.h`, `pcbnew/drc/drc_rtree.h`, `pcbnew/pcb_marker.cpp`, and `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp`.
- PCB presentation/calculator and 3D preview: `pcbnew/CMakeLists.txt`, `pcbnew/toolbars_pcb_editor.cpp`, `pcb_calculator/calculator_panels/panel_pth_size.cpp`, `pcb_calculator/calculator_panels/panel_pth_size.fbp`, `pcb_calculator/calculator_panels/panel_pth_size_base.cpp`, `3d-viewer/3d_rendering/opengl/create_scene.cpp`, and `utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp`.

**None of these 22 paths touches Eeschema sheet hierarchy, navigation, its KIAPI handler, legacy cross-probing mail, KIFACE/KIWAY dispatch, or TOOL_MANAGER.** In particular, the interval does not change `api/proto/schematic/schematic_commands.proto`, `api/proto/common/commands/editor_commands.proto`, `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`.

#### 10.2 Navigation and in-process dispatch findings remain unchanged

The preceding `d51e9b1` findings remain current at `b720909`:

- `GetSchematicHierarchy` and `FocusOnItems` are still on the separate KIAPI server handler path. `FocusOnItems` can switch to an exact `sheet_path` only with at least one valid item on that sheet and zoom-fits those item bounds; it is not empty-sheet/path-only navigation.
- Eeschema's in-process `API_HANDLER_SCH::HandleInternalApiRequest` still accepts only `GenerateNetlistRequest`; the general KIAPI handler registry is not routed through `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest`.
- `MAIL_SCH_NAVIGATE_TO_SHEET` remains filename-first and picks the first matching live path, so repeated instances sharing one screen remain ambiguous.
- KUA still exposes read-only sheet-path snapshots, not a path setter or navigation operation.

A KiCad-owned, frame-scoped, GUI-thread in-process service that accepts a copied full canonical `KIID_PATH`, resolves it against the live hierarchy and invokes the native `SCH_ACTIONS::changeSheet` transaction remains required. It must support an empty target sheet without requiring an item or silently zoom-fitting. No KUA path-navigation API can safely be inferred from this unrelated PCB/DRC delta.

This is source-only re-verification. It does not claim that KUA has built or live-tested KiCad master `b720909`; the accepted production pin stays `984d9ebb`. No KUA API/runtime, source pin or root #3 / consumer #31 acceptance checkbox changes in this audit.


### 11. Full navigation dependency re-verification — f1071ac to b720909 (2026-12-26)

The first current-master audit in this proposal began at KiCad source mirror commit `f1071ac5732b8f95982ed0d2360ede483bc5fa6c`. The current upstream master remains `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact end-to-end upstream comparison is [f1071ac...b720909](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...b720909b6cf1e733af35e37b4d6fc0b513bb8731): **12 commits / 49 changed paths**. It combines the earlier field/Properties UI changes and the later PCB collision/DRC, 3D preview, calculator and toolbar changes already described in sections 9 and 10.

The only changed paths under `eeschema/` are field/property presentation paths: `dialogs/dialog_lib_fields_table.cpp/.h`, `dialogs/dialog_symbol_fields_table.cpp/.h`, `fields_grid_table.cpp`, `sch_field.cpp/.h`, and `widgets/sch_properties_panel.cpp/.h`. The `SCH_FIELD` changes concern field URL/text resolution, not sheet-path selection or navigation. The remaining changed paths are common field/property-grid UI, PCB API/DRC/geometry and presentation, PCB Calculator, and 3D preview.

**None of the 49 changed paths touches the navigation or dispatch route**: `api/proto/schematic/schematic_commands.proto`, `api/proto/common/commands/editor_commands.proto`, `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/kiface_base.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`. In particular, the interval does not change the separate API-server registration of `GetSchematicHierarchy` / `FocusOnItems`, the Eeschema `HandleInternalApiRequest` allow-list, or the legacy `MAIL_SCH_NAVIGATE_TO_SHEET` filename-first navigation mail receiver.

The exact-path conclusion is therefore unchanged at the full current-master head: `FocusOnItems` can switch to a requested path only when at least one valid item on that path is supplied, and it zoom-fits those item bounds; it is not an empty-sheet/path-only navigation service. The KIFACE in-process hook still has no canonical-path navigation operation, and legacy filename-first mail remains ambiguous for repeated instances sharing one screen. KUA's sheet-path operations remain read-only snapshots.

A KiCad-owned, frame-scoped, GUI-thread service accepting a copied full canonical `KIID_PATH`, resolving it against the current hierarchy and invoking native `SCH_ACTIONS::changeSheet` remains the required upstream dependency. It must support empty target sheets without requiring an item or silently zoom-fitting. No KUA path-navigation API can be inferred from this upstream delta.

This is source-only re-verification. It does not change the accepted production pin, add a KUA navigation API, provide live-editor evidence, or close the root #3 / consumer #31 navigation acceptance gate.


### Current KiCad master delta re-audit — 2026-12-26

KiCad master advanced 23 commits and 45 changed paths from `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` to `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`. The only sheet-model path in this delta that is adjacent to navigation is `eeschema/sch_sheet.cpp`: `SCH_SHEET::GetNoConnects()` now filters the R-tree overlap result by exact pin/no-connect position. This affects no-connect association during sheet transforms, not active-sheet selection or path resolution.

The interval does not change `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `eeschema/cross-probing.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/kiface_base.h`, or the Eeschema API request handler. The group move/rotate/mirror updates in `sch_edit_tool.cpp`, `sch_move_tool.cpp` and `sch_line_wire_bus_tool.cpp` retain the existing internal tool/commit path; they do not add a path-only navigation request or a KIFACE navigation bridge. The filename-based legacy navigation mail and its repeated-screen ambiguity therefore remain unchanged.

**Conclusion unchanged:** KUA still has no canonical full-`KIID_PATH`, empty-target-sheet navigation operation. A KiCad-owned frame-scoped GUI-thread bridge must resolve the copied path against the live hierarchy and invoke the native sheet transition; no KUA navigation API can be inferred from this master delta. This is source-only re-verification and does not change the accepted production pin, provide live-editor evidence, or close the root #3 / consumer #31 navigation gate.


<a id="sheet-navigation-current-upstream-b221dae"></a>

### 12. Current upstream sheet-navigation re-verification — `b221dae` baseline (2026-12-27)

This audit rechecks the exact in-process Eeschema navigation boundary against KiCad source-mirror master [`b221dae1030be378ecad4850ce568f31275511ba`](https://github.com/KiCad/kicad-source-mirror/tree/b221dae1030be378ecad4850ce568f31275511ba). The previously audited source was [`b720909b6cf1e733af35e37b4d6fc0b513bb8731`](https://github.com/KiCad/kicad-source-mirror/tree/b720909b6cf1e733af35e37b4d6fc0b513bb8731). The exact [compare](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...b221dae1030be378ecad4850ce568f31275511ba) contains **20 commits / 42 changed paths**.

The interval contains several adjacent Eeschema editing changes, but does not add a path-only navigation service:

- `eeschema/sch_sheet.cpp` tightens the association of no-connect markers with sheet pins by verifying the marker position after the spatial query. It does not change `SCH_SHEET_PATH` resolution or active-sheet navigation.
- `eeschema/tools/sch_selection_tool.cpp` excludes drag-selected items from one entered-group edit condition. Other changed Eeschema tool files (`sch_edit_tool.cpp`, `sch_line_wire_bus_tool.cpp`, and `sch_move_tool.cpp`) are editor interaction changes, not a new extension navigation boundary.
- The only change in `api/proto/common/commands/base_commands.proto` adds the `GetLocale` request/response; `common/api/api_handler_common.cpp` registers the corresponding locale handler. It adds no schematic command or active-sheet request.

The files that define the native navigation transaction and extension route are unchanged in this interval: `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/tools/sch_navigate_tool.h`, `eeschema/tools/sch_actions.cpp`, `eeschema/tools/sch_actions.h`, `eeschema/sch_edit_frame.cpp`, `eeschema/sch_edit_frame.h`, `eeschema/api/api_handler_sch.cpp`, `eeschema/api/api_sch_utils.cpp`, `api/proto/common/commands/editor_commands.proto`, `common/kiway.cpp`, and `include/kiway.h`. `eeschema/cross-probing.cpp` is part of the diff, but its change is unrelated to navigation; the current master follow-up below records the exact delta.

#### 12.1 The existing native transition is still an internal tool action

`SCH_ACTIONS::changeSheet` is still registered as `eeschema.NavigateTool.changeSheet` with `AS_CONTEXT` scope ([action definition](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/tools/sch_actions.cpp#L1645-L1655), [action declaration](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/tools/sch_actions.h#L268-L280)). `SCH_NAVIGATE_TOOL::ChangeSheet()` obtains a `SCH_SHEET_PATH*` from the internal `TOOL_EVENT` and delegates to its private `changeSheet()` implementation ([handler](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/tools/sch_navigate_tool.cpp#L236-L244), [transition](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/tools/sch_navigate_tool.cpp#L317-L336)).

The transition rejects a path without a screen, cancels interactive work, clears the current selection, stores the outgoing screen's zoom, updates navigation history, clears focus, sets the current schematic path and displays the target sheet. `SCH_EDIT_FRAME::SetCurrentSheet()` also updates page number/count and the canvas ([frame transition](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/sch_edit_frame.cpp#L1195-L1225)). Those behaviors are the native contract a bridge must preserve; calling the frame setter alone is not equivalent.

#### 12.2 No new in-process extension route was added

`API_HANDLER_SCH` still registers `FocusOnItems` on the separate typed KIAPI server, while its `HandleInternalApiRequest()` path unpacks only `GenerateNetlistRequest` ([handler registration and internal request boundary](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/api/api_handler_sch.cpp#L160-L235)). `FocusOnItems` takes a target path together with one or more item identities and zoom-fits the selected items ([request schema](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/api/proto/common/commands/editor_commands.proto#L417-L430), [handler](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/api/api_handler_sch.cpp#L1253-L1285)); it is not an empty-sheet/path-only operation on the in-process KIFACE route.

`KIWAY::ProcessApiRequest()` forwards to `KIFACE::HandleApiRequest()` ([forwarder](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/common/kiway.cpp#L860-L864), [KIFACE virtual](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/include/kiway.h#L310-L329)); it does not dispatch arbitrary requests into the separate `API_HANDLER_SCH` registry. The legacy `MAIL_SCH_NAVIGATE_TO_SHEET` receiver remains filename-first and therefore ambiguous for repeated instances sharing one screen ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/eeschema/cross-probing.cpp#L730-L755)).

KUA's current `KUA_EditorApi` still exposes only read-only `ui_schematic_get_sheet_path_count` and `ui_schematic_get_sheet_path_at` snapshots ([public fields](https://github.com/Uhrendoktor/kicad-unstable-api/blob/8345b51a20403764ece8cb2c886cf1dd11ba7843/include/kicad_unstable_api/extension_api.h#L1063-L1093), [implementation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/8345b51a20403764ece8cb2c886cf1dd11ba7843/src/editor_api.cpp#L881-L910)). There is no KUA path setter or navigation callback. KiCad's top-level CMake configuration also continues to hide unannotated C++ symbols by default ([visibility settings](https://github.com/KiCad/kicad-source-mirror/blob/b221dae1030be378ecad4850ce568f31275511ba/CMakeLists.txt#L297-L300)); an extension must not link to Eeschema's internal `SCH_NAVIGATE_TOOL`, `SCH_ACTIONS`, `SCH_EDIT_FRAME` or `TOOL_MANAGER` objects.

#### 12.3 Required upstream service contract and acceptance

KiCad still needs a frame-scoped, GUI-thread in-process service that accepts a root-document identity and a copied, canonical full `KIID_PATH`; resolves that identity against the owning live schematic hierarchy; and invokes the existing synchronous `SCH_ACTIONS::changeSheet` route with a host-owned `SCH_SHEET_PATH`. The path pointer must remain host-owned and alive for the synchronous `RunAction` call. Return a copied result/current path and explicit invalid-document, invalid-path, wrong-editor and wrong-thread failures; do not expose `SCH_SHEET_PATH*`, `TOOL_MANAGER*` or other KiCad C++ objects across the KUA ABI.

The service must support an existing but blank target sheet without requiring an item or implicitly zoom-fitting. Exact-instance validation must distinguish repeated instances of one screen, reject stale/foreign-root paths without partial state changes, and preserve native cancellation, selection clearing, outgoing zoom, navigation history, focus and display behavior. Live acceptance must cover nested paths, repeated-screen instances, blank sheets, malformed/stale/cross-document paths, back/forward history, modified-state invariants and graceful Eeschema/PCB/KIFACE lifecycle.

**Conclusion for this baseline:** this section records source-only re-verification against upstream master `b221dae`. The current-master follow-up is below. The accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`. Neither audit adds KUA API/runtime behavior or claims a live editor test on its audited source revision.

---

<a id="sheet-navigation-current-upstream-0196e"></a>

### 12.4 Current master follow-up — `0196e6f` (2026-12-27)

The KiCad source mirror master advanced from `b221dae1030be378ecad4850ce568f31275511ba` to `0196e6f9a95af4cda16fe6790588b18c37118698`, commit “API: Raise exec plugins on macOS”. The exact compare contains **4 commits / 18 changed paths**.

This delta touches two files near Eeschema navigation, so they were inspected rather than treating the entire path as unchanged:

- `eeschema/cross-probing.cpp` changes the import-project-properties mail payload for Altium schematics: the existing import net-name map uses a tagged representation, and a new Altium sheet-name map payload is added. The change is in the import-property handling path, not the `MAIL_SCH_NAVIGATE_TO_SHEET` receiver. The filename-based navigation receiver remains unchanged: it still searches the hierarchy for the first screen whose filename matches, so repeated sheet instances remain ambiguous.
- `eeschema/schematic.h` adds storage/access for an imported Altium sheet-name map and adjusts the import-net-map optional accessor/member layout. It does not change `CurrentSheet`, hierarchy path resolution, or the native navigation action.
- The files defining the navigation transaction and in-process extension boundary remain unchanged in this interval: `eeschema/tools/sch_navigate_tool.cpp/.h`, `eeschema/tools/sch_actions.cpp/.h`, `eeschema/sch_edit_frame.cpp/.h`, `eeschema/api/api_handler_sch.cpp`, `eeschema/api/api_sch_utils.cpp`, `api/proto/common/commands/editor_commands.proto`, `common/kiway.cpp`, and `include/kiway.h`.

The previously established result therefore remains current: `SCH_ACTIONS::changeSheet` is available only through the Eeschema tool manager's internal action path, `FocusOnItems` remains item-bearing and zoom-fits through the separate API-server registry, the KIFACE internal request hook still accepts only its narrow internal request allow-list, and the legacy mail receiver still lacks exact `KIID_PATH` identity. There is still no path-only, frame-scoped KUA navigation service for blank targets or repeated instances.

**Conclusion:** this is a source-only follow-up against current upstream master `0196e6f`. The accepted KUA production/runtime source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; no KUA API/runtime change or live editor test on `0196e6f` is claimed. Root #3 / consumer #31 acceptance is unchanged.

---

<a id="native-cross-probe-and-net-highlight-boundary"></a>

## Native cross-probe and net-highlight boundary

**Status:** pinned-source audit and proposed append-only C ABI. No KUA cross-probe function is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** issue #31 cross-probe/highlight; parent issue #3 editor/document/navigation operations.

### Executive summary

KiCad already has a value-based, typed route for cross-probe net highlighting:

- The request is a generated protobuf value, `kiapi::internal::HighlightNets`, containing one or more UTF-8 net names.
- In project-manager mode, KiCad packs it with the exported `kiapi::common::PackKiwayApiMessage()` helper and sends it through exported `KIWAY::ExpressMail()` as `MAIL_CROSS_PROBE`.
- In standalone mode, KiCad sends the same protobuf value through exported `CROSS_PROBE_CLIENT::SendToFrame()` over the native local IPC API.
- Both target editors already register `HighlightNets` handlers and apply their normal user cross-probe preferences. An empty name clears the highlight.

This is a plausible first C-ABI cross-probe slice. It must remain a *single-net highlight/clear request* until the schematic receiver handles multiple names consistently. The two transports have different delivery guarantees: standalone IPC returns an outer API response, while project-manager KIWAY mail is normally processed synchronously but exposes no result to its sender. Neither guarantee proves that the requested highlight was applied. In particular, the standalone helper checks only the outer `ApiResponse.status`, not the embedded `HighlightNetsResponse.status`; a typed `CPS_DISABLED` result can still be carried inside an outer `AS_OK` response.

Native cross-probe selection synchronization is a separate, larger slice. It uses typed `SyncSelection` messages with a `SelectionSpec` oneof (footprint, pad, schematic symbol, sheet path, and other kinds), resolves model items in the target document, invokes native selection tools, and may flash the selection. It should not be approximated by directly mutating the local KUA selection group.

### 1. Native message and transport

All KiCad source links below use revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

#### 1.1 Typed value payload

[`api/proto/internal/cross_probe_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/internal/cross_probe_commands.proto) defines:

- `HighlightNets`: repeated UTF-8 `net_name` strings.
- `SyncSelection`: selection context, selection mode, a repeated `SelectionSpec` collection and an optional focus item.
- `SelectionSpec`: a oneof that carries value identities such as a footprint reference, pad reference/number or schematic sheet-instance path.

No native `EDA_ITEM*`, `BOARD_ITEM*`, tool, frame or commit pointer is needed in the cross-probe payload. The protobuf schema is internal KiCad API, not a KUA-owned stable ABI; KUA should expose only its own narrow operation and keep generated protobuf objects inside the host.

#### 1.2 Project-manager route

[`include/api/api_utils.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_utils.h#L125-L129) declares the exported `PackKiwayApiMessage()` helper. Its implementation in [`common/api/api_utils.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_utils.cpp#L427-L447) wraps a protobuf value in an `ApiRequest`, sets the native Kiway client name and serializes the request.

[`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L450) declares the exported `KIWAY` service and virtual `ExpressMail()` method. [`common/kiway.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L505-L515) constructs a `KIWAY_MAIL_EVENT` and processes it synchronously on the GUI thread unless the caller explicitly requests cross-thread queuing.

An `EDA_DRAW_FRAME` is a `KIWAY_PLAYER`; it inherits `EDA_BASE_FRAME`, which inherits the exported [`KIWAY_HOLDER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway_holder.h#L37-L66). The holder provides inline `HasKiway()` and `Kiway()` accessors, so a validated primary editor frame can resolve its owning project-scoped KIWAY synchronously without a process-global project guess.

The existing native senders prove the intended routing:
- [Eeschema `sendHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L405-L418) sends `MAIL_CROSS_PROBE` to `FRAME_PCB_EDITOR`.
- [PCB Editor `SendCrossProbeNetName()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L565-L590) sends the same message to `FRAME_SCH`.
- Both native `KiwayMailIn()` handlers parse the request and hand it to the editor's API handler: [Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L455-L491), [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L772-L795).

#### 1.3 Standalone route

When the source KIFACE has the standalone start flag, upstream uses [`CROSS_PROBE_CLIENT::SendToFrame()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/cross_probe_client.h#L37-L64) rather than KIWAY mail. The class is exported from common KiCad code. The implementation in [`common/api/cross_probe_client.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/cross_probe_client.cpp#L60-L80) resolves an announced peer socket (or the standard socket path) and synchronously sends the typed request; it returns true only when the remote API response status is `AS_OK`.

The source KIFACE's `IsSingle()` reflects the standalone start flag in [`include/kiface_base.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiface_base.h#L96-L106). A KUA wrapper must use the same mode split as the native Eeschema/PCB sender rather than assuming that a KIWAY mail event reaches an editor running in a different standalone process.

### 2. Highlight behavior and limitations

#### 2.1 Native settings are authoritative

Both editor handlers preserve the application's cross-probe preferences:

- [PCB `handleHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L3077-L3105) returns `CPS_DISABLED` when auto-highlight is disabled for Kiway/standalone cross-probe clients; otherwise it passes the net names to `PCB_EDIT_FRAME::HandleRemoteNetHighlight()`.
- [Eeschema `handleHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2739-L2767) applies the same preference check and calls `SCH_EDIT_FRAME::HandleRemoteNetHighlight()`.

Do not bypass these settings by changing render flags directly or inventing a second highlight implementation.

#### 2.2 Clear and multi-net differences

[`PCB_EDIT_FRAME::HandleRemoteNetHighlight()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L308-L360) explicitly clears highlight when it receives an empty list or a single empty name. It supports multiple named nets and updates PCB render settings, board highlight state, status panel and canvas refresh.

[`SCH_EDIT_FRAME::HandleRemoteNetHighlight()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L320-L332) accepts one `wxString`, checks that the net exists in the schematic connectivity graph, clears for an empty/unknown net, then updates the native net-chain and view highlight.

The Eeschema `HighlightNets` handler currently reads only `net_name(0)`; the PCB handler iterates every repeated name. Therefore the first public KUA function should take exactly one name or an empty string for clear. A future multi-net wrapper should wait until the native Eeschema receiver is made symmetric.

#### 2.3 Result semantics are asymmetric

In standalone mode, `CROSS_PROBE_CLIENT::SendToFrame()` returns a boolean derived from the **outer** `kiapi::common::ApiResponse.status` only. It does not unpack the `HighlightNetsResponse` stored in the envelope's `message` field. The registered API-handler wrapper sets the outer status to `AS_OK` whenever the typed handler returns a value response and successfully packs it—even when that typed response contains `CPS_DISABLED`. Consequently, `SendToFrame()` can return `true` for a request rejected by the user's auto-highlight preference. Its boolean proves outer request/response success, not `CPS_OK`, highlight application, or even that auto-highlight was enabled.

In project-manager mode, the native senders call `KIWAY::ExpressMail()` without setting `aFromOtherThread`, so its default `false` path invokes `ProcessEvent()` synchronously on the current thread. The call nevertheless returns `void`: the receiving `KiwayMailIn()` parses the payload, calls `m_apiHandler->Handle(request)`, and discards the returned `API_RESULT`. KUA therefore cannot observe `CPS_DISABLED`, a missing/unknown net, or another handler-level result through this route. This is synchronous dispatch without an acknowledgement, not asynchronous delivery. Do not label the return value `highlighted=true`.

The UI operation is also project-scoped: a KIWAY route can reach the peer editor belonging to the same project. It is not a generic way to address an arbitrary other open project.

### 3. Recommended first KUA C ABI

A bounded first operation is:

```c
int32_t (*ui_cross_probe_highlight_net)(uint64_t editor_frame, const char* net_name);
```

Semantics:

- `editor_frame` must resolve to a live primary Eeschema or PCB Editor frame on the GUI thread. Use the existing editor-frame registry/handle validator and the owning frame's `KIWAY_HOLDER`; do not accept project IDs, frame pointers or caller-provided KIWAY pointers.
- `net_name` is a NUL-terminated UTF-8 net name. An empty string requests native clear-highlight. Reject a null pointer, an overlong input, malformed UTF-8 and an invalid/stale/cross-editor frame before dispatch.
- The host creates `kiapi::internal::HighlightNets`, adds the one supplied name (or an empty name for clear), and routes it exactly as KiCad does:
  - standalone KIFACE: `CROSS_PROBE_CLIENT::SendToFrame(peerFrameType, message)`;
  - project-manager KIFACE: `PackKiwayApiMessage(message, payload)` then `KIWAY::ExpressMail(peerFrameType, MAIL_CROSS_PROBE, payload, sourceFrame)`.
- Preserve native highlight settings. Do not directly alter `VIEW` render flags, board net state or schematic net-chain state.
- Return `1` when the standalone helper reports outer `ApiResponse.status == AS_OK`, or when the project-manager request has been packed and sent through the live peer's KIWAY route without a local dispatch failure. Neither result proves that the embedded `HighlightNetsResponse.status` is `CPS_OK` or that a visible highlight was applied; in standalone mode the helper can return `true` for an embedded `CPS_DISABLED` response, and project-manager KIWAY mail has no returned acknowledgement. Return `-1` for invalid arguments/handles, unavailable peer/transport, serialization failure, non-primary editor or GUI-thread/lifecycle violation. The initial operation need not use `0`.
- This operation changes only the counterpart editor's transient highlight. It must not change either editor's selection, current document, modified flag, save state or undo stack.
- An empty name explicitly clears the counterpart highlight. There is no separate subscription or cleanup token for this one-shot native command.

The host should validate all string lengths and UTF-8 before constructing the protobuf. Keep the generated protobuf message, KIWAY and CROSS_PROBE_CLIENT objects inside the host. No native pointer or C++ object crosses the extension ABI.

### 4. Separate follow-up: native selection synchronization

The native `MAIL_SELECTION` route is more involved than highlighting:

- Eeschema's [`SendSelectItemsToPcb()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L333-L402) maps selected schematic items to value-based `SelectionSpec` variants such as footprint reference, pad number and full sheet path.
- PCB's [`SendSelectItemsToSch()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L480-L638) maps board items back into schematic references/sheet paths.
- The receivers resolve those specifications in the target document and invoke the native selection tools. They also preserve recursion guards, optional flash behavior, and editor-specific sync preferences: [Eeschema handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2645-L2735) and [PCB handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L3022-L3075).

KUA should not implement this by taking its local `ui_selection_set_item_selected()` result and copying UUIDs into the other editor. The native cross-probe mapping contract is based on footprint references, pad numbers and sheet-instance paths, not necessarily equal UUIDs across the two documents. A future `ui_cross_probe_sync_selection()` should accept a typed, value-only list of supported source identities and let the existing target handler resolve/select items. It needs a result-bearing native API contract if callers must know which items were found or why sync was disabled.

### 5. Acceptance tests

For `ui_cross_probe_highlight_net()`:

1. Run with both Eeschema and PCB Editor open in the same project, and with one known net present in both documents.
2. From Eeschema, highlight the net in PCB; verify the native board highlight/render settings. Repeat from PCB to Eeschema and verify schematic connection/net-chain highlighting.
3. Send an empty name from each editor and verify the counterpart highlight is cleared.
4. Send an unknown net name; verify native clear behavior and no document-modified/undo changes.
5. Disable auto-highlight in the destination preferences; standalone mode must return the native non-success response; project-manager mode may report only dispatch because KIWAY mail currently drops the handler response.
6. Verify standalone peer lookup and missing-peer errors using `CROSS_PROBE_CLIENT`, and project-manager peer availability/dispatch through KIWAY mail.
7. Reject null/overlong/malformed UTF-8 names, stale/cross-editor frame handles, non-primary frames and off-GUI-thread calls without dispatch.
8. Verify the source and destination editor selection, active sheet/document, document-modified state and undo/redo history remain unchanged.
9. Close either peer, destroy frames, unload the extension and shut down KIFACE; verify no retained KIWAY, frame, message or callback pointer.

For later selection sync, add fixtures containing a schematic symbol/instance, a child sheet, a matching footprint and pad, and verify selection mapping, focus, optional flashing, recursion guards and disabled-preference behavior in both directions.

### Pinned source references

- [`MAIL_CROSS_PROBE` and `MAIL_SELECTION` command IDs](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L33-L40)
- [`PackKiwayApiMessage` exported declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_utils.h#L125-L129)
- [`PackKiwayApiMessage` client identity and serialization](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_utils.cpp#L427-L447)
- [`KIWAY::ExpressMail` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L430-L442) and [implementation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L505-L515)
- [`KIWAY_HOLDER` frame-owned project context](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway_holder.h#L37-L66)
- [Standalone `CROSS_PROBE_CLIENT` declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/cross_probe_client.h#L37-L64) and [synchronous response behavior](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/cross_probe_client.cpp#L60-L80)
- [Eeschema highlight sender](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L405-L452)
- [PCB highlight sender](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L565-L590)
- [Eeschema mail routing](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L455-L491) and [PCB mail routing](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L772-L795)
- [Eeschema native highlight handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2739-L2767)
- [PCB native highlight handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L3077-L3105)
- [PCB multi-net/clear highlight behavior](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L308-L360)
- [Eeschema single-net/clear highlight behavior](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L320-L332)
- [Eeschema native selection-to-PCB mapping](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L333-L402)
- [PCB native selection-to-schematic mapping](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L480-L638)

### Explicit status

- Native one-net highlight/clear transport: source audit complete; **KUA C ABI not yet implemented**.
- Native cross-probe selection synchronization: source routes exist; **KUA wrapper not yet implemented**.
- Selection mapping should remain separate from local KUA selection mutation and requires a real two-editor acceptance fixture.


### Candidate-source re-verification (2026-12-25)

The native cross-probe route was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- The `HighlightNets` protobuf moved from `api/proto/common/commands/cross_probe_commands.proto` / `kiapi::common::commands` in the earlier pin to [`api/proto/internal/cross_probe_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/cross_probe_commands.proto#L20-L24), package `kiapi.internal`. The `HighlightNets` payload remains a repeated UTF-8 `net_name` field at [lines 107–110](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/cross_probe_commands.proto#L107-L110). A KUA implementation synced to this pin must use the new generated header and namespace; this is a KiCad source/protobuf move, not a C ABI change.
- Eeschema still chooses the native standalone `CROSS_PROBE_CLIENT::SendToFrame()` route or packs the same request and calls `KIWAY::ExpressMail(..., MAIL_CROSS_PROBE, ...)` in project mode ([`eeschema/cross-probing.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/cross-probing.cpp#L406-L418)). PCB Editor makes the symmetric choice ([`pcbnew/cross-probing.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/cross-probing.cpp#L583-L596)).
- The new KIFACE `HandleApiRequest()` hook is not this cross-probe transport; the native highlight path remains a typed `HighlightNets` value on the dedicated IPC/KIWAY service. The empty-net clear convention remains. On the project-manager path, the default KIWAY dispatch is synchronous but the receiver's handler result is discarded; on the standalone path the helper reads only the outer API status, not the embedded `CPS_*` result.

The source route remains suitable for the existing narrowly scoped single-net highlight/clear C ABI proposal, provided it stays inside the KUA host and reports dispatch rather than remote acknowledgement. The implementation and paired live-editor acceptance in PR #145 remain pending; this note does not mark the capability implemented.

### Latest upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are separate evidence sets:

- **Accepted production source:** [KiCad source mirror `984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), which remains the source/runtime boundary used by KUA's production validation.
- **Latest upstream source audited here:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits ahead of the accepted production pin.
- This is a **source-only re-verification**. It does not claim that KUA has compiled the complete proxy, loaded a module, or run paired Eeschema/PCB smoke against this newer revision.

The transport route remains present and the relevant handler/sender blocks are unchanged from the accepted pin:

- The internal protobuf remains in package `kiapi.internal`; `HighlightNets.net_name` is still a repeated UTF-8 string and `HighlightNetsResponse` still carries a separate `CrossProbeStatus` ([schema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/internal/cross_probe_commands.proto#L20-L24), [message and response](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/internal/cross_probe_commands.proto#L107-L116)).
- Both editor senders still choose `CROSS_PROBE_CLIENT::SendToFrame()` in standalone mode and `PackKiwayApiMessage()` plus `KIWAY::ExpressMail(..., MAIL_CROSS_PROBE, ...)` in project-manager mode ([Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L406-L428), [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/cross-probing.cpp#L581-L598)).
- **Standalone result semantics need an important qualification.** `CROSS_PROBE_CLIENT::SendToFrame()` returns the boolean from its request helper, which tests only the outer `ApiResponse.status == AS_OK` ([client implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/cross_probe_client.cpp#L36-L80)). The API-handler registration wrapper packs a successful typed handler value into `ApiResponse.message` and sets the outer status to `AS_OK` ([wrapper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/api/api_handler.h#L151-L190), [envelope](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/envelope.proto#L88-L104)). Since each editor returns a value-bearing `HighlightNetsResponse` whose `status` field can be `CPS_DISABLED` when auto-highlight is disabled, the standalone helper can still return `true`; it does not unpack or inspect that inner status ([Eeschema handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L3087-L3115), [PCB handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L3332-L3361)). Therefore `true` means outer API request/response success, not `CPS_OK` or confirmed highlight application.
- **Project-manager result semantics also need precision.** The current `KIWAY::ExpressMail()` default path calls `ProcessEvent()` synchronously when `aFromOtherThread` is false ([declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/kiway.h#L450-L457), [implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L545-L555)). The native senders use that default. Both receiving `KiwayMailIn()` handlers call `m_apiHandler->Handle(request)` but discard its return value ([Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L456-L492), [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/cross-probing.cpp#L739-L745)). The transport is therefore normally synchronous but result-less: a sender cannot learn whether the typed result was `CPS_DISABLED`, whether the requested net existed, or whether the editor applied a highlight.
- The standalone client remains explicitly described as a workaround for standalone mode which may be removed when that mode is removed ([declaration and comment](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/api/cross_probe_client.h#L35-L51)). It should not be treated as a durable general cross-process extension ABI.
- The native multi-net asymmetry remains. Eeschema's handler reads only `net_name(0)`, while PCB Editor iterates all repeated names ([Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L3106-L3114), [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L3352-L3361)). Eeschema's `SetCrossProbeConnection()` can populate multiple signal names ([sender](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L431-L447)); the receiving asymmetry is why the first KUA operation should remain single-net or empty-for-clear.

The source-only audit confirms the original narrow host-side proposal remains feasible, but its result contract must describe transport-level success only. A stronger cross-probe acknowledgement would require a KiCad-owned result-bearing route or a transport that returns and inspects the typed `HighlightNetsResponse`. No KUA cross-probe capability is marked implemented by this appendix; the active implementation work remains in [PR #145](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145), whose branch and shared workflow are outside this documentation-only change.


### Upstream-master delta after PR #271 audit — 2026-12-25

PR [#271](https://github.com/Uhrendoktor/kicad-unstable-api/pull/271)
re-verified the cross-probe result boundary against KiCad source mirror
`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`. The upstream master branch has
since advanced one commit to
[`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c).

The one-commit comparison
[0ddb266...f1071ac](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c)
changes only these six PCB generator/commit files:

- `pcbnew/board_commit.cpp`
- `pcbnew/dialogs/dialog_global_deletion.cpp`
- `pcbnew/generators/pcb_tuning_pattern.cpp`
- `pcbnew/generators/pcb_tuning_pattern.h`
- `pcbnew/pcb_generator.h`
- `qa/tests/pcbnew/test_board_commit.cpp`

The new behavior removes an orphaned tuning pattern when its final member
track is deleted. None of the changed files intersects the cross-probe
senders/receivers, `HighlightNets` protobuf schema, or
`CROSS_PROBE_CLIENT`. Thus the #271 conclusions remain current at this
upstream tip: standalone success observes only the outer API envelope;
project-manager KIWAY mail does not return the receiver's typed status; and
Eeschema/PCB multi-net handling remains asymmetric.

This is a **source-only delta check**, not a KUA production build or live
Eeschema/PCB test. The accepted KUA production pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`. No KUA ABI implementation,
capability status or root acceptance item changes as a result.

### Current upstream-master re-verification — d51e9b (2026-12-25)

The preceding cross-probe source audit covered upstream master **f1071ac5732b8f95982ed0d2360ede483bc5fa6c**. Current master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**; KUA's accepted production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The compare from f1071ac to d51e9b contains **two commits / 27 changed paths**: the field-URL presentation change at commit e3efa3e925e51ac46897204142e0c7146b124539 and the PCB via-stack member-requirement change at d51e9b. None of those changed paths includes the cross-probe protobuf schema, Eeschema/PCB sender or receiver, standalone cross-probe client, KIWAY mail transport, or the API handler route.

The section above therefore remains current at d51e9b:

- The standalone client still observes the outer API envelope, not necessarily the nested `HighlightNetsResponse.status`; a successful outer response does not prove that the editor applied the requested highlight.
- The project-manager `KIWAY::ExpressMail` path remains normally synchronous for same-thread sends, but the receiving Eeschema/PCB mail handlers discard their typed `m_apiHandler->Handle(request)` result. There is no sender-visible acknowledgement of `CPS_DISABLED`, missing nets or application failure.
- The Eeschema receiver still reads only `net_name(0)`, while PCB Editor iterates repeated net names. Eeschema's sender can populate multiple names, so the receiving asymmetry remains material.
- The standalone socket/client route remains a separate transport with its own lifetime and shutdown considerations; it does not become an in-process KUA API.

No cross-probe sender/receiver, `HighlightNets` schema, `CROSS_PROBE_CLIENT`, `KIWAY::ExpressMail` or relevant API-handler file changed in this delta. The active #145 implementation branch remains owner-controlled and is not modified here.

This is a source-only current-master check. It changes no KUA ABI/runtime, does not claim live Eeschema/PCB acceptance at d51e9b, and leaves root #3 and consumer #31 cross-probe capability items unchecked.


### 11. Current upstream-master re-verification — b720909 (2026-12-26)

The preceding cross-probe audit ended at KiCad source-mirror master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. Current upstream master remains `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731) contains **10 commits / 22 changed paths**. It adds the typed PCB `CheckItemCollisions` query/handler and its geometry tests, preserves DRC exclusion item associations, and changes PCB/3D preview/calculator presentation. The board handler change registers a model-geometry collision query on `API_HANDLER_BOARD`; it is not a cross-probe sender, receiver or transport change.

**None of the 22 changed paths touches the cross-probe route**: `api/proto/internal/cross_probe_commands.proto`, `eeschema/cross-probing.cpp`, `pcbnew/cross-probing.cpp`, `common/api/cross_probe_client.cpp`, `include/api/cross_probe_client.h`, `common/kiway.cpp`, `include/kiway.h`, `eeschema/api/api_handler_sch.cpp`, or `pcbnew/api/api_handler_pcb.cpp`. The touched `pcbnew/api/api_handler_board.cpp` file only registers the new collision-query handler; it does not add a highlight handler or widen the KIFACE in-process allow-list.

The preceding result and behavior conclusions therefore remain current at `b720909`:

- `HighlightNets` still uses the internal protobuf and repeated `net_name` strings. The first KUA operation should remain single-net or empty-for-clear because Eeschema reads only `net_name(0)`, while PCB Editor iterates repeated names.
- Standalone `CROSS_PROBE_CLIENT::SendToFrame()` still reports the outer API envelope result rather than the nested `HighlightNetsResponse.status`; a successful boolean is not proof of `CPS_OK` or applied highlight.
- Project-mode `KIWAY::ExpressMail(..., MAIL_CROSS_PROBE, ...)` remains normally synchronous for same-thread sends, but both receiver mail handlers discard the typed `m_apiHandler->Handle(request)` result. The sender receives no acknowledgement of `CPS_DISABLED`, a missing net or application failure.
- The board-family `CheckItemCollisions` API-server command is a DRC/model-geometry query, not a cross-probe service or a KUA extension route.

The narrow KUA contract remains transport/dispatch acceptance only, not remote application acknowledgement. The active implementation remains owner-controlled in [PR #145](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145); no branch, fixture or shared runner from that PR is changed here.

This is source-only re-verification. It changes no KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested KiCad master `b720909`.

### Current upstream-master re-verification — `1ed62b5` (2026-12-26)
The preceding cross-probe audit ended at KiCad master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current upstream `KiCad/kicad-source-mirror` master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46) contains **18 commits / 37 changed paths**. The delta updates schematic group editing/moving/selection, bus-wire junction handling, sheet no-connect matching, symbol/library import behavior, local history and PADS/board import. It does **not** change any cross-probe protocol, sender, receiver, client, or transport route.

In particular, none of the changed paths includes `api/proto/internal/cross_probe_commands.proto`, `eeschema/cross-probing.cpp`, `pcbnew/cross-probing.cpp`, `common/api/cross_probe_client.cpp`, `include/api/cross_probe_client.h`, `common/kiway.cpp`, `include/kiway.h`, `eeschema/api/api_handler_sch.cpp`, or `pcbnew/api/api_handler_pcb.cpp`. The schematic move/group edits are unrelated to the `HighlightNets` sender/receiver schema and do not add a response path for the typed receiver result.

The previous cross-probe conclusions therefore remain current at `1ed62b5`: Eeschema reads only the first `net_name`, PCB Editor iterates repeated net names, and the project-mode mail receiver still discards the typed `HighlightNetsResponse.status`. A successful outer transport/dispatch result is still not proof that the remote highlight was applied. Acknowledgement, clear/unsubscribe lifecycle, and paired-editor live validation remain outstanding.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or root #3 / consumer #31 acceptance state, and it does not claim that KUA has built or live-tested KiCad master `1ed62b5`.

---

<a id="native-symbol-editor-lifecycle-integration"></a>

## Native Symbol Editor lifecycle integration

**Status:** pinned-source audit and integration proposal. The initial Symbol Editor frame-kind/root-registration slice is implemented. KiCad also has internal, result-bearing KIAPI handlers for opening, saving, saving a copy and reverting a library symbol; the remaining KUA gap is an in-process route to those handlers, identity snapshots and document lifecycle notifications.  
**Original audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400). The current accepted production source pin is [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); its Symbol Editor/API-server routing was re-verified on 2026-12-25 below.  
**Scope:** #31, section 1 — opening, identifying and observing the native Symbol Editor.

### Decision

KiCad already has a native path to create/retrieve the Symbol Editor and ask it to load an exact library symbol:

1. `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, ...)` returns the existing player frame or creates one through the Eeschema KIFACE.
2. `KIWAY::ExpressMail(FRAME_SCH_SYMBOL_EDITOR, MAIL_SCH_EDIT_LIBID, payload, ...)` sends a typed mail event. The Symbol Editor parses the payload as a `LIB_ID`, loads the symbol and raises its frame.

Both are public virtual methods on the exported `KICOMMON_API KIWAY` class. This is a safer foundation than linking to Eeschema's concrete `SYMBOL_EDIT_FRAME` methods.

KUA now exposes the player creation/reuse portion through `ui_symbol_editor_open(eeschema_frame)`. Its primary Eeschema frame registry retains that frame's KIWAY internally for the frame's lifetime, and the wrapper calls `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, true)` on the GUI thread. The Symbol Editor remains a separate KIWAY player, not the primary Eeschema frame.

**Implemented boundary:** `ui_symbol_editor_open(eeschema_frame)` validates a live primary Eeschema root, resolves its owning KIWAY from the frame registry, opens/reuses the native player, shows/raises/focuses it, and returns a stable opaque Symbol Editor root handle. No `KIWAY*`, `SYMBOL_EDIT_FRAME*` or `LIB_SYMBOL*` crosses the extension C ABI.

**Existing native KIAPI capability:** each live `SYMBOL_EDIT_FRAME` owns an `API_HANDLER_SYMBOL` and registers it with the process-wide `Pgm().GetApiServer()` when the frame is constructed; it deregisters the handler on close/destruction. The handler registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`. These typed commands have response semantics: `OpenLibraryItem` validates the document type and value `LIB_ID`, calls the symbol-editor context's `LoadSymbol()` and reports load failure; `SaveDocument` reports failure when no target library is associated or the native save fails (including read-only library cases). This is a real registration with the process-wide socket API server, not a frame-scoped KUA in-process dispatch API. The exported `KICAD_API_SERVER` publicly exposes handler registration/deregistration, but its request-string dispatcher and handler registry are private; incoming socket requests are queued to the wx main thread and then dispatched through that registry. The `OpenLibraryItem` protobuf contains only document type and `LIB_ID` (no Symbol Editor handle), so the process-wide registry does not provide an explicit target-player identity when more than one matching handler exists. KUA must not treat that global registration as a direct, deterministic call into the Symbol Editor associated with a particular opaque root handle. See [the document-operations dispatch audit](native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary) for the broader server and in-process boundary.

**Additional routing constraint from the accepted KiCad source pin `984d9ebb915cfca766b15527c391174a8afaab23`:** `KIFACE::HandleApiRequest` / `KIWAY::ProcessApiRequest` does not reach the live Symbol Editor handler. Eeschema's `IFACE::HandleApiRequest` selects only the primary `FRAME_SCH` player and forwards to its frame handler; if no primary schematic frame is open it falls back to the headless schematic `m_openHandler`. It does not select `FRAME_SCH_SYMBOL_EDITOR` or call `m_openSymbolHandler`. The `m_openSymbolHandler` is separately registered with `KICAD_API_SERVER` for a headless symbol context, but the KIFACE virtual does not route through that server registry. The virtual is synchronous and does not marshal work to the GUI thread. See [the exact call-path analysis in the document-operations proposal](native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary). Therefore the new virtual slot is not sufficient for Symbol Editor load/save; KiCad must add explicit Symbol Editor player/frame routing to the in-process dispatch service (or provide an equivalent frame-bound service) before KUA can wrap `OpenLibraryItem` or `SaveDocument`.

The live implementation proves player open/reuse and root-handle lifecycle. Still to implement/verify: the in-process handler route, exact loaded `LIB_ID` read-back, project-switch isolation, and document changed/saved notifications. Generic window lifecycle observers already expose show/hide/destroy events for the Symbol Editor root.

### Current accepted-source re-verification (2026-12-25)

The production pin confirms three distinct mechanisms; they must not be conflated:

1. **Live frame → global socket API registry.** The `SYMBOL_EDIT_FRAME` constructor creates `API_HANDLER_SYMBOL(this)` and calls `Pgm().GetApiServer().RegisterHandler(...)` ([frame construction](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L414-L423)). It deregisters that handler in the destructor ([destructor cleanup](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L431-L441)) and in `doCloseWindow()` ([close-window cleanup](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L950-L962)). The handler's constructor registers the typed commands ([handler registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L56-L74)); `handleOpenLibraryItem()` validates the symbol document type and `LIB_ID`, calls `context()->LoadSymbol(libId)`, and returns an error when the load fails ([typed load implementation](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L206-L239)). Thus the handler is not headless-only: a live Symbol Editor contributes a handler to the process-wide API server.

2. **Socket server → registered handler set.** `KICAD_API_SERVER` publicly exposes `RegisterHandler()` and `DeregisterHandler()`, but its request event and `handleApiRequestString()` are private ([server interface](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/api/api_server.h#L55-L146)). A request arriving from the listener is transferred to a wx event with `QueueEvent()` and processed on the main thread; `handleApiRequestString()` then iterates `m_handlers`, calls each `API_HANDLER::Handle()`, and stops when one handles the message ([socket-to-handler dispatch](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp#L254-L373)). That path is preference-dependent IPC, not a public in-process dispatch function for an extension.

3. **KIFACE → in-process cross-face hook.** The Eeschema KIFACE implementation's `IFACE::HandleApiRequest()` forwards to the primary `FRAME_SCH` player if present; otherwise it calls the headless schematic `m_openHandler`. It does not select the live `FRAME_SCH_SYMBOL_EDITOR` or invoke the headless `m_openSymbolHandler` ([Eeschema request route](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp#L1529-L1541)). `KIWAY::ProcessApiRequest()` synchronously invokes that virtual, without the socket server's queue-to-main-thread path. This matches the broader [KIFACE request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary).

There is one more frame-targeting constraint: the `OpenLibraryItem` request contains only `DocumentType` and `LibraryIdentifier` ([protobuf request](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/common/commands/editor_commands.proto#L38-L43)); it carries no Symbol Editor/player handle. Even though live handlers are registered globally, that message and the process-wide handler set do not define a deterministic call to the editor represented by a specific KUA root handle. A future KUA API therefore needs a KiCad-owned in-process service that accepts an explicit opaque frame/player identity, marshals execution to that player's GUI thread, and returns a copied typed response.

### 1. Pinned KiCad source audit

#### Frame identity and creation

- `FRAME_SCH_SYMBOL_EDITOR` is an explicit `FRAME_T` value in [`include/frame_type.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/frame_type.h#L20-L74), distinct from the primary `FRAME_SCH`.
- [`KIWAY`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L452) is declared `KICOMMON_API`. Its public virtual `Player(FRAME_T, bool, wxTopLevelWindow*)`, `ExpressMail(...)` and `KiFACE(...)` methods are the native entry points.
- [`KIWAY::Player()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L388-L453) first checks the existing player-frame registry. If a matching frame exists, it returns it; otherwise, when creation is enabled, it gets the KIFACE and calls `CreateKiWindow()`. This is the native duplicate-avoidance mechanism for a given KIWAY instance and frame type.
- Eeschema's [`CreateKiWindow()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/eeschema.cpp#L456-L483) handles `FRAME_SCH_SYMBOL_EDITOR` by constructing `SYMBOL_EDIT_FRAME(aKiway, aParent)`.

The implemented `ui_symbol_editor_open(eeschema_frame)` uses `Player(FRAME_SCH_SYMBOL_EDITOR, true)` on the GUI thread, shows/raises/focuses the top-level window, and returns its root handle. Repeating the operation against the same Eeschema/KIWAY returns the same handle. The implementation uses one root-handle registry entry per live Symbol Editor window; project isolation remains an acceptance-test requirement for configurations with multiple simultaneous KIWAY contexts.

#### Loading the exact library item

There are two native routes with different guarantees. The legacy mail route described below is fire-and-forget; however, the same Symbol Editor now has a typed KIAPI route which returns a real handler response. KUA should prefer a KiCad-owned in-process dispatch to that existing handler rather than change the legacy mail contract or call `SYMBOL_EDIT_FRAME` directly.

The pinned [mail command enum](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L45-L72) includes `MAIL_SCH_EDIT_LIBID`, `MAIL_LIB_HAS_UNSAVED` and `MAIL_LIB_SAVE_ALL`.

[The Symbol Editor's `KiwayMailIn()` handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2030-L2090) handles `MAIL_SCH_EDIT_LIBID` by parsing the payload as a `LIB_ID`, calling `LoadSymbol(libId, 1, BODY_STYLE::BASE)`, then raising the frame. The handler currently discards the boolean returned by `LoadSymbol()`; it also leaves the mail payload unchanged for both malformed IDs and missing library items. The project/library context therefore comes from the KIWAY/player instance receiving the mail. This is the native load route to extend for project-generated libraries such as `KBlocks.kicad_sym`.

[`KIWAY::ExpressMail()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L505-L520) constructs a `KIWAY_MAIL_EVENT` and, for the default `aFromOtherThread = false`, dispatches it synchronously with `ProcessEvent()`. The API is therefore capable of returning a result through the referenced `std::string` payload when the receiver calls `mail.SetPayload()`; the existing Symbol Editor handler simply does not do so for `MAIL_SCH_EDIT_LIBID`. Other commands demonstrate the reply convention: `MAIL_LIB_HAS_UNSAVED` returns `yes`/`no`, and `MAIL_LIB_SAVE_ALL` returns `success`/`failed`.

The legacy mail route would need a reply-capable contract if KUA chose to keep using it. That is not the preferred route for the first KUA wrapper: `API_HANDLER_SYMBOL::handleOpenLibraryItem()` already accepts the typed `OpenLibraryItem` request, validates the requested document type and `LIB_ID`, calls the editor context's `LoadSymbol()` and returns an error when loading fails. It therefore supplies the native success/failure result that the legacy mail receiver discards.

The remaining work is an in-process dispatch seam from a live KUA Symbol Editor handle to that registered handler, then a copied current-identity result for callers. Until that exists, do not report load success from `ui_symbol_editor_open()`, the legacy mail payload or the fact that the frame was raised. Calling non-exported `SYMBOL_EDIT_FRAME::LoadSymbol()` directly is not a substitute: its header declaration does not make the implementation a stable module boundary.

#### Save and unsaved-state limits

The legacy mail handler reports `yes` / `no` for `MAIL_LIB_HAS_UNSAVED`, and `success` / `failed` for `MAIL_LIB_SAVE_ALL`. These are library-editor-wide results, not a per-symbol save result or a save-completed notification for the item KUA originally requested.

The modern `API_HANDLER_SYMBOL::handleSaveDocument()` is narrower: it validates the Symbol Editor document and busy state, calls `SYMBOL_EDITOR_CONTEXT::SaveSymbol()`, and returns an error if no library is associated or the save fails (including a read-only library). `SaveCopyOfDocument` and `RevertDocument` also have dedicated handlers and error results. KUA should reuse these handlers through the in-process dispatch seam, not infer a per-symbol save result from `MAIL_LIB_SAVE_ALL`.

- `MAIL_LIB_SAVE_ALL` saves all modified symbol libraries; it is not a narrowly scoped `Save(LIB_ID)` operation.
- `MAIL_LIB_HAS_UNSAVED` is a query, not an event subscription.
- A symbol created from a schematic and not yet saved to a library is a different state from a modified library symbol.
- The KIAPI save result confirms the save command outcome, but it is not itself a document-changed/saved subscription or a canonical file-path notification.

KUA must preserve these distinctions in its API. Do not expose a generic `symbol_saved` event or a per-item saved notification based solely on the library-wide mail response. The KIAPI save operation gives a command result; a future document-change/save observer still needs its own verified source/behavior.

#### Why not call `SYMBOL_EDIT_FRAME` directly?

[`SYMBOL_EDIT_FRAME`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.h#L70-L116) is an Eeschema implementation class with methods such as `GetCurSymbol()`, `SetCurSymbol()`, `LoadSymbol()` and `Save()`. It is not declared with a KiCad shared-library export annotation, and its implementation is compiled into the Eeschema KIFACE object/module. KiCad's global CMake configuration defaults to hidden C++ visibility ([lines 293–294](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)). A header declaration therefore does not make these out-of-line methods a safely linkable extension ABI.

Use the exported KIWAY service plus value snapshots. Do not cast an opaque window to `SYMBOL_EDIT_FRAME*` and invoke its private editor operations from KUA.

### 2. Current KUA boundary

The current KUA source confirms the gap:

- [`is_primary_editor_frame()`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_proxy.cpp#L75-L83) continues to distinguish the primary schematic and PCB EDA draw frames.
- [`notify_editor_window_created()`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_proxy.cpp#L1900-L1970) now has a separate `FRAME_SCH_SYMBOL_EDITOR` path which registers the `KIWAY_PLAYER` root without casting it to `EDA_DRAW_FRAME` and emits `KUA_EDITOR_SYMBOL_EDITOR` with null canvas/view fields.
- The public [`KUA_EditorKind` / `KUA_EditorContext`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h) now represents the Symbol Editor root in the callback. Generic window APIs can wrap/inspect it; primary document/GAL accessors remain restricted to registered primary draw frames.
- [`initialize_extensions(PGM_BASE*, KIWAY*)`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/extension_runtime.cpp#L87-L158) currently ignores the KIWAY argument rather than retaining an internal service reference.

The existing UI handle registry and window destroy tracking register each Symbol Editor window as its own editor root. A separate map retains the root opaque handle for the lifetime of that `KIWAY_PLAYER`, so repeated open calls and callback discovery agree on its identity. The open operation is resolved through the originating primary Eeschema frame rather than by searching child windows. Library-item loading remains a separate KIWAY/project-scoped operation.

### 3. Proposed KUA API flow

The exact public names can be decided during implementation. A minimal safe flow is:

1. **Acquire internal KIWAY context.** Implemented for player open/reuse: the primary frame registry stores the KIWAY pointer associated with that frame, and the UI operation accepts only that live frame's opaque handle. It is not stored globally or returned to the extension. Project switching/multiple-KIWAY tests remain open.
2. **Open or retrieve.** On the GUI thread call `Player(FRAME_SCH_SYMBOL_EDITOR, false)`; if no frame exists, call `Player(FRAME_SCH_SYMBOL_EDITOR, true)`. Return/reuse an opaque editor-root handle and focus the existing player when present. PR #92's exact-source test proves that two open calls return the same player/root handle; this is distinct from loading or identifying its active library item.
3. **Load by value identity.** Validate a fully qualified `LIB_ID` as bounded UTF-8 and route an `OpenLibraryItem` value request to the existing `API_HANDLER_SYMBOL` associated with the target Symbol Editor. Do not use the legacy `MAIL_SCH_EDIT_LIBID` path as a success-reporting API.
4. **Confirm readiness.** Return the KIAPI handler's success/error response and add a copied current `LIB_ID` snapshot so callers can confirm the actual loaded identity. A malformed ID, missing library/item and load failure must be distinguishable from success. A window-ready callback alone is not library-item readiness.
5. **Save/revert by value request.** Route `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` to the same editor handler and preserve its command-specific response. A successful save command is not a save-notification subscription.
6. **Observe lifecycle.** Deliver an editor-ready callback after the native window is created and its UI is ready. Reuse safe wxWindow close/destroy observation for editor-closed and handle revocation. Keep document/library changed and saved notifications separate: a close event is not proof of save.
7. **Expose identity/state snapshots.** Report editor kind, KIWAY/project scope, current `LIB_ID` (when available), unit/body style and unsaved state as copied fixed-width/value data. A stale or closed editor handle must be rejected.
8. **Preserve primary-editor isolation.** Opening/loading/editing the Symbol Editor must not change the primary schematic's active document, selection, view, undo stack or document-modified state.

Suggested C ABI shape (illustrative): `ui_symbol_editor_open()`, `ui_symbol_editor_load_library_item(editor, lib_id, ...)`, `ui_symbol_editor_save_document(editor, ...)`, `ui_symbol_editor_revert_document(editor, ...)`, `ui_symbol_editor_get_identity(editor, ...)`, `ui_symbol_editor_get_unsaved_state(editor, ...)`, and a scoped `ui_editor_observe_lifecycle()`. All additions must be append-only and size-checked; use opaque editor handles and snapshots. The save operation's immediate result and a later document-saved event must remain distinct.

#### Lifecycle and ownership requirements

- Each Symbol Editor root is scoped to the KIWAY/project context that created it; the same frame type in another project is a different editor.
- `Player()` returning an existing frame must reuse the registered KUA handle rather than creating duplicate handles for the same live window.
- Close/destroy invalidates the root and every child/resource handle owned by it; callbacks are revoked before extension shutdown or module teardown.
- A parent window, KIFACE or KIWAY context disappearing must invalidate only the handles owned by that context.
- All wxWidgets, KIWAY and mail calls run on the GUI thread. Background providers marshal requests to GUI and receive value-only callback results.
- No `KIWAY*`, `SYMBOL_EDIT_FRAME*`, `LIB_SYMBOL*`, native library manager, wxWindow pointer or native C++ layout crosses the extension C ABI.

### 4. Acceptance tests before marking #31 §1 implemented

1. Open a Symbol Editor from the real Eeschema process and verify the returned root has kind `SYMBOL_EDITOR`; open it a second time and prove the same KIWAY player/window is focused instead of duplicated.
2. Dispatch `OpenLibraryItem` for an existing symbol by `LIB_ID` and verify the native editor displays that exact library item and that the returned identity matches; reject malformed IDs and missing libraries/items with the handler's error result.
3. Load a symbol from a project-generated library (including a generated `KBlocks.kicad_sym`) in the owning project context; open the same nickname in a different project and prove identities do not collide.
4. Open two different project contexts and verify that editor/root handles, callbacks and close operations remain isolated.
5. Observe ready, close and destroy; confirm all stale handles are rejected, subscriptions are revoked and shutdown is graceful.
6. Query unsaved state, change a library symbol and save through `SaveDocument`; verify that writable saves succeed and read-only/no-library saves return errors. Distinguish the KIAPI command result from `MAIL_LIB_SAVE_ALL` (library-wide) and from a future per-document save notification. Verify that a schematic-origin unsaved symbol is not incorrectly reported as a library save.
7. Confirm that preview/open operations do not mutate the primary schematic document, selection, view or undo stack.
8. Build the production KIFACE modules against exact KiCad headers and verify KIWAY symbol availability/dynamic loading on supported platforms; run the lifecycle smoke against real Eeschema.

### 5. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad/KIWAY | Own player creation/reuse, Symbol Editor instance and native symbol-load/save behavior. |
| KUA | Retain/scope KIWAY internally; bridge player/mail calls; register a Symbol Editor root; expose safe editor kind, identity/state snapshots and lifecycle callbacks. |
| Consuming plugin | Decide which library symbol to open, interpret metadata/revisions, own publishing and business workflow. |

Until KUA root registration, identity confirmation and lifecycle behavior are implemented and live-tested, the Symbol Editor requirements in #31 remain open. This source audit identifies the native route; it does not mark the API capability complete.

#### Current production-pin references

- [Live Symbol Editor handler registration and deregistration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L414-L441)
- [Process-wide API server public/private boundary](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/api/api_server.h#L55-L146)
- [Socket listener queue and registered-handler iteration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp#L254-L373)
- [Eeschema KIFACE request fallback](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp#L1529-L1541)
- [`OpenLibraryItem` fields (no editor/player identity)](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/common/commands/editor_commands.proto#L38-L43)
### Latest upstream-master re-verification (2026-12-25)

The KiCad source mirror's current `master` is [`e3efa3e925e51ac46897204142e0c7146b124539`](https://github.com/KiCad/kicad-source-mirror/tree/e3efa3e925e51ac46897204142e0c7146b124539), 68 commits ahead of KUA's accepted production source pin [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23). This is a source re-verification only; the production build pin is unchanged.

The relevant source comparison confirms that the dispatch boundary has not moved:

1. **The live Symbol Editor still registers a typed handler only with the process-wide API server.** `SYMBOL_EDIT_FRAME` constructs `API_HANDLER_SYMBOL`, registers it with `Pgm().GetApiServer().RegisterHandler(...)`, and deregisters it during destruction. The `API_HANDLER_SYMBOL` implementation is byte-identical between the accepted production pin and current master; its constructor registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handlers. See [live frame registration and teardown](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441) and [typed handler registration](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/api/api_handler_symbol.cpp#L56-L74).

2. **The current Eeschema KIFACE hook still does not select a live Symbol Editor.** Although the surrounding `eeschema.cpp` file has changed since the accepted pin, the body of `IFACE::HandleApiRequest()` is byte-identical. It checks only `FRAME_SCH` and forwards to that primary `SCH_EDIT_FRAME`; otherwise it calls `m_openHandler->HandleInternalApiRequest(...)`. It does not resolve `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler`. [Current-master implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/eeschema.cpp#L1545-L1558).

3. **The result-bearing Symbol Editor operations exist, but their dispatch remains inside the socket-server registry.** `API_HANDLER_SYMBOL::handleOpenLibraryItem()` validates the symbol document and `LIB_ID`, calls `context()->LoadSymbol(libId)`, and returns an error on parse/load failure. `handleSaveDocument()` validates the document, rejects busy/no-library cases, invokes `context()->SaveSymbol()` and reports save failure (including a read-only library). Save-copy and revert also have typed handler results. The handler source is byte-identical to the accepted production pin. [Current-master handler methods](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/api/api_handler_symbol.cpp#L207-L374).

4. **The API-server dispatcher is not an extension-callable frame dispatcher.** `KICAD_API_SERVER::RegisterHandler()` and `DeregisterHandler()` are public, but its `m_handlers` registry, request-event handler and `handleApiRequestString()` dispatcher are private. The socket listener's `onApiRequest()` queues a wx event; the event handler then invokes the private dispatcher, which searches the registered handlers. The API-server header and implementation are byte-identical between the production pin and current master. [Current-master API-server boundary](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/include/api/api_server.h#L72-L160) and [socket request queue/dispatch](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/api/api_server.cpp#L254-L373).

5. **The KIFACE route still has different execution semantics.** `KIWAY::ProcessApiRequest()` synchronously calls `KIFACE::HandleApiRequest()`; unlike the socket listener it does not queue the request to the GUI thread. Its implementation is byte-identical between the production pin and current master. [Current-master KIWAY forwarding](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/kiway.cpp#L860-L866).

6. **The typed open request has no explicit Symbol Editor/player target.** `OpenLibraryItem` carries only `DocumentType` and a `LibraryIdentifier`; it does not carry the KUA opaque Symbol Editor root or another explicit target-player identity. [Current-master request schema](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/api/proto/common/commands/editor_commands.proto#L39-L44).

#### Updated disposition

Current master confirms the existing proposal rather than closing the gap. A safe KUA implementation still requires a KiCad-owned in-process service that accepts the target live Symbol Editor/player identity, marshals the call to that editor's GUI thread, dispatches the existing typed operation against that exact handler, and returns a copied result. It must not infer the destination editor from a process-wide handler search or call unexported `SYMBOL_EDIT_FRAME` methods.

No KUA ABI, runtime behavior, fixtures, production source pin or live-editor acceptance evidence changes in this audit. No root #3 or consumer #31 implementation checkbox is changed.

### Pinned source references

- [Frame types](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/frame_type.h#L20-L74)
- [Exported KIWAY interface](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L452)
- [KIWAY Player open/reuse](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L388-L453)
- [KIWAY mail dispatch](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L500-L530)
- [Eeschema player construction](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/eeschema.cpp#L456-L483)
- [Legacy Symbol Editor mail handling](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2030-L2090)
- [Symbol Editor KIAPI handler and result semantics](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L66-L284)
- [Symbol Editor value context](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L35-L130)
- [OpenLibraryItem request](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/common/commands/editor_commands.proto#L35-L52)
- [Symbol Editor implementation declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.h#L70-L116)
- [Mail command IDs](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L45-L72)
- [KiCad hidden-visibility defaults](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)

### 9. Current KiCad master re-verification — b720909 (2026-12-25)

The prior Symbol Editor dispatch audit ended at source mirror commit **e3efa3e925e51ac46897204142e0c7146b124539**. Current KiCad master is **b720909b6cf1e733af35e37b4d6fc0b513bb8731**, **79 commits ahead** of KUA's accepted production/runtime pin **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from e3efa3e to b720909 contains **11 commits / 23 changed paths**. The delta is limited to 3D preview, board collision-query/DRC geometry and exclusion-marker logic, PCB calculator UI, and PCB toolbar changes. It contains no Eeschema Symbol Editor frame, Symbol Editor handler, editor command schema, common API-server or KIWAY routing path.

#### 9.1 Exact dispatch files remain at the production source boundary

The following files are byte-identical between the accepted production pin and current master:

- `eeschema/symbol_editor/symbol_edit_frame.cpp` — live frame construction, `API_HANDLER_SYMBOL` registration with `Pgm().GetApiServer()`, and deregistration during teardown ([current-master registration and teardown](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441));
- `eeschema/api/api_handler_symbol.cpp` — typed `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handler registration and implementation ([registration](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/api/api_handler_symbol.cpp#L56-L74), [operations](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/api/api_handler_symbol.cpp#L207-L374));
- `api/proto/common/commands/editor_commands.proto` — typed request schema ([`OpenLibraryItem`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/api/proto/common/commands/editor_commands.proto#L39-L44));
- `include/api/api_server.h` and `common/api/api_server.cpp` — handler registry visibility and socket event/dispatch path ([server API](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/include/api/api_server.h#L72-L160), [request queue and dispatcher](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/api/api_server.cpp#L254-L373));
- `common/kiway.cpp` — synchronous forwarding to the KIFACE virtual ([`KIWAY::ProcessApiRequest`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/kiway.cpp#L860-L866)).

The surrounding `eeschema/eeschema.cpp` file is **not** byte-identical to the accepted production pin. However, the `IFACE::HandleApiRequest()` function body itself is byte-identical: it resolves only the primary `FRAME_SCH` / `SCH_EDIT_FRAME`, otherwise forwards to `m_openHandler->HandleInternalApiRequest(...)`, then returns false. It still does not select `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler` ([current-master function](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/eeschema.cpp#L1545-L1558)).

#### 9.2 Disposition is unchanged

The Symbol Editor continues to own a live `API_HANDLER_SYMBOL` on the process-wide native socket API server. That typed handler provides useful load/save/revert operations and result semantics, but it does not create an extension-callable, frame-scoped in-process service. The current KIFACE route remains a different execution path and does not target the live Symbol Editor player. `OpenLibraryItem` still carries only a document type and library identifier; it does not identify a target Symbol Editor/player.

A safe KUA operation still requires a KiCad-owned in-process service that accepts the target live Symbol Editor/player identity, marshals execution to that editor's GUI thread, invokes the existing typed operation against the exact handler, and returns a copied result. Do not infer the destination from a process-wide handler search or call unexported `SYMBOL_EDIT_FRAME` methods.

This is source-only re-verification against upstream master `b720909`. It changes no KUA ABI/runtime, accepted production pin, fixtures or live-editor acceptance evidence, and no root #3 / consumer #31 implementation checkbox changes.


### 10. Latest upstream-master re-verification — 1ed62b5 (2026-12-26)

KiCad source-mirror master is now `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`. The accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`. The exact upstream interval from the previous audit head `b720909b6cf1e733af35e37b4d6fc0b513bb8731` to current master is [18 commits / 37 changed paths](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46).

#### 10.1 Changed-path disposition

The interval adds Eeschema-side changes, but they do not add a Symbol Editor/player dispatch route:

- `eeschema/eeschema_jobs_handler.cpp` changes the CLI schematic-loading path to load symbol libraries before processing. This is a command-line schematic-job/library-resolution change; it does not register a player-scoped Symbol Editor handler or add a KIFACE request route.
- `eeschema/sch_sheet.cpp` changes `SCH_SHEET::GetNoConnects()` to filter spatial-query candidates by exact pin/no-connect position. This is sheet-model connectivity geometry, not Symbol Editor window or request dispatch.
- `eeschema/sch_edit_tool.cpp`, `eeschema/tools/sch_move_tool.cpp`, `eeschema/tools/sch_line_wire_bus_tool.cpp`, `eeschema/tools/sch_selection_tool.cpp`, and related connectivity paths refine schematic editing/move behavior. They do not add a Symbol Editor target identity to the API handler or KIFACE interface.

The compare contains no change to the Symbol Editor frame implementation, Symbol Editor API handler, editor-command schema, common API-server dispatch, or KIWAY/KIFACE routing. The following dispatch-critical files were also fetched at both endpoints; their Git blob SHAs are identical between `b720909` and `1ed62b5`:

- `eeschema/symbol_editor/symbol_edit_frame.cpp` and `.h`;
- `eeschema/api/api_handler_symbol.cpp` and `.h`;
- `api/proto/common/commands/editor_commands.proto`;
- `eeschema/eeschema.cpp`;
- `include/kiway.h` and `common/kiway.cpp`;
- `include/api/api_server.h` and `common/api/api_server.cpp`;
- `include/kiface_base.h`.

#### 10.2 Current-master source references and disposition

- [Live Symbol Editor frame registration/teardown](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441) still registers `API_HANDLER_SYMBOL` with the process-wide `Pgm().GetApiServer()` and deregisters it during frame teardown.
- [Typed Symbol Editor handler registration](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/api/api_handler_symbol.cpp#L56-L74) and [result-bearing operations](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/api/api_handler_symbol.cpp#L207-L374) still provide open/list/save/save-copy/revert behavior through the socket-server handler.
- [The Eeschema `IFACE::HandleApiRequest()` path](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/eeschema.cpp#L1545-L1558) remains restricted to the primary `FRAME_SCH` / `m_openHandler` route; it does not select `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler`.
- The [`OpenLibraryItem` request](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/api/proto/common/commands/editor_commands.proto#L39-L44) still carries document type and library identifier, not an explicit target Symbol Editor/player identity.
- The [API-server registry surface](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/include/api/api_server.h#L72-L160) and [request dispatcher](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/api/api_server.cpp#L254-L373) remain the process-wide socket route; the [KIWAY forwarding implementation](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/kiway.cpp#L860-L866) still calls the KIFACE virtual synchronously rather than routing to the Symbol Editor's registered handler.

**Conclusion unchanged:** the typed Symbol Editor commands exist, but there is still no extension-callable, frame-scoped, GUI-thread in-process service that targets a specific live Symbol Editor and returns copied result values. The required KiCad-owned bridge must accept an explicit player identity, marshal to that editor's GUI thread, invoke the existing typed operation against the matching handler, and copy its result across the boundary. Do not search the process-wide handler registry to guess the target, call unexported `SYMBOL_EDIT_FRAME` methods, or expose KiCad pointers through the KUA ABI.

This is source-only re-verification against upstream master `1ed62b5`. It changes no KUA ABI/runtime, accepted production pin, fixture or live-editor evidence, and does not close the root #3 / consumer #31 Symbol Editor dispatch gate.

### Document state and save semantics

**Status:** pinned-source audit and KUA design recommendation; no KUA API is added by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400).  
**Roadmap:** #31 — Symbol Editor load/save and document lifecycle; related to #3 document state and API dispatch.

#### Summary

KiCad already has result-bearing Symbol Editor commands for open, save, save-copy and revert. It also has an unsaved-state mail query. These surfaces do **not** provide one consistent per-symbol dirty-state contract:

- `GetOpenDocuments` reports the current symbol's `LIB_ID` and optional project identity, but no dirty flag.
- `SYMBOL_EDIT_FRAME::IsContentModified()` is an aggregate over the current symbol screen **and** modified writable library buffers.
- `MAIL_LIB_HAS_UNSAVED` is also editor-wide and deliberately treats symbols opened from a schematic differently.
- `MAIL_LIB_SAVE_ALL` reports the result of saving all modified symbol libraries, not the result of saving one current symbol.
- The KIAPI `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handlers return command success/error for their respective operation. A command response is not a later document-saved notification.

KUA should preserve those distinctions. It should not expose the frame-wide mail query as `current_symbol_is_dirty`, nor infer a save-completed event from an immediate command result.

#### 1. Native source behavior

##### Current document identity

`API_HANDLER_SYMBOL::handleGetOpenDocuments` returns an empty response when no symbol is loaded. Otherwise it adds one `DocumentSpecifier` built from the current symbol's `LIB_ID`; when the Symbol Editor belongs to a non-null project, the response also carries project name and path. It does not include modified state, save path, or a dirty-generation counter.

Source: [`api_handler_symbol.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L171-L204).

##### Modified state is not per-symbol

The frame-backed `SYMBOL_EDITOR_CONTEXT::IsContentModified()` delegates directly to `SYMBOL_EDIT_FRAME::IsContentModified()`.

The frame implementation returns true when either:
1. the current symbol's screen is content-modified and a current symbol exists; or
2. any library buffer known to the Symbol Editor library manager is modified and is not read-only.

That second condition is not scoped to the currently loaded symbol or its library. A true result can therefore mean that another open/managed library buffer is modified. It is an aggregate editor-content predicate, not a per-document dirty bit.

Sources: [`symbol_editor_context.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L56) and [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2248-L2275).

##### The legacy unsaved query is editor-wide and source-sensitive

`SYMBOL_EDIT_FRAME::KiwayMailIn()` implements:

```cpp
bool unsaved = HasLibModifications() || ( IsContentModified() && !IsSymbolFromSchematic() );
```

It returns `yes` or `no` through the `MAIL_LIB_HAS_UNSAVED` payload. The explicit exclusion for a symbol originating from a schematic is intentional: that symbol is saved with the schematic, so saving all symbol libraries cannot clear its schematic-owned modification state. `HasLibModifications()` still contributes independently, so the result can be true because of a modified library buffer even when the current symbol is schematic-sourced.

The adjacent `MAIL_LIB_SAVE_ALL` case returns `success` or `failed` from `saveAllLibraries(false)`. That is a library-wide operation and result, not a save result for the current `LIB_ID`.

Source: [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2067-L2083).

##### KIAPI save and revert commands have explicit command results

- **OpenLibraryItem:** validates the document type and `LIB_ID`, then calls the Symbol Editor context's `LoadSymbol`. Invalid identifiers and failed loads return an error response.
- **SaveDocument:** rejects a symbol with no library nickname (directing callers to SaveCopy), validates the requested document, checks the editor busy state, and calls `SaveSymbol()`. The frame context's `SaveSymbol()` requires a current symbol, a non-empty library nickname, a writable target library, and successful `SaveLibraryHeadless`. A successful handler result therefore means that this save command completed successfully under those checks.
- **SaveCopyOfDocument:** validates the document and busy state, then validates the destination directory, overwrite policy and `.kicad_sym` extension before calling `SaveSymbolCopy`. Its result belongs to that copy operation.
- **RevertDocument:** validates the document and busy state, then invokes the context's revert operation and reports an error if it returns false.

Sources: [Symbol Editor handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L206-L340) and [frame-backed context operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L112).

These KIAPI handlers are the preferred behavior to reuse. They already perform native validation, busy checks and library permission checks. KUA should not reproduce those rules using direct calls into private `SYMBOL_EDIT_FRAME` or library-manager methods.

#### 2. What KUA must not claim

| Native signal or operation | What it actually means | What it does not prove |
|---|---|---|
| `GetOpenDocuments` | Current loaded `LIB_ID` and optional project identity | Current-symbol dirty state, save path, or saved notification |
| `SYMBOL_EDIT_FRAME::IsContentModified()` | Current screen dirty **or** any modified writable library buffer | That the current symbol alone is dirty |
| `MAIL_LIB_HAS_UNSAVED` | Editor-wide unsaved predicate with special handling for schematic-origin symbols | A per-symbol dirty flag or a library-only dirty flag |
| `MAIL_LIB_SAVE_ALL` | Result of saving modified symbol libraries | Result of saving the active symbol only |
| `SaveDocument` success | The requested native save command succeeded | A future save event, file watcher completion, or no other dirty buffers |
| `SaveCopyOfDocument` success | The requested copy operation succeeded | That the current document was rebound to the copy |
| `RevertDocument` success | Native revert handler accepted/completed its command path | A generic "document saved" event |

In particular, KUA must not map `MAIL_LIB_HAS_UNSAVED` to a boolean named `current_symbol_is_dirty`. That would be a semantic bug for both multi-buffer library editing and schematic-origin symbols.

#### 3. Recommended KUA contract

The current roadmap needs two separate concepts, not one overloaded flag:

1. **Current document state:** identity of the loaded symbol (project identity when present plus `LIB_ID`), its source kind (library-backed, schematic-origin, or a new unsaved symbol), and a dirty flag only if KiCad supplies a source-backed predicate scoped to that current document.
2. **Editor/library aggregate state:** whether the Symbol Editor has any unsaved library work across its managed buffers. This may be exposed only as an explicitly named aggregate, with semantics matching a pinned native implementation.

Until a KiCad-owned in-process handler or status service can return a trustworthy per-document dirty state, KUA should expose identity and command results but leave `current_document_is_modified` unavailable. If an aggregate query is retained, name and document it as editor-wide; do not silently substitute it for per-document state.

Save APIs should return a KUA status mapped from the native handler response. Keep save-copy and revert separate. Do not promise that successful save means the whole Symbol Editor is clean: other library buffers may still be modified, and schematic-origin symbols have a different owner for persistence.

#### 4. Future notifications require a separate native contract

The audited handlers are command handlers and snapshots; the source inspected here does not establish a KUA-ready, per-symbol document-changed or document-saved callback. Do not synthesize one from polling `MAIL_LIB_HAS_UNSAVED` or from the return of `SaveDocument`.

Before adding notifications, KiCad should provide a frame-scoped lifecycle/status seam with explicit identity and transition semantics. At minimum, the contract must distinguish:
- current-symbol content changed / reverted;
- library-buffer state changed, including changes in a buffer other than the current symbol;
- active symbol identity changed (open, switch, close, reload);
- a specific save command completed successfully or failed;
- the aggregate editor/library dirty state changed.

Notifications should carry a copied identity snapshot and a generation or equivalent ordering token, run on the owning editor GUI thread, and be invalidated before the editor context is destroyed. A save-command completion event must reference the command/request that completed; it must not be interpreted as a global clean-state assertion. If KiCad cannot supply these transitions reliably, keep explicit snapshot queries and command results rather than inventing event semantics inside KUA.

#### 5. Acceptance tests for a future implementation

1. Open a library-backed symbol, query identity, modify it, undo back to the saved state, modify again, save, and verify dirty-state transitions only when a source-backed per-document predicate exists.
2. Modify a different library buffer while another symbol is active. The current-symbol dirty result must stay scoped to the active symbol while the editor-wide aggregate becomes dirty.
3. Open a symbol from a schematic. Confirm its source kind and prove that the library-unsaved query does not misclassify its schematic-owned edits as symbol-library edits.
4. Save a writable library symbol and verify command success. Attempt to save to a read-only library and verify the native error response is preserved.
5. Save a new/unsaved symbol copy to a writable `.kicad_sym` path; test invalid path, existing target without overwrite, and wrong extension.
6. Revert a library-backed symbol and verify the identity and native content after revert; distinguish this from save completion.
7. Close or switch the Symbol Editor while an observer is registered. Verify callbacks are revoked before the editor/module lifecycle ends and stale handles are rejected.
8. Keep selection, active schematic document, editor view and undo state in the primary Eeschema frame unchanged during Symbol Editor state queries and save/revert operations.

#### 6. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad | Provide frame-scoped access to existing Symbol Editor handlers and, if required, an authoritative current-document dirty/status and lifecycle notification contract. |
| KUA | Expose copied identity/state snapshots and map native command results to fixed-width KUA statuses; scope callbacks and handles to a live Symbol Editor root. |
| Extension | Decide which symbol to open, own revision/publish workflow, and interpret plugin-specific persistence/business rules. |

This audit is a source-backed design slice for #31. It does not claim that KUA currently exposes Symbol Editor load/save, dirty-state or document-changed APIs.

---

<a id="selection-observer-lifecycle-close-begin-veto-and-shutdown"></a>

## Selection observer lifecycle: close-begin, veto and shutdown

**Status:** source-backed integration proposal; no KUA API or runtime capability is added here.  
**KUA source baseline:** `956855d0efb434eba7a5c603f00bcdbfd5976357`.  
**Accepted KiCad production source pin:** `984d9ebb915cfca766b15527c391174a8afaab23`.  
**Current KiCad source-mirror master:** `1ed62b5336bb1915348f6e3bf1c2b564a0921b46` (identical to the source audit already recorded in PR #395).  
**wxWidgets production CI version:** 3.4.0.  
**Scope:** consumer issue #31, selection notifications and lifecycle; SDK issue #117, callback/unsubscription/shutdown semantics; owner-controlled PR #223.

### Executive summary

The KUA host deliberately invalidates selection-observer registrations at the beginning of a primary editor frame's `wxEVT_CLOSE_WINDOW` event, before KiCad decides whether that close can proceed. This is safe against callbacks running while native document teardown starts, but it creates a real recovery hole when KiCad vetoes the close:

1. KUA's later-bound `Bind(wxEVT_CLOSE_WINDOW, ...)` handler runs before the earlier `EDA_BASE_FRAME::windowClosing()` handler.
2. KUA erases the frame's selection-observer entries and releases the native selection timer, then calls `event.Skip()` so KiCad's earlier `Connect()` handler can decide the close.
3. KiCad can veto the event and leave the frame alive. The KUA observer token has already been removed.
4. The public window-observer API exposes only `SHOWN`, `HIDDEN` and `DESTROYING`. A vetoed close need not produce any of those notifications, so a C extension using the published callback surface cannot reliably know when to re-subscribe. A C++ extension can obtain a borrowed frame window; however, a direct wxWidgets workaround is not yet a supported or validated close-outcome mechanism, as detailed below.

The current public selection contract says the observer is revoked when close begins even if the close is later vetoed, and a still-open frame must re-subscribe. The public C ABI/window-observer callback surface does not provide the close-cancelled signal needed to do that. C++ extensions can obtain a borrowed `wxWindow*` and could investigate a direct wxWidgets event binding, but that is not currently a documented or validated close-outcome contract; see §2.1. This is a contract/API seam, not merely an omitted branch in the #223 sample.

There is a second, related but distinct case at KIFACE shutdown: the host disables callbacks and clears the observer map before calling extension shutdown. A still-owned C++ RAII wrapper then holds a stale token; `reset()` correctly receives `-1`, even though the host has already revoked the native observer. The sample must not report this as an ordinary unsubscription failure.

### 1. Exact KUA close-event order

The source path is in `src/kiface_proxy.cpp`:

- `notify_editor_window_created()` installs a dynamic `window->Bind(wxEVT_CLOSE_WINDOW, ...)` handler after the KiCad frame has been created.
- That handler calls `clear_selection_observers_for_frame(window)`, clears canvas subscriptions and destroys overlays, then calls `event.Skip()`.
- `clear_selection_observers_for_frame()` erases every `g_selection_observers` entry for the frame and calls `release_native_selection_observer()` for the affected editor-frame handles.

Pinned source links:
- [KUA close handler](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L2449-L2464)
- [KUA per-frame selection-observer erasure](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L1109-L1127)

#### Why KUA's handler runs before KiCad's close decision

KiCad's `EDA_BASE_FRAME` constructor calls legacy `Connect(wxEVT_CLOSE_WINDOW, ...)` for `EDA_BASE_FRAME::windowClosing()` at [common/eda_base_frame.cpp:182](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/eda_base_frame.cpp#L182). KUA binds its lambda later, after frame creation.

This order is not inferred from the source line order alone. The production wxWidgets 3.4.0 implementation shows that:
- `Connect()` and `Bind()` both register dynamic event-table entries through `DoBind()` ([wx/event.h:4000-4030](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/event.h#L4000-L4030)).
- `DoBind()` appends entries to the dynamic table ([event.cpp:1800-1820](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1800-L1820)).
- The dynamic table is traversed in LIFO / reverse registration order ([event.cpp:1882-1905](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1882-L1905), [event.cpp:1934-1948](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/common/event.cpp#L1934-L1948)).
- `wxEvent::Skip()` continues event processing to the next matching handler; without it, processing stops. See the [wxWidgets event-processing contract](https://www.ibaku.net/stable/overview_events.html) and [wxEvent::Skip() reference](https://www.ibaku.net/stable/classwx_event.html).

Therefore KUA's later-bound close lambda runs first. It clears the observer registry before `event.Skip()` advances to KiCad's previously connected close handler.

### 2. KiCad can veto after KUA has revoked the observer

The pinned `EDA_BASE_FRAME::windowClosing()` implementation has several early-veto paths:
- `m_closeInProgress` re-entry;
- a quasi-modal or modal dialog / nested event-loop close block;
- an editor-specific `canCloseWindow()` refusal, including unsaved or busy editor state.

For vetoable events these paths call `event.Veto()` and return. Only the accepted path sets `m_isClosing`, saves frame settings, calls `doCloseWindow()`, and schedules `Destroy()` for a non-modal frame. See [KiCad EDA_BASE_FRAME::windowClosing() at the audited source pin](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/eda_base_frame.cpp#L348-L455).

Because KUA clears observers before KiCad's handler decides, a veto leaves:
- the editor frame and document alive;
- the former KUA selection observer token absent from `g_selection_observers`;
- the native selection timer released when it was the last observer;
- no public callback that tells the extension the close was cancelled.

The comment in the KUA handler says a vetoed close requires a fresh subscription, and the public `ui_selection_observe` Doxygen contract says the same. However, the only public `KUA_UiWindowEventKind` values are:
- `KUA_UI_WINDOW_SHOWN`;
- `KUA_UI_WINDOW_HIDDEN`;
- `KUA_UI_WINDOW_DESTROYING`.

See the [public event enum](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L174-L182), [selection observer contract](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L796-L824), and [window observer API](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/include/kicad_unstable_api/extension_api.h#L1352-L1372). A vetoed close does not have to hide, show or destroy the frame. Those events cannot be used as a reliable close-cancelled signal.


#### 2.1 C++ extensions can access the borrowed wx window, but the recovery hook is unproven

The C++ SDK exposes `kua::borrowed_wx_window::get()`, which returns a borrowed pointer to the editor-owned wx window. ADR 0001 allows direct wxWidgets use from C++ extensions for plugin-owned UI, including event binding; it does not expose KiCad C++ internals through the SDK. It also explicitly says not to use an extension-facing KiCad binding as a workaround for missing host integration seams.

The borrowed-window wrapper is deliberately narrow: it resolves the KUA handle on each call, does not own or extend the native window's lifetime, and says the pointer may become unavailable after its native owner starts destruction. The API does not define the relative ordering of an extension-installed close handler against KUA's existing handler, how an extension can observe KiCad's final veto decision, or a safe post-dispatch point to inspect the frame without racing deferred destruction.

Accordingly, do not claim that a C++ extension is technically unable to attach a wxWidgets handler. The precise current gap is that the public C ABI/window-observer callbacks have no close-outcome signal, while a direct borrowed-wx handler has not been proven to detect veto reliably or to re-subscribe without a lifetime race. Treat that route as an experiment requiring exact-build evidence, not as the supported fix and not as justification to bypass the host integration boundary.

Before relying on a direct wx hook, a real KiCad / wxWidgets 3.4.0 test would need to prove:
- actual event-handler ordering with KiCad's earlier `Connect()`, KUA's later `Bind()`, and the extension's binding;
- detection of a close veto versus an accepted close, including nested modal loops and repeated attempts;
- that any deferred/idle callback checks the borrowed frame safely and never dereferences it after native destruction begins;
- correct re-subscription after veto, with no duplicate native timers or callbacks after accepted close.

See the [C++ SDK interop contract](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/kua.hpp#L7-L80) and [ADR 0001](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/adr/0001-c11-capability-abi-native-cpp-sdk.md#2-allow-direct-wxwidgets-use-from-c-extensions).


### 3. Host shutdown is a separate revocation path

At KIFACE shutdown, `shutdown_extensions()` calls `disable_gui_callbacks_for_shutdown()` before invoking any extension's `shutdown` callback. The host sets the callbacks-enabled flag false, clears `g_selection_observers`, releases native selection observers, and only then calls extension shutdown:

- [shutdown_extensions() order](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/extension_runtime.cpp#L182-L201)
- [host callback and observer revocation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/956855d0efb434eba7a5c603f00bcdbfd5976357/src/kiface_proxy.cpp#L2424-L2444)

If an extension-owned `selection_subscription` still holds the old token, calling `reset()` during `shutdown()` reaches `ui_selection_unobserve()` with a stale token and correctly receives `-1`. That is distinct from a live token removal failing. Do not weaken the public stale-token contract or report that a failed unobserve removed a token.

The C++ sample needs distinct diagnostics for:
- explicit `ui_selection_unobserve()` success;
- host-side revocation before shutdown;
- a genuine unobserve failure while the token is still expected to be registered.

This does not make the close-veto case disappear: host shutdown has a definite one-way outcome, while a close veto leaves the same frame alive.

### 4. Required design boundary

A correct fix must preserve both sides of the safety requirement:
- no KUA selection callback may run against a frame/document after close has been accepted and teardown starts;
- if close is vetoed and the frame remains alive, the observer must either be restored automatically by the host or the extension must receive a reliable close-cancelled outcome before it is expected to re-subscribe.

Viable directions for the API owner to evaluate:

1. **KiCad-owned close-outcome hook.** Add a frame-scoped host hook that reports the result after `EDA_BASE_FRAME::windowClosing()` has completed its `canCloseWindow()` decision. The KUA host can keep the token/callback state suspended during the close attempt, resume it only on a veto, and permanently revoke it before native document teardown on acceptance.
2. **Explicit frame close-begin / close-cancelled notification.** A KiCad-owned hook can deliver a cancellable/outcome-aware notification after the native decision. A new KUA enum value by itself is insufficient: KUA's current early `Bind` handler cannot know whether the later KiCad handler will veto.
3. **Revise the observer contract.** If the host cannot offer a safe outcome hook, do not promise extension-driven re-subscription after veto. Define what happens to the token and callback state for a still-live frame and what externally observable event permits a consumer to create a replacement subscription. Without such a signal, permanent silent revocation is honest but not recoverable for an extension.

Do not use `SHOWN`, `HIDDEN`, `DESTROYING`, a timer delay, or a guessed `IsBeingDeleted()` check as a substitute for the native close outcome without proving the ordering for accepted and vetoed closes (including nested modal loops, repeated close attempts, forced session end and GTK deferred destruction). Do not implement a KUA-owned close state machine that competes with `EDA_BASE_FRAME::windowClosing()`.

### 5. Acceptance proof required before #223 can claim complete lifecycle support

A deterministic real-editor test must cover both primary editors and distinguish these cases:

| Scenario | Required evidence |
|---|---|
| Normal live observer | Register a nonzero token; receive a selection callback with the matching frame/token; explicitly unsubscribe; no later callbacks. |
| Close veto | With an observer active, force a real KiCad close veto; verify callbacks are suppressed while the close decision is active, then prove the same live frame resumes observation (host restoration) or receives an explicit close-cancelled notification and re-subscribes. |
| Accepted close | Verify callback delivery is stopped before document teardown; outstanding tokens are invalidated exactly once; no callbacks arrive after acceptance. |
| Repeated veto then accepted close | Verify no duplicate native timers, stale token resurrection, leaked callbacks or duplicate close-outcome events. |
| KIFACE shutdown with a still-live wrapper | Host revocation occurs before extension shutdown; the sample records host-revoked state separately from successful explicit unobserve; no selection callback runs after revocation. |
| Stale and foreign token | `ui_selection_unobserve()` continues to return `-1`; failed stale-token removal is never reported as success. |

The tests must use the exact matched KiCad / wxWidgets build and preserve the existing shared-loader owner boundary. PR #195 owns the shared native-loader/live-runner workflow; #223's owner must coordinate any new module/manifest or runner fixture through that owner.

### 6. Status and non-claims

- This is a source-backed proposal, not a KUA implementation or live-editor test.
- It adds no public C ABI member, event value, runtime behavior, C++ SDK wrapper or accepted capability.
- It does not close root issue #3, consumer issue #31, or SDK issue #117 acceptance.
- PR #223 remains owner-controlled. Its C++ SDK declaration inventory must be extended only when its new `selection_subscription` surface is integrated with #391's merged borrowed-window audit.
- PR #195 remains owner of the shared runner. No owner branch or shared workflow is changed by this proposal.

Related evidence: [integration-gates index](native-integration-gates.md), [#223 close-veto review finding](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8091168115), [#223 shutdown-revocation review finding](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8090880828).

---


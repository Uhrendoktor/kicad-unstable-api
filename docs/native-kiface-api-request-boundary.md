# KIFACE internal API-request hook: exact boundary and KUA rules

**Status:** current-source audit and integration guidance only. The production KUA adapter forwards the KiCad virtual, but KUA does not expose a generic KIAPI request C ABI or claim that this private internal route has been functionally exercised.
**Audited source:** accepted KiCad production source mirror commit [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23).
**Runtime context:** PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) merged the current production source pin and the KUA KIFACE adapter forwarding slot. Exact-source run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed matching wxWidgets 3.4 package/runtime checks, both production proxy builds, paired Eeschema/PCB live smoke, diagnostics and graceful KIFACE shutdown. That acceptance validates the production module/build/lifecycle path; it does **not** show a call through `KIWAY::ProcessApiRequest` or prove that this private cross-face request route is a general extension API.

**Current-source re-verification (2026-12-25):** The call path below was rechecked directly against the accepted source pin. The virtual call, primary-frame/headless fallback, internal request allow-lists, lack of GUI-thread marshalling, and absence of live Symbol Editor routing remain as described. The production adapter forwarding is visible in [`src/kiface_adapter.cpp`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_adapter.cpp). This runtime/build acceptance does not upgrade the internal route into a KUA capability or prove that any `HandleApiRequest` payload was exercised.

## Executive summary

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

## 1. Exact call path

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

## 2. This is not the socket server's handler registry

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

## 3. Routing, thread, lifetime and result semantics

### Frame/document scope

The call selects a KIFACE face, not an arbitrary frame handle. Eeschema and PCB then select the KIWAY primary frame of their face or one headless open-document handler. There is no request parameter for selecting among multiple editor frames or projects. This is not a complete document-identity or per-window routing contract.

Eeschema stores a separate `m_openSymbolHandler` for headless Symbol Editor/library requests, but its `HandleApiRequest` fallback calls only `m_openHandler`. It never selects `FRAME_SCH_SYMBOL_EDITOR` or dispatches to the Symbol Editor handler. Consequently this path does not expose Symbol Editor `OpenLibraryItem`, `SaveDocument` or `RevertDocument`.

### Threading and blocking

`KIWAY::ProcessApiRequest`, both KIFACE overrides and both frame forwarding methods call synchronously. They do not enqueue a work item, marshal to the GUI thread, check the caller thread or provide a cancellation token. The generic socket server's `QueueEvent` path is the counterexample: its header explicitly documents that the request event is processed on the main thread.

Any KUA use of this synchronous route must therefore be gated to the owning GUI thread before entering KiCad. It must also reject stale/foreign editor handles and prevent reentrant use where the native handler contract does not permit it. A timeout value in an `ApiStatusCode` enum is not an implemented timeout mechanism for this call path. The current hook provides no asynchronous completion, cancellation or in-flight shutdown coordination.

### Handled versus succeeded

The outer `bool` means that the target KIFACE/internal handler accepted and handled the serialized request. It is not the operation's success value. The internal handlers can return true after writing an error response such as a document-validation or busy status. A caller must parse `ApiResponse.status.status` and any typed response message; it must not treat a true outer return as `AS_OK`.

Malformed or unsupported payloads can return false. A recognized request may return true with `AS_BAD_REQUEST`, `AS_BUSY` or another non-success status in the serialized response.

### Tool/action execution is a separate boundary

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

## 4. Integration choices

### Option A — narrowly wrap only an existing internal request

This is viable only where an extension has a concrete need for one of the currently accepted request types. The host should expose a named KUA operation, not a raw byte tunnel. For example, a read-only schematic netlist operation could:

- take a live KUA editor-frame handle and use the owning document identity already validated by the host;
- construct the private `GenerateNetlistRequest` internally for the exact KiCad build;
- invoke the retained original Eeschema KIFACE virtual only on the owning GUI thread;
- decode the response status separately from the outer handled bool;
- copy the netlist into a caller-owned bounded UTF-8 buffer with unchanged outputs on insufficient capacity.

The C ABI remains versioned and stable even though the internal protobuf message is not. The host must treat the KiCad message as a per-build implementation detail and must not expose its type URL, protobuf serialization or internal package as the extension contract.

Do not expose `RelinkFootprintsRequest` by default: it mutates board state and is a substantially higher-risk first operation.

### Option B — add a real KiCad-owned frame-scoped in-process service

This is the preferred route for the broader document, library, project, ERC/DRC and Symbol Editor scope. KiCad should provide a virtual/exported service which accepts a typed allow-listed operation plus an opaque frame/document identity, resolves the correct live editor handler, and owns GUI-thread scheduling, busy/reentrancy checks, cancellation and shutdown behavior. It should route the live Symbol Editor explicitly and return copied `ApiResponse`-equivalent values without exposing `API_HANDLER*` or native document pointers.

The KUA C ABI should then add named operations in small groups. It should not become a generic KIAPI forwarding tunnel.

## 5. First bounded slice and falsifiable acceptance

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

## 6. Explicit status

- The `KIFACE::HandleApiRequest` forwarding slot is present in the accepted KiCad source pin and KUA's merged production adapter. Exact-source run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) validates the paired production modules, live editors, diagnostics and graceful shutdown; it did not send a request through `KIWAY::ProcessApiRequest`.
- The slot is not the general KIAPI registry, does not select an arbitrary live frame, and is not a GUI-thread dispatcher. Only a small internal cross-face allow-list is reachable through Eeschema/PCB today.
- No KUA C ABI wrapper or functional live request test is claimed. The frame-owned typed action-dispatch bridge described above is not implemented.
- The generic frame/document/Symbol Editor service and the typed action/toolbar dispatch contract remain upstream KiCad dependencies.


## 7. Additional upstream-master re-verification (2026-12-25)

The accepted production source pin and the newest upstream source are different evidence sets:

- **Accepted production pin:** `984d9ebb915cfca766b15527c391174a8afaab23`, used by the KUA exact-source build/runtime evidence described above.
- **Latest upstream source checked for this addendum:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits after the accepted pin (163 files changed in the comparison).

This is a **source-only re-verification of upstream master**, not a claim that KUA has built or live-tested that newer KiCad revision. The accepted production pin remains the runtime evidence boundary until KUA deliberately updates its source pin and reruns the exact-source gate.

### 7.1 The newer typed editor handlers do not widen the KIFACE hook

The newer source has substantially more typed KIAPI handlers registered by editor handlers. For example, the Eeschema handler registers commands for document save/revert, item lookup, selection, hierarchy, ERC tasks, cross-probe, highlighting and variants ([Eeschema handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L132-L213)). PCB's handler registers document, board, selection, net, design-rule, export and related commands ([PCB handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L128-L250)); its base board handler also registers `RunAction` and `InteractiveMoveItems` ([board handler registrations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L65-L100)).

Those registrations belong to the separate `KICAD_API_SERVER` handler registry. They do **not** make those commands callable through `KIFACE::HandleApiRequest`:

- `KIWAY::ProcessApiRequest` still synchronously selects the KIFACE for a face and calls its `HandleApiRequest` virtual ([KIWAY route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L860-L870)); the virtual remains default-false ([KIFACE declaration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/kiway.h#L320-L324)).
- Eeschema and PCB still forward that call to their primary editor frame, or a headless document handler ([Eeschema KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558), [PCB KIFACE](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcbnew.cpp#L1097-L1110)). The frame methods forward only to `m_apiHandler->HandleInternalApiRequest` ([Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sch_edit_frame.cpp#L1455-L1462), [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/pcb_edit_frame.cpp#L2482-L2489)).
- The Eeschema internal handler still unpacks only `GenerateNetlistRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L214-L273)). Its constructor's broader registrations are not consulted by this method.
- PCB's internal handler still has the explicit “only two requests” implementation: `GenerateNetlistRequest` and `RelinkFootprintsRequest` ([internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.cpp#L252-L350)). Its broader editor/board registrations are separate.

The socket API path remains different: the API event is queued to the wx event loop, and `handleApiRequestString` processes the request using the server's handler registry ([API-server event and registry path](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_server.cpp#L254-L365)). `KIWAY::ProcessApiRequest` does not call that registry or inherit its queue-to-main-thread behavior. Thus the newer commands are evidence that native operations exist, not evidence that KUA can reach them in-process through the current KIFACE hook.

### 7.2 Symbol Editor routing remains absent from this hook

The current Eeschema `IFACE::HandleApiRequest` still selects the primary `FRAME_SCH` player and otherwise falls back to `m_openHandler`; it does not select `m_openSymbolHandler` ([current Eeschema route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L1545-L1558), [distinct Symbol Editor/document handler members](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/eeschema.cpp#L770-L780)). Therefore the additional typed registrations do not make Symbol Editor open/save/revert reachable through this KIFACE request hook.

### 7.3 New hierarchy and focus APIs support exact paths, but not standalone navigation through the KIFACE hook

The upstream changes add `SCH_HIERARCHY::PathKey`, `SheetRefs` and `Scan` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.cpp#L64-L118), [declarations](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.h#L28-L48)). This is a filesystem/text scan of referenced schematic filenames into a set of normalized file paths; it is useful for project-tree discovery but does not itself identify a live `SCH_SHEET_PATH` instance. Separately, the typed API-server command `GetSchematicHierarchy` returns `SheetInstance.path` for each live hierarchy instance ([command/response types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/schematic/schematic_commands.proto#L29-L39), [path packing](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L2374-L2445)). The wire `SheetPath` contains the canonical ordered KIID path, with the root sheet first ([`SheetPath` and `DocumentSpecifier`](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/types/base_types.proto#L110-L151)).

There is also a typed API-server `FocusOnItems` operation. Its `DocumentSpecifier.sheet_path` selects a sheet placement and its item list identifies items to frame ([request definition](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L417-L430)). The Eeschema handler unpacks that path, resolves it with `GetSheetPathByKIIDPath`, validates that all supplied items exist on that specific sheet, calls `SCH_ACTIONS::changeSheet` for the resolved path, and then zoom-fits the items ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L1253-L1285), [path-aware resolver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_sch_utils.cpp#L702-L752)). The native tests verify that an explicit path pins the placement and rejects an item not present on that sheet ([resolver tests](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/qa/tests/eeschema/test_sch_api_proto.cpp#L535-L580)).

This provides a native exact-path focus-and-navigate operation **when at least one valid item on the target sheet is supplied**. It is not a standalone navigate-to-sheet request: the handler rejects an empty item list and deliberately changes the viewport by fitting the item bounds. It also remains on the separate API-server handler registry, so it is not callable through the narrow `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest` path described in this audit.

The native `MAIL_SCH_NAVIGATE_TO_SHEET` receiver is unchanged in the relevant respect: it interprets the payload as a filename, scans the live hierarchy and navigates to the first path whose last screen has that filename ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L730-L755)). Repeated instances that share one screen therefore remain ambiguous. The newer extraction of `ChangeSheetFile` from the GUI ([helper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L329-L400), [frame wrapper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L635-L646)) supports a reusable sheet-file-change operation; it is not a full-`KIID_PATH` navigation entry point.

### 7.4 Updated disposition

The upstream-master recheck does not change the KUA capability or acceptance status:

- There are now broader, typed native editor operations on the socket API handler path, including hierarchy, focus-on-items, selection, highlight/cross-probe and interactive action handlers. They remain inaccessible through the current `KIWAY::ProcessApiRequest` → `KIFACE::HandleApiRequest` → `HandleInternalApiRequest` path except for the narrow allow-lists stated above.
- A KiCad-owned in-process frame/document service is still required to expose those handlers safely to KUA. It must specify target-frame identity, GUI-thread scheduling, busy/reentrancy and shutdown behavior, typed request/response values, and Symbol Editor routing.
- KiCad master now has an exact-path `FocusOnItems` API-server operation: it resolves a full `KIID_PATH`, changes to that sheet instance and zoom-fits supplied items. It is not a standalone navigation command (a non-empty item list is required), and it is not exposed through the current KIFACE internal hook. A dedicated KUA `navigate_to_sheet` operation still needs a frame-scoped in-process route; the filename-based mail event remains ambiguous for repeated instances.
- This addendum is source audit only. It adds no KUA operation, does not alter the accepted production source pin, and does not change any root checklist item.

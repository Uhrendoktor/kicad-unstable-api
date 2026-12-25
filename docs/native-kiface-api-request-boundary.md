# KIFACE internal API-request hook: exact boundary and KUA rules

**Status:** source audit and integration guidance only. This document does not add a C ABI operation, change the production proxy, or claim that KUA can currently dispatch KIAPI requests.
**Audited source:** KiCad source mirror commit [`ea19b03c2acbd0505452302c6ec01b94c9a28b89`](https://github.com/KiCad/kicad-source-mirror/tree/ea19b03c2acbd0505452302c6ec01b94c9a28b89).
**Baseline distinction:** KUA main currently pins an earlier KiCad source revision that does not contain `KIFACE::HandleApiRequest`. PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) proposes the later source pin and forwards the virtual, but it remains unmerged; its exact-source smoke has not passed the live-editor startup gate. Treat this later-source hook as an architectural seam under evaluation, not a supported current KUA capability.

**Candidate-source re-verification (2026-12-25):** The call path below was rechecked against KiCad source `984d9ebb915cfca766b15527c391174a8afaab23`, now pinned by PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149). I compared `include/kiway.h`, `common/kiway.cpp`, the Eeschema and PCB KIFACE implementations, both editor-frame forwarding methods, and both internal API handlers with the earlier `ea19b03c2acbd0505452302c6ec01b94c9a28b89` revision used for the line references below. The virtual call, primary-frame/headless fallback, internal request allow-lists, lack of GUI-thread marshalling, and absence of live Symbol Editor routing are materially unchanged; some Eeschema source line numbers moved. The candidate-source comparison confirms the architectural boundary only. PR #149's exact-source runtime validation remains pending, so it does not make this request route an accepted KUA capability.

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
   [`include/kiway.h#L318-L322`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/include/kiway.h#L318-L322).

2. `KIWAY::ProcessApiRequest` selects `KiFACE(aFace)` and directly invokes `kiface->HandleApiRequest(aRequest, aResponse)`:
   [`common/kiway.cpp#L860-L865`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/common/kiway.cpp#L860-L865).
   This is a synchronous virtual call, not a request posted to the wx event loop.

3. Eeschema's KIFACE implementation first asks KIWAY for the primary `FRAME_SCH` player. If present, it calls that frame's `HandleApiRequest`; otherwise it falls back to `m_openHandler`, the headless schematic-document handler:
   [`eeschema/eeschema.cpp#L1426-L1438`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/eeschema/eeschema.cpp#L1426-L1438).

4. PCBNew does the equivalent for the primary `FRAME_PCB_EDITOR` player or its single headless board handler:
   [`pcbnew/pcbnew.cpp#L1081-L1093`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/pcbnew/pcbnew.cpp#L1081-L1093).

5. The frame methods only forward to their own `m_apiHandler->HandleInternalApiRequest`:
   [Eeschema frame](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/eeschema/sch_edit_frame.cpp#L1443-L1449) · [PCB frame](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/pcbnew/pcb_edit_frame.cpp#L2482-L2488).

6. Those frame-owned internal handlers unpack only the following request types:
   - [Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/eeschema/api/api_handler_sch.cpp#L214-L273): `kiapi.internal.GenerateNetlistRequest`.
   - [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/pcbnew/api/api_handler_pcb.cpp#L252-L340): `kiapi.internal.GenerateNetlistRequest` and `kiapi.internal.RelinkFootprintsRequest`.

   The request definitions are in [`api/proto/internal/annotation.proto`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/api/proto/internal/annotation.proto). The file explicitly labels these as private cross-editor messages that do not follow API stability guarantees.

## 2. This is not the socket server's handler registry

The generic API server has a different execution path:

1. Its socket/server-thread callback checks readiness and queues a wx command event:
   [`common/api/api_server.cpp#L242-L268`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/common/api/api_server.cpp#L242-L268).
2. The wx event is handled on the main thread and calls `handleApiRequestString`.
3. That method parses the envelope and iterates its own private `m_handlers` set, calling `API_HANDLER::Handle`:
   [`common/api/api_server.cpp#L271-L360`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/common/api/api_server.cpp#L271-L360).

`KIWAY::ProcessApiRequest` does not call `KICAD_API_SERVER::handleApiRequestString`, does not iterate `m_handlers`, and does not inherit the socket server's queue-to-main-thread behavior. Exported `KICAD_API_SERVER` / `API_HANDLER` types and the existence of this registry do not make the registry available through the KIFACE virtual.

The serialized envelope is protobuf `ApiRequest` with a `google.protobuf.Any` message and an `ApiResponse` with status plus an optional `Any` response:
[`api/proto/common/envelope.proto`](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/api/proto/common/envelope.proto).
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

The smallest useful candidate on the existing hook is a netlist retrieval operation for the active schematic, backed internally by `GenerateNetlistRequest`. The native handler validates the document and busy/commit state, then calls `GenerateSchematicNetlist`, which rebuilds the in-memory connectivity cache before formatting the netlist ([source](https://github.com/KiCad/kicad-source-mirror/blob/ea19b03c2acbd0505452302c6ec01b94c9a28b89/eeschema/api/api_sch_annotation.cpp#L71-L80)). The proposed C ABI can promise not to commit or mark the document modified; it should not describe the native implementation as a pure const read because it refreshes derived connectivity. This candidate is not implemented by KUA and must be rejected if the native handler's document/GUI-thread assumptions cannot be met through the host's current editor handle.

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

- A virtual request-forwarding slot exists in the later KiCad source revision and PR #149 adds forwarding in KUA's production KIFACE proxy; it is not in the current main source baseline.
- The new slot is not the general KIAPI registry and is not a GUI-thread dispatcher.
- Only a very small internal cross-face request allow-list is reachable through Eeschema/PCB today.
- No KUA C ABI wrapper, live request test or successful exact-source runtime acceptance is claimed.
- The generic frame/document/Symbol Editor service remains an upstream KiCad dependency.

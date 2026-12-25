# Native cross-probe and net-highlight boundary

**Status:** pinned-source audit and proposed append-only C ABI. No KUA cross-probe function is implemented by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** issue #31 cross-probe/highlight; parent issue #3 editor/document/navigation operations.

## Executive summary

KiCad already has a value-based, typed route for cross-probe net highlighting:

- The request is a generated protobuf value, `kiapi::internal::HighlightNets`, containing one or more UTF-8 net names.
- In project-manager mode, KiCad packs it with the exported `kiapi::common::PackKiwayApiMessage()` helper and sends it through exported `KIWAY::ExpressMail()` as `MAIL_CROSS_PROBE`.
- In standalone mode, KiCad sends the same protobuf value through exported `CROSS_PROBE_CLIENT::SendToFrame()` over the native local IPC API.
- Both target editors already register `HighlightNets` handlers and apply their normal user cross-probe preferences. An empty name clears the highlight.

This is a plausible first C-ABI cross-probe slice. It must remain a *single-net highlight/clear request* until the schematic receiver handles multiple names consistently. It also needs to report its delivery guarantee honestly: standalone IPC returns a response status, while the project-manager KIWAY mail route is fire-and-forget and discards the receiver's handler result.

Native cross-probe selection synchronization is a separate, larger slice. It uses typed `SyncSelection` messages with a `SelectionSpec` oneof (footprint, pad, schematic symbol, sheet path, and other kinds), resolves model items in the target document, invokes native selection tools, and may flash the selection. It should not be approximated by directly mutating the local KUA selection group.

## 1. Native message and transport

All KiCad source links below use revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

### 1.1 Typed value payload

[`api/proto/internal/cross_probe_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/api/proto/internal/cross_probe_commands.proto) defines:

- `HighlightNets`: repeated UTF-8 `net_name` strings.
- `SyncSelection`: selection context, selection mode, a repeated `SelectionSpec` collection and an optional focus item.
- `SelectionSpec`: a oneof that carries value identities such as a footprint reference, pad reference/number or schematic sheet-instance path.

No native `EDA_ITEM*`, `BOARD_ITEM*`, tool, frame or commit pointer is needed in the cross-probe payload. The protobuf schema is internal KiCad API, not a KUA-owned stable ABI; KUA should expose only its own narrow operation and keep generated protobuf objects inside the host.

### 1.2 Project-manager route

[`include/api/api_utils.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/api_utils.h#L125-L129) declares the exported `PackKiwayApiMessage()` helper. Its implementation in [`common/api/api_utils.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/api_utils.cpp#L427-L447) wraps a protobuf value in an `ApiRequest`, sets the native Kiway client name and serializes the request.

[`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L450) declares the exported `KIWAY` service and virtual `ExpressMail()` method. [`common/kiway.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L505-L515) constructs a `KIWAY_MAIL_EVENT` and processes it synchronously on the GUI thread unless the caller explicitly requests cross-thread queuing.

An `EDA_DRAW_FRAME` is a `KIWAY_PLAYER`; it inherits `EDA_BASE_FRAME`, which inherits the exported [`KIWAY_HOLDER`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway_holder.h#L37-L66). The holder provides inline `HasKiway()` and `Kiway()` accessors, so a validated primary editor frame can resolve its owning project-scoped KIWAY synchronously without a process-global project guess.

The existing native senders prove the intended routing:
- [Eeschema `sendHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L405-L418) sends `MAIL_CROSS_PROBE` to `FRAME_PCB_EDITOR`.
- [PCB Editor `SendCrossProbeNetName()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L565-L590) sends the same message to `FRAME_SCH`.
- Both native `KiwayMailIn()` handlers parse the request and hand it to the editor's API handler: [Eeschema](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L455-L491), [PCB Editor](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L772-L795).

### 1.3 Standalone route

When the source KIFACE has the standalone start flag, upstream uses [`CROSS_PROBE_CLIENT::SendToFrame()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/api/cross_probe_client.h#L37-L64) rather than KIWAY mail. The class is exported from common KiCad code. The implementation in [`common/api/cross_probe_client.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/api/cross_probe_client.cpp#L60-L80) resolves an announced peer socket (or the standard socket path) and synchronously sends the typed request; it returns true only when the remote API response status is `AS_OK`.

The source KIFACE's `IsSingle()` reflects the standalone start flag in [`include/kiface_base.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiface_base.h#L96-L106). A KUA wrapper must use the same mode split as the native Eeschema/PCB sender rather than assuming that a KIWAY mail event reaches an editor running in a different standalone process.

## 2. Highlight behavior and limitations

### 2.1 Native settings are authoritative

Both editor handlers preserve the application's cross-probe preferences:

- [PCB `handleHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L3077-L3105) returns `CPS_DISABLED` when auto-highlight is disabled for Kiway/standalone cross-probe clients; otherwise it passes the net names to `PCB_EDIT_FRAME::HandleRemoteNetHighlight()`.
- [Eeschema `handleHighlightNets()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2739-L2767) applies the same preference check and calls `SCH_EDIT_FRAME::HandleRemoteNetHighlight()`.

Do not bypass these settings by changing render flags directly or inventing a second highlight implementation.

### 2.2 Clear and multi-net differences

[`PCB_EDIT_FRAME::HandleRemoteNetHighlight()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L308-L360) explicitly clears highlight when it receives an empty list or a single empty name. It supports multiple named nets and updates PCB render settings, board highlight state, status panel and canvas refresh.

[`SCH_EDIT_FRAME::HandleRemoteNetHighlight()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L320-L332) accepts one `wxString`, checks that the net exists in the schematic connectivity graph, clears for an empty/unknown net, then updates the native net-chain and view highlight.

The Eeschema `HighlightNets` handler currently reads only `net_name(0)`; the PCB handler iterates every repeated name. Therefore the first public KUA function should take exactly one name or an empty string for clear. A future multi-net wrapper should wait until the native Eeschema receiver is made symmetric.

### 2.3 Result semantics are asymmetric

In standalone mode, `CROSS_PROBE_CLIENT::SendToFrame()` returns the remote API response status, so KUA can report whether the request was accepted by the remote API handler. A disabled request is not reported as success.

In project-manager mode, the existing `KiwayMailIn()` receivers call `m_apiHandler->Handle(request)` but discard the returned API response. `KIWAY::ExpressMail()` itself returns `void`. KUA can report only that a valid request was serialized and dispatched to the currently open peer through KIWAY; it cannot report `CPS_DISABLED`, a missing net, or remote handler failure through this route. Do not label that result `highlighted=true`.

The UI operation is also project-scoped: a KIWAY route can reach the peer editor belonging to the same project. It is not a generic way to address an arbitrary other open project.

## 3. Recommended first KUA C ABI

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
- Return `1` when standalone IPC receives `AS_OK`, or when the project-manager request is successfully dispatched to a live peer. For the project-manager route, this means dispatched, not remotely applied. Return `-1` for invalid arguments/handles, unavailable peer/transport, serialization failure, non-primary editor or GUI-thread/lifecycle violation. The initial operation need not use `0`.
- This operation changes only the counterpart editor's transient highlight. It must not change either editor's selection, current document, modified flag, save state or undo stack.
- An empty name explicitly clears the counterpart highlight. There is no separate subscription or cleanup token for this one-shot native command.

The host should validate all string lengths and UTF-8 before constructing the protobuf. Keep the generated protobuf message, KIWAY and CROSS_PROBE_CLIENT objects inside the host. No native pointer or C++ object crosses the extension ABI.

## 4. Separate follow-up: native selection synchronization

The native `MAIL_SELECTION` route is more involved than highlighting:

- Eeschema's [`SendSelectItemsToPcb()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/cross-probing.cpp#L333-L402) maps selected schematic items to value-based `SelectionSpec` variants such as footprint reference, pad number and full sheet path.
- PCB's [`SendSelectItemsToSch()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/cross-probing.cpp#L480-L638) maps board items back into schematic references/sheet paths.
- The receivers resolve those specifications in the target document and invoke the native selection tools. They also preserve recursion guards, optional flash behavior, and editor-specific sync preferences: [Eeschema handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_sch.cpp#L2645-L2735) and [PCB handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/api/api_handler_pcb.cpp#L3022-L3075).

KUA should not implement this by taking its local `ui_selection_set_item_selected()` result and copying UUIDs into the other editor. The native cross-probe mapping contract is based on footprint references, pad numbers and sheet-instance paths, not necessarily equal UUIDs across the two documents. A future `ui_cross_probe_sync_selection()` should accept a typed, value-only list of supported source identities and let the existing target handler resolve/select items. It needs a result-bearing native API contract if callers must know which items were found or why sync was disabled.

## 5. Acceptance tests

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

## Pinned source references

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

## Explicit status

- Native one-net highlight/clear transport: source audit complete; **KUA C ABI not yet implemented**.
- Native cross-probe selection synchronization: source routes exist; **KUA wrapper not yet implemented**.
- Selection mapping should remain separate from local KUA selection mutation and requires a real two-editor acceptance fixture.


## Candidate-source re-verification (2026-12-25)

The native cross-probe route was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- The `HighlightNets` protobuf moved from `api/proto/common/commands/cross_probe_commands.proto` / `kiapi::common::commands` in the earlier pin to [`api/proto/internal/cross_probe_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/cross_probe_commands.proto#L20-L24), package `kiapi.internal`. The `HighlightNets` payload remains a repeated UTF-8 `net_name` field at [lines 107–110](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/internal/cross_probe_commands.proto#L107-L110). A KUA implementation synced to this pin must use the new generated header and namespace; this is a KiCad source/protobuf move, not a C ABI change.
- Eeschema still chooses the native standalone `CROSS_PROBE_CLIENT::SendToFrame()` route or packs the same request and calls `KIWAY::ExpressMail(..., MAIL_CROSS_PROBE, ...)` in project mode ([`eeschema/cross-probing.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/cross-probing.cpp#L406-L418)). PCB Editor makes the symmetric choice ([`pcbnew/cross-probing.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/cross-probing.cpp#L583-L596)).
- The new KIFACE `HandleApiRequest()` hook is not this cross-probe transport; the native highlight path remains a typed `HighlightNets` value on the dedicated IPC/KIWAY service. The empty-net clear convention and the project-mode fire-and-forget delivery guarantee remain as described above.

The source route remains suitable for the existing narrowly scoped single-net highlight/clear C ABI proposal, provided it stays inside the KUA host and reports dispatch rather than remote acknowledgement. The implementation and paired live-editor acceptance in PR #145 remain pending; this note does not mark the capability implemented.

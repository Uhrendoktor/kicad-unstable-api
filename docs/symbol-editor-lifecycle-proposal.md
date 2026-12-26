# Native Symbol Editor lifecycle integration

**Status:** pinned-source audit and integration proposal. The initial Symbol Editor frame-kind/root-registration slice is implemented. KiCad also has internal, result-bearing KIAPI handlers for opening, saving, saving a copy and reverting a library symbol; the remaining KUA gap is an in-process route to those handlers, identity snapshots and document lifecycle notifications.  
**Original audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400). The current accepted production source pin is [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); its Symbol Editor/API-server routing was re-verified on 2026-12-25 below.  
**Scope:** #31, section 1 — opening, identifying and observing the native Symbol Editor.

## Decision

KiCad already has a native path to create/retrieve the Symbol Editor and ask it to load an exact library symbol:

1. `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, ...)` returns the existing player frame or creates one through the Eeschema KIFACE.
2. `KIWAY::ExpressMail(FRAME_SCH_SYMBOL_EDITOR, MAIL_SCH_EDIT_LIBID, payload, ...)` sends a typed mail event. The Symbol Editor parses the payload as a `LIB_ID`, loads the symbol and raises its frame.

Both are public virtual methods on the exported `KICOMMON_API KIWAY` class. This is a safer foundation than linking to Eeschema's concrete `SYMBOL_EDIT_FRAME` methods.

KUA now exposes the player creation/reuse portion through `ui_symbol_editor_open(eeschema_frame)`. Its primary Eeschema frame registry retains that frame's KIWAY internally for the frame's lifetime, and the wrapper calls `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, true)` on the GUI thread. The Symbol Editor remains a separate KIWAY player, not the primary Eeschema frame.

**Implemented boundary:** `ui_symbol_editor_open(eeschema_frame)` validates a live primary Eeschema root, resolves its owning KIWAY from the frame registry, opens/reuses the native player, shows/raises/focuses it, and returns a stable opaque Symbol Editor root handle. No `KIWAY*`, `SYMBOL_EDIT_FRAME*` or `LIB_SYMBOL*` crosses the extension C ABI.

**Existing native KIAPI capability:** each live `SYMBOL_EDIT_FRAME` owns an `API_HANDLER_SYMBOL` and registers it with the process-wide `Pgm().GetApiServer()` when the frame is constructed; it deregisters the handler on close/destruction. The handler registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`. These typed commands have response semantics: `OpenLibraryItem` validates the document type and value `LIB_ID`, calls the symbol-editor context's `LoadSymbol()` and reports load failure; `SaveDocument` reports failure when no target library is associated or the native save fails (including read-only library cases). This is a real registration with the process-wide socket API server, not a frame-scoped KUA in-process dispatch API. The exported `KICAD_API_SERVER` publicly exposes handler registration/deregistration, but its request-string dispatcher and handler registry are private; incoming socket requests are queued to the wx main thread and then dispatched through that registry. The `OpenLibraryItem` protobuf contains only document type and `LIB_ID` (no Symbol Editor handle), so the process-wide registry does not provide an explicit target-player identity when more than one matching handler exists. KUA must not treat that global registration as a direct, deterministic call into the Symbol Editor associated with a particular opaque root handle. See [the document-operations dispatch audit](native-document-operations-proposal.md) for the broader server and in-process boundary.

**Additional routing constraint from the accepted KiCad source pin `984d9ebb915cfca766b15527c391174a8afaab23`:** `KIFACE::HandleApiRequest` / `KIWAY::ProcessApiRequest` does not reach the live Symbol Editor handler. Eeschema's `IFACE::HandleApiRequest` selects only the primary `FRAME_SCH` player and forwards to its frame handler; if no primary schematic frame is open it falls back to the headless schematic `m_openHandler`. It does not select `FRAME_SCH_SYMBOL_EDITOR` or call `m_openSymbolHandler`. The `m_openSymbolHandler` is separately registered with `KICAD_API_SERVER` for a headless symbol context, but the KIFACE virtual does not route through that server registry. The virtual is synchronous and does not marshal work to the GUI thread. See [the exact call-path analysis in the document-operations proposal](native-document-operations-proposal.md#14-kifacehandleapirequest-is-not-a-general-kiapi-dispatch-bridge). Therefore the new virtual slot is not sufficient for Symbol Editor load/save; KiCad must add explicit Symbol Editor player/frame routing to the in-process dispatch service (or provide an equivalent frame-bound service) before KUA can wrap `OpenLibraryItem` or `SaveDocument`.

The live implementation proves player open/reuse and root-handle lifecycle. Still to implement/verify: the in-process handler route, exact loaded `LIB_ID` read-back, project-switch isolation, and document changed/saved notifications. Generic window lifecycle observers already expose show/hide/destroy events for the Symbol Editor root.

## Current accepted-source re-verification (2026-12-25)

The production pin confirms three distinct mechanisms; they must not be conflated:

1. **Live frame → global socket API registry.** The `SYMBOL_EDIT_FRAME` constructor creates `API_HANDLER_SYMBOL(this)` and calls `Pgm().GetApiServer().RegisterHandler(...)` ([frame construction](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L414-L423)). It deregisters that handler in the destructor ([destructor cleanup](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L431-L441)) and in `doCloseWindow()` ([close-window cleanup](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L950-L962)). The handler's constructor registers the typed commands ([handler registration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L56-L74)); `handleOpenLibraryItem()` validates the symbol document type and `LIB_ID`, calls `context()->LoadSymbol(libId)`, and returns an error when the load fails ([typed load implementation](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/api/api_handler_symbol.cpp#L206-L239)). Thus the handler is not headless-only: a live Symbol Editor contributes a handler to the process-wide API server.

2. **Socket server → registered handler set.** `KICAD_API_SERVER` publicly exposes `RegisterHandler()` and `DeregisterHandler()`, but its request event and `handleApiRequestString()` are private ([server interface](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/api/api_server.h#L55-L146)). A request arriving from the listener is transferred to a wx event with `QueueEvent()` and processed on the main thread; `handleApiRequestString()` then iterates `m_handlers`, calls each `API_HANDLER::Handle()`, and stops when one handles the message ([socket-to-handler dispatch](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp#L254-L373)). That path is preference-dependent IPC, not a public in-process dispatch function for an extension.

3. **KIFACE → in-process cross-face hook.** The Eeschema KIFACE implementation's `IFACE::HandleApiRequest()` forwards to the primary `FRAME_SCH` player if present; otherwise it calls the headless schematic `m_openHandler`. It does not select the live `FRAME_SCH_SYMBOL_EDITOR` or invoke the headless `m_openSymbolHandler` ([Eeschema request route](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp#L1529-L1541)). `KIWAY::ProcessApiRequest()` synchronously invokes that virtual, without the socket server's queue-to-main-thread path. This matches the broader [KIFACE request-boundary audit](native-kiface-api-request-boundary.md).

There is one more frame-targeting constraint: the `OpenLibraryItem` request contains only `DocumentType` and `LibraryIdentifier` ([protobuf request](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/common/commands/editor_commands.proto#L38-L43)); it carries no Symbol Editor/player handle. Even though live handlers are registered globally, that message and the process-wide handler set do not define a deterministic call to the editor represented by a specific KUA root handle. A future KUA API therefore needs a KiCad-owned in-process service that accepts an explicit opaque frame/player identity, marshals execution to that player's GUI thread, and returns a copied typed response.

## 1. Pinned KiCad source audit

### Frame identity and creation

- `FRAME_SCH_SYMBOL_EDITOR` is an explicit `FRAME_T` value in [`include/frame_type.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/frame_type.h#L20-L74), distinct from the primary `FRAME_SCH`.
- [`KIWAY`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L452) is declared `KICOMMON_API`. Its public virtual `Player(FRAME_T, bool, wxTopLevelWindow*)`, `ExpressMail(...)` and `KiFACE(...)` methods are the native entry points.
- [`KIWAY::Player()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L388-L453) first checks the existing player-frame registry. If a matching frame exists, it returns it; otherwise, when creation is enabled, it gets the KIFACE and calls `CreateKiWindow()`. This is the native duplicate-avoidance mechanism for a given KIWAY instance and frame type.
- Eeschema's [`CreateKiWindow()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/eeschema.cpp#L456-L483) handles `FRAME_SCH_SYMBOL_EDITOR` by constructing `SYMBOL_EDIT_FRAME(aKiway, aParent)`.

The implemented `ui_symbol_editor_open(eeschema_frame)` uses `Player(FRAME_SCH_SYMBOL_EDITOR, true)` on the GUI thread, shows/raises/focuses the top-level window, and returns its root handle. Repeating the operation against the same Eeschema/KIWAY returns the same handle. The implementation uses one root-handle registry entry per live Symbol Editor window; project isolation remains an acceptance-test requirement for configurations with multiple simultaneous KIWAY contexts.

### Loading the exact library item

There are two native routes with different guarantees. The legacy mail route described below is fire-and-forget; however, the same Symbol Editor now has a typed KIAPI route which returns a real handler response. KUA should prefer a KiCad-owned in-process dispatch to that existing handler rather than change the legacy mail contract or call `SYMBOL_EDIT_FRAME` directly.

The pinned [mail command enum](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L45-L72) includes `MAIL_SCH_EDIT_LIBID`, `MAIL_LIB_HAS_UNSAVED` and `MAIL_LIB_SAVE_ALL`.

[The Symbol Editor's `KiwayMailIn()` handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2030-L2090) handles `MAIL_SCH_EDIT_LIBID` by parsing the payload as a `LIB_ID`, calling `LoadSymbol(libId, 1, BODY_STYLE::BASE)`, then raising the frame. The handler currently discards the boolean returned by `LoadSymbol()`; it also leaves the mail payload unchanged for both malformed IDs and missing library items. The project/library context therefore comes from the KIWAY/player instance receiving the mail. This is the native load route to extend for project-generated libraries such as `KBlocks.kicad_sym`.

[`KIWAY::ExpressMail()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L505-L520) constructs a `KIWAY_MAIL_EVENT` and, for the default `aFromOtherThread = false`, dispatches it synchronously with `ProcessEvent()`. The API is therefore capable of returning a result through the referenced `std::string` payload when the receiver calls `mail.SetPayload()`; the existing Symbol Editor handler simply does not do so for `MAIL_SCH_EDIT_LIBID`. Other commands demonstrate the reply convention: `MAIL_LIB_HAS_UNSAVED` returns `yes`/`no`, and `MAIL_LIB_SAVE_ALL` returns `success`/`failed`.

The legacy mail route would need a reply-capable contract if KUA chose to keep using it. That is not the preferred route for the first KUA wrapper: `API_HANDLER_SYMBOL::handleOpenLibraryItem()` already accepts the typed `OpenLibraryItem` request, validates the requested document type and `LIB_ID`, calls the editor context's `LoadSymbol()` and returns an error when loading fails. It therefore supplies the native success/failure result that the legacy mail receiver discards.

The remaining work is an in-process dispatch seam from a live KUA Symbol Editor handle to that registered handler, then a copied current-identity result for callers. Until that exists, do not report load success from `ui_symbol_editor_open()`, the legacy mail payload or the fact that the frame was raised. Calling non-exported `SYMBOL_EDIT_FRAME::LoadSymbol()` directly is not a substitute: its header declaration does not make the implementation a stable module boundary.

### Save and unsaved-state limits

The legacy mail handler reports `yes` / `no` for `MAIL_LIB_HAS_UNSAVED`, and `success` / `failed` for `MAIL_LIB_SAVE_ALL`. These are library-editor-wide results, not a per-symbol save result or a save-completed notification for the item KUA originally requested.

The modern `API_HANDLER_SYMBOL::handleSaveDocument()` is narrower: it validates the Symbol Editor document and busy state, calls `SYMBOL_EDITOR_CONTEXT::SaveSymbol()`, and returns an error if no library is associated or the save fails (including a read-only library). `SaveCopyOfDocument` and `RevertDocument` also have dedicated handlers and error results. KUA should reuse these handlers through the in-process dispatch seam, not infer a per-symbol save result from `MAIL_LIB_SAVE_ALL`.

- `MAIL_LIB_SAVE_ALL` saves all modified symbol libraries; it is not a narrowly scoped `Save(LIB_ID)` operation.
- `MAIL_LIB_HAS_UNSAVED` is a query, not an event subscription.
- A symbol created from a schematic and not yet saved to a library is a different state from a modified library symbol.
- The KIAPI save result confirms the save command outcome, but it is not itself a document-changed/saved subscription or a canonical file-path notification.

KUA must preserve these distinctions in its API. Do not expose a generic `symbol_saved` event or a per-item saved notification based solely on the library-wide mail response. The KIAPI save operation gives a command result; a future document-change/save observer still needs its own verified source/behavior.

### Why not call `SYMBOL_EDIT_FRAME` directly?

[`SYMBOL_EDIT_FRAME`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.h#L70-L116) is an Eeschema implementation class with methods such as `GetCurSymbol()`, `SetCurSymbol()`, `LoadSymbol()` and `Save()`. It is not declared with a KiCad shared-library export annotation, and its implementation is compiled into the Eeschema KIFACE object/module. KiCad's global CMake configuration defaults to hidden C++ visibility ([lines 293–294](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)). A header declaration therefore does not make these out-of-line methods a safely linkable extension ABI.

Use the exported KIWAY service plus value snapshots. Do not cast an opaque window to `SYMBOL_EDIT_FRAME*` and invoke its private editor operations from KUA.

## 2. Current KUA boundary

The current KUA source confirms the gap:

- [`is_primary_editor_frame()`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_proxy.cpp#L75-L83) continues to distinguish the primary schematic and PCB EDA draw frames.
- [`notify_editor_window_created()`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/kiface_proxy.cpp#L1900-L1970) now has a separate `FRAME_SCH_SYMBOL_EDITOR` path which registers the `KIWAY_PLAYER` root without casting it to `EDA_DRAW_FRAME` and emits `KUA_EDITOR_SYMBOL_EDITOR` with null canvas/view fields.
- The public [`KUA_EditorKind` / `KUA_EditorContext`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h) now represents the Symbol Editor root in the callback. Generic window APIs can wrap/inspect it; primary document/GAL accessors remain restricted to registered primary draw frames.
- [`initialize_extensions(PGM_BASE*, KIWAY*)`](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/extension_runtime.cpp#L87-L158) currently ignores the KIWAY argument rather than retaining an internal service reference.

The existing UI handle registry and window destroy tracking register each Symbol Editor window as its own editor root. A separate map retains the root opaque handle for the lifetime of that `KIWAY_PLAYER`, so repeated open calls and callback discovery agree on its identity. The open operation is resolved through the originating primary Eeschema frame rather than by searching child windows. Library-item loading remains a separate KIWAY/project-scoped operation.

## 3. Proposed KUA API flow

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

### Lifecycle and ownership requirements

- Each Symbol Editor root is scoped to the KIWAY/project context that created it; the same frame type in another project is a different editor.
- `Player()` returning an existing frame must reuse the registered KUA handle rather than creating duplicate handles for the same live window.
- Close/destroy invalidates the root and every child/resource handle owned by it; callbacks are revoked before extension shutdown or module teardown.
- A parent window, KIFACE or KIWAY context disappearing must invalidate only the handles owned by that context.
- All wxWidgets, KIWAY and mail calls run on the GUI thread. Background providers marshal requests to GUI and receive value-only callback results.
- No `KIWAY*`, `SYMBOL_EDIT_FRAME*`, `LIB_SYMBOL*`, native library manager, wxWindow pointer or native C++ layout crosses the extension C ABI.

## 4. Acceptance tests before marking #31 §1 implemented

1. Open a Symbol Editor from the real Eeschema process and verify the returned root has kind `SYMBOL_EDITOR`; open it a second time and prove the same KIWAY player/window is focused instead of duplicated.
2. Dispatch `OpenLibraryItem` for an existing symbol by `LIB_ID` and verify the native editor displays that exact library item and that the returned identity matches; reject malformed IDs and missing libraries/items with the handler's error result.
3. Load a symbol from a project-generated library (including a generated `KBlocks.kicad_sym`) in the owning project context; open the same nickname in a different project and prove identities do not collide.
4. Open two different project contexts and verify that editor/root handles, callbacks and close operations remain isolated.
5. Observe ready, close and destroy; confirm all stale handles are rejected, subscriptions are revoked and shutdown is graceful.
6. Query unsaved state, change a library symbol and save through `SaveDocument`; verify that writable saves succeed and read-only/no-library saves return errors. Distinguish the KIAPI command result from `MAIL_LIB_SAVE_ALL` (library-wide) and from a future per-document save notification. Verify that a schematic-origin unsaved symbol is not incorrectly reported as a library save.
7. Confirm that preview/open operations do not mutate the primary schematic document, selection, view or undo stack.
8. Build the production KIFACE modules against exact KiCad headers and verify KIWAY symbol availability/dynamic loading on supported platforms; run the lifecycle smoke against real Eeschema.

## 5. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad/KIWAY | Own player creation/reuse, Symbol Editor instance and native symbol-load/save behavior. |
| KUA | Retain/scope KIWAY internally; bridge player/mail calls; register a Symbol Editor root; expose safe editor kind, identity/state snapshots and lifecycle callbacks. |
| Consuming plugin | Decide which library symbol to open, interpret metadata/revisions, own publishing and business workflow. |

Until KUA root registration, identity confirmation and lifecycle behavior are implemented and live-tested, the Symbol Editor requirements in #31 remain open. This source audit identifies the native route; it does not mark the API capability complete.

### Current production-pin references

- [Live Symbol Editor handler registration and deregistration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/symbol_editor/symbol_edit_frame.cpp#L414-L441)
- [Process-wide API server public/private boundary](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/api/api_server.h#L55-L146)
- [Socket listener queue and registered-handler iteration](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/api/api_server.cpp#L254-L373)
- [Eeschema KIFACE request fallback](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/eeschema.cpp#L1529-L1541)
- [`OpenLibraryItem` fields (no editor/player identity)](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/api/proto/common/commands/editor_commands.proto#L38-L43)
## Latest upstream-master re-verification (2026-12-25)

The KiCad source mirror's current `master` is [`e3efa3e925e51ac46897204142e0c7146b124539`](https://github.com/KiCad/kicad-source-mirror/tree/e3efa3e925e51ac46897204142e0c7146b124539), 68 commits ahead of KUA's accepted production source pin [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23). This is a source re-verification only; the production build pin is unchanged.

The relevant source comparison confirms that the dispatch boundary has not moved:

1. **The live Symbol Editor still registers a typed handler only with the process-wide API server.** `SYMBOL_EDIT_FRAME` constructs `API_HANDLER_SYMBOL`, registers it with `Pgm().GetApiServer().RegisterHandler(...)`, and deregisters it during destruction. The `API_HANDLER_SYMBOL` implementation is byte-identical between the accepted production pin and current master; its constructor registers `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handlers. See [live frame registration and teardown](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441) and [typed handler registration](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/api/api_handler_symbol.cpp#L56-L74).

2. **The current Eeschema KIFACE hook still does not select a live Symbol Editor.** Although the surrounding `eeschema.cpp` file has changed since the accepted pin, the body of `IFACE::HandleApiRequest()` is byte-identical. It checks only `FRAME_SCH` and forwards to that primary `SCH_EDIT_FRAME`; otherwise it calls `m_openHandler->HandleInternalApiRequest(...)`. It does not resolve `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler`. [Current-master implementation](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/eeschema.cpp#L1545-L1558).

3. **The result-bearing Symbol Editor operations exist, but their dispatch remains inside the socket-server registry.** `API_HANDLER_SYMBOL::handleOpenLibraryItem()` validates the symbol document and `LIB_ID`, calls `context()->LoadSymbol(libId)`, and returns an error on parse/load failure. `handleSaveDocument()` validates the document, rejects busy/no-library cases, invokes `context()->SaveSymbol()` and reports save failure (including a read-only library). Save-copy and revert also have typed handler results. The handler source is byte-identical to the accepted production pin. [Current-master handler methods](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/eeschema/api/api_handler_symbol.cpp#L207-L374).

4. **The API-server dispatcher is not an extension-callable frame dispatcher.** `KICAD_API_SERVER::RegisterHandler()` and `DeregisterHandler()` are public, but its `m_handlers` registry, request-event handler and `handleApiRequestString()` dispatcher are private. The socket listener's `onApiRequest()` queues a wx event; the event handler then invokes the private dispatcher, which searches the registered handlers. The API-server header and implementation are byte-identical between the production pin and current master. [Current-master API-server boundary](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/include/api/api_server.h#L72-L160) and [socket request queue/dispatch](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/api/api_server.cpp#L254-L373).

5. **The KIFACE route still has different execution semantics.** `KIWAY::ProcessApiRequest()` synchronously calls `KIFACE::HandleApiRequest()`; unlike the socket listener it does not queue the request to the GUI thread. Its implementation is byte-identical between the production pin and current master. [Current-master KIWAY forwarding](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/common/kiway.cpp#L860-L866).

6. **The typed open request has no explicit Symbol Editor/player target.** `OpenLibraryItem` carries only `DocumentType` and a `LibraryIdentifier`; it does not carry the KUA opaque Symbol Editor root or another explicit target-player identity. [Current-master request schema](https://github.com/KiCad/kicad-source-mirror/blob/e3efa3e925e51ac46897204142e0c7146b124539/api/proto/common/commands/editor_commands.proto#L39-L44).

### Updated disposition

Current master confirms the existing proposal rather than closing the gap. A safe KUA implementation still requires a KiCad-owned in-process service that accepts the target live Symbol Editor/player identity, marshals the call to that editor's GUI thread, dispatches the existing typed operation against that exact handler, and returns a copied result. It must not infer the destination editor from a process-wide handler search or call unexported `SYMBOL_EDIT_FRAME` methods.

No KUA ABI, runtime behavior, fixtures, production source pin or live-editor acceptance evidence changes in this audit. No root #3 or consumer #31 implementation checkbox is changed.

## Pinned source references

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

## 9. Current KiCad master re-verification — b720909 (2026-12-25)

The prior Symbol Editor dispatch audit ended at source mirror commit **e3efa3e925e51ac46897204142e0c7146b124539**. Current KiCad master is **b720909b6cf1e733af35e37b4d6fc0b513bb8731**, **79 commits ahead** of KUA's accepted production/runtime pin **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from e3efa3e to b720909 contains **11 commits / 23 changed paths**. The delta is limited to 3D preview, board collision-query/DRC geometry and exclusion-marker logic, PCB calculator UI, and PCB toolbar changes. It contains no Eeschema Symbol Editor frame, Symbol Editor handler, editor command schema, common API-server or KIWAY routing path.

### 9.1 Exact dispatch files remain at the production source boundary

The following files are byte-identical between the accepted production pin and current master:

- `eeschema/symbol_editor/symbol_edit_frame.cpp` — live frame construction, `API_HANDLER_SYMBOL` registration with `Pgm().GetApiServer()`, and deregistration during teardown ([current-master registration and teardown](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441));
- `eeschema/api/api_handler_symbol.cpp` — typed `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handler registration and implementation ([registration](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/api/api_handler_symbol.cpp#L56-L74), [operations](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/api/api_handler_symbol.cpp#L207-L374));
- `api/proto/common/commands/editor_commands.proto` — typed request schema ([`OpenLibraryItem`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/api/proto/common/commands/editor_commands.proto#L39-L44));
- `include/api/api_server.h` and `common/api/api_server.cpp` — handler registry visibility and socket event/dispatch path ([server API](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/include/api/api_server.h#L72-L160), [request queue and dispatcher](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/api/api_server.cpp#L254-L373));
- `common/kiway.cpp` — synchronous forwarding to the KIFACE virtual ([`KIWAY::ProcessApiRequest`](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/common/kiway.cpp#L860-L866)).

The surrounding `eeschema/eeschema.cpp` file is **not** byte-identical to the accepted production pin. However, the `IFACE::HandleApiRequest()` function body itself is byte-identical: it resolves only the primary `FRAME_SCH` / `SCH_EDIT_FRAME`, otherwise forwards to `m_openHandler->HandleInternalApiRequest(...)`, then returns false. It still does not select `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler` ([current-master function](https://github.com/KiCad/kicad-source-mirror/blob/b720909b6cf1e733af35e37b4d6fc0b513bb8731/eeschema/eeschema.cpp#L1545-L1558)).

### 9.2 Disposition is unchanged

The Symbol Editor continues to own a live `API_HANDLER_SYMBOL` on the process-wide native socket API server. That typed handler provides useful load/save/revert operations and result semantics, but it does not create an extension-callable, frame-scoped in-process service. The current KIFACE route remains a different execution path and does not target the live Symbol Editor player. `OpenLibraryItem` still carries only a document type and library identifier; it does not identify a target Symbol Editor/player.

A safe KUA operation still requires a KiCad-owned in-process service that accepts the target live Symbol Editor/player identity, marshals execution to that editor's GUI thread, invokes the existing typed operation against the exact handler, and returns a copied result. Do not infer the destination from a process-wide handler search or call unexported `SYMBOL_EDIT_FRAME` methods.

This is source-only re-verification against upstream master `b720909`. It changes no KUA ABI/runtime, accepted production pin, fixtures or live-editor acceptance evidence, and no root #3 / consumer #31 implementation checkbox changes.


## 10. Latest upstream-master re-verification — 1ed62b5 (2026-12-26)

KiCad source-mirror master is now `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`. The accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`. The exact upstream interval from the previous audit head `b720909b6cf1e733af35e37b4d6fc0b513bb8731` to current master is [18 commits / 37 changed paths](https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46).

### 10.1 Changed-path disposition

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

### 10.2 Current-master source references and disposition

- [Live Symbol Editor frame registration/teardown](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/symbol_editor/symbol_edit_frame.cpp#L415-L441) still registers `API_HANDLER_SYMBOL` with the process-wide `Pgm().GetApiServer()` and deregisters it during frame teardown.
- [Typed Symbol Editor handler registration](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/api/api_handler_symbol.cpp#L56-L74) and [result-bearing operations](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/api/api_handler_symbol.cpp#L207-L374) still provide open/list/save/save-copy/revert behavior through the socket-server handler.
- [The Eeschema `IFACE::HandleApiRequest()` path](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/eeschema/eeschema.cpp#L1545-L1558) remains restricted to the primary `FRAME_SCH` / `m_openHandler` route; it does not select `FRAME_SCH_SYMBOL_EDITOR` or dispatch through `m_openSymbolHandler`.
- The [`OpenLibraryItem` request](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/api/proto/common/commands/editor_commands.proto#L39-L44) still carries document type and library identifier, not an explicit target Symbol Editor/player identity.
- The [API-server registry surface](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/include/api/api_server.h#L72-L160) and [request dispatcher](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/api/api_server.cpp#L254-L373) remain the process-wide socket route; the [KIWAY forwarding implementation](https://github.com/KiCad/kicad-source-mirror/blob/1ed62b5336bb1915348f6e3bf1c2b564a0921b46/common/kiway.cpp#L860-L866) still calls the KIFACE virtual synchronously rather than routing to the Symbol Editor's registered handler.

**Conclusion unchanged:** the typed Symbol Editor commands exist, but there is still no extension-callable, frame-scoped, GUI-thread in-process service that targets a specific live Symbol Editor and returns copied result values. The required KiCad-owned bridge must accept an explicit player identity, marshal to that editor's GUI thread, invoke the existing typed operation against the matching handler, and copy its result across the boundary. Do not search the process-wide handler registry to guess the target, call unexported `SYMBOL_EDIT_FRAME` methods, or expose KiCad pointers through the KUA ABI.

This is source-only re-verification against upstream master `1ed62b5`. It changes no KUA ABI/runtime, accepted production pin, fixture or live-editor evidence, and does not close the root #3 / consumer #31 Symbol Editor dispatch gate.

## Document state and save semantics

**Status:** pinned-source audit and KUA design recommendation; no KUA API is added by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400).  
**Roadmap:** #31 — Symbol Editor load/save and document lifecycle; related to #3 document state and API dispatch.

### Summary

KiCad already has result-bearing Symbol Editor commands for open, save, save-copy and revert. It also has an unsaved-state mail query. These surfaces do **not** provide one consistent per-symbol dirty-state contract:

- `GetOpenDocuments` reports the current symbol's `LIB_ID` and optional project identity, but no dirty flag.
- `SYMBOL_EDIT_FRAME::IsContentModified()` is an aggregate over the current symbol screen **and** modified writable library buffers.
- `MAIL_LIB_HAS_UNSAVED` is also editor-wide and deliberately treats symbols opened from a schematic differently.
- `MAIL_LIB_SAVE_ALL` reports the result of saving all modified symbol libraries, not the result of saving one current symbol.
- The KIAPI `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handlers return command success/error for their respective operation. A command response is not a later document-saved notification.

KUA should preserve those distinctions. It should not expose the frame-wide mail query as `current_symbol_is_dirty`, nor infer a save-completed event from an immediate command result.

### 1. Native source behavior

#### Current document identity

`API_HANDLER_SYMBOL::handleGetOpenDocuments` returns an empty response when no symbol is loaded. Otherwise it adds one `DocumentSpecifier` built from the current symbol's `LIB_ID`; when the Symbol Editor belongs to a non-null project, the response also carries project name and path. It does not include modified state, save path, or a dirty-generation counter.

Source: [`api_handler_symbol.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L171-L204).

#### Modified state is not per-symbol

The frame-backed `SYMBOL_EDITOR_CONTEXT::IsContentModified()` delegates directly to `SYMBOL_EDIT_FRAME::IsContentModified()`.

The frame implementation returns true when either:
1. the current symbol's screen is content-modified and a current symbol exists; or
2. any library buffer known to the Symbol Editor library manager is modified and is not read-only.

That second condition is not scoped to the currently loaded symbol or its library. A true result can therefore mean that another open/managed library buffer is modified. It is an aggregate editor-content predicate, not a per-document dirty bit.

Sources: [`symbol_editor_context.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L56) and [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2248-L2275).

#### The legacy unsaved query is editor-wide and source-sensitive

`SYMBOL_EDIT_FRAME::KiwayMailIn()` implements:

```cpp
bool unsaved = HasLibModifications() || ( IsContentModified() && !IsSymbolFromSchematic() );
```

It returns `yes` or `no` through the `MAIL_LIB_HAS_UNSAVED` payload. The explicit exclusion for a symbol originating from a schematic is intentional: that symbol is saved with the schematic, so saving all symbol libraries cannot clear its schematic-owned modification state. `HasLibModifications()` still contributes independently, so the result can be true because of a modified library buffer even when the current symbol is schematic-sourced.

The adjacent `MAIL_LIB_SAVE_ALL` case returns `success` or `failed` from `saveAllLibraries(false)`. That is a library-wide operation and result, not a save result for the current `LIB_ID`.

Source: [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2067-L2083).

#### KIAPI save and revert commands have explicit command results

- **OpenLibraryItem:** validates the document type and `LIB_ID`, then calls the Symbol Editor context's `LoadSymbol`. Invalid identifiers and failed loads return an error response.
- **SaveDocument:** rejects a symbol with no library nickname (directing callers to SaveCopy), validates the requested document, checks the editor busy state, and calls `SaveSymbol()`. The frame context's `SaveSymbol()` requires a current symbol, a non-empty library nickname, a writable target library, and successful `SaveLibraryHeadless`. A successful handler result therefore means that this save command completed successfully under those checks.
- **SaveCopyOfDocument:** validates the document and busy state, then validates the destination directory, overwrite policy and `.kicad_sym` extension before calling `SaveSymbolCopy`. Its result belongs to that copy operation.
- **RevertDocument:** validates the document and busy state, then invokes the context's revert operation and reports an error if it returns false.

Sources: [Symbol Editor handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L206-L340) and [frame-backed context operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L112).

These KIAPI handlers are the preferred behavior to reuse. They already perform native validation, busy checks and library permission checks. KUA should not reproduce those rules using direct calls into private `SYMBOL_EDIT_FRAME` or library-manager methods.

### 2. What KUA must not claim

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

### 3. Recommended KUA contract

The current roadmap needs two separate concepts, not one overloaded flag:

1. **Current document state:** identity of the loaded symbol (project identity when present plus `LIB_ID`), its source kind (library-backed, schematic-origin, or a new unsaved symbol), and a dirty flag only if KiCad supplies a source-backed predicate scoped to that current document.
2. **Editor/library aggregate state:** whether the Symbol Editor has any unsaved library work across its managed buffers. This may be exposed only as an explicitly named aggregate, with semantics matching a pinned native implementation.

Until a KiCad-owned in-process handler or status service can return a trustworthy per-document dirty state, KUA should expose identity and command results but leave `current_document_is_modified` unavailable. If an aggregate query is retained, name and document it as editor-wide; do not silently substitute it for per-document state.

Save APIs should return a KUA status mapped from the native handler response. Keep save-copy and revert separate. Do not promise that successful save means the whole Symbol Editor is clean: other library buffers may still be modified, and schematic-origin symbols have a different owner for persistence.

### 4. Future notifications require a separate native contract

The audited handlers are command handlers and snapshots; the source inspected here does not establish a KUA-ready, per-symbol document-changed or document-saved callback. Do not synthesize one from polling `MAIL_LIB_HAS_UNSAVED` or from the return of `SaveDocument`.

Before adding notifications, KiCad should provide a frame-scoped lifecycle/status seam with explicit identity and transition semantics. At minimum, the contract must distinguish:
- current-symbol content changed / reverted;
- library-buffer state changed, including changes in a buffer other than the current symbol;
- active symbol identity changed (open, switch, close, reload);
- a specific save command completed successfully or failed;
- the aggregate editor/library dirty state changed.

Notifications should carry a copied identity snapshot and a generation or equivalent ordering token, run on the owning editor GUI thread, and be invalidated before the editor context is destroyed. A save-command completion event must reference the command/request that completed; it must not be interpreted as a global clean-state assertion. If KiCad cannot supply these transitions reliably, keep explicit snapshot queries and command results rather than inventing event semantics inside KUA.

### 5. Acceptance tests for a future implementation

1. Open a library-backed symbol, query identity, modify it, undo back to the saved state, modify again, save, and verify dirty-state transitions only when a source-backed per-document predicate exists.
2. Modify a different library buffer while another symbol is active. The current-symbol dirty result must stay scoped to the active symbol while the editor-wide aggregate becomes dirty.
3. Open a symbol from a schematic. Confirm its source kind and prove that the library-unsaved query does not misclassify its schematic-owned edits as symbol-library edits.
4. Save a writable library symbol and verify command success. Attempt to save to a read-only library and verify the native error response is preserved.
5. Save a new/unsaved symbol copy to a writable `.kicad_sym` path; test invalid path, existing target without overwrite, and wrong extension.
6. Revert a library-backed symbol and verify the identity and native content after revert; distinguish this from save completion.
7. Close or switch the Symbol Editor while an observer is registered. Verify callbacks are revoked before the editor/module lifecycle ends and stale handles are rejected.
8. Keep selection, active schematic document, editor view and undo state in the primary Eeschema frame unchanged during Symbol Editor state queries and save/revert operations.

### 6. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad | Provide frame-scoped access to existing Symbol Editor handlers and, if required, an authoritative current-document dirty/status and lifecycle notification contract. |
| KUA | Expose copied identity/state snapshots and map native command results to fixed-width KUA statuses; scope callbacks and handles to a live Symbol Editor root. |
| Extension | Decide which symbol to open, own revision/publish workflow, and interpret plugin-specific persistence/business rules. |

This audit is a source-backed design slice for #31. It does not claim that KUA currently exposes Symbol Editor load/save, dirty-state or document-changed APIs.

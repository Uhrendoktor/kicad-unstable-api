# Native Symbol Editor lifecycle integration

**Status:** pinned-source audit and integration proposal. The initial Symbol Editor frame-kind/root-registration slice is implemented. KiCad also has internal, result-bearing KIAPI handlers for opening, saving, saving a copy and reverting a library symbol; the remaining KUA gap is an in-process route to those handlers, identity snapshots and document lifecycle notifications.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the production smoke workflow.  
**Scope:** #31, section 1 — opening, identifying and observing the native Symbol Editor.

## Decision

KiCad already has a native path to create/retrieve the Symbol Editor and ask it to load an exact library symbol:

1. `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, ...)` returns the existing player frame or creates one through the Eeschema KIFACE.
2. `KIWAY::ExpressMail(FRAME_SCH_SYMBOL_EDITOR, MAIL_SCH_EDIT_LIBID, payload, ...)` sends a typed mail event. The Symbol Editor parses the payload as a `LIB_ID`, loads the symbol and raises its frame.

Both are public virtual methods on the exported `KICOMMON_API KIWAY` class. This is a safer foundation than linking to Eeschema's concrete `SYMBOL_EDIT_FRAME` methods.

KUA now exposes the player creation/reuse portion through `ui_symbol_editor_open(eeschema_frame)`. Its primary Eeschema frame registry retains that frame's KIWAY internally for the frame's lifetime, and the wrapper calls `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, true)` on the GUI thread. The Symbol Editor remains a separate KIWAY player, not the primary Eeschema frame.

**Implemented boundary:** `ui_symbol_editor_open(eeschema_frame)` validates a live primary Eeschema root, resolves its owning KIWAY from the frame registry, opens/reuses the native player, shows/raises/focuses it, and returns a stable opaque Symbol Editor root handle. No `KIWAY*`, `SYMBOL_EDIT_FRAME*` or `LIB_SYMBOL*` crosses the extension C ABI.

**Existing native KIAPI capability:** the Symbol Editor registers an internal `API_HANDLER_SYMBOL` with `KICAD_API_SERVER`. It handles `OpenLibraryItem`, `GetOpenDocuments`, `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument`. These commands already have response semantics; `OpenLibraryItem` validates the value `LIB_ID` and reports load failure, and `SaveDocument` reports failure when no target library is associated or the native save fails (including read-only library cases). They are not yet callable through a KUA in-process C ABI because the concrete handler is KIFACE-private and the current API server exposes socket dispatch rather than direct frame-scoped in-process dispatch. See [the document-operations dispatch audit](native-document-operations-proposal.md).

**Additional routing constraint from KiCad source `ea19b03c2acbd0505452302c6ec01b94c9a28b89`:** the new `KIFACE::HandleApiRequest` / `KIWAY::ProcessApiRequest` path does not reach this Symbol Editor handler. Eeschema's KIFACE route selects only the live primary `FRAME_SCH` or one headless schematic handler; it does not select `FRAME_SCH_SYMBOL_EDITOR` or `m_openSymbolHandler`. The virtual is synchronously invoked without GUI-thread marshalling and its current frame handler reaches only a small cross-face request set, not `KICAD_API_SERVER::m_handlers`. See [the exact call-path analysis in the document-operations proposal](native-document-operations-proposal.md#14-kifacehandleapirequest-is-not-a-general-kiapi-dispatch-bridge). Therefore the new virtual slot is not sufficient for Symbol Editor load/save; KiCad must add explicit Symbol Editor player routing to the in-process dispatch service (or provide an equivalent frame-bound service) before KUA can wrap `OpenLibraryItem` or `SaveDocument`.

The live implementation proves player open/reuse and root-handle lifecycle. Still to implement/verify: the in-process handler route, exact loaded `LIB_ID` read-back, project-switch isolation, and document changed/saved notifications. Generic window lifecycle observers already expose show/hide/destroy events for the Symbol Editor root.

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

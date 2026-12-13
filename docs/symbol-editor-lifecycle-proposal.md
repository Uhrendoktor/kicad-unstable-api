# Native Symbol Editor lifecycle integration

**Status:** partial lifecycle/open implementation in PR; exact-source runtime validation pending. The current slice adds typed Symbol Editor root registration, project-scoped open/reuse, a ready callback and a post-revocation close callback. It does not load a `LIB_ID`, identify the active library symbol or expose save/document-change results. This document tracks the remaining integration.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the production smoke workflow.  
**Scope:** #31, section 1 — opening, identifying and observing the native Symbol Editor.

## Decision

KiCad already has a native path to create/retrieve the Symbol Editor and ask it to load an exact library symbol:

1. `KIWAY::Player(FRAME_SCH_SYMBOL_EDITOR, ...)` returns the existing player frame or creates one through the Eeschema KIFACE.
2. `KIWAY::ExpressMail(FRAME_SCH_SYMBOL_EDITOR, MAIL_SCH_EDIT_LIBID, payload, ...)` sends a typed mail event. The Symbol Editor parses the payload as a `LIB_ID`, loads the symbol and raises its frame.

Both are public virtual methods on the exported `KICOMMON_API KIWAY` class. This is a safer foundation than linking to Eeschema's concrete `SYMBOL_EDIT_FRAME` methods.

KUA now exposes the initial open/reuse route through `ui_symbol_editor_open(eeschema_frame)`. It resolves KIWAY from the owning primary Eeschema frame's internal root state, calls `Player(FRAME_SCH_SYMBOL_EDITOR, true)`, registers the returned top-level window as a separate `KUA_EDITOR_SYMBOL_EDITOR` root and returns an opaque handle. The extension runtime provides optional ready and post-revocation close callbacks. Project scope is kept per root; no process-global KIWAY singleton is used.

The remaining gap is loading/selecting a requested `LIB_ID`, confirming current symbol identity and observing save/document-change results. The Symbol Editor is a separate KIWAY player, not the primary Eeschema frame.

**Recommended boundary:** retain the appropriate KIWAY service internally in the KUA proxy for the lifetime guaranteed by the target KIFACE/KIWAY contract, use the exported KIWAY player/mail API on the GUI thread, and register the returned Symbol Editor window as a separately typed KUA editor root. Never pass `KIWAY*`, `SYMBOL_EDIT_FRAME*` or `LIB_SYMBOL*` to an extension.

The exact-source live-editor smoke must still prove KIWAY/player behavior and handle cleanup on the pinned build. Symbol loading remains separate: the inspected mail handler has no explicit success reply, so KUA does not report a load result. No per-symbol save result or document-changed/saved callback is included in this slice.

## 1. Pinned KiCad source audit

### Frame identity and creation

- `FRAME_SCH_SYMBOL_EDITOR` is an explicit `FRAME_T` value in [`include/frame_type.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/frame_type.h#L20-L74), distinct from the primary `FRAME_SCH`.
- [`KIWAY`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L452) is declared `KICOMMON_API`. Its public virtual `Player(FRAME_T, bool, wxTopLevelWindow*)`, `ExpressMail(...)` and `KiFACE(...)` methods are the native entry points.
- [`KIWAY::Player()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L388-L453) first checks the existing player-frame registry. If a matching frame exists, it returns it; otherwise, when creation is enabled, it gets the KIFACE and calls `CreateKiWindow()`. This is the native duplicate-avoidance mechanism for a given KIWAY instance and frame type.
- Eeschema's [`CreateKiWindow()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/eeschema.cpp#L456-L483) handles `FRAME_SCH_SYMBOL_EDITOR` by constructing `SYMBOL_EDIT_FRAME(aKiway, aParent)`.

A KUA wrapper should use `Player(FRAME_SCH_SYMBOL_EDITOR, false)` to discover an already-open editor, or `Player(FRAME_SCH_SYMBOL_EDITOR, true)` to obtain/create the native player. It should show/raise/focus the returned top-level window on the GUI thread, then wrap it in a KUA-owned opaque handle. Calling `Player()` again in the same KIWAY context should focus the existing frame, not create another one. Separate KIWAY/project contexts must remain isolated.

### Loading the exact library item

The pinned [mail command enum](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L45-L72) includes `MAIL_SCH_EDIT_LIBID`, `MAIL_LIB_HAS_UNSAVED` and `MAIL_LIB_SAVE_ALL`.

[The Symbol Editor's `KiwayMailIn()` handler](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2030-L2090) handles `MAIL_SCH_EDIT_LIBID` by parsing the payload as a `LIB_ID`, calling its native symbol-loading operation with unit 1 and base body style, then raising the frame. The project/library context therefore comes from the KIWAY/player instance receiving the mail. This is the path to exercise with project-generated libraries such as `KBlocks.kicad_sym`.

The load command does **not** return an explicit success/failure payload in the inspected handler. An invalid or unresolved `LIB_ID` must not be reported as successfully loaded merely because `ExpressMail()` was invoked. KUA needs a ready/identity confirmation (or an upstream reply-capable mail contract) before reporting success.

### Save and unsaved-state limits

The same handler reports `yes` / `no` for `MAIL_LIB_HAS_UNSAVED`, and `success` / `failed` for `MAIL_LIB_SAVE_ALL`. These are library-editor-wide results, not a per-symbol save result or a save-completed notification for the item KUA originally requested.

- `MAIL_LIB_SAVE_ALL` saves all modified symbol libraries; it is not a narrowly scoped `Save(LIB_ID)` operation.
- `MAIL_LIB_HAS_UNSAVED` is a query, not an event subscription.
- A symbol created from a schematic and not yet saved to a library is a different state from a modified library symbol.
- The current mail handler does not provide a structured result identifying which library/item was written or the final file path.

KUA must preserve these distinctions in its API. Do not expose a generic `symbol_saved` event or per-item success result based solely on the library-wide mail response. A typed item identity snapshot and a future save-result notification need their own verified source/behavior.

### Why not call `SYMBOL_EDIT_FRAME` directly?

[`SYMBOL_EDIT_FRAME`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.h#L70-L116) is an Eeschema implementation class with methods such as `GetCurSymbol()`, `SetCurSymbol()`, `LoadSymbol()` and `Save()`. It is not declared with a KiCad shared-library export annotation, and its implementation is compiled into the Eeschema KIFACE object/module. KiCad's global CMake configuration defaults to hidden C++ visibility ([lines 293–294](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)). A header declaration therefore does not make these out-of-line methods a safely linkable extension ABI.

Use the exported KIWAY service plus value snapshots. Do not cast an opaque window to `SYMBOL_EDIT_FRAME*` and invoke its private editor operations from KUA.

## 2. Current KUA boundary

The current KUA source confirms the gap:

- `is_primary_editor_frame()` still identifies only the primary schematic/PCB roots for the document and selection API.
- `notify_editor_window_created()` separately recognizes `FRAME_SCH_SYMBOL_EDITOR`, registers it as its own root with `KUA_EDITOR_SYMBOL_EDITOR`, and schedules the optional ready callback after initial UI setup.
- `ui_symbol_editor_open()` resolves the KIWAY from the supplied primary Eeschema root and calls the exported `Player()` method. No KIWAY pointer or Symbol Editor C++ object crosses the extension ABI.
- The appended `KUA_EditorKind` / `KUA_EditorContext` and optional extension callbacks identify the Symbol Editor root; primary document/selection resolvers explicitly reject it.

The existing UI handle registry and window destroy tracking are useful building blocks, but the Symbol Editor can be a separate top-level player window. It must be registered as its own editor root; simply enumerating children of the primary Eeschema frame is insufficient. The registry must keep the new root's KIWAY/project scope and editor kind with its opaque handle generation.

## 3. Proposed KUA API flow

The exact public names can be decided during implementation. A minimal safe flow is:

1. **Acquire project scope.** The registered primary Eeschema root stores its own KIWAY pointer in KUA-private frame state. A Symbol Editor opened for one project therefore cannot reuse a player from another KIWAY context.
2. **Open or retrieve.** `ui_symbol_editor_open(primary_eeschema_handle)` calls `Player(FRAME_SCH_SYMBOL_EDITOR, true)`, registers the new/existing top-level player as a separate typed root, shows/raises/focuses it and returns the stable opaque root handle. Repeated calls in the same KIWAY context must return the same handle.
3. **Load by value identity.** Validate and encode a `LIB_ID` as a length-bounded UTF-8 string, then send `MAIL_SCH_EDIT_LIBID` through `ExpressMail()` to the same KIWAY context. Do not accept native C++ objects or pointers from the extension.
4. **Confirm readiness.** The existing mail command has no explicit reply for load success. KUA needs to observe the matching Symbol Editor root and obtain a confirmed current-library/item identity snapshot before returning a successful load result. A failed parse, missing library or missing item must be distinguishable from a successful open.
5. **Observe lifecycle.** Deliver an editor-ready callback after the native window is created and its UI is ready. Reuse safe wxWindow close/destroy observation for editor-closed and handle revocation. Keep document/library changed and saved notifications separate: a close event is not proof of save.
6. **Expose identity/state snapshots.** Report editor kind, KIWAY/project scope, current `LIB_ID` (when available), unit/body style and unsaved state as copied fixed-width/value data. A stale or closed editor handle must be rejected.
7. **Preserve primary-editor isolation.** Opening/loading/editing the Symbol Editor must not change the primary schematic's active document, selection, view, undo stack or document-modified state.

Suggested C ABI shape (illustrative): `ui_symbol_editor_open()`, `ui_symbol_editor_load_library_item(editor, lib_id, ...)`, `ui_symbol_editor_get_identity(editor, ...)`, `ui_symbol_editor_get_unsaved_state(editor, ...)`, and a scoped `ui_editor_observe_lifecycle()`. All additions must be append-only and size-checked; use opaque editor handles and snapshots.

### Lifecycle and ownership requirements

- Each Symbol Editor root is scoped to the KIWAY/project context that created it; the same frame type in another project is a different editor.
- `Player()` returning an existing frame must reuse the registered KUA handle rather than creating duplicate handles for the same live window.
- Close/destroy invalidates the root and every child/resource handle owned by it; callbacks are revoked before extension shutdown or module teardown.
- A parent window, KIFACE or KIWAY context disappearing must invalidate only the handles owned by that context.
- All wxWidgets, KIWAY and mail calls run on the GUI thread. Background providers marshal requests to GUI and receive value-only callback results.
- No `KIWAY*`, `SYMBOL_EDIT_FRAME*`, `LIB_SYMBOL*`, native library manager, wxWindow pointer or native C++ layout crosses the extension C ABI.

## 4. Acceptance tests before marking #31 §1 implemented

1. Open a Symbol Editor from the real Eeschema process and verify the returned root has kind `SYMBOL_EDITOR`; open it a second time and prove the same KIWAY player/window is focused instead of duplicated.
2. Load an existing symbol by `LIB_ID` and verify the native editor displays that exact library item; reject malformed IDs and missing libraries/items without reporting success.
3. Load a symbol from a project-generated library (including a generated `KBlocks.kicad_sym`) in the owning project context; open the same nickname in a different project and prove identities do not collide.
4. Open two different project contexts and verify that editor/root handles, callbacks and close operations remain isolated.
5. Observe ready, close and destroy; confirm all stale handles are rejected, subscriptions are revoked and shutdown is graceful.
6. Query unsaved state, change a library symbol and save through the native editor; distinguish the library-wide `MAIL_LIB_SAVE_ALL` response from a per-symbol result. Verify that a schematic-origin unsaved symbol is not incorrectly reported as a library save.
7. Confirm that preview/open operations do not mutate the primary schematic document, selection, view or undo stack.
8. Build the production KIFACE modules against exact KiCad headers and verify KIWAY symbol availability/dynamic loading on supported platforms; run the lifecycle smoke against real Eeschema.

## 5. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad/KIWAY | Own player creation/reuse, Symbol Editor instance and native symbol-load/save behavior. |
| KUA | Retain/scope KIWAY internally; bridge player/mail calls; register a Symbol Editor root; expose safe editor kind, identity/state snapshots and lifecycle callbacks. |
| Consuming plugin | Decide which library symbol to open, interpret metadata/revisions, own publishing and business workflow. |

Root registration/open/reuse and ready/closed callback code is now present; it remains pending exact-source CI evidence. The full Symbol Editor requirements in #31 remain open until requested-`LIB_ID` loading, library/item identity, document-changed/saved results and real editor acceptance tests are implemented. The source audit does not mark those capabilities complete.

## Pinned source references

- [Frame types](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/frame_type.h#L20-L74)
- [Exported KIWAY interface](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiway.h#L347-L452)
- [KIWAY Player open/reuse](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L388-L453)
- [KIWAY mail dispatch](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/kiway.cpp#L500-L530)
- [Eeschema player construction](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/eeschema.cpp#L456-L483)
- [Symbol Editor mail handling](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2030-L2090)
- [Symbol Editor implementation declaration](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.h#L70-L116)
- [Mail command IDs](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/mail_type.h#L45-L72)
- [KiCad hidden-visibility defaults](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/CMakeLists.txt#L293-L294)

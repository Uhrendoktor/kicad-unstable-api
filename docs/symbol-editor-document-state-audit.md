# Symbol Editor document state and save semantics

**Status:** pinned-source audit and KUA design recommendation; no KUA API is added by this document.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400).  
**Roadmap:** #31 — Symbol Editor load/save and document lifecycle; related to #3 document state and API dispatch.

## Summary

KiCad already has result-bearing Symbol Editor commands for open, save, save-copy and revert. It also has an unsaved-state mail query. These surfaces do **not** provide one consistent per-symbol dirty-state contract:

- `GetOpenDocuments` reports the current symbol's `LIB_ID` and optional project identity, but no dirty flag.
- `SYMBOL_EDIT_FRAME::IsContentModified()` is an aggregate over the current symbol screen **and** modified writable library buffers.
- `MAIL_LIB_HAS_UNSAVED` is also editor-wide and deliberately treats symbols opened from a schematic differently.
- `MAIL_LIB_SAVE_ALL` reports the result of saving all modified symbol libraries, not the result of saving one current symbol.
- The KIAPI `SaveDocument`, `SaveCopyOfDocument` and `RevertDocument` handlers return command success/error for their respective operation. A command response is not a later document-saved notification.

KUA should preserve those distinctions. It should not expose the frame-wide mail query as `current_symbol_is_dirty`, nor infer a save-completed event from an immediate command result.

## 1. Native source behavior

### Current document identity

`API_HANDLER_SYMBOL::handleGetOpenDocuments` returns an empty response when no symbol is loaded. Otherwise it adds one `DocumentSpecifier` built from the current symbol's `LIB_ID`; when the Symbol Editor belongs to a non-null project, the response also carries project name and path. It does not include modified state, save path, or a dirty-generation counter.

Source: [`api_handler_symbol.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L171-L204).

### Modified state is not per-symbol

The frame-backed `SYMBOL_EDITOR_CONTEXT::IsContentModified()` delegates directly to `SYMBOL_EDIT_FRAME::IsContentModified()`.

The frame implementation returns true when either:
1. the current symbol's screen is content-modified and a current symbol exists; or
2. any library buffer known to the Symbol Editor library manager is modified and is not read-only.

That second condition is not scoped to the currently loaded symbol or its library. A true result can therefore mean that another open/managed library buffer is modified. It is an aggregate editor-content predicate, not a per-document dirty bit.

Sources: [`symbol_editor_context.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L56) and [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2248-L2275).

### The legacy unsaved query is editor-wide and source-sensitive

`SYMBOL_EDIT_FRAME::KiwayMailIn()` implements:

```cpp
bool unsaved = HasLibModifications() || ( IsContentModified() && !IsSymbolFromSchematic() );
```

It returns `yes` or `no` through the `MAIL_LIB_HAS_UNSAVED` payload. The explicit exclusion for a symbol originating from a schematic is intentional: that symbol is saved with the schematic, so saving all symbol libraries cannot clear its schematic-owned modification state. `HasLibModifications()` still contributes independently, so the result can be true because of a modified library buffer even when the current symbol is schematic-sourced.

The adjacent `MAIL_LIB_SAVE_ALL` case returns `success` or `failed` from `saveAllLibraries(false)`. That is a library-wide operation and result, not a save result for the current `LIB_ID`.

Source: [`symbol_edit_frame.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/symbol_editor/symbol_edit_frame.cpp#L2067-L2083).

### KIAPI save and revert commands have explicit command results

- **OpenLibraryItem:** validates the document type and `LIB_ID`, then calls the Symbol Editor context's `LoadSymbol`. Invalid identifiers and failed loads return an error response.
- **SaveDocument:** rejects a symbol with no library nickname (directing callers to SaveCopy), validates the requested document, checks the editor busy state, and calls `SaveSymbol()`. The frame context's `SaveSymbol()` requires a current symbol, a non-empty library nickname, a writable target library, and successful `SaveLibraryHeadless`. A successful handler result therefore means that this save command completed successfully under those checks.
- **SaveCopyOfDocument:** validates the document and busy state, then validates the destination directory, overwrite policy and `.kicad_sym` extension before calling `SaveSymbolCopy`. Its result belongs to that copy operation.
- **RevertDocument:** validates the document and busy state, then invokes the context's revert operation and reports an error if it returns false.

Sources: [Symbol Editor handlers](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/api_handler_symbol.cpp#L206-L340) and [frame-backed context operations](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/api/symbol_editor_context.cpp#L45-L112).

These KIAPI handlers are the preferred behavior to reuse. They already perform native validation, busy checks and library permission checks. KUA should not reproduce those rules using direct calls into private `SYMBOL_EDIT_FRAME` or library-manager methods.

## 2. What KUA must not claim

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

## 3. Recommended KUA contract

The current roadmap needs two separate concepts, not one overloaded flag:

1. **Current document state:** identity of the loaded symbol (project identity when present plus `LIB_ID`), its source kind (library-backed, schematic-origin, or a new unsaved symbol), and a dirty flag only if KiCad supplies a source-backed predicate scoped to that current document.
2. **Editor/library aggregate state:** whether the Symbol Editor has any unsaved library work across its managed buffers. This may be exposed only as an explicitly named aggregate, with semantics matching a pinned native implementation.

Until a KiCad-owned in-process handler or status service can return a trustworthy per-document dirty state, KUA should expose identity and command results but leave `current_document_is_modified` unavailable. If an aggregate query is retained, name and document it as editor-wide; do not silently substitute it for per-document state.

Save APIs should return a KUA status mapped from the native handler response. Keep save-copy and revert separate. Do not promise that successful save means the whole Symbol Editor is clean: other library buffers may still be modified, and schematic-origin symbols have a different owner for persistence.

## 4. Future notifications require a separate native contract

The audited handlers are command handlers and snapshots; the source inspected here does not establish a KUA-ready, per-symbol document-changed or document-saved callback. Do not synthesize one from polling `MAIL_LIB_HAS_UNSAVED` or from the return of `SaveDocument`.

Before adding notifications, KiCad should provide a frame-scoped lifecycle/status seam with explicit identity and transition semantics. At minimum, the contract must distinguish:
- current-symbol content changed / reverted;
- library-buffer state changed, including changes in a buffer other than the current symbol;
- active symbol identity changed (open, switch, close, reload);
- a specific save command completed successfully or failed;
- the aggregate editor/library dirty state changed.

Notifications should carry a copied identity snapshot and a generation or equivalent ordering token, run on the owning editor GUI thread, and be invalidated before the editor context is destroyed. A save-command completion event must reference the command/request that completed; it must not be interpreted as a global clean-state assertion. If KiCad cannot supply these transitions reliably, keep explicit snapshot queries and command results rather than inventing event semantics inside KUA.

## 5. Acceptance tests for a future implementation

1. Open a library-backed symbol, query identity, modify it, undo back to the saved state, modify again, save, and verify dirty-state transitions only when a source-backed per-document predicate exists.
2. Modify a different library buffer while another symbol is active. The current-symbol dirty result must stay scoped to the active symbol while the editor-wide aggregate becomes dirty.
3. Open a symbol from a schematic. Confirm its source kind and prove that the library-unsaved query does not misclassify its schematic-owned edits as symbol-library edits.
4. Save a writable library symbol and verify command success. Attempt to save to a read-only library and verify the native error response is preserved.
5. Save a new/unsaved symbol copy to a writable `.kicad_sym` path; test invalid path, existing target without overwrite, and wrong extension.
6. Revert a library-backed symbol and verify the identity and native content after revert; distinguish this from save completion.
7. Close or switch the Symbol Editor while an observer is registered. Verify callbacks are revoked before the editor/module lifecycle ends and stale handles are rejected.
8. Keep selection, active schematic document, editor view and undo state in the primary Eeschema frame unchanged during Symbol Editor state queries and save/revert operations.

## 6. Implementation boundary

| Layer | Responsibility |
|---|---|
| KiCad | Provide frame-scoped access to existing Symbol Editor handlers and, if required, an authoritative current-document dirty/status and lifecycle notification contract. |
| KUA | Expose copied identity/state snapshots and map native command results to fixed-width KUA statuses; scope callbacks and handles to a live Symbol Editor root. |
| Extension | Decide which symbol to open, own revision/publish workflow, and interpret plugin-specific persistence/business rules. |

This audit is a source-backed design slice for #31. It does not claim that KUA currently exposes Symbol Editor load/save, dirty-state or document-changed APIs.

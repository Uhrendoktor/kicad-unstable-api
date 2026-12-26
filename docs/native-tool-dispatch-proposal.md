# Native action discovery, dispatch and commit boundary

**Status:** pinned-source audit and integration proposal. This document does not claim that KUA currently enumerates or dispatches KiCad actions through its C ABI.  
**Audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400), the exact source revision pinned by the repository's production live-editor workflow.  
**Scope:** parent issue #3, “Menus and actions”; child issue #31, section 5, native tool dispatch and undoable move/commit handoff.

## Executive summary

The native tool API is not one uniform boundary:

1. **Read-only action descriptor snapshots are implemented.** `KIFACE::GetActions()` is the KiCad-owned virtual discovery seam. The production KUA KIFACE forwarding adapter forwards it to the original editor KIFACE, and `KIFACE_BASE::GetActions()` appends the process-local action list. Merged [PR #94](https://github.com/Uhrendoktor/kicad-unstable-api/pull/94) exposes `ui_action_get_count` and `ui_action_get_descriptor`, copying scope, action-group name, action/UI IDs, activation/notification flags, toolbar state, icon ID and hotkeys into caller-owned storage. Exact current-pin Eeschema/PCB smoke in [run #51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) also reported `action_descriptor=1` in both editors.
2. **Stable in-process KUA action execution is still blocked at the binary boundary.** Direct `TOOL_MANAGER::PostAPIAction()`, `RunAction()`, `PostAction()` and `ProcessEvent()` calls do not provide a usable exported call path from the separately loaded KUA module. Current upstream master adds a low-level `RunAction` command through the board-family API-server handler registry shared by PCB and footprint editors; its schema warns that TOOL_ACTION names are not a stable API. Do not treat that separate transport handler as a KUA extension ABI or infer safety from a public header declaration.
3. **Undoable interactive operations need a KiCad-owned commit bridge.** `PostAPIAction()` itself contains a TODO warning that user events can interleave between API actions and tangle commits, leading to bad-pointer crashes. A `COMMIT*` must not cross the C ABI, and KUA must not stage native model pointers or emulate KiCad's move/snap/undo machinery.

The recommended sequence is to implement read-only action descriptor snapshots through the existing virtual KIFACE boundary first, then obtain a small exported/virtual KiCad action-dispatch service with explicit parameter schemas. Treat interactive move and commit handoff as a separate document-scoped service.

## 1. Source audit

All KiCad source links in this section refer to revision `b7066f886375b186ca8fa469de3a6382f6bba400`.

### 1.1 KIFACE exposes a virtual action-list hook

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

### 1.2 A limited set of TOOL_ACTION metadata getters is inline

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

### 1.3 TOOL_MANAGER action dispatch is not a usable direct module call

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

A later KiCad revision also adds `KIFACE::HandleApiRequest`, but its current internal handlers accept only schematic/PCB netlist generation and PCB footprint relinking. It does not invoke `ACTION_MANAGER` or `TOOL_MANAGER`, does not provide typed action parameters, and does not make action execution safe from the separately loaded KUA module. See [the exact request-boundary audit](native-kiface-api-request-boundary.md); the native action/commit service described below remains an upstream requirement.

### 1.4 COMMIT cannot be passed through as an opaque-looking pointer

The inline `PostAPIAction()` body includes this explicit TODO:

> we need a way to guarantee that user events can't be processed in between API actions. Otherwise the COMMITs will get tangled up and we'll crash on bad pointers.

A `COMMIT` stages native `EDA_ITEM` pointers and document-specific model state. Turning that pointer into `void*` or an integer token does not solve ownership, document identity, undo-stack ordering, or cancellation. A commit handle must be owned and resolved entirely inside the native editor context, and all staged objects must be resolved from copied item identity immediately before native use.

## 2. Implemented C ABI slice: read-only action descriptor snapshots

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

## 3. KiCad-owned action-dispatch service required next

The next boundary should be implemented in KiCad, where it can call its own hidden manager methods and validate the active frame. Suitable shapes include a new virtual KIFACE service or another KiCad-exported editor service that accepts the owning native frame and an action name. It should:

1. Validate that the requested frame belongs to the current KIFACE/face and has a live tool manager.
2. Resolve the name against that frame's registered action manager; do not trust a numeric ID supplied by the extension as the authority.
3. Expose a first set of **parameterless** command/activation actions, with a documented result distinguishing unknown, unavailable/disabled, rejected and queued/started outcomes.
4. Invoke the native tool-manager path from the editor's GUI thread and preserve its normal mouse position, action state, event ordering, cancellation and cleanup behavior.
5. Reject notification-only actions unless the KiCad service explicitly supports them. Do not invoke arbitrary notifications merely because they appear in the descriptor list.
6. Add typed parameter schemas for specific actions only when their semantics are audited. Do not pass an untyped `ki::any`, borrowed C++ object, arbitrary pointer or guessed byte blob across the extension boundary.
7. Keep action discovery independent from action invocation. An action can be discoverable but not appropriate to run in the current selection/tool/document state.

A native `TOOL_DISPATCHER` input adapter is still needed for operations whose semantics depend on physical pointer/key interaction. It should subscribe/translate native input rather than synthesize operating-system mouse or keyboard events. A command dispatcher and an interactive-input adapter are different capabilities.

## 4. Separate document-scoped commit and move service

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

## 5. Acceptance tests

### Action snapshot

- Run in a real Eeschema frame and a real PCB Editor frame after the native tool manager is initialized.
- Verify that the returned action count is nonzero and includes editor-specific action names; copy each action name and scalar metadata, and compare selected entries against the same native descriptors within the live smoke fixture.
- Verify name-buffer sizing, zero/undersized capacity, null output pointers, invalid frame, stale frame, off-GUI-thread and invalid index behavior. Invalid calls must leave all outputs unchanged.
- Verify no KUA API or extension can obtain or retain `TOOL_ACTION*`, `ACTION_MANAGER*` or `TOOL_MANAGER*` pointers.
- Verify editor reset/close and KIFACE shutdown reject subsequent calls cleanly.

### Dispatch and transaction (future KiCad service)

- Exercise a parameterless action in each editor and compare it with the native menu/hotkey path.
- Verify unknown names, disabled actions, unsupported parameter types and wrong-editor actions are rejected without changing selection/document state.
- Exercise interactive start, pointer follow, native snapping, confirm, Escape rollback and cancellation.
- Verify one undo restores the complete operation; redo reapplies it; a second editor/document cannot consume the first editor's commit token.
- Attempt document change, frame close, reset, extension unload and reentrant action delivery during an active transaction. The native bridge must cancel/reject safely with no dangling items or callbacks.

Run the exact-source production KIFACE build and live Eeschema/PCB smoke, plus the Ubuntu/Windows/macOS adapter and C ABI checks. Discovery passing does not count as dispatch or commit acceptance.

## Pinned source references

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

## Explicit status

- Action descriptors: **implemented and exact-source validated** through `ui_action_get_count` / `ui_action_get_descriptor`; see PR #94, the [C11 action inventory example](https://github.com/Uhrendoktor/kicad-unstable-api/tree/main/examples/c/action-inventory), and current pinned run #51764848557.
- KUA in-process action execution: **not implemented**. Current upstream master additionally registers a low-level, unstable `RunAction` command on the separate board-family API-server handler path (PCB and footprint editors, not Eeschema; not on the KIFACE internal route); the request schema explicitly warns that TOOL_ACTION names are not an API and may change or disappear. `PostAPIAction()` remains an inline wrapper around the non-exported `doRunAction()` implementation and carries KiCad's explicit commit/event-ordering TODO.
- Toolbar lookup/mutation: **not implemented**; copied action descriptor toolbar flags and icon IDs do not expose live toolbar objects or mutation.
- PCB interactive move: **native KIAPI request exists** (`InteractiveMoveItems`) on the board-family API-server handler path and owns the native move/commit flow, but KUA has no in-process wrapper. The command transfers ownership of the client's active commit to the move tool, which pushes on confirmation or rolls back on cancellation. Eeschema move/commit handoff still requires a KiCad-owned document-scoped service.


## Candidate-source re-verification (2026-12-25)

The action boundary was rechecked against candidate KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now pinned by KUA PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149).

- `KIFACE::GetActions()` remains a virtual descriptor-discovery seam ([`include/kiway.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h#L261-L262)); `KIFACE_BASE::GetActions()` still appends `ACTION_MANAGER::GetActionList()` ([`include/kiface_base.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiface_base.h#L115-L119)). This does not grant extension ownership of `TOOL_ACTION*` or `ACTION_MANAGER*`; copy only the metadata that is safe to read at the exact pinned boundary.
- `TOOL_MANAGER::PostAPIAction()` remains inline but calls `doRunAction()` ([`include/tool/tool_manager.h`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/tool/tool_manager.h#L279-L285)). The implementation remains in `common/tool/tool_manager.cpp` ([string-action overload](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L298-L314), [typed-action overload](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/tool/tool_manager.cpp#L337-L357)), not an exported KIFACE dispatch service for a separately loaded KUA module.
- The new `KIFACE::HandleApiRequest()` / `KIWAY::ProcessApiRequest()` virtual route does not call `ACTION_MANAGER` or `TOOL_MANAGER`; it does not add parameter schemas, action invocation or transaction ownership. It therefore does not change the dispatch conclusion above.

This re-verification is source-level only. A KiCad-owned action-dispatch service and separate document-scoped interactive move/commit service remain required; no action execution capability is claimed in KUA.

The current KUA implementation demonstrates the descriptor-discovery slice only: on the exact current pin, the paired Eeschema/PCB smoke reports action counts 465/685 and `action_descriptor=1` in both editors. This does not imply ACTION_MANAGER-backed enabled-state queries, dispatch, toolbar discovery/mutation or native commit transactions.


## 7. Latest upstream-master re-verification (2026-12-25)

The production evidence and latest upstream source remain separate:

- **Accepted production pin used for KUA exact-source runtime validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest KiCad source mirror audited here:** [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond the accepted production pin.

This addendum is a source-only audit of upstream master. It is not evidence that KUA has built or live-tested that newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

### 7.1 Board-family API-server action execution exists, but is deliberately not a stable action API

The latest source registers `RunAction` in `API_HANDLER_BOARD`, which is shared by both PCB and footprint editors ([registration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L65-L101), [base-class documentation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.h#L45-L56), [PCB inheritance](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_pcb.h#L54-L64), [footprint inheritance](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_footprint.h#L33-L38)). The `RunAction` schema explicitly warns that TOOL_ACTIONs are “specifically not an API”, action names may change or disappear, and the command is for low-level prototyping only ([schema and warning](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L124-L143)). The shared board handler checks for a live frame and busy state, then calls `toolManager()->RunAction( action, true )` and returns `RAS_OK` or `RAS_INVALID` ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L773-L791)).

This is a native board-family API-server command, not a KUA extension ABI or a promise of stable action identifiers/parameter schemas. The current Eeschema `API_HANDLER_SCH` registrations do not register `RunAction`; do not generalize this board-family handler to Eeschema or Symbol Editor. More importantly, this does not widen `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest`: the narrow in-process request hook still reaches only the internal allow-lists recorded in [the KIFACE boundary audit](native-kiface-api-request-boundary.md#7-additional-upstream-master-re-verification-2026-12-25).

### 7.2 PCB interactive move is a first-party board API-server command with explicit commit transfer semantics

The latest board command schema documents `InteractiveMoveItems` and states that it takes ownership of an active commit: the move tool pushes the commit when the user confirms the move, or rolls it back if the user cancels ([schema and ownership note](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/board/board_commands.proto#L692-L700)). `API_HANDLER_BOARD` registers the request ([registration](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L92-L101)). Its handler requires an interactive frame, validates the board and busy state, resolves the requested item KIIDs, selects those items, obtains the current commit for the API client, and posts the native PCB move action with that commit ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/pcbnew/api/api_handler_board.cpp#L1340-L1380)).

This confirms that KiCad owns a typed PCB interactive-move transaction on the API-server path. It does **not** make a `COMMIT*` safe to expose across the KUA C ABI, nor does it provide an in-process extension route. The native `TOOL_MANAGER::PostAPIAction` still carries an explicit warning that interleaved user events can tangle commits and cause bad-pointer crashes ([current source comment](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/include/tool/tool_manager.h#L279-L290)). KUA must not call this method through an unexported implementation, borrow the server's client-owned commit, or reproduce its raw model-pointer flow.

### 7.3 The handler registry is separate from the KIFACE internal request hook

The `RunAction` and `InteractiveMoveItems` registrations live in the normal `API_HANDLER_BOARD::m_handlers` map. Requests on the native API-server path are queued as wx events before `handleApiRequestString` dispatches through the registry ([event queue and registry dispatch](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/api/api_server.cpp#L254-L365)). `KIWAY::ProcessApiRequest` synchronously calls the target KIFACE's `HandleApiRequest` virtual ([in-process route](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/common/kiway.cpp#L860-L895)); the editor frame forwards to `HandleInternalApiRequest`, which does not consult the general handler registry. Eeschema and PCB internal allow-lists remain the limited ones documented in [the boundary audit](native-kiface-api-request-boundary.md#7-additional-upstream-master-re-verification-2026-12-25).

Therefore the latest master changes the source-level description, not the KUA capability disposition:

- A low-level, unstable action-by-name command exists for board/footprint API-server clients, not Eeschema.
- A typed native PCB interactive move exists and correctly coordinates a client-owned commit on the board API-server path.
- Neither operation is registered on Eeschema's corresponding API-handler path or callable through the current KIFACE internal hook.
- KUA still needs a KiCad-owned, frame-scoped in-process dispatch/transaction service (or a deliberately designed transport binding) before exposing stable action execution or interactive move through its C ABI.

No KUA ABI, runtime behavior, fixtures, workflows, accepted source pin or root checklist item changes in this audit.

## 8. Current KiCad master re-verification — d51e9b (2026-12-25)

The previous source audit was pinned at **0ddb26684c89ade26b0667bcb0920ddc01bd20d7**. Current KiCad master is **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**; the accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from 0ddb266 to d51e9b is **three commits / 33 changed paths**:

- **f1071ac5732b8f95982ed0d2360ede483bc5fa6c** — removes orphaned tuning-pattern generators after their last member track is deleted; includes `pcbnew/board_commit.cpp`, generator/deletion code and the native board-commit QA test.
- **e3efa3e925e51ac46897204142e0c7146b124539** — resolves field text variables when opening datasheet/document URLs; changes field/property presentation paths.
- **d51e9b12d9b4faa595033c7013ee7b1300b05f2f** — marks PCB via-stack generators as requiring members.

The latter two changes do not touch action or move dispatch. Across the complete delta, the API command schemas, board/Eeschema API handlers, API-server dispatch, `KIWAY::ProcessApiRequest`, `TOOL_MANAGER` dispatch interface and Eeschema in-process request hook remain outside the changed path set.

### 8.1 Existing board API-server dispatch remains separate from KUA

The current source still has the same division documented in section 7:

- Board/footprint API-server clients can invoke the low-level, explicitly unstable `RunAction` operation. It dispatches a named `TOOL_ACTION`; the schema warns that tool-action names are not a stable API contract.
- The typed `InteractiveMoveItems` board request still transfers ownership of its client commit to KiCad's move tool, which pushes on confirm or rolls back on cancel.
- The handlers remain registered in the normal board `API_HANDLER_BOARD` registry, while Eeschema's corresponding `API_HANDLER_SCH` handler set does not add a general action/move route.
- The in-process `KIFACE::HandleApiRequest` / `HandleInternalApiRequest` route remains distinct from the native API-server handler registry. `KIWAY::ProcessApiRequest` does not turn the socket-server registry into a general in-process extension service.

The latest source delta does not make the API-server commands a KUA extension API, export a safe `TOOL_MANAGER` bridge, or define a stable cross-editor action identifier/parameter contract.

### 8.2 PCB transaction cleanup now explicitly covers member-dependent via stacks

The upstream transaction change is relevant to the commit boundary even though it does not add an extension dispatch route:

- `BOARD_COMMIT::Push()` retains the generic orphan-generator cleanup introduced by the earlier tuning-pattern fix: after the transaction applies its board changes, it removes generators for which `RequiresMembers()` is true and `GetItems()` is empty, subject to the generator not being in edit mode. The cleanup also updates native selection bookkeeping before removing the generator.
- Current `PCB_VIA_STACK` overrides `RequiresMembers()` to return true. Therefore deleting its final member via allows the same native commit cleanup to remove the now-orphaned via-stack generator.
- The latest `d51e9b` commit changes `pcbnew/generators/pcb_via_stack.h`; it does not change `pcbnew/board_commit.cpp` or the previously audited transaction algorithm.

This strengthens the reason not to expose or recreate `BOARD_COMMIT` from KUA. A future KUA transaction service must execute inside the owning editor/document and delegate push/revert/selection/generator cleanup to the native transaction implementation.

### 8.3 Disposition

The current-master delta changes no KUA implementation boundary:

- Stable native action dispatch still needs a KiCad-owned, frame-scoped in-process service.
- Interactive move must retain native tool-manager semantics and editor-owned commit lifetime; raw commit pointers must not cross the C ABI.
- The new via-stack generator membership flag is consumed by native `BOARD_COMMIT::Push()`; it is not an invitation for KUA to implement a parallel cleanup path.

This is source-only re-verification. It does not change the accepted production pin, KUA ABI/runtime, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested KiCad master `d51e9b`.

## 9. Current KiCad master re-verification — PCB collision query API (c00f0ef, 2026-12-25)

The previous action/transaction audit ended at KiCad master **d51e9b12d9b4faa595033c7013ee7b1300b05f2f**. Current upstream source mirror master is **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from d51e9b to c00f0ef contains **five commits / 14 changed paths**:

- **776397ea8a85881c78ad2e02636e4bfade6c2fea** — adds the `CheckItemCollisions` request/response messages.
- **f4ce614a22e72311445df9dec15b0745fb252a7e** — adds the PCB handler and collision geometry implementation.
- **6af0d3630391f012a7826250661031a7ce2c1b43** — adds whole-board collision queries.
- **a9cc35604fa936c86be66c167831edb26044a42e** — avoids creating new board nets while deserializing proposed candidates.
- **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6** — rejects non-geometric item types and handles further collision-query edge cases.

The changed paths are limited to the board protobuf, PCB API handler/utility, DRC geometry/R-tree, PCB CMake registration and API tests. This is a new **PCB geometric collision-query capability on KiCad's native board API-server path**, not a generic action dispatcher or a new KUA extension entry point.

### 9.1 Typed request and result contract

The new `CheckItemCollisions` protobuf command (`Since: 11.0`) carries a board document specifier and a batch of independent queries. Each query contains a `CollisionItem` source plus:

- an existing board item KIID or a proposed item packed in `google.protobuf.Any`; an optional container KIID supports proposed child items such as a pad inside a footprint;
- optional non-negative clearance in nanometers;
- at least one board layer;
- an optional list of target KIIDs. An empty list means all eligible existing board geometry; otherwise only the explicit targets are tested.

Each query returns its own status and collision list, preserving request order even when one query fails. A collision record contains the other item's KIID, optional parent-footprint KIID, board layer, actual geometric distance (excluding the requested clearance), and a geometric position. Whole-board results are grouped by requested layer order and sorted by item UUID within each layer; explicit-target results preserve the requested target order. Proposed candidates are each tested against existing board items, not against one another.

### 9.2 Implementation is DRC/model geometry, not rendered visibility

The handler resolves existing KIID references or deserializes proposed values into detached `BOARD_ITEM` candidates. It validates types using `DRC_PROVIDER::IsGeometryItem()`, enumerates whole-board geometry through `DRC_PROVIDER::ForEachGeometryItem()`, and computes effective shapes through `GetEffectiveShape()` using a `DRC_RTREE` spatial index. Compound/subshape matches are collapsed so the result reports the minimum actual distance and corresponding position for each target.

This deliberately answers a model-geometry question. The request has no cursor/screen point, view handle, viewport or GAL layer-item query input. The returned distance/position describe shape collision geometry, not the topmost object at a mouse location. The narrow `PCB_FIELD::IsVisible()` check used to reject invisible text fields as explicit targets is a model-level field flag; it is not the private per-view `VIEW_ITEM_DATA::HIDDEN` state or a general rendered-visibility/occlusion predicate. No painter-order key is returned.

The upstream API tests cover existing and proposed tracks, footprint courtyards, batch error isolation, whole-board traversal, layer filtering, independent proposed candidates, minimum compound-shape distance, non-mutation for proposed candidates/new nets, non-geometric rejection and invisible-field filtering. These tests validate the upstream API-server implementation; they are not KUA extension live-load evidence.

### 9.3 Registered on the board API server, absent from the in-process allow-list

`API_HANDLER_BOARD` registers `CheckItemCollisions` in its normal typed handler map ([registration](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_board.cpp#L64-L111)); the implementation lives in [`api_handler_board_collisions.cpp`](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_board_collisions.cpp). The `PCB_EDIT_FRAME` constructs and registers its `API_HANDLER_PCB` with `Pgm().GetApiServer()` ([frame registration](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/pcb_edit_frame.cpp#L562-L570)).

This route remains separate from the KIFACE in-process hook. `PCB_EDIT_FRAME::HandleApiRequest()` forwards to `API_HANDLER_PCB::HandleInternalApiRequest()`; the latter explicitly unpacks only `GenerateNetlistRequest` and `RelinkFootprintsRequest`, then returns false for other request types ([internal allow-list](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/api_handler_pcb.cpp#L252-L353)). `CheckItemCollisions` is registered in the API-server handler map, not in this internal allow-list.

The new command therefore cannot be treated as a KUA extension call or as evidence that the KIFACE request boundary has become a general dispatcher. KUA would still require an upstream-owned, frame-scoped in-process service or a deliberately designed transport binding before consuming it through its C ABI.

### 9.4 Disposition

- The new board command is useful typed DRC/model geometry functionality and may provide a native collision primitive for future board-side services.
- It does not expose a generic `TOOL_MANAGER` action/toolbar dispatch service, a native interactive-move transaction handoff through KUA, or an ABI-safe `BOARD_COMMIT` operation.
- It does not provide point-based GAL picking, per-item rendered visibility, viewport clipping or actual painter-order/topmost identity.
- It does not change KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state.

This is source-only re-verification against KiCad master `c00f0ef`; it does not claim that KUA has built or live-tested that upstream revision.


## 10. Latest KiCad master delta — DRC exclusion marker restoration (b720909, 2026-12-25)

The collision-query source audit above is pinned to KiCad master **c00f0efac3309830e4c27f9150dc68a0b7f4dbe6**. Current source-mirror master has advanced to **b720909b6cf1e733af35e37b4d6fc0b513bb8731**. The accepted KUA production/runtime pin remains **984d9ebb915cfca766b15527c391174a8afaab23**.

The upstream compare from c00f0ef to b720909 contains **five commits / nine changed paths**:

- **6215791ea05a7bbf2da45a9db92dd4daa6943b4f** — skips 3D viewer plugs for holes without machining.
- **e50cb19c08df241172a390c76ebb6fcd1e47866f** — adjusts Windows 3D preview lighting for off-axis cameras.
- **2fd7535767fbf92ee744cee4e6a85a2977c9a635** — keeps the through-hole size summary visible in PCB Calculator.
- **21e3c0d73faa2f6171da53b145def60017f4b3e6** — removes Barcode from the default PCB editor right toolbar.
- **b720909b6cf1e733af35e37b4d6fc0b513bb8731** — preserves every associated item UUID when restoring a DRC exclusion marker.

### 10.1 DRC exclusion fix

The DRC-related change modifies only `pcbnew/pcb_marker.cpp` and adds `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp` coverage. Previously, `PCB_MARKER::FromProto()` read the first four item identifiers through four fixed accessors; the current implementation iterates all repeated `DrcMarker.items` and passes the complete vector to `DRC_ITEM::SetItems()`.

The regression test constructs an unconnected-item DRC marker with more than four associated item UUIDs and verifies the marker survives exclusion serialization/restoration with all item associations intact. This is a DRC marker/exclusion persistence correction, not a change to the collision-query shape index or API route.

### 10.2 Collision and dispatch boundary unchanged

None of the nine changed upstream paths includes:

- `api/proto/board/board_commands.proto` or `pcbnew/api/api_handler_board_collisions.cpp`;
- `pcbnew/api/api_handler_board.cpp`, `pcbnew/api/api_handler_pcb.cpp` or `pcbnew/pcb_edit_frame.cpp`;
- `pcbnew/drc/drc_provider.cpp` or `pcbnew/drc/drc_rtree.h`;
- `common/view/view.cpp`, GAL renderer/draw-priority code or editor point-selection collectors.

Thus the `CheckItemCollisions` request/result contract and its registration on the typed `API_HANDLER_BOARD` / `KICAD_API_SERVER` route remain as described in section 9. The PCB in-process `API_HANDLER_PCB::HandleInternalApiRequest()` allow-list remains limited to `GenerateNetlistRequest` and `RelinkFootprintsRequest`; the collision request is not an in-process KUA service. No cursor-point, viewport, hidden-view-state or painter-order/topmost result has been introduced.

This is source-only re-verification of KiCad master `b720909`. It changes no KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested that upstream revision.


## 11. Current KiCad master re-verification — d51e9b to b720909 (2026-12-26)

The previous action/transaction re-verification ended at KiCad master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The current `KiCad/kicad-source-mirror` master is `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact upstream comparison is [d51e9b...b720909](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...b720909b6cf1e733af35e37b4d6fc0b513bb8731): **ten commits / 22 changed paths**. The commits add PCB collision-query messages and handler/edge-case coverage, update 3D preview rendering, adjust PCB Calculator layout, remove Barcode from the default PCB right toolbar, and preserve all item UUIDs when restoring DRC exclusion markers.

### 11.1 The new board handler is a typed collision query, not action dispatch

The only changed action-dispatch-adjacent source file is `pcbnew/api/api_handler_board.cpp`. Its change registers `CheckItemCollisions` with `handleCheckItemCollisions` in the normal board API-server handler map. The implementation is the new `pcbnew/api/api_handler_board_collisions.cpp`; it performs typed PCB geometry queries. This is not a general action dispatcher and does not add a KUA extension entry point.

The change does **not** touch `pcbnew/api/api_handler_pcb.cpp`, where the PCB KIFACE internal request allow-list remains limited to `GenerateNetlistRequest` and `RelinkFootprintsRequest`. It also does not change `common/kiway.cpp` or the KIFACE in-process request hook. The new collision command therefore remains on the native board API-server path and is not in the KIFACE in-process allow-list.

### 11.2 The toolbar change is only a default-layout edit

The sole toolbar-source change is in `pcbnew/toolbars_pcb_editor.cpp`: `PCB_EDIT_TOOLBAR_SETTINGS::DefaultToolbarConfiguration()` no longer appends `PCB_ACTIONS::placeBarcode` to the default right toolbar. This is a default configuration edit, not a toolbar-mutation service. It does not add a toolbar-mutation API for extensions and does not establish programmatic toolbar ownership or update semantics.

### 11.3 Dispatch and transaction implementation files are unchanged

None of the 22 changed paths includes `include/tool/tool_manager.h`, `common/tool/tool_manager.cpp`, `include/kiway.h`, `include/kiface_base.h`, `common/kiway.cpp`, `common/api/api_server.cpp`, `pcbnew/api/api_handler_pcb.cpp`, `eeschema/api/api_handler_sch.cpp`, `pcbnew/board_commit.cpp`, or `eeschema/sch_commit.cpp`. The inline `TOOL_MANAGER::PostAPIAction()` boundary and its non-exported `doRunAction()` implementation are unchanged. The native `RunAction` and `InteractiveMoveItems` requests remain distinct board-family API-server operations; this delta does not add a frame-scoped in-process dispatch bridge, stable cross-editor action parameters, or a native commit service for KUA.

The Barcode default-toolbar change and the `CheckItemCollisions` handler registration do not alter the earlier conclusion: action discovery is implemented, but stable action execution, toolbar mutation, Eeschema move/commit handoff, and ABI-safe native transaction ownership still require a KiCad-owned in-process service.

This is source-only re-verification against KiCad master `b720909`. It changes no KUA ABI/runtime, accepted production pin, or root #3 / consumer #31 acceptance state, and does not claim that KUA has built or live-tested KiCad master `b720909`.


## Current KiCad master delta re-audit — 2026-12-26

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

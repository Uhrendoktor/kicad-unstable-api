# Native Eeschema sheet navigation and active-path switching

**Status:** source audit and upstream integration proposal. This document does not claim that KUA currently switches the active Eeschema sheet.  
**Original source-audit baseline:** KiCad source mirror commit [`b7066f886375b186ca8fa469de3a6382f6bba400`](https://github.com/KiCad/kicad-source-mirror/tree/b7066f886375b186ca8fa469de3a6382f6bba400). The current production live-editor workflow now pins accepted KiCad source [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), and the KIFACE request/navigation boundary was rechecked against that source below.  
**Scope:** issue #31, section 4 — explicit navigation to other Eeschema sheet paths.

## Executive summary

KUA can read the current full `SCH_SHEET_PATH` as a copied KIID path and can focus one or multiple items only when they belong to the currently active sheet instance. A correct sheet switch is not just changing `SCHEMATIC::CurrentSheet()`: KiCad must cancel interactive tools, clear selection, save the outgoing screen's zoom, update the active page/path, replace the visible screen, reset tools for the new model, refresh symbol/sheet references, and refresh the GAL display. Native navigation also maintains Back/Forward history.

The pinned source identifies the correct native sequence in `SCH_NAVIGATE_TOOL::changeSheet()`, which delegates to `SCH_EDIT_FRAME::SetCurrentSheet()` and `DisplayCurrentSheet()`. Those operations and the path-construction helpers are Eeschema C++ implementation APIs, not a C/KIFACE extension service that KUA can safely assume is exported to a separately loaded module. In particular, `SCH_SHEET_PATH` construction and `push_back()` are out-of-line, while `SCHEMATIC::Hierarchy()` and `SCH_SHEET_LIST::GetSheetPathByKIIDPath()` are also out-of-line.

The safe implementation therefore needs a KiCad-owned, per-build navigation bridge that accepts a copied `KIID_PATH`, resolves it to a real `SCH_SHEET_PATH` inside Eeschema, and performs the complete native navigation transaction. KUA can then expose a small document-scoped C function that accepts only the root document UUID and the target path string. Do not write to `SCHEMATIC::CurrentSheet()` directly and stop there, and do not synthesize private TOOL_MANAGER or wx menu events from KUA.

### Accepted-source re-verification (2026-12-25)

The navigation boundary was rechecked against accepted KiCad production source commit [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), now used by main after PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) merged.

The accepted source still exposes only the filename-based mail operation for this scenario:
- [`MAIL_SCH_NAVIGATE_TO_SHEET`](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/mail_type.h#L58) is explicitly documented as navigation by filename.
- [Project Manager sender](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/kicad/kicad_manager_frame.cpp#L1944-L1948) puts `fullFileName` in the mail payload.
- [Eeschema receiver](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/cross-probing.cpp#L730-L748) interprets that payload as a filename, scans `m_schematic->Hierarchy()`, and chooses the first path whose last screen has that filename. If two sheet instances share the same screen/file, this request cannot select the second instance deterministically.
- The receiver does invoke the native [`SCH_ACTIONS::changeSheet` action](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322), which cancels interactive work, clears selection, preserves outgoing zoom, updates navigation history and delegates to the frame's display transition. The missing behavior is exact path identity at the receiving boundary, not the native screen-change transaction.
- The [`KIFACE::HandleApiRequest` virtual](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/include/kiway.h#L320-L324) does not add a sheet-navigation request; the accepted Eeschema internal handler allow-list remains the narrow one described in [the request-boundary audit](native-kiface-api-request-boundary.md).


#### Exact native transition sequence in accepted source 984d9ebb

The accepted source also clarifies which frame method is, and is not, the complete navigation transaction:

- [SCH_NAVIGATE_TOOL::changeSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/tools/sch_navigate_tool.cpp#L309-L322) runs cancelInteractive and selectionClear, saves the outgoing screen's current zoom, pushes the target path into navigation history, clears focus, assigns the target through SCHEMATIC::SetCurrentSheet(), and calls SCH_EDIT_FRAME::DisplayCurrentSheet().
- [SCH_EDIT_FRAME::DisplayCurrentSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L2578-L2607) cancels/clears again, installs the target screen on the frame, updates sheet numbering, resets tools with TOOL_BASE::MODEL_RELOAD, updates sheet/symbol references, retests dangling ends and refreshes the operating-point display. The rest of the method refreshes selection-tool visibility/highlighting and the canvas.
- [SCH_EDIT_FRAME::SetCurrentSheet()](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/sch_edit_frame.cpp#L1193-L1210) is a narrower method: when the path differs it clears focus, assigns the path, updates sheet numbering and calls GetCanvas()->DisplaySheet(). It does not save zoom, update Back/Forward history, cancel the active tool, clear selection or reset tools. It is not a substitute for the navigation action.

### Safe use of the existing native action requires a synchronous path pointer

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

## 1. KIID path identity is an instance path, not a file path

The pinned [`SCH_SHEET_PATH` documentation](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L192-L228) describes a hierarchical path as a sequence of sheet-instance UUIDs:

```
/ROOT_SHEET_UUID/SHEET_UUID/SUB_SHEET_UUID/...
```

A path identifies a particular sheet instance. It is not the sheet filename and must not be reduced to the child screen's identity: a reused schematic file can appear at multiple places in a project hierarchy, and those instances can share one `SCH_SCREEN` while having distinct `SCH_SHEET_PATH` values.

KUA's current `ui_schematic_get_current_sheet_path()` returns the active path from `SCHEMATIC::CurrentSheet().PathRef().AsString()`. The existing item identity, selection mutation and focus APIs also validate against this exact active KIID path. That is the appropriate identity to keep using for explicit navigation.

The parser `KIID_PATH(const wxString&)` and `KIID_PATH::AsString()` are exported from `kicommon` in the pinned source ([`include/kiid.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/kiid.h#L173-L213)). Parsing a path string is therefore distinct from resolving that path to Eeschema-owned sheet objects.

## 2. Native switching sequence

### `SCHEMATIC::SetCurrentSheet()` is only a state setter

[`SCHEMATIC::SetCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L399-L409) is inline and assigns the supplied path to the schematic's current-path state. That assignment alone does not display the new screen, cancel an active tool, clear native selection, update all references, or maintain navigation history. It is not a suitable complete public navigation operation.

### The editor frame has the native display operations

[`SCH_EDIT_FRAME::SetCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L1154-L1170) clears focus, writes the current path, updates the sheet-number metadata and calls the schematic canvas's `DisplaySheet()` with the target screen. Its declaration is in [`sch_edit_frame.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.h#L476-L493).

[`SCH_EDIT_FRAME::DisplayCurrentSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_edit_frame.cpp#L2512-L2565) performs the broader transition: cancel interactive operation, clear selection, update the active screen on the frame, update sheet numbering, reset tools with `MODEL_RELOAD`, update sheet/symbol instance references, retest dangling ends and refresh the operating-point display and selection-tool state. The remaining implementation refreshes item visibility and the displayed canvas state.

### The navigation tool adds history and zoom preservation

[`SCH_NAVIGATE_TOOL::changeSheet()`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/tools/sch_navigate_tool.cpp#L309-L322) is the authoritative full sequence used by native sheet navigation. It cancels interactive work and selection, stores the current screen's last zoom level, pushes the target path into navigation history, clears focus, sets the current path and calls `DisplayCurrentSheet()`.

A KUA wrapper that calls only `SCHEMATIC::SetCurrentSheet()` would leave the frame showing the wrong screen. A wrapper that calls only `SCH_EDIT_FRAME::SetCurrentSheet()` would omit the native tool reset, selection cleanup, reference refresh and Back/Forward history behavior. A correct bridge should reuse this navigation tool behavior or a KiCad-owned helper that deliberately preserves its semantics.

## 3. Why the current KUA module must not implement this by direct calls

The exact-source audit finds no exported C entry point or existing KIFACE virtual hook that accepts a KIID path and performs an Eeschema navigation operation.

The missing operations sit behind the Eeschema module boundary:

- `SCH_EDIT_FRAME::SetCurrentSheet()` and `DisplayCurrentSheet()` are ordinary out-of-line frame methods, not a KUA/KIFACE C ABI.
- `SCH_SHEET_PATH` has an out-of-line default constructor and `push_back(SCH_SHEET*)`; callers cannot assume that a separately loaded KUA proxy can construct and mutate paths by linking against arbitrary Eeschema internals ([header](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L254-L310)).
- `SCHEMATIC::Hierarchy()` and `SCH_SHEET_LIST::GetSheetPathByKIIDPath()` are out-of-line Eeschema functions ([`schematic.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/schematic.h#L182-L206), [`sch_sheet_path.h`](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_sheet_path.h#L637-L717)).
- `SCH_NAVIGATE_TOOL::changeSheet()` is an Eeschema tool implementation, not a callable extension entry point.

Public header declarations and successful compilation against those headers are not proof that the symbols are exported from the editor module. The KUA proxy should not bind to mangled Eeschema implementation symbols, infer private object layouts, retain `SCH_SHEET*` pointers, or construct synthetic `TOOL_EVENT` / `wxCommandEvent` messages in an attempt to reach the private navigation tool.

The safe dependency is a KiCad-owned service that performs path resolution and native switching inside the module that owns the Eeschema frame and its tools.

## 4. Recommended KiCad-owned bridge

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

## 5. Recommended append-only KUA C ABI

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

## 6. Exact-source acceptance tests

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

## Pinned source references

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


## 7. Latest upstream-master re-verification (2026-12-25)

The production evidence and latest upstream source are separate:

- **Accepted production pin used by KUA exact-source validation:** `984d9ebb915cfca766b15527c391174a8afaab23`.
- **Latest upstream source audited here:** [KiCad source mirror `0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7), 66 commits/163 changed files beyond that accepted pin.

This addendum is a source-only audit of upstream master. It does not claim that KUA has built or live-tested the newer KiCad revision; the accepted production pin remains the runtime evidence boundary.

### 7.1 Upstream now has an exact-path focus-and-navigate API operation

The latest source adds a typed hierarchy query and a path-aware focus command on the KIAPI server handler path:

- `GetSchematicHierarchy` returns nested `SheetInstance` values containing a `path` field. The handler builds each path with `PackSheetPath` while recursively traversing the live `SCH_SHEET_PATH` hierarchy ([request/response types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/schematic/schematic_commands.proto#L29-L39), [path packing and hierarchy handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L2374-L2445)).
- The wire `SheetPath` is a canonical ordered KIID path (root first); `DocumentSpecifier.sheet_path` identifies that child-sheet instance ([base types](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/types/base_types.proto#L110-L151)).
- `FocusOnItems` accepts a `DocumentSpecifier` and one or more item KIIDs. Its schema explicitly says that, for schematics, a document with a sheet path focuses that sheet's placement of the items ([request schema](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/api/proto/common/commands/editor_commands.proto#L417-L430)).
- The Eeschema handler unpacks the requested path, resolves it with `GetSheetPathByKIIDPath`, and verifies that the supplied items resolve on that exact sheet instance. If the target differs from the current sheet, it invokes the native `SCH_ACTIONS::changeSheet` action with the resolved `SCH_SHEET_PATH`; it then zoom-fits the supplied items ([handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L1253-L1285), [resolver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_sch_utils.cpp#L702-L752)). Native tests verify that an explicit path selects the correct instance and rejects items belonging to another sheet ([tests](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/qa/tests/eeschema/test_sch_api_proto.cpp#L535-L580)).

This is genuine exact-instance switching when a caller supplies at least one valid item on the target sheet. It is **not** a standalone navigation operation: an empty item list is rejected, and the handler deliberately changes the viewport by fitting the item bounds. It can serve as a path-aware focus/navigation capability when those semantics are acceptable, but it does not replace a path-only `navigate_to_sheet` API.

### 7.2 Why this still does not complete the KUA binding

`GetSchematicHierarchy` and `FocusOnItems` are registered on the separate `KICAD_API_SERVER` handler registry. They are not handled by the narrow in-process route `KIWAY::ProcessApiRequest` → `KIFACE::HandleApiRequest` → `API_HANDLER_SCH::HandleInternalApiRequest`; that route still accepts only `GenerateNetlistRequest` for Eeschema ([request-boundary audit](native-kiface-api-request-boundary.md#7-additional-upstream-master-re-verification-2026-12-25), [current internal handler](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/api/api_handler_sch.cpp#L214-L273)). The socket/server registry path queues its requests through the wx event loop, whereas `KIWAY::ProcessApiRequest` is synchronous and does not inherit that marshalling. Treating a local API socket as the implicit KUA extension ABI is not the proposed solution.

Separately, `SCH_HIERARCHY::SheetRefs/Scan` is a filesystem/text scan of sheet filenames into normalized file paths, useful for project-tree discovery but not an active-instance navigation API ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/kicad/schematic_hierarchy.cpp#L64-L118)). The existing `MAIL_SCH_NAVIGATE_TO_SHEET` receiver still matches a filename and selects the first live hierarchy path with that screen ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/cross-probing.cpp#L730-L755)); it remains ambiguous for repeated instances sharing one screen. The extracted `ChangeSheetFile` helper changes a sheet's backing file and is not a navigation entry point ([helper](https://github.com/KiCad/kicad-source-mirror/blob/0ddb26684c89ade26b0667bcb0920ddc01bd20d7/eeschema/sheet.cpp#L329-L400)).

### 7.3 Updated implementation choice

Keep the proposed path-only KUA API and its lifecycle/visual acceptance tests. KiCad can implement it by reusing the proven frame-owned `SCH_ACTIONS::changeSheet` path after resolving the copied, full KIID path on the owning Eeschema frame and GUI thread. If a separate KUA focus operation is desired, the current `FocusOnItems` schema and resolver are a useful native precedent, but its non-empty-item and zoom-fit semantics must be preserved explicitly rather than hidden behind a name that promises only navigation.

No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes in this audit.


## 8. Latest upstream-master re-verification — `f1071ac` (2026-12-25)

The production evidence and latest upstream source remain separate:

- **Accepted production source pin:** [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23), still the source revision used by KUA's exact-source/runtime validation.
- **Latest upstream source audited here:** [`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/tree/f1071ac5732b8f95982ed0d2360ede483bc5fa6c).
- This master is one commit beyond the previous audit pin [`0ddb26684c89ade26b0667bcb0920ddc01bd20d7`](https://github.com/KiCad/kicad-source-mirror/tree/0ddb26684c89ade26b0667bcb0920ddc01bd20d7). The complete [upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c) contains one commit and six changed paths, all under `pcbnew/` or `qa/tests/pcbnew/`. None of the schematic hierarchy, API schema, Eeschema handler, KIWAY or sheet-navigation receiver files discussed below changed in that interval.

This is source-only re-verification. It does not claim that KUA has built the complete production proxy, loaded an extension or run Eeschema/PCB smoke against `f1071ac`.

### 8.1 Exact-path focus exists, but it is not path-only navigation

The upstream KIAPI server still offers useful exact-instance primitives:

- `GetSchematicHierarchy` is defined in [`schematic_commands.proto`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/schematic/schematic_commands.proto#L29-L39). Its nested [`SheetInstance`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/schematic/schematic_types.proto#L693-L701) contains a `SheetPath`. That path is a canonical ordered KIID path (root first) as specified by [`base_types.proto`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/common/types/base_types.proto#L110-L151).
- `FocusOnItems` accepts a `DocumentSpecifier` with an optional schematic `sheet_path` plus one or more item KIIDs. Its schema says that it focuses the specified sheet's placement and zoom-fits the items; all schematic items must belong to one sheet ([request schema](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/api/proto/common/commands/editor_commands.proto#L417-L430)).
- The Eeschema handler resolves the supplied path and invokes native `SCH_ACTIONS::changeSheet` when the resolved target differs from the current sheet, then calls `ZoomFitBox` for the item bounds ([handler](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L1253-L1280)). The resolver uses `GetSheetPathByKIIDPath`, resolves each item on that explicit `SCH_SHEET_PATH`, rejects missing items, and builds the bounding box ([resolver](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_sch_utils.cpp#L702-L752)). The hierarchy handler recursively packs live sheet instances and their paths ([handler](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L2422-L2453)).

This is genuine exact-instance switching **when at least one valid item on that target sheet is supplied**. It is not a standalone navigation operation: [`ResolveFocusItems`](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_sch_utils.cpp#L702-L715) rejects an empty item list, and the handler deliberately changes the viewport by fitting item bounds. It is therefore a path-aware focus operation, not a path-only `navigate_to_sheet` command.

### 8.2 The exact-path KIAPI handlers are still outside the in-process request hook

The full `GetSchematicHierarchy` and `FocusOnItems` handlers are registered on `API_HANDLER_SCH` ([registrations](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L168-L190)). The separate in-process `HandleInternalApiRequest` entry point still unpacks only `GenerateNetlistRequest` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/api/api_handler_sch.cpp#L214-L273)). `KIWAY::ProcessApiRequest` simply forwards to `KIFACE::HandleApiRequest` ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/common/kiway.cpp#L860-L864)); it does not dispatch the request into the general `API_HANDLER` registry. The API server's typed handler registry and the in-process KIFACE hook remain distinct routes.

Calling the local KIAPI socket/server from an extension is not an implicit replacement for a KUA host operation. It would create a separate transport, lifecycle, authentication and GUI-thread marshalling contract instead of exposing the owning live Eeschema frame through the existing in-process boundary.

### 8.3 Legacy mail navigation is still filename-first

`MAIL_SCH_NAVIGATE_TO_SHEET` still treats its payload as a filename, walks the live hierarchy and selects the first `SCH_SHEET_PATH` whose last screen has that filename ([receiver](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/eeschema/cross-probing.cpp#L730-L755)). Repeated instances sharing the same `SCH_SCREEN` remain ambiguous. The receiver does use native `SCH_ACTIONS::changeSheet` after choosing a path, but the filename lookup cannot identify which repeated instance was intended.

`KIWAY::ExpressMail` dispatches synchronously with `ProcessEvent` by default and queues only when `aFromOtherThread` is true ([implementation](https://github.com/KiCad/kicad-source-mirror/blob/f1071ac5732b8f95982ed0d2360ede483bc5fa6c/common/kiway.cpp#L545-L554)). That threading choice does not add a full KIID path to the legacy mail payload or remove the first-filename-match ambiguity.

### 8.4 KUA remains read-only for sheet paths; the upstream bridge is still required

The current KUA ABI exposes `ui_schematic_get_sheet_path_count` and `ui_schematic_get_sheet_path_at` as read-only snapshots. Their implementation reconstructs the active schematic's distinct full paths and copies them out; neither operation changes the active sheet ([header](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/include/kicad_unstable_api/extension_api.h#L1063-L1093), [implementation](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/src/editor_api.cpp#L881-L910)). There is no KUA path setter or navigation function in the current capability table.

The required KiCad-owned service remains a GUI-thread, frame-owned operation that accepts a root document identity plus a full canonical KIID path, resolves that path against the same live schematic hierarchy, and invokes native `SCH_ACTIONS::changeSheet` with the exact resolved `SCH_SHEET_PATH`. It should return an explicit success/invalid-document/invalid-path/thread result without relying on filename matching. Empty-sheet navigation must be supported independently of `FocusOnItems` and must not silently zoom-fit or alter selection.

The acceptance proof remains a paired live Eeschema test which switches between repeated instances sharing one screen (including nested paths), verifies the active full KIID path, rejects malformed/stale/cross-document paths, preserves selection/document-modified state, and survives frame close, extension unload and KIFACE shutdown. Windows/macOS production-proxy validation is also required.

No KUA sheet-navigation API, runtime behavior, source pin or root checklist item changes in this audit.


## 9. Latest upstream-master re-verification — `d51e9b1` (2026-12-25)

The navigation boundary was rechecked after the preceding `f1071ac` audit. The accepted KUA production/runtime source pin remains [`984d9ebb915cfca766b15527c391174a8afaab23`](https://github.com/KiCad/kicad-source-mirror/tree/984d9ebb915cfca766b15527c391174a8afaab23); the latest KiCad source-mirror master is [`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`](https://github.com/KiCad/kicad-source-mirror/tree/d51e9b12d9b4faa595033c7013ee7b1300b05f2f).

The [complete upstream compare](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...d51e9b12d9b4faa595033c7013ee7b1300b05f2f) contains two commits and 27 changed paths. The Eeschema paths touched in that interval are limited to library/symbol field tables, `SCH_FIELD`, the fields grid, and the schematic Properties panel. The interval does **not** change the navigation/dispatch files that establish the boundary above: `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`.

Therefore the `f1071ac` findings remain current at upstream master `d51e9b1`: KIAPI exact-path focus still belongs to the separate API-server registry; the in-process Eeschema KIFACE hook still lacks a path-only navigation operation; and legacy mail remains filename-first. A KiCad-owned, frame-scoped, GUI-thread service that accepts a full canonical KIID path and invokes the native `SCH_ACTIONS::changeSheet` transaction remains the required upstream integration point.

This is source-only re-verification. It does not change the accepted production pin, add a KUA navigation API, provide live-editor evidence, or close the root/consumer navigation acceptance gate.


## 10. Latest upstream-master re-verification — `b720909` (2026-12-25)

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

### 10.1 Changed-path boundary

The 22 changed paths are confined to:

- PCB API schema, handlers and tests: `api/proto/board/board_commands.proto`, `pcbnew/api/api_handler_board.cpp`, `pcbnew/api/api_handler_board.h`, `pcbnew/api/api_handler_board_collisions.cpp`, `pcbnew/api/api_pcb_utils.cpp`, `pcbnew/api/api_pcb_utils.h`, `qa/tests/api/CMakeLists.txt`, and `qa/tests/api/test_api_collision.cpp`.
- PCB geometry, connectivity and DRC: `pcbnew/board_connected_item.cpp`, `pcbnew/board_connected_item.h`, `pcbnew/drc/drc_provider.cpp`, `pcbnew/drc/drc_provider.h`, `pcbnew/drc/drc_rtree.h`, `pcbnew/pcb_marker.cpp`, and `qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp`.
- PCB presentation/calculator and 3D preview: `pcbnew/CMakeLists.txt`, `pcbnew/toolbars_pcb_editor.cpp`, `pcb_calculator/calculator_panels/panel_pth_size.cpp`, `pcb_calculator/calculator_panels/panel_pth_size.fbp`, `pcb_calculator/calculator_panels/panel_pth_size_base.cpp`, `3d-viewer/3d_rendering/opengl/create_scene.cpp`, and `utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp`.

**None of these 22 paths touches Eeschema sheet hierarchy, navigation, its KIAPI handler, legacy cross-probing mail, KIFACE/KIWAY dispatch, or TOOL_MANAGER.** In particular, the interval does not change `api/proto/schematic/schematic_commands.proto`, `api/proto/common/commands/editor_commands.proto`, `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`.

### 10.2 Navigation and in-process dispatch findings remain unchanged

The preceding `d51e9b1` findings remain current at `b720909`:

- `GetSchematicHierarchy` and `FocusOnItems` are still on the separate KIAPI server handler path. `FocusOnItems` can switch to an exact `sheet_path` only with at least one valid item on that sheet and zoom-fits those item bounds; it is not empty-sheet/path-only navigation.
- Eeschema's in-process `API_HANDLER_SCH::HandleInternalApiRequest` still accepts only `GenerateNetlistRequest`; the general KIAPI handler registry is not routed through `KIWAY::ProcessApiRequest` / `KIFACE::HandleApiRequest`.
- `MAIL_SCH_NAVIGATE_TO_SHEET` remains filename-first and picks the first matching live path, so repeated instances sharing one screen remain ambiguous.
- KUA still exposes read-only sheet-path snapshots, not a path setter or navigation operation.

A KiCad-owned, frame-scoped, GUI-thread in-process service that accepts a copied full canonical `KIID_PATH`, resolves it against the live hierarchy and invokes the native `SCH_ACTIONS::changeSheet` transaction remains required. It must support an empty target sheet without requiring an item or silently zoom-fitting. No KUA path-navigation API can safely be inferred from this unrelated PCB/DRC delta.

This is source-only re-verification. It does not claim that KUA has built or live-tested KiCad master `b720909`; the accepted production pin stays `984d9ebb`. No KUA API/runtime, source pin or root #3 / consumer #31 acceptance checkbox changes in this audit.


## 11. Full navigation dependency re-verification — f1071ac to b720909 (2026-12-26)

The first current-master audit in this proposal began at KiCad source mirror commit `f1071ac5732b8f95982ed0d2360ede483bc5fa6c`. The current upstream master remains `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact end-to-end upstream comparison is [f1071ac...b720909](https://github.com/KiCad/kicad-source-mirror/compare/f1071ac5732b8f95982ed0d2360ede483bc5fa6c...b720909b6cf1e733af35e37b4d6fc0b513bb8731): **12 commits / 49 changed paths**. It combines the earlier field/Properties UI changes and the later PCB collision/DRC, 3D preview, calculator and toolbar changes already described in sections 9 and 10.

The only changed paths under `eeschema/` are field/property presentation paths: `dialogs/dialog_lib_fields_table.cpp/.h`, `dialogs/dialog_symbol_fields_table.cpp/.h`, `fields_grid_table.cpp`, `sch_field.cpp/.h`, and `widgets/sch_properties_panel.cpp/.h`. The `SCH_FIELD` changes concern field URL/text resolution, not sheet-path selection or navigation. The remaining changed paths are common field/property-grid UI, PCB API/DRC/geometry and presentation, PCB Calculator, and 3D preview.

**None of the 49 changed paths touches the navigation or dispatch route**: `api/proto/schematic/schematic_commands.proto`, `api/proto/common/commands/editor_commands.proto`, `eeschema/api/api_handler_sch.cpp`, `eeschema/cross-probing.cpp`, `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/kiface_base.h`, `include/tool/tool_manager.h`, or `common/tool/tool_manager.cpp`. In particular, the interval does not change the separate API-server registration of `GetSchematicHierarchy` / `FocusOnItems`, the Eeschema `HandleInternalApiRequest` allow-list, or the legacy `MAIL_SCH_NAVIGATE_TO_SHEET` filename-first navigation mail receiver.

The exact-path conclusion is therefore unchanged at the full current-master head: `FocusOnItems` can switch to a requested path only when at least one valid item on that path is supplied, and it zoom-fits those item bounds; it is not an empty-sheet/path-only navigation service. The KIFACE in-process hook still has no canonical-path navigation operation, and legacy filename-first mail remains ambiguous for repeated instances sharing one screen. KUA's sheet-path operations remain read-only snapshots.

A KiCad-owned, frame-scoped, GUI-thread service accepting a copied full canonical `KIID_PATH`, resolving it against the current hierarchy and invoking native `SCH_ACTIONS::changeSheet` remains the required upstream dependency. It must support empty target sheets without requiring an item or silently zoom-fitting. No KUA path-navigation API can be inferred from this upstream delta.

This is source-only re-verification. It does not change the accepted production pin, add a KUA navigation API, provide live-editor evidence, or close the root #3 / consumer #31 navigation acceptance gate.


## Current KiCad master delta re-audit — 2026-12-26

KiCad master advanced 23 commits and 45 changed paths from `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` to `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`. The only sheet-model path in this delta that is adjacent to navigation is `eeschema/sch_sheet.cpp`: `SCH_SHEET::GetNoConnects()` now filters the R-tree overlap result by exact pin/no-connect position. This affects no-connect association during sheet transforms, not active-sheet selection or path resolution.

The interval does not change `eeschema/tools/sch_navigate_tool.cpp`, `eeschema/sch_edit_frame.cpp`, `eeschema/cross-probing.cpp`, `common/kiway.cpp`, `include/kiway.h`, `include/kiface_base.h`, or the Eeschema API request handler. The group move/rotate/mirror updates in `sch_edit_tool.cpp`, `sch_move_tool.cpp` and `sch_line_wire_bus_tool.cpp` retain the existing internal tool/commit path; they do not add a path-only navigation request or a KIFACE navigation bridge. The filename-based legacy navigation mail and its repeated-screen ambiguity therefore remain unchanged.

**Conclusion unchanged:** KUA still has no canonical full-`KIID_PATH`, empty-target-sheet navigation operation. A KiCad-owned frame-scoped GUI-thread bridge must resolve the copied path against the live hierarchy and invoke the native sheet transition; no KUA navigation API can be inferred from this master delta. This is source-only re-verification and does not change the accepted production pin, provide live-editor evidence, or close the root #3 / consumer #31 navigation gate.

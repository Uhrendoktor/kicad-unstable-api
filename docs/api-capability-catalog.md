# Native KiCad binding catalogue

> Developer onboarding and lifecycle contract: [`docs/api/README.md`](api/README.md). Function reference: [`docs/api/reference.md`](api/reference.md). This catalogue remains the architecture/coverage roadmap, not the complete API reference.

## Scope and boundary

The current prototype exposes existing KiCad and wxWidgets behavior through `KUA_HostApi`, an
in-process C ABI consumed by native extension modules loaded into KiCad. The target architecture keeps
KiCad C++ integration for volatile/internal functionality inside the per-build KUA host adapter.
Extension modules use KUA capabilities by default. Direct dependencies are exceptional and limited to
documented, exported, low-churn public APIs with deliberate exact-build coupling. C++ extensions may use wxWidgets directly for
plugin-owned UI, using a borrowed editor `wxWindow*` and the matching wxWidgets binary configuration.
They do not receive KiCad C++ object pointers or a KUA copy of wxWidgets. This catalogue describes the
native-to-KUA mapping; an eventual out-of-process transport and typed conversion layer are separate future work.

KUA does not implement Blocks, JLCPCB or Clippy features, workflows, business logic, metadata
schemas or plugin UI.

```
Native extension module (inside KiCad)
  owns: windows, layout, pages, menus, panes, metadata, workflows,
        persistence, event interpretation and business logic
             |
             | KUA_HostApi calls + opaque native handles (in process)
             v
KUA native bindings
  owns: ABI validation, handle lifetime, GUI-thread dispatch,
        conversion at the native boundary and version-specific invocation
             |
             v
Existing KiCad / wxWidgets
  wxWindow / wxDialog / wxFrame / wxNotebook / wxMenu / wxAuiManager
  wxPropertyGrid / wxSizer / TOOL_MANAGER / ACTION_MANAGER
  SCH_COMMIT / BOARD_COMMIT / GAL / VIEW / VIEW_OVERLAY / libraries
```

Each KUA call should map to an existing native method/event or a mechanical sequence needed to
invoke it. Plugins decide what to create, when to show it, what it means and how to persist it.

## Status vocabulary

| Label | Meaning |
|---|---|
| Implemented | Present in this prototype and exercised by tests/live smoke. |
| Native behavior exists | KiCad/wxWidgets implements it; KUA needs a binding. |
| Binding gap | Existing behavior is not yet reachable through the exposed native extension ABI. |
| Native extension point absent | No corresponding native container/hook exists in the inspected target. |
| Unverified | Needs exact-build or real-editor testing. |

## 1. Binding requirements

- The current native extension boundary is a C-compatible/versioned in-process ABI with opaque native
  handles and fixed-width values. Any future IPC/RPC wire contract must be separately versioned and
  must not expose pointers or native object layout.
- Never expose raw C++ pointer values or native object layout to external clients.
- Bind handles to editor/document generation; reject after close/reload/project switch.
- Schematic identity includes document, sheet-instance path and item UUID/KIID. PCB identity includes
  board/document and UUID/KIID.
- Marshal wxWidgets/AUI/GAL/tool operations to the owning editor GUI thread.
- Preserve native ownership, focus, modal scope, event routing, selection, snapping, undo and cancel.
- Each plugin owns its own windows, pages, menus, panes and property content.
- Do not add a shared workspace, page/provider registry, plugin metadata model, workflow manager, job
  framework or feature-specific widgets.

## 2. Existing KUA API slice

| Existing call/field | Behavior | Status |
|---|---|---|
| `abi_version` | Fixed-layout ABI v1 selection | Implemented |
| `host_build_tag`, `editor_kind` | Host/editor identity | Implemented |
| `log(level, message)` | Logging | Implemented |
| `KUA_Status` / `KUA_STATUS_*` | Fixed-width `int32_t` host-operation result vocabulary: zero success; negative codes cover invalid input/handle, wrong thread, unsupported/not applicable, not found, insufficient buffer, cancelled, shutdown, internal failure and unavailable runtime. Only `KUA_DispatchApi::post_to_gui` has migrated so far; legacy `int32_t` callbacks retain their operation-specific results until individually migrated | Introduced in this PR; partial migration only |
| `kua::dispatch_client` (header-only C++ facade over `KUA_DispatchApi`) | Borrow the optional ABI-v1 Dispatch table and map `KUA_Status` to `queued`, `invalid_argument`, `unavailable`, `shutting_down`, `internal_error` or defensive `unexpected_status`; supports raw `KUA_GuiCallback` and stable-address `gui_callback_adapter`. Queue acceptance is not callback completion; the host does not own/copy callback `user_data`, queued work can be suppressed during shutdown, and there is no cancellation token | Implemented wrapper over Dispatch; this PR migrates the underlying host function to distinct results |
| `post_to_gui(callback, user_data)` | GUI-thread dispatch; returns `KUA_STATUS_OK` when queued, `INVALID_ARGUMENT` for NULL callbacks, `UNAVAILABLE` without `wxTheApp`, `SHUTTING_DOWN` after callback dispatch is disabled and `INTERNAL_ERROR` when event-loop queueing throws | Migrated to `KUA_Status` in this PR |
| `post_to_gui(callback, user_data)` | GUI-thread dispatch | Implemented |
| `kua::core_client` (header-only C++ facade over `KUA_CoreApi`) | Borrow the process-lifetime Core table; expose copied `editor_kind`, a non-owning `std::string_view` of the host build tag, and synchronous forwarding of the host diagnostic callback without exposing `user_data` or inventing severity values | Implemented and merged in [PR #462](https://github.com/Uhrendoktor/kicad-unstable-api/pull/462) as [`94a51f4`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/94a51f4060d0ff1bd8211aaf38a49344aa97a64a); the C++ Core client CTest, header/test compilation, Python documentation-contract test and 247-test Python suite passed in the Ubuntu/Windows/macOS + Sway PR matrix [#51975158461](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975158461). The restored generated-site workflow passed source validators, warnings-as-errors Doxygen and the Core header/page assertions on main in [#51976807519](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976807519), artifact [#17923675339](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976807519/artifacts/17923675339). This is an extension-side convenience facade only: no C ABI entry point/layout changed. |
| `kua::editor_document_client` (header-only C++ facade over `KUA_EditorApi`) | Borrow the host-owned optional Editor table using an `editor_frame_handle`; expose read-only active-document path and root UUID, modified-state as `std::optional<bool>`, active Eeschema sheet-instance path, plus `sheet_path_count()` / `sheet_path_at()` for the copied hierarchy snapshot. UTF-8 output buffers remain caller-owned; path indices are snapshot-local and do not navigate the active sheet. Host retains editor-context, stale-handle and GUI-thread validation. | Implemented and merged in [PR #476](https://github.com/Uhrendoktor/kicad-unstable-api/pull/476) as [`3d69d10`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/3d69d102ff9dde34c6fc60da1bc77e3d3c0fd438), then extended with the two typed sheet-path snapshot wrappers in [PR #481](https://github.com/Uhrendoktor/kicad-unstable-api/pull/481), merged as [`15df3df`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/15df3df33dba09bf2335772daa8d51b2802b568a). Final-head Native matrix [#51981349716](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981349716) passed Ubuntu, Windows, macOS and Sway; strict Doxygen generation passed in [#51981349674](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981349674). These extension-side wrappers add no C ABI member or native runtime operation and had no separate live-editor smoke. |
| `kua::window_client` (header-only C++ facade over `KUA_WindowsApi`) | Borrow the optional ABI-v1 Windows table and use typed `window_handle` values for native child creation/destruction, show/hide, generic text, enable/raise/focus, size/position setters, text-control set/get, checkbox set/get, and wxChoice append/clear/count/selection/text. The non-owning client preserves native 1/0/-1 status domains through `window_operation_result` for tri-state calls; strict 1/-1 mutators map only 1 to `applied`; checkbox reads preserve 1/0 as `std::optional<bool>` and map invalid/unexpected results to `std::nullopt`; choice count preserves zero versus unavailable, while selected-index reads retain the underlying `-1` ambiguity. Text/choice output uses caller-owned bounded UTF-8 buffers, NUL-terminates and may truncate; these methods have no length-query form. It owns no native window and queues no GUI work; editor-context, stale-handle, lifetime and GUI-thread validation remain in the host. | Core facade merged in [PR #483](https://github.com/Uhrendoktor/kicad-unstable-api/pull/483) as [`0a1fc51`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/0a1fc51b1896ef84ece015794c40f497880d9b7f); text-control/checkbox methods merged in [PR #486](https://github.com/Uhrendoktor/kicad-unstable-api/pull/486) as [`fc42807`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fc4280782c4d663e894e62db2a51d44645fada51); wxChoice methods merged in [PR #492](https://github.com/Uhrendoktor/kicad-unstable-api/pull/492) as [`05aded6`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/05aded6b9c9de526c1df6fb306579a0c729103e5). #486 Native [#51982955881](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982955881) and Doxygen [#51982955844](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982955844) passed; #492 Native [#51986987653](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986987653) and Doxygen [#51986987646](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986987646) passed. These are extension-side wrappers over existing host callbacks: no C ABI member or native host/runtime operation was added. |
| `kua::menu_client` (header-only C++ facade over `KUA_MenusApi`) | Borrow the optional ABI-v1 Menus table and use editor-scoped `menu_bar_handle`, `menu_handle` and `menu_binding_token` values. Menu-bar access now includes borrowed bar lookup, count and attached-menu lookup, title set/copy, and item deletion by command ID. Existing menu operations include detached-menu create/destroy, append, popup and command binding; item operations include count, item/separator insertion, separator append, enable/check mutation, enabled/checked queries, and item-label set/get. `menu_bar_menu_at()` returns a borrowed attached menu handle, not an owned detached menu. `delete_item()` uses strict 1/-1 status and preserves the existing token of a KUA-owned submenu that it detaches; an untracked native submenu is destroyed by the host. Menu and menu-bar handles remain host/editor scoped. Item-state queries preserve native 1/0 as `std::optional<bool>`; tri-state operations retain `applied`/`not_applied`/`error`, while strict 1/-1 mutators map only 1 to `applied`. Menu and menu-bar title output uses caller-owned bounded UTF-8 buffers, NUL-terminates and may truncate; no length-query form is provided. The client does not own the host table or dispatch GUI work; stale-handle, editor-context and GUI-thread checks remain in the host. | Initial facade implemented and merged in [PR #487](https://github.com/Uhrendoktor/kicad-unstable-api/pull/487) as [`bfcad49`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/bfcad4910596278132ef051b12aea0dc06b726f0). Final-head Native [#51985149862](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51985149862), strict Doxygen [#51985149907](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51985149907), post-merge Native [#51985505389](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51985505389) and Doxygen [#51985505357](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51985505357) passed. Menu-bar lookup/title and command-ID deletion wrappers merged in [PR #497](https://github.com/Uhrendoktor/kicad-unstable-api/pull/497) as [`302490c`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/302490c95646abdf0ee83f03b31d3dcf033e1ffb); post-merge Native [#51991337425](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51991337425), strict Doxygen [#51991337431](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51991337431), and follow-up Native [#51991702512](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51991702512) passed on main. These are header-only C++ wrappers over existing ABI-v1 callbacks: no C ABI member or native runtime operation was added. |
| `kua::aui_client` (header-only C++ facade over `KUA_DockingApi`) | Borrow the host-owned optional Docking table and resolve editor-scoped manager/pane handles. The typed surface includes pane count/window lookup; value-copy basic and extended pane snapshots (`pane_state()` / `pane_details()`); add/detach/insert/show; caption and best/minimum/maximum-size/floating-geometry/flag configuration; typed pane presets and dock location; maximize/restore; serialized manager-perspective and per-pane-info save/load; and bounded RGBA8 pane-icon set/clear. Snapshot output is copied to caller storage only on native success. Pane mutations retain 1/0/-1 as `applied` / `not_applied` / `error` where the ABI is tri-state; strict calls preserve their strict result domain. Caption/perspective/pane-info reads retain required-length and bounded UTF-8 copy behavior. Icon set validates dimensions from 1 through 256 and an exact `width * height * 4` byte count; the host copies the pixels synchronously and retains no pointer. Pane-info loading retains host validation, including the 16 KiB serialized-input bound. The client owns no manager, window or pane; editor-context, stale-handle, GUI-thread and explicit `update()` semantics remain host/native responsibilities. | Initial typed client merged in [PR #489](https://github.com/Uhrendoktor/kicad-unstable-api/pull/489) as [`ced4e24`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/ced4e241b5b2d98fa26edd8e569d637f15232399); value snapshots merged in [PR #494](https://github.com/Uhrendoktor/kicad-unstable-api/pull/494) as [`a7bf524`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/a7bf524bed919de5c47698e617c186f38b9791d8); placement/lifecycle wrappers merged in [PR #495](https://github.com/Uhrendoktor/kicad-unstable-api/pull/495) as [`47149dc`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/47149dcc50eeab99531217eb3aaac61e3b163506); serialized perspective/pane-info wrappers merged in [PR #496](https://github.com/Uhrendoktor/kicad-unstable-api/pull/496) as [`ea4e450`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/ea4e450cc48b17ee703b0051dab62d31fe36cf58); icon set/clear wrappers merged in [PR #499](https://github.com/Uhrendoktor/kicad-unstable-api/pull/499) as [`27f62dd`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/27f62ddaef0bacac7e3f24a14fc1ccb6077b6204). Exact PR-head Native and strict Doxygen passed for #489 ([#51986221859](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986221859), [#51986221844](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986221844)), #494 ([#51987174613](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51987174613), [#51987174607](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51987174607)), #495 ([#51987931188](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51987931188), [#51987931211](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51987931211)) and #496 ([#51989376935](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51989376935), [#51989376939](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51989376939)). PR #499 final-head Native [#51990616407](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51990616407) and strict Doxygen passed. These are typed C++ wrappers over existing ABI-v1 behavior, not new host services or C ABI operations; exact-source live-editor checks were skipped by design for these facade-only changes. |
| `overlay_create/destroy/clear` | GAL overlay lifetime | Implemented |
| `overlay_set_style` | Overlay style | Implemented; RGBA and width arguments must be finite. NaN and ±infinity are rejected with `-1` before overlay resolution/mutation, without changing overlay style. Exact-source Eeschema/PCB smoke, diagnostics and graceful shutdown passed on [PR #336](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336), run [#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087). |
| `overlay_line/circle/rectangle` | Initial GAL primitives | Implemented; all coordinate and radius inputs must be finite. NaN and ±infinity return `-1` before overlay lookup or native mutation; existing radius/range validation remains. The exact-source live smoke exercises all three non-finite classes for each affected argument in both Eeschema and PCB Editor with cleanup, diagnostics and graceful shutdown; [PR #336](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336), run [#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087). |
| `ui_view_to_world/ui_view_to_screen` | Convert between GAL screen-space pixels and KiCad world coordinates using an editor-frame handle; supports point and vector transforms | Implemented; exact-source live smoke covers inverse round-trips and invalid inputs in Eeschema and PCB Editor (run 48098279259) |
| `ui_view_get_scale/get_center/get_screen_pixel_size/get_viewport/refresh` | Read native VIEW scale, world center, screen pixel size and world viewport bounds; refresh the owning GAL canvas | Implemented; exact-source live smoke covers all getters, refresh and invalid arguments in Eeschema and PCB Editor |
| `ui_view_set_scale/set_center` | Set native GAL VIEW scale and world-space center; retain KiCad's native scale/boundary clamping and refresh the owning canvas | Implemented and validated in [PR #29](https://github.com/Uhrendoktor/kicad-unstable-api/pull/29); Ubuntu/Windows/macOS matrix [48421804176](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48421804176) and exact-source Eeschema/PCB smoke [48421739883](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48421739883) passed. |
| `ui_view_fit_bounds` | Fit a non-degenerate world-space IU rectangle into the canvas with a per-side margin; apply the native GAL scale/center setters and refresh while retaining KiCad's normal zoom/boundary clamps | Implemented in this slice; exact-source Eeschema/PCB smoke validates viewport containment, invalid bounds/margins and restoration of the original scale/center. |
| `overlay_segment/arc/polygon/polyline/bitmap_text` | Expose native GAL segment, arc, polygon and bitmap text primitives; polyline is an equivalent sequence of native line calls to retain double-IU precision | Implemented; exact-source smoke checks every primitive and invalid inputs in both editors |
| `ui_view_set_layer_visible/set_layer_display_only` | Call native VIEW layer visibility/display-only setters for a native GAL layer ID passed unchanged to `KIGFX::VIEW` (not an AUI docking-layer index); only `0`/`1` flags are valid and unknown IDs are ignored by KiCad | Implemented; exact-source smoke covers both setters and invalid handles/flags in both editors |
| `KUA_EditorContext.editor_kind/editor_window` | Editor identity and borrowed KUA root-window handle; C++ can obtain a borrowed wxWindow through `ui_window_get_native_window` | Implemented in capability ABI v1 |
| extension lifecycle callbacks | Initialize, editor-created, reset and shutdown | Implemented |
| `ui_window_get_top_level_windows` | Enumerate top-level windows owned by an editor frame | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| `ui_window_observe/unobserve` | Observe native window show/hide/destroy events without consuming KiCad events | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| native window destroy tracking | Invalidate window and owned sizer/property handles when the wxWindow is destroyed | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| precise menu callback unbind | Remove only KUA's own `wxEVT_MENU` handler for its ID | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| wxMenu submenu composition | Append/insert KUA-owned detached submenus, transfer ownership to the parent, return ownership on Delete, and revoke descendant handles on parent/owner destruction or KIFACE shutdown (maximum nesting depth 64) | Implemented; exact-source live smoke covers append/insert/detach, cycle rejection, nested-parent destruction and owner teardown in both editors |
| `ui_document_get_path/get_identity/is_modified` | Read the active document path, stable root schematic/board UUID (independent of selection), and `BASE_SCREEN` modified flag; string outputs support length queries and bounded NUL-terminated copies | Implemented; exact-source Eeschema/PCB smoke passed with `document_identity=1`, empty-selection identity, bounded copies, invalid-input rejection and graceful KIFACE shutdown in [run 49146550230](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49146550230); Ubuntu/Windows/macOS ABI matrix [run 49146559147](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49146559147) passed |
| `ui_schematic_get_current_sheet_path` | Read the active hierarchical `SCH_SHEET_PATH::PathRef().AsString()` in Eeschema; same length-query and bounded UTF-8 copy semantics as document paths | Implemented; exact-source smoke checks the active Eeschema sheet path and rejects PCB Editor use |
| `ui_schematic_get_sheet_path_count/ui_schematic_get_sheet_path_at` | Reconstruct the active root schematic's full sheet-instance path snapshot from native `SCH_SCREEN`/`SCH_SHEET` records, following `GetSheets()` X/Y/UUID traversal and native page-number ordering; preserve repeated paths that share one screen | Implemented. The live `sheet-path-control` smoke calls both functions and verifies a successful count plus seven unique paths in native order (one root, two shared-child and four nested paths). Exact-source run [#51767922684](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684) on KiCad source `984d9ebb915cfca766b15527c391174a8afaab23` / wxWidgets 3.4.0 passed paired Eeschema/PCB smoke, native diagnostics and graceful KIFACE shutdown, as well as the Ubuntu/Windows/macOS adapter/ABI/installer matrix and Sway integration. This supersedes the earlier [#51705562395](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51705562395) run, which failed later in AUI after the sheet-path control passed. Explicit sheet navigation remains unimplemented. Merged [PR #338](https://github.com/Uhrendoktor/kicad-unstable-api/pull/338) re-audited KiCad master `f1071ac` to `b720909` (12 commits / 49 paths); none of those paths touches Eeschema navigation, KIAPI/KIFACE/KIWAY dispatch or TOOL_MANAGER navigation. Native `FocusOnItems` still requires at least one valid item on the requested sheet path and then zoom-fits its bounds; it is not a path-only command for an empty sheet. A KiCad-owned, frame-scoped GUI-thread bridge remains required. |
| `ui_project_get_net_class_count/name/properties` | Read-only project net-class snapshot resolved through the editor frame's owning KIWAY: the default class is index zero; named classes follow native lexical map order; nine explicit PCB routing dimensions are copied as raw IU values into `KUA_NetClassProperties`; `-1` means a dimension is not explicitly set. Names use required-length/bounded-copy UTF-8 semantics; out-of-range and invalid operations preserve caller outputs. It does not expose a `NETCLASS*`, net-to-class assignments, pattern/composite matching, inherited/effective values or setters. | Implemented and merged in [PR #201](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) as [`3453d68`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/3453d6878d64481520a47c810c8f42e8dea6e94e). Exact-head Native [#51986056370](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986056370) and strict Doxygen [#51986056283](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986056283) passed. The pinned exact-source job built both production proxies, ran real Eeschema and PCB Editor, and reported `project_netclasses=1` plus `document_modified=0` in both editors. It verified `Default` and `KUA_Test`, all nine IU fields, the unset `KUA_Test` microvia-drill sentinel `-1`, name/index/length/truncation behavior, invalid inputs, no-write error/out-of-range behavior and unchanged modified state, followed by diagnostics and graceful shutdown. Artifact [#17927143995](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51986056370/artifacts/17927143995). |
| `ui_board_get_item_counts` | Read native PCB `BOARD` collection sizes for footprints, tracks/vias, drawings and zones into distinct 64-bit outputs | Implemented; exact-source smoke checks PCB Editor output writes and rejects Eeschema/wrong handles |
| `ui_selection_get_count/get_item_identity/get_item_bounds/set_item_selected/clear` | Copy selection snapshots and bounding boxes, or set/clear native selection by document-scoped UUID without returning KiCad pointers | Implemented and merged in [PR #78](https://github.com/Uhrendoktor/kicad-unstable-api/pull/78) as [`5093175`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/5093175c59b585c88e7f323d700ad540f217d92d). The current-main push workflow [49188911859](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49188911859) passed. The smoke covers document/sheet scoping, idempotent select, unselect, re-add, clear, selected-flag and identity read-back, invalid handle/document/sheet rejection and unchanged document-modified state. Empty PCB boards accept the root BOARD UUID when no child item exists. Mutation updates native selection-group membership, selected flags and GAL highlight visibility; it does not dispatch internal TOOL_MANAGER item-selection/clear events, alter group-editing/reference state or hide the PCB local ratsnest. |
| `ui_document_focus_item/ui_document_focus_items` | Resolve one item UUID or aggregate 1–256 item UUIDs in the active document and sheet, then fit the native bounds (or union) into the GAL viewport without changing selection or document-modified state | Single-item focus is implemented in [PR #99](https://github.com/Uhrendoktor/kicad-unstable-api/pull/99); multi-item focus is implemented in [PR #101](https://github.com/Uhrendoktor/kicad-unstable-api/pull/101) as [`86f9b2e`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/86f9b2e59c375e8e5dcda9783497b8e44e57d490). Exact-source Eeschema/PCB smoke passed in [run 49387293126](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49387293126): union containment, duplicate handling, mixed-valid/missing atomicity, invalid document/sheet/UUID/count/margin rejection, selection preservation, camera restoration, unchanged document-modified state and graceful KIFACE shutdown. Ubuntu/Windows/macOS adapter/ABI checks and headless Sway integration passed in that PR run; post-merge main validation passed in [run 49388773585](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49388773585). Explicit sheet switching remains open: [source audit and KiCad-owned bridge proposal](native-integration-boundaries.md#native-eeschema-sheet-navigation-and-active-path-switching) documents the full native navigation sequence and the Eeschema module boundary. The UUID array is consumed synchronously on the owning editor GUI thread; the host retains no input string or native item pointer. Cross-probe/highlight remains tracked separately. |
| `ui_document_get_item_class/ui_document_get_item_bounds` | Resolve one item UUID by root document UUID and an explicit full Eeschema sheet-instance path (including non-displayed sheets and multiple paths sharing one screen), then copy class or native world-space IU bounds without switching sheets or changing selection/view/document state; PCB requires an empty sheet path | Implemented and exact-source validated in [PR #143](https://github.com/Uhrendoktor/kicad-unstable-api/pull/143), merged as [`6df0faf`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/6df0fafdfd9b199b79a00ce5ad900227b13c97b0). Exact wxWidgets 3.4 paired-editor run [#51767922684](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684) passed: the seven-path fixture resolved the same symbol UUID through two distinct nested shared-screen paths (including a non-displayed path) with matching class/native bounds, and verified not-found, invalid-path and read-only state preservation. Diagnostics and graceful KIFACE shutdown passed in Eeschema and PCB Editor. |
| `ui_document_get_builtin_field_value` | Read Reference, Value, Datasheet, Description and schematic-symbol Footprint stored text for a placed `SCH_SYMBOL` or PCB `FOOTPRINT`, using the active root document identity and exact current active Eeschema sheet path (PCB requires empty path); distinguishes absent fields/items from empty stored values with `field_found`; returns raw UTF-8 only, never resolves instance/variant substitutions or mutates editor state | Implemented and merged in [PR #138](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) as [`b64eebd`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/b64eebd8a597aa5644ccace273f345265fb352cf). Final-head Native Loader validation, including exact-source Eeschema/PCB parity, passed in [run #52043931309](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/52043931309); the mixed Python runtime [#52043931331](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/52043931331) and developer documentation [#52043931341](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/52043931341) passed. The five KUA field-kind values are stable and deliberately distinct from KiCad `FIELD_T` ordinals. PCB footprint library IDs are separate metadata, not a PCB_FIELD; Footprint kind is therefore absent for PCB items. |
| `ui_canvas_query_unique_item_candidate` | Query a GAL world-space point through `VIEW::Query()` and native `EDA_ITEM::HitTest()`, deduplicating candidates across layers and copying identity/bounds only for a unique match | The KUA-side candidate query is partial. It reports no match as `0`, one geometry candidate as `1`, and ambiguous overlaps as `2` with a count; errors return `-1` without writes. The isolated live smoke was moved after all existing document, selection, menu, modal and canvas-input tests; in exact-source run [49427579417](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49427579417), both Eeschema and PCB Editor reported `native-ui-ready` with `canvas_item_candidate=1`, and graceful KIFACE shutdown passed. It returns no native pointers; the copied UUID/class/document/sheet/layer/bounds are a moment-in-time snapshot, not a persistent item handle, so re-query before acting after pointer movement or document/view changes. The production proxy classifies model `VIEW_ITEM`s using the public schematic/board-kind flags before a static `EDA_ITEM` downcast, avoiding hidden KiCad RTTI imports. This is not authoritative visible/topmost picking: public `VIEW::Query()` does not expose per-item `HIDDEN` state, and same-layer R-tree order is not guaranteed to match draw priority. A KiCad-owned view helper is still required before the API can promise visible topmost-item picking or drive reliable hover overlays. The header-only C++ `kua::canvas_client` facade now wraps this operation only: it uses the typed `editor_frame_handle`, maps the native -1/0/1/2 result domain to `canvas_candidate_result`, and forwards caller-owned outputs without changing the C ABI. Fake-table tests cover availability, argument forwarding, output mapping and untouched sentinel buffers for no-match/ambiguous/error paths. Merged in [PR #442](https://github.com/Uhrendoktor/kicad-unstable-api/pull/442) as [`eaf0b4e`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/eaf0b4e7d375c3c65a2c47cffa9114ab6608baed); portable Ubuntu/Windows/macOS + Sway and Doxygen passed, and exact-source run [#51964141126](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964141126) passed production proxies, wxWidgets 3.4 link/import checks, paired Eeschema/PCB smoke (`canvas_item_candidate=1` in both), diagnostics, graceful shutdown, symbolication and artifact [17920205362](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964141126/artifacts/17920205362). This adds a narrow typed C++ facade only; it does not change the remaining authoritative visible/topmost hit-test dependency. |
| `kua::graphics_client` (header-only C++ facade over `KUA_GraphicsApi`) | Borrow the optional ABI-v1 Graphics table and use editor-scoped `overlay_handle` values for overlay create/destroy/clear, RGBA stroke/fill style, line/circle/rectangle/segment/arc/polygon/polyline/bitmap text, point transforms, copied view scale/center/screen-size/viewport, refresh, set/fit view and native GAL layer visibility/display-only controls. It validates finite colors/coordinates, non-negative dimensions, bounded point counts and UTF-8 bitmap text; results are typed `graphics_operation_result` or optional copied values. `polyline()` persistently sets stroke=true and fill=false; call `set_style()` after it when subsequent geometry needs another style. It adds no selection, tool dispatch, preview context or authoritative topmost/pixel-visible picking, and does not change the C ABI or native ownership model. | Implemented and merged in [PR #445](https://github.com/Uhrendoktor/kicad-unstable-api/pull/445) as [`d8ed76d`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/d8ed76df749d79a56a23d2bd600b14ce4eb81098). Final-head Native [#51983119956](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51983119956) passed Ubuntu, Windows, macOS and Sway; strict Doxygen [#51983119945](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51983119945) passed and asserts the header, class and source-authored `kua_graphics_client` pages. Exact-source live-editor and changed C/C++ formatting jobs were skipped for this C++ facade-only PR; this is extension-side wrapper validation, not new host/runtime capability evidence. |
| `ui_selection_observe/unobserve` | Subscribe to coalesced frame-scoped selection-snapshot changes; a GUI-thread wxTimer samples selected item UUID/pointer identities and the native primary (last-added) item every 100 ms; callbacks receive the current selection count and cannot mutate or consume editor input; close requests revoke observers before document teardown | Implemented and validated in [PR #66](https://github.com/Uhrendoktor/kicad-unstable-api/pull/66); exact-source Eeschema/PCB smoke, graceful close/KIFACE cleanup and Ubuntu/Windows/macOS adapter/ABI checks passed in [run 49108105507](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/49108105507). Changes within the sampling interval may coalesce, and a change reverted before the next sample is not reported; this is a snapshot observer, not per-message TOOL_MANAGER event categories. |
| menu-bar insert/list/label | Query and insert top-level menus and read/change their titles | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| menu-bar replace | Replace a top-level menu, return the displaced detached menu as a KUA-owned handle, transfer the incoming menu to wxMenuBar ownership, and apply the requested title | Implemented and validated in [PR #37](https://github.com/Uhrendoktor/kicad-unstable-api/pull/37); Ubuntu/Windows/macOS matrix [48436581584](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48436581584) and exact-source Eeschema/PCB ownership-transfer smoke [48436458013](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/48436458013) passed. Both editors verified displaced-menu ownership, invalid-input rejection and graceful KIFACE shutdown. |
| menu item insert/separator/state/label | Insert normal/check/radio items, separators, enable/check them and read/write labels | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| KUA menu ownership/disposal | Explicitly destroy detached KUA menus; reject attached/borrowed handles; reclaim detached menus when their editor-owned window is destroyed and defer attached menus to wxMenuBar ownership | Implemented; exact-head live-editor smoke passed with `menu_owner_destroy=1` and `menu_lifetime=1` in both editors (run 45491972521). Process-level `KIFACE_PROXY::OnKifaceEnd` cleanup is implemented but not directly smoke-tested because the harness terminates KiCad with SIGTERM. |
| `ui_text_ctrl_*` | Read/write native `wxTextCtrl` values | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| `ui_check_box_*` | Read/write native `wxCheckBox` state | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| `KUA_UI_WINDOW_LIST_CTRL` / `ui_list_ctrl_*` | Create report-mode native `wxListCtrl` tables; append columns, insert rows at `0..item_count`, copy/set cell text, query row counts, select/deselect rows, delete one/all rows | Candidate implementation in [PR #551](https://github.com/Uhrendoktor/kicad-unstable-api/pull/551); not yet accepted. Exact-head Eeschema/PCB live validation is required before this catalogue row can be marked implemented. |
| `ui_choice_*` | Append/clear items, count, select and read selected text | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| `ui_window_enable/raise/set_focus` | Direct native window enable, raise and focus calls | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| `ui_window_set/get_size/position` | Read/write native window geometry | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| AUI manager owner tracking | Invalidate manager handles with `wxAuiManager::GetManagedWindow()` | Implemented; live-editor smoke passed in both Eeschema and PCB Editor (run 45478187892). |
| AUI pane state/insert/visibility/perspective | Return stable pane-state snapshots, insert/reposition via wxAuiManager::InsertPane, show/hide, save/load native perspectives and per-pane SavePaneInfo/LoadPaneInfo | Implemented; exact-source smoke checks per-pane serialization round-trip and invalid-input handling in both editors |
| AUI pane configuration | Read caption, best/min/max size, floating position/size and extended wxAuiPaneInfo flags; set caption, sizes, floating geometry, button/gripper/dock flags and an existing pane's dock direction/layer/row/position without exposing mutable native references | Implemented; exact-source live-editor smoke covers round-trips, redocking, restoration and invalid inputs in both editors |
| AUI pane advanced controls | Apply native Default/Toolbar/Center presets and set/clear an RGBA8 icon copied into wxBitmapBundle; pane details snapshots preserve the original struct-size prefix; reuse the manager-native maximize/restore API | Implemented and validated for the current KiCad source `984d9ebb915cfca766b15527c391174a8afaab23` / wxWidgets 3.4.0 package. Exact-source Eeschema + PCB Editor smoke [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed on merged [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149), along with both production proxy builds, wx3.2 import rejection, native diagnostics and graceful KIFACE shutdown; post-merge push run [#51764840764](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764840764) also passed. Both editors reported `default=1`, `advanced=1`, DEFAULT flags `toolbar=0, caption=1, border=1, close=1`, and preserved center geometry `direction=4, layer=0, row=0, position=1` after manager Update. PR #163's fluent-setter experiment was closed without merge because it uses the same wx 3.4 validity gate. PR [#172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172) added the explicit post-Update geometry-equality regression assertion and merged as [`26d0880`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/26d08809a18660bc3dbb50b50322d9ee6822ad83). Its final rebased-head exact-source run [#51768647880](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51768647880) passed the assertion in both Eeschema and PCB Editor: CENTER-before `0,0,1,0,4,0,0,1`, DEFAULT-after manager Update `0,1,1,1,4,0,0,1`, with all center coordinates unchanged. The merge added only `tests/native/real_smoke_aui.cpp`; no duplicate implementation was introduced. Windows/macOS full production-proxy build/load validation remains a separate outstanding gate. See the [dated validation record](native-validation-history.md) for diagnostic output and remaining platform boundaries. |
| Notebook page lifecycle | Retrieve page handles, query selection, update labels, remove pages without destroying them and explicitly delete pages | Implemented; exact-head Eeschema/PCB Editor smoke passed with `notebook_ops=1` in both editors (run 45484673610). |



### Runnable C11 examples

The repository includes standalone C11 extension examples built by the Ubuntu,
Windows and macOS fast matrix. These samples demonstrate existing API usage;
they do not imply that adjacent unimplemented capabilities are available.

| Example | Demonstrated API path | Explicit non-goals |
|---|---|---|
| [selection-identity-inspector](../examples/c/selection-identity-inspector/selection_identity_inspector.c) | Coalesced selection snapshots; copied item UUID/class, root document UUID, active sheet-instance path and selected-item bounds | Not a stream of every TOOL_MANAGER selection message; no whole-document enumeration, selection mutation, sheet switching or native action dispatch |
| [canvas-candidate-inspector](../examples/c/canvas-candidate-inspector/canvas_candidate_inspector.c) | Native canvas pointer-move subscription followed by unique geometric-candidate query | Not authoritative pixel-visible/topmost picking; does not consume input, change selection or dispatch native tools |
| [selection-framing](../examples/c/selection-framing/selection_framing.c) | Native menu callback reads selected-item identity and calls `ui_document_focus_items` for 1–256 items in one document/sheet | Changes only the active view; no selection/document mutation, sheet switching or independent preview context |

The selection-framing sample verifies selection identity/count after the focus
operation. Its API contract promises no document-modified or undo-state change;
the sample is a usage demonstration and is not a substitute for exact-source
live-editor smoke of the underlying API.

## Historical validation evidence

Detailed PR-by-PR evidence for the initial menu, notebook, AUI and menu-ownership slices is preserved in [`native-validation-history.md`](native-validation-history.md). The capability table above remains the concise current-status reference; this history file records the original implementation and validation runs.

## 3. Native windows and controls

Expose wxWidgets windows and controls so plugins can create native subwindows inside KiCad and
parent them to the invoking editor.

### Window APIs

- `UI.Window.Create(kind, parent, id, title, position, size, style)`
- `UI.Window.Destroy(handle)`, `UI.Window.Close(handle, force)`
- `UI.Window.Show(handle, visible)`, `UI.Window.Raise(handle)`, `UI.Window.SetFocus(handle)`
- `UI.Window.Enable(handle, enabled)`, `UI.Window.SetTitle(handle, title)`
- `UI.Window.SetSize(handle, rect)`, `UI.Window.SetPosition(handle, point)`
- `UI.Window.GetTopLevelWindows()` / `UI.Window.GetTopLevelWindows(editor)`
- `UI.Window.GetParent/GetChildren/GetTopLevelParent(handle)`
- `UI.Window.FindTopLevelByClass(wx_class_name)`
- `UI.Window.GetName/GetId/GetClassName(handle)`
- `UI.Window.FindChildByName(parent, name, recursive)`
- `UI.Window.FindChildrenByClass(parent, wx_class_name, recursive)`
- `UI.Window.GetState(handle)` (shown, enabled, focused, iconized, geometry)
- `UI.Window.BindEvent/UnbindEvent(handle, event_type, callback_id)`

The current native binding slice adds `ui_window_get_top_level_windows(editor_frame, handles,
capacity)`, which lists top-level wxWindows whose parent chain leads to the given editor. This
includes native modal Properties dialogs parented to that editor. It also adds
`ui_window_observe(editor_frame, callback, user_data)` / `ui_window_unobserve(observer)`. Observers
receive opaque handles and one of `KUA_UI_WINDOW_SHOWN`, `KUA_UI_WINDOW_HIDDEN` or
`KUA_UI_WINDOW_DESTROYING`. The observer is a thin `wxEventFilter` over existing wxWidgets events;
it always returns `Event_Skip` so KiCad continues processing them normally. Notifications run on the
GUI thread. A handle received for `DESTROYING` is valid only during that callback.

Every registered native window has a `wxEVT_DESTROY` cleanup hook. Destroying a window invalidates
its window handle and handles for resources owned by that window, including an attached sizer or
property grid. Owner-bound native handles are revoked before `DESTROYING` observers run: wxWidgets
emits `wxEVT_DESTROY` from the base window destructor, after derived members such as a member-owned
`wxAuiManager` have already been destroyed. The temporary window handle remains valid only for the
callback; owned manager/sizer/menu handles do not. Destroying the editor invalidates all remaining
handles and removes its observers. These lifetime rules apply to native windows destroyed by KiCad
as well as windows explicitly destroyed through KUA. `ui_window_get_handle()` can wrap a borrowed
native window only when its parent chain belongs to a registered KiCad editor frame.

The initial control operations are direct wxWidgets calls: `ui_text_ctrl_set/get_value`,
`ui_check_box_set/get_value`, and
`ui_choice_append/clear/get_count/set/get_selection/get_string_selection`. Common window operations
expose enable, raise, focus, and size/position get/set. Wrong control classes and stale handles are
rejected; these calls do not create KUA-owned widgets. The pinned live smoke round-trips text,
checkbox and choice state, then reads back a requested window position and size.

AUI manager handles are associated with `wxAuiManager::GetManagedWindow()`, not merely the editor
frame passed by the caller, so destroying a child managed window invalidates the manager handle.

Supported control kinds should include wxDialog, wxFrame, wxPanel, wxNotebook, wxButton, wxTextCtrl,
wxChoice, wxCheckBox, wxStaticText, wxListCtrl, wxTreeCtrl, wxGrid and wxPropertyGrid. Add native
wxWidgets control types as required; do not create feature-specific KUA widgets.

A plugin-owned dialog should use the invoking KiCad editor frame as its wxWidgets parent/owner.
wxWidgets supplies native platform ownership/transient behavior and window grouping. The plugin owns
content, layout, controls, state and close behavior.

### Layout/sizers

- `UI.Sizer.Create(kind, parameters)` (wxBoxSizer, wxFlexGridSizer, wxGridSizer, wxStaticBoxSizer)
- `UI.Sizer.Add/Insert(sizer, window_or_sizer, proportion, flags, border)`
- `UI.Sizer.Detach(sizer, window_or_sizer)`
- `UI.Window.SetSizer(window, sizer)`, `UI.Window.Layout(window)`, `UI.Window.Fit(window)`

KUA tracks ownership recursively through nested sizers. Replacing a window's root sizer invalidates
all registered handles in the old tree before wxWidgets deletes it; destroying the owning window
invalidates the root and nested sizer handles. A registered sizer cannot be attached to more than
one owner.

Expose common native control methods such as text get/set, button label/enabled, choice
items/selection, checkbox value, list/tree items, grid cells and event binding as thin wrappers
around wxWidgets.

## 4. Notebook/page operations

Expose wxNotebook directly:

- `UI.Notebook.GetPageCount/GetPage/GetSelection(notebook, ...)`
- `UI.Notebook.SetSelection/ChangeSelection(notebook, index)`
- `UI.Notebook.AddPage(notebook, page_window, label, select, image_id)`
- `UI.Notebook.InsertPage(notebook, index, page_window, label, select, image_id)`
- `UI.Notebook.RemovePage/DeletePage(notebook, index)`
- `UI.Notebook.SetPageText/GetPageText(notebook, index, label)`
- `UI.Notebook.SetPageImage(notebook, index, image_id)`
- `UI.Notebook.BindEvent(notebook, event_type, callback_id)`

### Verified notebook containers in KiCad

In pinned KiCad source `b7066f886375b186ca8fa469de3a6382f6bba400`:

- Eeschema `DIALOG_SYMBOL_PROPERTIES_BASE` contains protected `wxNotebook* m_notebook1`. Existing
  pages include General, Pin Functions and Pin Map; the derived dialog may add Embedded Files.
- PCB Editor `DIALOG_FOOTPRINT_PROPERTIES_BASE` contains protected `wxNotebook* m_NoteBook`. Existing
  pages include General and Clearance Overrides & Pad Connections; the derived dialog adds 3D Models
  and Embedded Files.

The notebook fields are protected, but each notebook is an ordinary child in the dialog's wxWindow
tree. A plugin can enumerate descendants, inspect runtime class/page labels, create a wxPanel
parented to the matching notebook, and call AddPage/InsertPage. This is direct wxWindow/wxNotebook
behavior, not a KUA page registry or a new KiCad feature.

The native page-changing handlers commit pending built-in grid edits. Plugin controls are not
automatically persisted by KiCad's TransferDataFromWindow; the plugin must own its page validation
and write its values through the relevant object/commit calls. Select the correct notebook by dialog
type and page labels, never by blindly choosing the first notebook in an arbitrary window.

## 5. Menu and toolbar operations

Expose wxMenuBar/wxMenu methods and events so plugins can insert their own menu entries:

- `UI.MenuBar.Get(frame)`
- `UI.MenuBar.GetMenuCount/GetMenu(menu_bar, index)`
- `UI.MenuBar.Append/Insert(menu_bar, menu, title)`
- `UI.MenuBar.Remove/Replace(menu_bar, index, menu, title)`
- `UI.MenuBar.SetMenuLabel/GetMenuLabel(menu_bar, index, title)`
- `UI.Menu.Create()`
- `UI.Menu.Append(menu, id, label, help, kind)`
- `UI.Menu.AppendSeparator(menu)`, `UI.Menu.AppendSubMenu(menu, submenu, label, help)`
- `UI.Menu.Insert(menu, index, id, label, help, kind)`
- `UI.Menu.Remove/Delete(menu, id)`, `UI.Menu.Enable/Check(menu, id, state)`
- `UI.Menu.SetLabel(menu, id, label)`
- `UI.Menu.GetItemDetails(menu, index)` — copy the command ID, item kind, enabled/checked state, submenu presence, label and help text for an existing item without exposing native pointers.
- `UI.Menu.Popup(window, menu, x, y)` — show a KUA-owned detached menu at a native window's client-coordinate position; menu command events use the existing frame bindings.
- `UI.Menu.BindEvent/UnbindEvent(frame, menu_id, callback_id)`

Menu-bar bindings expose count/index lookup, insertion, replacement, title get/set, append and
removal. `ui_menu_bar_replace` transfers the incoming detached KUA-owned menu to wxMenuBar ownership
and returns the displaced detached menu under a KUA-owned handle; callers can continue editing or
explicitly destroy the returned menu. The replacement title is applied explicitly because
wxMenuBarBase::Replace does not consume its title parameter. Menu bindings expose item count,
insertion of normal/check/radio items, separator append/insert, enable/check state get/set, and
label get/set. Per-index snapshots copy the item ID, kind, label/help, enabled/checked state and submenu-presence flag into caller buffers without exposing wxMenuItem pointers. Output storage must be distinct and string capacities are checked before any field is written. Item operations validate IDs and checkability; menu-bar append/insert reject menus
created for another editor or menus already attached to a menu bar. All calls execute on the editor
GUI thread.

Menu lifetime is explicit: `ui_menu_create` returns a KUA-owned detached menu. Append/Insert
transfer it to wxMenuBar ownership. Remove detaches it and transfers ownership back to the KUA
handle; extensions should retain the handle returned by Create or obtain it through GetMenu before
removal. `ui_menu_destroy` accepts only detached owned menus and rejects attached/borrowed handles.
Detached owned menus are reclaimed on editor destruction; KIFACE shutdown removes and destroys
KUA-owned menus still attached to a live editor bar. Native KiCad menus returned by GetMenu are
borrowed until Remove transfers ownership. `ui_menu_popup` accepts only a detached KUA-owned
root menu and a window from the same editor frame. It keeps the menu alive through the native
nested popup loop, including owner-destruction cleanup, and returns it to detached KUA ownership
when the call completes. The popup position is relative to the supplied window's client area;
(-1,-1) requests wxWidgets' default placement.

Use unique IDs. Menu callbacks use a per-binding wxEvtHandler object attached to the target frame;
dispatch is independent of wxCommandEvent::GetEventObject(), which wxWidgets sets to the source
wxMenu. Unbinding removes only the matching handler object and ID, leaving unrelated KiCad or plugin
handlers intact. Editor close and extension shutdown disconnect outstanding KUA menu handlers before
their callback state is released.

### Read-only native action descriptors

Implemented on the in-process host ABI through the existing virtual `KIFACE::GetActions()` forwarding
hook and inline `TOOL_ACTION` getters. Plugins can enumerate a copied action list and read each action's
name, optional group, scope, registered/UI IDs, activation/notification flags, toolbar-state flags,
build-specific bitmap enum ID and default/current primary/alternate hotkeys. The list is queried from
the KIFACE associated with the validated primary editor frame. Null entries are skipped and duplicate
pointers are emitted only once, preserving first-occurrence order; indexes address this filtered snapshot
and remain transient enumeration positions, not persistent identifiers.

This surface deliberately does not call `ACTION_MANAGER` registry methods or non-inline
`TOOL_ACTION` label/tooltip/description getters. Native pointers, `ki::any` parameters, action
dispatch and toolbar mutation remain unavailable until KiCad supplies a suitable extension dispatch
bridge. The read-only snapshot does not constitute a plugin-owned action framework.

Typed action execution, toolbar discovery/mutation and native command
handoff remain deferred until a KiCad-owned dispatch bridge is available. Do not call hidden
ACTION_MANAGER methods or implement a competing KUA action/hotkey framework.

A buildable C11 example is available at [action-inventory](../examples/c/action-inventory/action_inventory.c).
It logs a bounded sample of copied descriptors in each primary editor and deliberately does not
execute actions, mutate toolbars or retain native action pointers.

## 6. AUI docking

Expose wxAuiManager and wxAuiPaneInfo directly:

- `UI.Aui.GetManager(window)`, `UI.Aui.GetManagedWindow(manager)`
- `UI.Aui.GetPane/GetAllPanes(manager, window_or_name)`
- `UI.Aui.AddPane(manager, window, pane_info)`
- `UI.Aui.InsertPane(manager, window, pane_info, insert_level)`
- `UI.Aui.DetachPane(manager, window)`, `UI.Aui.Update(manager)`
- `UI.Aui.SavePerspective/LoadPerspective(manager, perspective, update)`
- `UI.Aui.SavePaneInfo/LoadPaneInfo(manager, pane, serialized_info)` with copied UTF-8 state and
  preservation of the live pane window pointer.
- `UI.Aui.MaximizePane/RestorePane/RestoreMaximizedPane(manager, pane)` with native pane-state
  snapshots and explicit manager updates.
- `UI.AuiPaneInfo.Get/Set(pane, property, value)`

The append-only C ABI exposes safe pane enumeration as `ui_aui_get_pane_count(manager)` plus
`ui_aui_get_pane_window(manager, index)`. The second call returns a borrowed KUA window handle
that can be passed to the existing `ui_aui_get_pane_state` API; it never exposes a pointer into
wxAuiManager's mutable pane array. Indices reflect current array order and must not be retained
across docking mutations. Out-of-range indices return zero, while an invalid manager returns
-1 from the count operation and zero from window lookup. Floating panes are enumerated by manager
membership, not by their current parent chain, because wxAuiManager reparents them into native
floating frames. The live smoke checks enumeration, state lookup, detach, destruction and stale
handle invalidation for an actual floating pane in both editors.

Expose native pane properties: name, caption, left/right/top/bottom, center, floating position/size,
best/min/max size, layer, row, position, show/hide, close/pin buttons, movable, resizable, dockable,
toolbar and border flags.

wxWidgets `wxAuiManager::GetManager(wxWindow*)` accepts the managed frame or any child/grandchild.
The pinned KiCad source calls it from a child pane. This avoids an Eeschema-only AUI accessor. A
manager handle is borrowed and tied to `GetManagedWindow()`: it is invalidated before `DESTROYING`
callbacks for that window, because a member-owned manager may already have been destructed before
`wxEVT_DESTROY` is emitted. Plugins create their own wxPanel/window, add it to the existing manager
and choose pane settings. Never call UnInit on KiCad's manager.

The buildable [C11 AUI pane profile example](../examples/c/aui-pane-profile/aui_pane_profile.c) exercises these operations using opaque KUA handles and copied pane values. Its perspective round-trip saves and reloads state immediately on the same manager; it is not a persisted workspace format. The sample owns its child panels but borrows the frame's manager and never calls `UnInit`. On normal editor reset it detaches and destroys both owned panes while KUA UI calls remain enabled; a root-frame `DESTROYING` callback only invalidates local state, and final extension shutdown performs local bookkeeping only because normal GUI callbacks have already been disabled.

## 7. Existing Properties panel and property-grid operations

Two native controls must be distinguished.

### Persistent side Properties panel

Pinned KiCad headers expose `EDA_DRAW_FRAME::GetPropertiesPanel()`,
`PROPERTIES_PANEL::GetPropertyGrid()` and `PROPERTIES_PANEL::UpdateData()`. Bind these plus native
wxPropertyGrid methods:

- `Properties.GetPanel/GetGrid/UpdateData(...)`
- `PropertyGrid.CreateProperty(kind, label, name, initial_value)` (wxStringProperty, wxIntProperty,
  wxFloatProperty, wxBoolProperty, wxEnumProperty, wxFileProperty, wxDirProperty, wxDateProperty,
  wxColourProperty, wxFontProperty, etc.)
- `PropertyGrid.Append/Insert/AppendIn(grid, property_spec)`
- `PropertyGrid.DeleteProperty/Clear(grid, name)`
- `PropertyGrid.GetValue/SetValue(grid, name, value)`
- `PropertyGrid.SetAttribute(grid, name, attribute, value)`
- `PropertyGrid.BindEvent(grid, event_type, callback_id)`

The current C ABI adds typed bool/int/float value getters and setters, property label and
help-string read/write operations, and generic typed string/bool/int/float attribute set/get/clear
operations. The row-scoped `ui_property_grid_set_read_only()` operation toggles one
existing property between user-editable and read-only without changing child-row states; it
returns 1 on success and -1 for invalid handles, names, missing properties or rejected calls.
Attribute getters return 0 when the attribute is absent or stored as another type;
invalid handles, property names and output arguments return -1. Integer values follow the native
`wxIntProperty` `long` range. The C ABI also exposes category creation and typed child-row append
for string/bool/int/float
properties. Category and child properties remain wxPropertyGrid-owned; category names are validated
as actual category rows, duplicate property names are rejected, and deleting the category deletes
its children. Category names are unique within a grid; attempting to create an existing name returns
`-1` without changing the existing category. The C ABI also exposes typed string/bool/int/float
insert-before operations and a sibling-index query so callers can verify native order without
receiving `wxPGProperty*` pointers. Insert-before preserves the target property's parent, and the
live smoke verifies the inserted/shifted sibling indices in both editors. The C ABI also exposes
notification-only subscriptions for the public wxPropertyGrid selected/changed/highlighted,
right-click, page, collapse/expand, double-click, label edit and column drag events. Callbacks run
synchronously on the GUI thread with a callback-scoped UTF-8 property name. The host keeps the
source wxString alive while deriving and passing the non-owning UTF-8 view; extensions must copy
the property name before returning. The separate `ui_property_grid_bind_changing_event()` callback
runs synchronously before a user edit is committed and receives callback-scoped UTF-8 property-name
and proposed-value strings. Returning exactly 1 accepts the pending value; every other result vetoes
it. Exceptions are contained by the host and fail closed. Both callback types share the same
explicit unbind token and are automatically unbound
when the grid, native Properties panel or editor frame is destroyed. Bind returns 0 for an
invalid grid, callback or event kind; unbind returns 1 when removed and -1 for a stale token or
non-GUI thread. Unbind remains permitted on the GUI thread during KIFACE teardown. The exact-editor
smoke synthesizes a changed event through KiCad's native `PROPERTIES_PANEL` event target
(wxPropertyGrid forwards its notifications to its parent panel), verifies the grid/event/property
callback data, checks explicit unbind, and verifies the binding token is stale by the Properties-panel
destroy observer or, as a fallback, the extension shutdown callback. It also synthesizes accepted
and vetoed `wxEVT_PG_CHANGING` events, verifies the proposed-value snapshot and confirms callbacks
stop after explicit unbind.

This side panel contains one wxPropertyGrid, not a notebook. Plugins add their own rows/categories,
define values/editors and refresh them when native selection/grid content changes.

### Modal Symbol/Footprint Properties

The modal Eeschema Symbol Properties and PCB Footprint Properties dialogs already contain the
wxNotebook controls described above. Plugins add an owned page through native wxNotebook calls. No
KUA-managed provider registry is needed.

## 8. Existing editor/document/object operations

Expose KiCad accessors through typed requests and opaque handles.

### Symbol Editor lifecycle

**Partially implemented:** KUA emits `KUA_EDITOR_SYMBOL_EDITOR` for the native `FRAME_SCH_SYMBOL_EDITOR` KIWAY player, registers its top-level window as an independent opaque UI root, and permits generic window/class/top-level enumeration and lifecycle observation. The append-only `ui_symbol_editor_open(eeschema_frame)` host operation now opens or activates that project's native player, returns its stable root handle, and reuses the same handle on repeated calls. It is GUI-thread-only and rejects PCB, stale, child-window and foreign handles. The primary Eeschema/PCB document, selection and GAL accessors remain restricted to their actual primary `EDA_DRAW_FRAME` roots.
The buildable [C11 window hierarchy inspector](../examples/c/window-hierarchy-inspector/window_hierarchy_inspector.c) provides an opt-in `KUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR=ON` path that calls `ui_symbol_editor_open` and inspects the returned opaque window root. It demonstrates player open/reuse only; it does not load or edit a library symbol.

Still open: a KUA in-process route to the existing `API_HANDLER_SYMBOL` commands (`OpenLibraryItem`, `SaveDocument`, `SaveCopyOfDocument`, `RevertDocument`), confirmation of the current loaded `LIB_ID`, document-changed/saved notifications and project-switch isolation tests. The latest source audit [PR #337](https://github.com/Uhrendoktor/kicad-unstable-api/pull/337) compared KiCad master `e3efa3e` to `b720909` (11 commits / 23 paths). Although `eeschema.cpp` changed, `IFACE::HandleApiRequest()` remained byte-identical: the KIFACE in-process hook still targets the primary `FRAME_SCH` / `m_openHandler`, not `FRAME_SCH_SYMBOL_EDITOR` or `m_openSymbolHandler`. The typed `API_HANDLER_SYMBOL` still sits on the process-wide socket API server, and `OpenLibraryItem` has no target-player identity. A KiCad-owned in-process service must accept the live Symbol Editor player identity, marshal to its GUI thread and return copied results. This is source-only re-verification; no KUA load/save capability or live-editor acceptance is added. Do not call hidden `SYMBOL_EDIT_FRAME` methods.

The source-backed wrapper sequence and remaining save/unsaved limitations are documented in [`docs/native-integration-boundaries.md#native-symbol-editor-lifecycle-integration`](native-integration-boundaries.md#native-symbol-editor-lifecycle-integration). This completes only the initial frame-discovery/identity slice; the other #31 Symbol Editor requirements remain open.

### Editor/document

Implemented read-only baseline:
- `ui_document_get_path(frame, buffer, capacity)` reads `SCH_SCREEN::GetFileName()` in Eeschema or
  `BOARD::GetFileName()` in PCB Editor. `ui_document_get_identity(frame, buffer, capacity)` returns
  the root `SCH_SHEET` UUID or `BOARD` UUID even when the current native selection is empty; pair
  the UUID with the frame-scoped opaque handle to attribute events to an editor/document instance. Both
  string APIs return the required UTF-8 byte count and support a
  NULL/zero-capacity length query, NUL-terminates truncated buffers, and returns an empty path for a
  new unsaved document.
- `ui_document_is_modified(frame)` reads the active `BASE_SCREEN::IsContentModified()` flag.
- `ui_schematic_get_current_sheet_path(frame, buffer, capacity)` reads the live Eeschema
  `SCHEMATIC::CurrentSheet().PathRef()` used for selection and focus. This identifies the displayed
  instance even when several paths share a screen. Missing paths and PCB calls return `-1` without
  writing. This query does not switch sheets.
- `ui_board_get_item_counts(frame, footprints, tracks, drawings, zones)` snapshots four native PCB
  `BOARD` collection sizes into distinct 64-bit output pointers and returns `-1` in Eeschema.
- `ui_selection_get_count(frame)` reads the active `EDA_DRAW_FRAME::GetCurrentSelection()` count.
  `ui_selection_get_item_identity(...)` copies an item KIID, runtime class, root document UUID and
  the active Eeschema sheet-instance path. `ui_selection_get_item_bounds(...)` returns the
  selected `EDA_ITEM::GetBoundingBox()` as left/top/right/bottom world-space IU coordinates. Its
  `has_bounds` output distinguishes an uninitialized native `BOX2I` (all coordinates are zero)
  from a real zero-area box. The live smoke temporarily adds an editor-owned `SCH_SCREEN` or `BOARD`
  to the selection, compares all identity and bounds values against the native objects, checks
  invalid-index and overlapping-output no-write behavior, then removes the same object and verifies
  the original selection count. The bounds snapshot is a navigation primitive only; it is not a
  persistent item handle or a selection mutation operation.
  ``ui_selection_observe(frame, callback, user_data)` starts a frame-scoped wxTimer while observers are active.
  It samples selected-item UUID/pointer identities and the native primary (last-added) item every 100 ms,
  emitting a coalesced `KUA_UI_SELECTION_CHANGED` callback when the snapshot differs. Query the existing
  count/identity functions during callbacks. This is not a TOOL_MANAGER message subscription and cannot
  distinguish point-selected/added/removed/cleared/property-modified messages. `ui_selection_unobserve(token)`
  removes one subscription; the timer stops after the last observer is removed and on frame/shutdown cleanup.

  - These are read-only snapshots, not stable document or object handles. Project/document generation identity,
    complete schematic hierarchy enumeration, arbitrary custom-field/property access and mutable item operations remain open. Five common built-in field snapshots are available through `ui_document_get_builtin_field_value`; they are read-only raw stored values and do not resolve sheet-instance or board-variant substitutions.

Remaining editor/document work:
- `ui_document_get_item_class(frame, document_uuid, sheet_path, item_uuid, buffer, capacity)` resolves one native
  item UUID in the matching PCB board or on the exact full Eeschema sheet-instance path beneath the active root
  schematic. The path need not be the currently displayed sheet; separate instance paths remain addressable even
  when they share one `SCH_SCREEN`. The call supports a length query and bounded truncation, rejects malformed or
  non-existent paths, and returns no native pointer. The buildable [C11 selection identity inspector](../examples/c/selection-identity-inspector/selection_identity_inspector.c)
  demonstrates the item-class lookup using the copied document UUID, full sheet path and item UUID, then compares it
  with the class from the selection snapshot. `ui_document_get_item_bounds(frame, document_uuid, sheet_path,
  item_uuid, has_bounds, left, top, right, bottom)` independently copies the item's native `BOX2I` bounds in
  world-space IU for the same supplied path; it does not require the item to be selected and does not switch sheets
  or change selection, view or document state. Uninitialized geometry is reported through `has_bounds=0` and zero
  coordinates. View-changing focus operations remain explicitly active-sheet-only. `ui_document_get_builtin_field_value(frame, document_uuid, sheet_path, item_uuid, field_kind, field_found, buffer, capacity)` reads five common built-in text fields from the placed symbol/footprint addressed by the active document and sheet. Eeschema accepts only the exact current active sheet-instance path; it does not enumerate other sheet instances sharing the same screen. PCB requires an empty sheet path. Values are the raw stored `EDA_TEXT::GetText()` UTF-8 strings: no sheet-instance/reference/variant substitution is applied. Reference, Value, Datasheet and Description are supported on both item types; Footprint is available only on `SCH_SYMBOL`, because PCB footprint library identifiers are separate metadata rather than `PCB_FIELD` entries. The separate `field_found` output distinguishes an empty stored field (found=1, length 0) from an absent item/field (found=0, result 0). Invalid arguments, foreign documents/sheets and output overlap return -1 without modifying outputs. The operation changes no selection, view, modified flag or undo state. Custom user fields and all-sheet/property enumeration remain open. **Native KIAPI read operations already exist**: Eeschema and PCB
  handlers implement type-filtered `GetItems` and identity-based `GetItemsById`; Eeschema also returns a typed
  `GetSchematicHierarchy` response. KUA still lacks broad C DTO wrappers for those responses, and KIAPI's
  `google.protobuf.Any` item values do not constitute a generic field/property API. Field access, KUA item enumeration
  and hierarchy snapshots remain open.

- `Editor.GetContext/GetActiveDocument/GetActiveTool/Activate()`
- `Document.GetIdentity/GetPath/GetKind/GetProject/GetModifiedState(document)`
- `Document.Save/Reload/Close(document, policy)`
- `Document.OpenInEditor(path, editor_kind)`
- `Document.GetItems(document, kind, filter)`
- `Document.GetItemById(document, uuid, sheet_path)`

  Native KIAPI already provides typed `GetItems` / `GetItemsById` handlers for schematic and board editors, including schematic sheet-path scoping, plus a `GetSchematicHierarchy` value response. KUA does not yet expose the broad typed DTO wrappers. The KIAPI responses use `google.protobuf.Any` and an explicit allowlist; this is not a generic field/property schema and must be mapped to copied, versioned C DTOs.

### Common objects
- `Object.GetKind/GetUuid/GetParent/GetPosition/GetOrientation/GetBoundingBox/GetProperties(object)`

  Native KIAPI already returns typed serialized values for its supported `GetItems` types and offers PCB item/board bounding-box requests. The common editor API has a per-item `HitTest` by KIID/position/tolerance. These do not provide a uniform generic object-field/property getter/setter, and there is no KUA DTO wrapper for the broader responses yet.
- `Object.GetField/GetFields(object)`
- `Object.SetField/SetFields(object, fields, commit)`
- `Object.GetGeometry/GetRelatedObjects(object)`

### Schematic
- `Schematic.GetHierarchy/GetSheets/GetSheet(sheet_path)`
- `Schematic.GetSymbols/GetSymbol/GetSymbolPins(sheet_path, uuid)`
- `Schematic.GetLabels/GetWires/GetBuses/GetJunctions/GetNoConnects(sheet_path)`
- `Schematic.GetTextAndGraphics/GetNetForPin/ExportNetlist(...)`
- `Schematic.PlaceSymbol/UpdateSymbolFields/NavigateToSheet(...)`

### PCB
- `Board.GetInfo/GetLayers/GetNets/GetFootprints/GetTracks/GetVias/GetZones/GetGraphics/GetGroups()`
- `Board.GetFootprint/GetPads/GetNetForPad(...)`
- `Board.PlaceFootprint/SetActiveLayer/SetVisibleLayers/Get3DModels(...)`

Selection/navigation:
- `Editor.GetSelection/GetPrimarySelection/ClearSelection/AddToSelection/RemoveFromSelection/SetSelection`
- `Editor.Selection.Subscribe(callback_id)`
- `Editor.FocusItems/ZoomToItems/ZoomToBounds` (partial: `ui_document_focus_item` and `ui_document_focus_items` focus one or multiple UUID-resolved native items in the active document/sheet; explicit sheet switching and cross-probe/highlight remain open)
- `Editor.CrossProbeToSchematic/CrossProbeToBoard/HighlightNet/ClearHighlight`

**Cross-probe/highlight remains not implemented:** merged [PR #340](https://github.com/Uhrendoktor/kicad-unstable-api/pull/340) reverified KiCad master `d51e9b` to `b720909` (10 commits / 22 paths) and found no changes to the `HighlightNets` schema, Eeschema/PCB senders or receivers, standalone client, KIWAY transport or KIFACE in-process allow-list. The result contract is transport/dispatch success only: standalone IPC observes the outer response, while project-mode `KIWAY::ExpressMail()` is normally synchronous but its receiving handlers discard the typed result. There is no sender-visible acknowledgement that a remote highlight was applied. Keep the #145 implementation pending final-head, paired-editor validation; do not report `highlighted=true` from dispatch success.

Preserve schematic sheet paths and PCB board identity. Do not add a second domain object model
beyond typed native-extension wrappers.

## 9. Native tools, placement and transactions

Expose existing TOOL_MANAGER/ACTION_MANAGER:
- `Editor.GetToolManager/GetActionManager()`
- `Action.GetRegisteredActions/Run(action_id, parameters)`
- `Tool.Invoke/Cancel/GetState()`
- `Tool.PostAPIAction(action_id, parameters, commit)`
- `Input.GetCursorPosition/GetModifiers/Subscribe(...)`

Eeschema already has `SCH_ACTIONS::move` and `TOOL_MANAGER::PostAPIAction()`. The binding gap is a
call that lets a plugin hand an existing SCH_COMMIT and selection to that native action. KiCad's
tool remains responsible for cursor, snapping, confirm, Escape and undo. KUA does not implement a
move mode.

KiCad already has a typed PCB KIAPI `InteractiveMoveItems` request: it validates board/item IDs, builds the native selection/reference point, and starts `PCB_ACTIONS::move` with the API client's active native commit. The native tool owns confirm/push and cancel/revert. This is not yet a KUA C ABI and requires in-process dispatch; there is no matching Eeschema KIAPI move request, so the schematic move/commit handoff remains a separate KiCad-owned service.

The current-master action-boundary audit [PR #334](https://github.com/Uhrendoktor/kicad-unstable-api/pull/334) reverified that the new board `CheckItemCollisions` command is registered on the process-wide board API-server handler map, not the PCB KIFACE in-process allow-list. Removing Barcode from the default PCB toolbar is only a layout change, not an extension toolbar-mutation service. The TOOL_MANAGER/KIFACE/KIWAY dispatch and commit implementation paths remain unchanged; a KiCad-owned, frame-scoped dispatch service is still required. The PCB transaction audit [PR #328](https://github.com/Uhrendoktor/kicad-unstable-api/pull/328) also confirmed that `BOARD_COMMIT::Push()` retains native generator/selection cleanup and that KUA still needs a document-scoped service; no `BOARD_COMMIT` object or native model pointer may cross the C ABI. Both are source-only audits and do not add a KUA action or commit capability.

Expose native commits:
- `Schematic.BeginCommit`, `SCH_COMMIT.Stage/Push/Revert/RevertToCheckpoint`
- `Board.BeginCommit`, `BOARD_COMMIT.Stage/Push/Revert/RevertToCheckpoint`

The plugin decides transaction boundaries and workflow.

## 10. GAL/view bindings

Expose existing EDA_DRAW_PANEL_GAL, VIEW and VIEW_OVERLAY:
- `Canvas.GetView()`
- `View.GetViewport/GetScale/GetCenter/GetScreenPixelSize/ToWorld/ToScreen`
- `Canvas.Refresh`
- `View.MakeOverlay/Remove/SetLayerVisible/SetLayerDisplayOnly`
- `Overlay.Clear/Line/Segment/Circle/Arc/Rectangle/Polygon/Polyline/BitmapText`
- `Overlay.SetStrokeColor/SetFillColor/SetLineWidth/SetIsFill/SetIsStroke/SetGlyphSize`
- `View.SetLayerVisible/SetLayerDisplayOnly`
- `Canvas.SubscribeInput/UnsubscribeInput(frame, callback, user_data)` — opt in to pointer enter/leave/move, mouse buttons/double-click/wheel and key down/up/char events on the native canvas subtree.

The buildable [C11 GAL overlay and view example](../examples/c/graphics-overlay-view/graphics_overlay_view.c) exercises transient overlay creation/cleanup, drawing primitives, coordinate transforms and camera/viewport reads plus fit/restore. Layer visibility/display-only setters are opt-in because the API has no getter to snapshot and restore arbitrary existing layer state. The example is not an authoritative pixel-visible/topmost item hit-test; that boundary remains separate below.

KUA overlay geometry uses KiCad internal units (IU). The `ui_view_to_world` and
`ui_view_to_screen` calls convert between screen-space pixels and world-space IU using the
registered editor-frame handle returned by `ui_window_get_handle`. Set `absolute=1` for points
(translations included) or `absolute=0` for direction vectors (translation excluded).
`ui_view_get_scale`, `ui_view_get_center`, `ui_view_get_screen_pixel_size` and
`ui_view_get_viewport` return native VIEW state as fixed-width scalar outputs; world positions
and bounds are in IU, while pixel dimensions are screen pixels. `ui_view_set_scale` and
`ui_view_set_center` call the corresponding native VIEW methods, preserve KiCad's scale and
drawing-boundary clamps, and refresh the canvas after the camera update. `ui_view_fit_bounds` computes a uniform scale from the requested world-space rectangle, current canvas pixel size and per-side margin fraction, then centers and refreshes the view; native scale limits and drawing-boundary clamps remain in force, so query `ui_view_get_viewport` for the actual result. Scale must be positive
and finite; center coordinates are finite world-space IU. `ui_view_refresh` refreshes the
owning GAL canvas. The appended layer setters call the native void
`VIEW::SetLayerVisible` and `VIEW::SetLayerDisplayOnly` methods; as in KiCad, unknown layer IDs
are ignored by those native methods. Segment/arc/polygon/text inputs are translated to the matching
`VIEW_OVERLAY` calls. KUA polyline uses the equivalent sequence of `VIEW_OVERLAY::Line` calls
because KiCad's `Polyline` signature accepts integer `SHAPE_LINE_CHAIN` coordinates, while KUA
preserves the double-IU precision of its other overlay geometry. Polygon and polyline inputs are
bounded to 4096 points; their coordinates are interleaved x,y pairs. Arc angles use degrees.
Bitmap-text positions are integer world coordinates and glyph
dimensions use native GAL glyph-size units. Canvas input callbacks receive the native event kind, desktop screen
coordinates, canvas-client coordinates, transformed world-space IU coordinates, active modifiers, pressed mouse
buttons, wheel rotation/delta and keyboard key code. Keyboard events use the current pointer location for coordinates.
The callback returns exactly `1` to consume the event; any other value passes it through to normal KiCad handlers.
Callbacks are synchronous on the GUI thread and receive a borrowed event snapshot valid only until they return.
Subscriptions are scoped to one primary editor's GAL canvas subtree and are revoked when the frame/canvas is destroyed,
the frame begins closing, or host shutdown starts. Native `VIEW` and `VIEW_OVERLAY` pointers remain host-owned and
never cross the C ABI. Overlays are view-owned transient drawing; plugins decide what and when to draw.


### Native canvas item hit-testing

**Partial candidate query / authoritative hit-test not implemented:** [PR #87](https://github.com/Uhrendoktor/kicad-unstable-api/pull/87) contains the pinned-source audit; this slice adds `ui_canvas_query_unique_item_candidate` as a conservative KUA-side geometry-candidate query. It uses `VIEW::Query()` for broad-phase spatial candidates and `EDA_ITEM::HitTest()` for native model geometry, deduplicates items rendered on multiple layers, and returns copied UUID/class/document/sheet/layer/bounds values only when exactly one unique geometry candidate matches. Ambiguous overlaps return a count rather than choosing an unverified result. The API does **not** claim that a candidate is currently visible or topmost: the public `VIEW::Query()` does not filter per-item `HIDDEN` state, `VIEW::IsVisible()` checks a different flag, and same-layer R-tree results are not explicitly ordered by draw priority. A KiCad-owned view helper is still needed to apply private hidden-state and actual draw ordering before KUA can provide exact visible/topmost picking suitable for reliable hover overlays. The latest re-audit [PR #326](https://github.com/Uhrendoktor/kicad-unstable-api/pull/326), following [PR #310](https://github.com/Uhrendoktor/kicad-unstable-api/pull/310), compares KiCad `c00f0ef` to `b720909` (5 commits / 8 paths) and confirms that none of the changed paths touches GAL `VIEW::Query()`, renderer/draw-priority ordering or Eeschema/PCB point-selection collectors. The DRC exclusion-marker UUID restoration fix is unrelated to per-item hidden state or painter order. This remains a source-only boundary audit, not a KUA visible/topmost hit-test capability. The production KIFACE avoids hidden `_ZTI8EDA_ITEM` imports by using `VIEW_ITEM` model-kind flags for a guarded static downcast. Passive item picking remains separate from native TOOL_MANAGER dispatch. A separate typed KIAPI `HitTest` command tests one caller-specified KIID against a point/tolerance; it is not candidate enumeration, and KUA does not wrap it yet.


### Native preview-context boundary

**SDK implemented; native bridge in progress:** KUA exposes one generic append-only `KUA_PreviewApi` with typed symbol, hierarchical-schematic, footprint and full-PCB-layout source descriptors, plus a C++17 `preview_client` / move-only `preview_widget` facade. The native implementation path uses a KUA-owned CMake source overlay to compile a versioned bridge into the existing Eeschema and PCBNew KIFACE object targets. It does not modify KiCad's tracked source tree. See the [native preview bridge audit](native-ui-platform-audits.md#10-native-preview-factories-through-a-kua-cmake-source-overlay-2026-12-27).

The source bridge maps the four renderer kinds to KiCad's actual native controls: Eeschema's `SYMBOL_PREVIEW_WIDGET`, a sheet-selecting subclass of `SCH_DESIGN_BLOCK_PREVIEW_WIDGET`, PCBNew's `FOOTPRINT_PREVIEW_PANEL` for footprints, and that same native PCB GAL canvas with an independently loaded `BOARD` for full layouts. Native wheel/drag/pan input remains in KiCad's existing GAL controls. The public extension boundary carries only opaque handles and copied scalar snapshots; no KiCad model, widget, renderer, GAL or KIWAY pointer crosses the public C ABI.

**Build requirement:** source-build both matching KIFACEs with `-DCMAKE_PROJECT_INCLUDE=<KUA-root>/cmake/kicad-native-preview-inject.cmake`. Stock prebuilt KIFACEs do not contain the bridge and correctly report the renderer as unsupported. The [integration branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/560) extends [the original proposal](https://github.com/Uhrendoktor/kicad-unstable-api/pull/530). The gates for exact-source compilation, runtime interaction and multi-platform acceptance are still pending. Root #3 / consumer #31 remains open.

| Operation | Contract | Status |
|---|---|---|
| `ui_preview_create(editor_frame, parent, kind, options)` | Create the requested native renderer under a tracked wx parent and return opaque preview + child-window handles. | Generic host callback and typed C++ facade implemented; in-module factory routing added on the feature branch; exact-source build pending. |
| `ui_preview_load_symbol(preview, library, symbol, unit, body_style)` | Load a configured library symbol or an exact item in an absolute `.kicad_sym` file, including its unit and body style. | Eeschema bridge implemented using `SYMBOL_PREVIEW_WIDGET`; compile/live check pending. |
| `ui_preview_load_schematic(preview, project, schematic)` | Load an independent schematic hierarchy, including standalone block snapshots, and select a sheet. | Eeschema bridge implemented using native `SCH_VIEW` and sheet paths; compile/live check pending. |
| `ui_preview_load_footprint(preview, library, footprint)` | Load a configured native footprint preview. | PCBNew bridge now uses the owning KIFACE's native `FOOTPRINT_PREVIEW_PANEL`; compile/live check pending. |
| `ui_preview_load_pcb_layout(preview, project, board)` | Load an independent board snapshot and render its native full layout. | PCBNew bridge uses an independent `PCB_IO_MGR::Load` snapshot and `PCB_DRAW_PANEL_GAL::DisplayBoard`; compile/live check pending. |
| `ui_preview_fit/refresh/get_viewport/set_viewport/destroy` | Fit, repaint, copy/set the viewport, and release a preview on the GUI thread. | Common callback table and both bridge sides implemented; exact-source lifecycle validation pending. |

## 11. Libraries and native analysis

Expose existing APIs as required:
- `Project.GetInfo/GetPathVariables/GetSettings`
- `Library.GetSymbolLibraryTable/GetFootprintLibraryTable/FindSymbol/FindFootprint/LoadSymbol/LoadFootprint/Register/Remove/Reload/SaveSymbol/SaveFootprint/Get3DModels`
- `Schematic.RunERC/GetERCReport/ExportNetlist`
- `Board.RunDRC/GetDRCReport`

**Existing native KIAPI coverage (not yet wrapped by KUA):** the common API handlers expose `GetNetClasses/SetNetClasses`, `GetNetClassAssignments/SetNetClassAssignments`, `GetTextVariables/SetTextVariables`, and mode-provided document open/create/close commands. Those mode-provided callbacks can return `AS_UNIMPLEMENTED` when the selected mode has no callback. Editor handlers also expose document modified-state, title-block and page-settings operations. The library API handler exposes `GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and `GetItemsFromLibrary`; Symbol/Footprint handlers provide result-bearing open/save/save-copy/revert operations; Eeschema/PCB also have netlist, ERC/DRC task and document item query handlers. These are bounded native commands, not a generic object/property or all-fields settings schema. KUA still needs the in-process dispatch seam and copied C DTO mapping to expose them safely.

**Native library-browser provider gap:** the existing library KIAPI queries configured KiCad libraries but does not insert extension-owned records into the native browser. The generic extension-service registry proposed separately in [PR #103](https://github.com/Uhrendoktor/kicad-unstable-api/pull/103) is an extension-to-extension callback-table discovery mechanism; it does not connect providers to the KiCad chooser/tree, common search, previews or native context actions. The required provider registry and UI lifecycle must remain KiCad-owned. See [the provider boundary audit](native-ui-platform-audits.md#native-library-browser-integration-point) for the three-layer distinction and acceptance criteria.

The common library handler does not establish a general library-table add/update/delete API. Do not implement JLCPCB catalogue services, Clippy rules/diagnostics or Blocks library policy in KUA.

## 12. Ownership: what remains in plugins

| Concern | Owner |
|---|---|
| Block library/browser, facade generation, variants/profiles/parameters, publish and PCB layout workflow | kicad-blocks |
| LCSC/JLCPCB/EasyEDA calls, caches, matching, supplier field semantics, stock/price UI, CAD attribution/import | kicad-jlcpcb-interface |
| Clippy parsers/rules, intent schema, diagnostics, finding-to-geometry mapping, fix planner and verification policy | kicad-clippy |
| Which windows/dialogs/controls/pages/menus/panes to create and their contents | Each plugin |
| Pane names/configuration and perspective persistence | Each plugin |
| Menu items, labels, ordering and callbacks | Each plugin |
| Property rows/pages, validation and persistence | Each plugin |
| In-process native extension ABI, native handle safety, GUI dispatch and native method invocation | KUA prototype |
| External IPC/RPC server/client transport and wire conversion | Not implemented |

## 13. Implementation sequence

1. Safe editor/frame/window handles and lifecycle invalidation.
2. wxWindow create/parent/child enumeration, sizers and control methods.
3. wxNotebook child discovery and AddPage/InsertPage/RemovePage.
4. wxMenuBar/wxMenu operations and event binding.
5. wxAuiManager GetManager/AddPane/InsertPane/DetachPane/Update/perspective.
6. EDA_DRAW_FRAME::GetPropertiesPanel, PROPERTIES_PANEL::GetPropertyGrid and wxPropertyGrid methods.
7. Native document/object/fields/selection/navigation calls.
8. TOOL_MANAGER/ACTION_MANAGER and Eeschema move commit handoff; reuse PCB interactive_move.
9. Remaining GAL, library and ERC/DRC bindings.
10. Verify each call against supported KiCad builds/platforms.

No shared workspace, plugin page registry, host property-provider system, metadata model, feature
workflow engine, diagnostics/fix engine or central job framework is in scope.

## Source references

- [EDA_DRAW_FRAME](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/eda_draw_frame.h)
- [PROPERTIES_PANEL](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/common/widgets/properties_panel.h)
- [Symbol Properties
  notebook](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/dialogs/dialog_symbol_properties_base.h)
- [Footprint Properties
  notebook](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/dialogs/dialog_footprint_properties_base.h)
- [TOOL_MANAGER](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/tool/tool_manager.h)
- [VIEW](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view.h)
- [VIEW_OVERLAY](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/include/view/view_overlay.h)
- [SCH_COMMIT](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/eeschema/sch_commit.h)
- [BOARD_COMMIT](https://github.com/KiCad/kicad-source-mirror/blob/b7066f886375b186ca8fa469de3a6382f6bba400/pcbnew/board_commit.h)

@page example_c_aui_pane_profile C11 AUI pane profile example

# C11 AUI pane profile example

This buildable C11 extension demonstrates the existing `KUA_DockingApi` against the Eeschema and PCB Editor frames' native `wxAuiManager`.

## Demonstrated operations

The sample creates two extension-owned child panels, adds the first as a dockable pane and inserts the second relative to it. It then demonstrates:

- Manager access, pane count/index enumeration and copied pane-state/details snapshots.
- Show/hide with explicit native `Update()` calls.
- Caption set/read, best/min/max pixel sizes, floating-frame geometry and a masked pane-flag update.
- Dock location changes between right and bottom, with updates and state read-back.
- Save/restore of one pane's serialized state and of the current manager perspective. The perspective round-trip uses an immediate snapshot from the same manager; it is not a request to restore persisted data from another editor/build.
- Maximize, per-pane restore, manager-wide restore-maximized and the native toolbar/center/default presets.
- A small caller-owned RGBA icon and explicit icon removal.
- Detach-before-destroy cleanup for the temporary inserted pane; the primary pane remains until editor reset or parent-frame teardown.

The normal editor-reset callback detaches and destroys both extension-owned panes while KUA UI calls are still enabled. A frame-destroying observer only invalidates local state, leaving the host-owned frame/AUI manager to reclaim its child windows. The final shutdown callback performs no KUA UI operations: the runtime disables normal GUI callbacks before invoking it, so shutdown only clears local bookkeeping.

The C extension keeps only opaque KUA manager/window handles and copied value structs. It does not retain `wxAuiManager*`, `wxAuiPaneInfo*` or `wxWindow*` pointers. Its panes use a unique per-manager name and deliberately omit the `DESTROY_ON_CLOSE` flag: the host remains responsible for the child window's lifecycle, and the extension detaches the pane before destroying its panel.

## Native layout boundaries

AUI is shared editor layout state. The sample changes only its own uniquely named panes and restores the primary pane's docking location after exercising the setters. The manager-wide perspective is saved and immediately loaded back into that same manager; do not persist or replay a perspective string across different KiCad frames/builds because it describes all managed panes, not only extension-owned panes.

`wxAuiPaneInfo::DefaultPane()` preserves its existing toolbar bit if the current pane is already a toolbar. The sample demonstrates the toolbar preset, then uses the center/default sequence to return the pane to an ordinary docked layout before cleanup.

## Build

The parent CMake project includes this directory from `examples/c/CMakeLists.txt`. A normal C11 examples build therefore compiles `kua_aui_pane_profile` and copies the manifest to the extension output directory.

## Scope

This is documentation and compile coverage for existing ABI v1 operations. It does not add host operations or claim that this example was loaded into a live editor by the generic smoke runner.

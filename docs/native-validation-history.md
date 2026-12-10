# Historical native validation evidence

This document preserves early pull-request-level validation narratives for the native window,
notebook, AUI and menu binding slices. It is intentionally separate from
[the current API capability catalogue](api-capability-catalog.md), which is the source of truth
for what is currently implemented and the latest validation status.

The runs listed below are historical evidence from the original implementation PRs. Later PRs
extended those capabilities; consult the capability catalogue and its linked current PR/run
evidence before treating any historical entry as the latest status.

### PR #8 exact-build live-editor evidence

The append-only menu-bar/menu-item binding slice was merged in [PR
#8](https://github.com/Uhrendoktor/kicad-unstable-api/pull/8) at commit
`73606aa16af0631f0f81114281e49186b6f5a1b3`. Exact-head fast validation
[45478202553](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45478202553) passed on
Ubuntu, Windows and macOS. Package-backed real-editor validation
[45478187892](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45478187892) passed
against KiCad nightly package `202611231147+b7066f8863~190~ubuntu26.04.1`, which matched pinned
source SHA `b7066f886375b186ca8fa469de3a6382f6bba400`.

Both Eeschema (`editor=1`) and PCB Editor (`editor=2`) emitted `native-ui-ready` with `menu_ops=1`,
`menu_dispatch=1`, `unbind=1`, `window_ops=1`, `aui_owner_lifetime=1` and `property=1`. The
diagnostic artifact is
[14961087054](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45478187892/artifacts/14961087054).
KiCad and GAL were not compiled in this validation: only the two KUA production proxies (~10.4
seconds) and smoke extension (~1.8 seconds) were compiled. The default three-platform PR matrix is
capped at five minutes per platform and never builds KiCad.

### PR #9 notebook page lifecycle evidence

The append-only notebook page operations were merged in [PR
#9](https://github.com/Uhrendoktor/kicad-unstable-api/pull/9) at commit
`17d9c2a5fb087aa1580d580dc8a53ae106dbbfbb`. Exact-head Linux, Windows and macOS fast validation [run
45484687798](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45484687798) passed.
Exact-source live validation [run
45484673610](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45484673610) passed
using the archived official KiCad nightly package matching the pinned source revision. Both Eeschema
(`editor=1`) and PCB Editor (`editor=2`) emitted `native-ui-ready` with `notebook_ops=1`,
`menu_ops=1`, and `menu_dispatch=1`. The smoke proved page lookup/identity, selection, page-label
round-trip, remove-without-destroy, reinsertion, delete and stale-handle invalidation. The
diagnostics are in [artifact
14963222092](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45484673610/artifacts/14963222092).
The full job took 194 seconds end-to-end including prerequisite installation; the KUA proxy
compilation step took 15 seconds and the smoke-extension build step 3 seconds. No KiCad or GAL
source build was run.

### PR #10 AUI pane state and perspective evidence

[PR #10](https://github.com/Uhrendoktor/kicad-unstable-api/pull/10) merged as commit
`b95e4929790d32b3635c6be094a9547e1c9bb148`. The append-only ABI exposes a value snapshot of
`wxAuiPaneInfo`, relative `InsertPane` for new or existing windows, pane visibility changes, and
native `SavePerspective/LoadPerspective`.

Exact-head Linux, Windows and macOS fast validation [run
45488137860](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45488137860) passed.
Exact-source live-editor validation [run
45488120370](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45488120370) passed.
Both Eeschema (`editor=1`) and PCB Editor (`editor=2`) emitted `native-ui-ready` with `aui_ops=1`,
`notebook_ops=1`, `menu_ops=1` and `menu_dispatch=1`; AUI owner-lifetime, sizer, window/control,
property-grid and event binding checks also passed.

The smoke covers `GetPane` state/direction/layer/flags, hide/show, perspective size-query and
save/load round-trip, inserting a previously unmanaged window, repositioning an already-managed
pane, invalid insert-level rejection, detach/destruction and stale-handle invalidation. The artifact
[14964718370](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45488120370/artifacts/14964718370)
contains both KIFACE proxies, the smoke extension and the two editor logs. The job completed in 168
seconds; KUA proxy and smoke-extension compilation took 11 and 2 seconds respectively. The
exact-source official KiCad nightly package was used; no KiCad or GAL source build was run.

### PR #11 menu ownership and disposal evidence

[PR #11](https://github.com/Uhrendoktor/kicad-unstable-api/pull/11) merged as [commit
`a669be9`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/a669be93b31a06abfddfe48ef333afcd3e0d887e).
It adds an append-only `ui_menu_destroy` call and tracks whether a menu was created/transferred to
KUA or is still attached to its wxMenuBar. Destruction is rejected for attached or borrowed menus.
`wxMenuBar::Remove` detaches the menu and transfers ownership back to KUA.

Exact-head Linux, Windows and macOS fast validation [run
45491984432](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45491984432) passed.
Exact-source live-editor validation [run
45491972521](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45491972521) passed.
Both Eeschema (`editor=1`) and PCB Editor (`editor=2`) emitted `native-ui-ready` with
`menu_owner_destroy=1`, `menu_lifetime=1`, `menu_ops=1`, `menu_dispatch=1`, and the existing
notebook/AUI/window/control/property-grid tests passing. The smoke covers explicit disposal of an
unattached menu, rejection of destroy while attached, Remove then destroy, and destruction of an
editor-owned child frame containing one detached and one attached KUA menu. The detached handle is
invalidated by KUA's destroy hook, while the attached menu is left to the wxMenuBar destructor.
Artifact
[14965339877](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/45491972521/artifacts/14965339877)
contains both production proxies, the smoke extension and editor diagnostics.

The pinned official nightly package version was `202611231147+b7066f8863~190~ubuntu26.04.1`,
matching source SHA `b7066f886375b186ca8fa469de3a6382f6bba400`. The live job compiled only the KUA
proxies and smoke extension (15 and 3 seconds); it did not compile KiCad or GAL.

Teardown boundary: `destroy_owned_menus_for_shutdown()` is implemented to remove and release
KUA-owned menus still attached to a live bar before the proxy clears its state. However, the smoke
runner stops the editor with SIGTERM after `native-ui-ready`; it does not exercise graceful
process-level `KIFACE_PROXY::OnKifaceEnd`. Keep a dedicated graceful application-exit test in the
remaining lifecycle validation scope.


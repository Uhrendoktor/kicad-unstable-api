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



## Current wxWidgets 3.4 candidate — AUI preset acceptance remains open (2026-12-25)

This section records the current candidate KiCad source/package validation separately from the older historical AUI success above. The older smoke used KiCad source `b7066f886375b186ca8fa469de3a6382f6bba400` and wxWidgets 3.2; it does **not** establish compatibility with the current candidate wxWidgets 3.4 runtime.

### Runtime/build alignment now demonstrated

PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) pins KiCad source `984d9ebb915cfca766b15527c391174a8afaab23` and nightly package `202612241626+984d9ebb91~194~ubuntu26.04.1`.

On exact-source run [#51705562395](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51705562395):

- The wxWidgets 3.4.0 development packages were built from the matching KiCad PPA wxWidgets 3.4 source and installed beside the exact nightly runtime.
- The exporter reported matching wxWidgets 3.4 metadata; the original packaged Eeschema/PCB KIFACE preflight passed.
- Both KUA production KIFACE proxies compiled against the wx 3.4 headers and matching packaged GAL. The proxy import check found no remaining wxWidgets 3.2-only `WXReservedEvtHandler1` import.
- The smoke extension built and its dynamic dependencies selected wxWidgets 3.4, not 3.2.
- Eeschema started, KUA initialized, and the upstream shared-screen issue10926 control fixture reported all seven expected sheet-instance paths.
- The selection/document smoke passed. In particular, `selection_mutation=1` is a passing subtest, not a failure.

These results isolate the remaining red condition from the earlier 3.2-header/3.4-runtime loader mismatch. They are necessary build/runtime checks, not whole-editor acceptance.

### Exact-source failure: Eeschema AUI DEFAULT preset after CENTER

The same run reached the Eeschema AUI preset group and failed with `default=0` and the dependent `advanced=0`. The logged AUI record showed:

- toolbar preset and toolbar-preservation checks passed;
- redock and redock-to-center checks passed;
- center, maximize/restore, icon set/clear and serialization checks passed;
- the aggregate default-preset assertion failed because the copied pane details did not show the expected non-toolbar/caption/border/close-button combination.

The observed dock-state sequence was:

| Stage | Direction | Layer | Row | Position |
|---|---:|---:|---:|---:|
| Redocked pane | 3 | 2 | 3 | 0 |
| Center pane after manager update | 4 (center) | 0 | 0 | 1 |

The original aggregate smoke result did not record the individual return codes or all pane properties after the final DEFAULT/update/read sequence. The position-1 center-pane value is relevant evidence, but **it is not by itself proof of the cause**. wxWidgets 3.4 has a stricter center-pane validity check than 3.2, and its `DefaultPane()` implementation is conditional on native validity. However, the current observation does not yet distinguish a native no-op from a KUA lookup/update/read issue or a copied-details mismatch.

An important API detail: `wxAuiPaneInfo::DefaultPane()` returns a `wxAuiPaneInfo&`, not a success boolean. KUA's wrapper return value indicates that it resolved the pane and called the method; it does not prove that wx accepted or applied the default state.


### wxWidgets 3.4 source mechanics and the discriminating experiment

The public wxWidgets 3.4.0 sources explain why a center pane whose manager-normalized position is 1 is a special case:

- `wxAuiPaneInfo::Center()` sets center direction and resets layer/row/position to (0,0,0): [`framemanager.h`](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/aui/framemanager.h#L261-L266).
- `wxAuiPaneInfo::Layer()`, `Row()` and `Position()` directly assign the dock coordinates: [`framemanager.h`](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/aui/framemanager.h#L275-L277).
- In 3.4, `wxAuiPaneInfo::IsValid()` requires a center pane to have layer=0, row=0 and position=0: [`framemanager.cpp`](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/aui/framemanager.cpp#L620-L642). This is stricter than the 3.2.6 implementation, which only checks toolbar validity: [wxWidgets 3.2.6 source](https://github.com/wxWidgets/wxWidgets/blob/v3.2.6/src/aui/framemanager.cpp#L578-L585).
- `wxAuiPaneInfo::DefaultPane()` copies the current pane, adds the default flags, and commits the copy only if `test.IsValid()` succeeds: [`framemanager.h`](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/aui/framemanager.h#L320-L330).
- Each fluent flag setter uses the same guarded `SetFlag()` path, so calling `TopDockable()`, `CaptionVisible()`, `PaneBorder()`, `CloseButton()` and similar setters does not bypass the center-pane validity requirement: [`framemanager.h`](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/include/wx/aui/framemanager.h#L290-L318).
- `wxAuiManager::Update()` calls `LayoutAll()`; for non-fixed docks, layout assigns the pane position ordinal from its order in that dock: [layout assignment](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/aui/framemanager.cpp#L3045-L3055), [Update call](https://github.com/wxWidgets/wxWidgets/blob/v3.4.0/src/aui/framemanager.cpp#L3306-L3316).

These source semantics define the temporary-coordinate sequence used by the current candidate implementation. The sequence is source-supported, but it is not an accepted fix until live-editor validation proves the post-update flags and geometry:

1. Capture the pane's current flags and dock coordinates.
2. Only when its direction is center, save its coordinates and temporarily set layer/row/position to (0,0,0) using the direct coordinate setters.
3. Call native `DefaultPane()` once.
4. Restore the saved layer/row/position using the direct coordinate setters, without manually writing the wx flag bitmask.
5. Call `wxAuiManager::Update()`, then read the native pane state and KUA copied details again.

The test must prove that the DEFAULT flags (toolbar=false, caption=true, border=true, close=true) are present **after** manager Update and that the final center geometry matches the expected manager-normalized dock position. Because Update can reassign the position ordinal, a successful pre-update DefaultPane call is not sufficient. Compare native state and KUA details to separate a native no-op from a getter/snapshot mismatch.

The fluent-setter workaround in [PR #163](https://github.com/Uhrendoktor/kicad-unstable-api/pull/163) does not bypass the `IsValid()` guard for this observed position-1 center-pane state. It remains a candidate only if the instrumented exact run proves otherwise; do not merge it based on API shape or adapter tests. The temporary-coordinate sequence above must likewise be live-tested on both Eeschema and PCB Editor before altering the acceptance claim.

Because the Eeschema AUI group fails first, the smoke harness stops before the remaining editor run and later diagnostic/graceful-shutdown validation. Do not claim paired Eeschema/PCB full smoke or graceful KIFACE shutdown from this run.

### Instrumented exact-source result — native no-op confirmed (2026-12-25)

The owner pushed the AUI diagnostic instrumentation on PR #149 and advanced the exact-source pin. The latest owner head is `cbd6c2fe5ae965856902952f07a4e909f2318bca`; its exact-source run is [#51760727107](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51760727107).

The following gates passed on that exact head before live smoke:

- Ubuntu, Windows and macOS KIFACE adapter/ABI/installer matrix; Sway graceful-close integration.
- Matching PPA wxWidgets 3.4.0 development packages built and installed alongside the pinned KiCad nightly runtime.
- Exact KiCad source metadata configure; wx exporter unit tests; exported version/header/library checks.
- Original packaged Eeschema/PCB KIFACE symbol preflight.
- Both production KUA proxy builds; no wxWidgets 3.2-only `WXReservedEvtHandler1` import in the proxies.
- Live smoke extension build and dynamic dependency assertion for wxWidgets 3.4.

Eeschema then started, KUA initialized, and the upstream issue10926 shared-screen control exposed all seven expected sheet-instance paths. The subsequent document/selection, canvas, view navigation, menu, PropertyGrid and modal-properties groups passed, including `selection_mutation=1`; that value is a passing subtest.

The instrumented AUI output was:

```text
aui_center_rc=1,1,1,1
aui_default_rc=1,1,1,1
aui_center_before=0,0,1,0,4,0,0,1
aui_default_after=0,0,1,0,4,0,0,1
default=0
advanced=0
```

The two return-code tuples each represent pane operation, manager update and details read for the respective step; all calls returned success. The pane-details tuple is `is_toolbar, caption_visible, pane_border, close_button, direction, layer, row, position`. Thus the values before and after DEFAULT are identical: toolbar=false, caption_visible=false, pane_border=true, close_button=false, center direction, coordinates (0,0,1). The expected DEFAULT caption and close-button flags were not applied.

**This confirms a native wxWidgets 3.4 `DefaultPane()` no-op on a position-1 center pane.** It is not a KUA pane-lookup, manager-update or snapshot-read failure. The source explanation above is now backed by direct before/after state. The earlier hypothesis that the position-1 state was merely a clue is superseded by this instrumented result.

The run is terminal failure at the Eeschema AUI assertion. The smoke harness therefore did not proceed to PCB Editor; the diagnostic validator and graceful KIFACE shutdown steps were skipped. Do not claim paired Eeschema/PCB runtime acceptance or lifecycle/shutdown acceptance from this run.

The retained [diagnostic artifact #17840206445](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51760727107/artifacts/17840206445) contains the proxy modules and AUI/runtime diagnostics. The original KiCad modules were restored after the failed Eeschema smoke.

### Candidate workaround status and merge gates

PR [#163](https://github.com/Uhrendoktor/kicad-unstable-api/pull/163) contains a candidate that applies the public wxAuiPaneInfo fluent setters to reproduce the DEFAULT flags while preserving the manager-normalized center coordinates. Its adapter/ABI and Sway checks passed, but its exact-source job was skipped; it has **not** been validated against the wxWidgets 3.4 live editor. The wxWidgets 3.4 source audit above shows those fluent setters use the same guarded `SetFlag()/IsValid()` path and therefore cannot bypass the invalid position-1 center-pane state observed in the instrumented run. Treat PR #163 as an unproven candidate, not an accepted fix for this failure.

#### Exact-source validation passed on wxWidgets 3.4 (2026-12-25)

The temporary-coordinate implementation was merged in [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) as commit [`fa8919f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fa8919f391e75b162e017cca8a0251e0f306c3d5). Exact-source PR run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) completed successfully on head `83525ae4086f82c4b72c6ddcfe7c0e4ec7b5fd7b`; the post-merge push run [#51764840764](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764840764) also completed successfully.

The exact run passed the matching KiCad nightly / wxWidgets 3.4.0 development build, metadata/runtime parity, original packaged KIFACE import preflight, both production proxy builds, rejection of wxWidgets 3.2-only proxy imports, smoke-extension build/link check, live Eeschema and PCB Editor smoke, native diagnostics validation, and graceful KIFACE shutdown. Ubuntu, Windows and macOS adapter/ABI/installer checks and Sway integration also passed.

The retained [live-editor diagnostic artifact #17841875188](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557/artifacts/17841875188) records the same AUI transition in both editors:

```text
aui_center_before=0,0,1,0,4,0,0,1
aui_default_after=0,1,1,1,4,0,0,1
default=1
advanced=1
```

The tuple is `is_toolbar, caption_visible, pane_border, close_button, direction, layer, row, position`. Thus DEFAULT changed the flags from toolbar=false/caption=false/border=true/close=false to toolbar=false/caption=true/border=true/close=true, while preserving the center geometry (direction=4, layer=0, row=0, position=1) after the manager update. The CENTER and DEFAULT operation/update/details/native-state read return codes were all positive. Both editors emitted `native-ui-ready` with `aui_ops=1`; the diagnostics validator passed; each editor completed its graceful KIFACE shutdown with stale-handle invalidation and extension cleanup.

**The wxWidgets 3.4 DEFAULT-after-CENTER behavior is now live-validated on the pinned Linux production build in both Eeschema and PCB Editor.** This supersedes the earlier failing instrumented result on the preceding PR #149 head. It does not establish a Windows/macOS production proxy module build/load/signing result, nor does it close the other root-level native-service requirements.

[PR #172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172) remains an owner-controlled follow-up carrying a stricter smoke assertion that directly compares the final center direction/layer/row/position with the pre-DEFAULT values after `Update()`. As of 2026-12-25 10:05 UTC, its exact-source run [#51765312837](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51765312837) had passed wxWidgets 3.4 package build and metadata parity and was compiling the production proxies. The merged #149 artifact already demonstrates the preserved geometry; #172 turns that observed invariant into an explicit regression assertion. Its branch must be rebased onto the merged baseline and its exact run allowed to reach terminal state before deciding whether to merge the additional test-only delta.

PR [#144](https://github.com/Uhrendoktor/kicad-unstable-api/pull/144) shares the exact-source smoke harness. The shared wxWidgets 3.4 AUI gate has now passed on merged PR #149, so #144 can be rebased onto the accepted toolchain and rerun. Its parent-destroy path and live-panel KIFACE-shutdown fallback must still be distinguished: the earlier review found that normal parent destruction may empty the panel map before KIFACE shutdown, leaving the fallback unexercised. A fresh lifecycle run must explicitly prove the fallback or narrow the acceptance claim.

**Current conclusion:** the wxWidgets 3.4 build/runtime alignment, both production KIFACE proxies, AUI DEFAULT-after-CENTER flags and preserved center geometry, shared-screen sheet-path control, Eeschema/PCB live smoke, native diagnostics and graceful KIFACE shutdown have passed on the pinned Linux production build. Windows/macOS full production proxy build/load/signing remains outstanding, as do the other root-level KiCad-owned service and interaction requirements. Do not mark those unrelated requirements complete from this AUI result.

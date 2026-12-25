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



## wxWidgets 3.4 AUI validation history (2026-12-25)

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

#### Temporary-coordinate implementation and acceptance history

The temporary-coordinate sequence is now implemented in the owner-controlled AUI patch on [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149), head `83525ae4086f82c4b72c6ddcfe7c0e4ec7b5fd7b`. The implementation saves the center pane's dock coordinates, temporarily sets them to (0,0,0) via the public direct-assignment setters, calls native `DefaultPane()`, then restores the saved coordinates before the caller's existing manager update. It does not hand-write the wxWidgets flag bitmask.

[PR #172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172), head `f690b030c2e4a354e1e4b566e0b6869b96c7a599`, carries the same `src/aui_api.cpp` implementation and adds a stricter smoke assertion: all DEFAULT operation/update/details/native-state results must be positive, the four expected flags must be present, and the final center direction/layer/row/position must equal the pre-DEFAULT center geometry after manager `Update()`.

At the 09:52 UTC checkpoint, both exact-source jobs were still building the matching wxWidgets 3.4.0 development packages. That was an intermediate status snapshot and is superseded by the completed exact-source run documented below. PR #172 remains the follow-up for an explicit post-Update geometry assertion; its current exact run is still in progress at the live-editor stage.

PR [#144](https://github.com/Uhrendoktor/kicad-unstable-api/pull/144) shares the same exact-source smoke harness and remains gated behind #149. Its earlier failed live run did not exercise the C++ parent-lifecycle acceptance because it stopped before KUA initialization under the old wx build/runtime mismatch; the current AUI failure still prevents the later paired lifecycle and shutdown gates from being accepted.

**Conclusion at the 09:52 UTC checkpoint:** the original DEFAULT-after-CENTER failure was localized to native `DefaultPane()` no-op semantics for a position-1 center pane. The temporary-coordinate implementation was then added and subsequently validated in both editors, as recorded below. This intermediate checkpoint is retained to preserve the investigation history.


### Final exact-source validation — temporary-coordinate AUI fix accepted (2026-12-25)

PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) merged to `main` as [`fa8919f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fa8919f391e75b162e017cca8a0251e0f306c3d5). Its terminal exact PR run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed the complete matching wxWidgets 3.4 build/runtime gate and live-editor acceptance:

- The matching wxWidgets 3.4.0 development packages were built from the KiCad PPA source and installed beside the exact pinned KiCad nightly runtime.
- The wx metadata exporter, runtime ABI parity checks, original packaged Eeschema/PCB KIFACE import preflight, both production proxy builds and the wxWidgets 3.2-only import guard passed.
- The live smoke extension built and linked to wxWidgets 3.4.
- The full Eeschema and PCB Editor smoke ran; both native diagnostic records passed validation.
- Both editors completed graceful top-level window close and KIFACE shutdown. Eeschema's Symbol Editor root destruction and observer invalidation also passed.
- Ubuntu, Windows and macOS adapter/ABI/installer jobs and headless Sway graceful-close integration passed.

The retained [exact-run artifact #17841875188](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557/artifacts/17841875188) contains the detailed AUI records for both editors. Both report the same transition:

```text
aui_center_before=0,0,1,0,4,0,0,1
aui_default_after=0,1,1,1,4,0,0,1
default=1
advanced=1
```

The tuple is toolbar, caption, border, close-button, direction, layer, row, position. The three DEFAULT-visible flags were applied while toolbar remained false, and the post-`Update()` center geometry was preserved at direction=4, layer=0, row=0, position=1. The native preset, manager-update, details-read and native-state-read return codes were all positive. Both editors emitted `aui_ops=1`; diagnostic validation and graceful KIFACE shutdown passed.

**Conclusion:** the temporary-coordinate implementation is live-validated on the pinned wxWidgets 3.4 runtime and is merged. This supersedes the earlier candidate/pending wording above.

### Follow-up regression assertion — PR #172

PR [#172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172) carries the same implementation and adds an explicit live-smoke invariant requiring the post-`Update()` center direction/layer/row/position to equal the captured pre-DEFAULT geometry, in addition to the expected flags and positive return codes. The merged #149 artifact already demonstrates those values in both editors. PR #172 remains a separate test-hardening follow-up; at the latest checkpoint its exact-source run [#51765312837](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51765312837) had reached the real Eeschema/PCB smoke stage, but was not yet terminal. Its base still referenced the now-closed #149 branch and must be retargeted to `main` before it can be merged. Do not treat the in-progress stricter run as a separate implementation acceptance.

The Windows/macOS production proxy module build/load/signing gap remains open and is not changed by this Linux exact-source acceptance.

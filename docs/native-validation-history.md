# Native validation history and current evidence

This document records dated validation evidence for KUA's native API. The opening entries preserve
early pull-request-level narratives for the window, notebook, AUI and menu binding slices; later
sections record subsequent production-build and live-editor results, including current accepted
regressions and outstanding probes.

It is an evidence archive, not the source of truth for implementation status. Use the
[API capability catalogue](api-capability-catalog.md) for the latest status of each operation and
the [native integration gates](native-integration-gates.md) for remaining acceptance boundaries.
For any capability, consult its linked current PR and workflow run rather than relying on an
older validation entry.

### 2027-01-01 — stock KiCad runtime for native extensions

[PR #568](https://github.com/Uhrendoktor/kicad-unstable-api/pull/568) moved renderer and schematic services into the two KUA proxies.
[Run 53069711702](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/53069711702) used
[KUA 2ccba0ce](https://github.com/Uhrendoktor/kicad-unstable-api/commit/2ccba0ce48cd44cd08e73ec073909f7deb698f7d)
and [Blocks 80ba3337](https://github.com/Uhrendoktor/kicad-blocks/commit/80ba33374d84ff59c5e93ca57672628ea56082c8)
on the official Ubuntu 26.04 amd64 nightly package `202612241626+984d9ebb91~194~ubuntu26.04.1`.
The [production pair](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/53069711702/artifacts/18373162309)
passed both live-editor smoke tests, including all four native preview kinds, with the test driver removed.
The job compared the original editor modules byte for byte before installation and after cleanup.

A separate Eeschema test proxy with a tool driver exercised the [Blocks workflows](https://github.com/Uhrendoktor/kicad-blocks/blob/main/docs/visual-evidence.md)
on the same stock package under Xvfb. It invoked the registered Properties action,
checked both interactive pin pages, tested selection, cancellation, placement and Undo,
and verified targeted Symbol Editor changes through save and publication.
The native proxy implementation is shared with the production pair.
The installer and preview consumer manifests subsequently advanced to 0.1.4
to trigger an upgrade from 0.1.3. Other KiCad builds, platforms and physical desktop input remain separate checks.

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



## Current wxWidgets 3.4 candidate — AUI DEFAULT preset acceptance passed (2026-12-25)

This section records the current pinned KiCad source/package validation separately from the older historical AUI success above. The older smoke used KiCad source `b7066f886375b186ca8fa469de3a6382f6bba400` and wxWidgets 3.2; it does **not** establish compatibility with the current wxWidgets 3.4 runtime. The current 3.4 AUI behavior is now accepted for the pinned Linux production runtime by exact paired-editor run #51764848557.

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

### Earlier exact-source failure: Eeschema AUI DEFAULT preset after CENTER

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

These source semantics explain the temporary-coordinate compatibility sequence merged in PR #149. The successful paired live-editor run below now confirms that its DEFAULT flags and restored geometry survive the manager Update:

1. Capture the pane's current flags and dock coordinates.
2. Only when its direction is center, save its coordinates and temporarily set layer/row/position to (0,0,0) using the direct coordinate setters.
3. Call native `DefaultPane()` once.
4. Restore the saved layer/row/position using the direct coordinate setters, without manually writing the wx flag bitmask.
5. Call `wxAuiManager::Update()`, then read the native pane state and KUA copied details again.

The fluent-setter workaround in [PR #163](https://github.com/Uhrendoktor/kicad-unstable-api/pull/163) was closed without merge: the exact source audit showed those setters use the same guarded `SetFlag()/IsValid()` path and cannot repair the position-1 center-pane no-op. The merged temporary-coordinate implementation retains native DEFAULT semantics rather than hand-writing flag bits.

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

### Accepted implementation and final exact-source validation

PR [#149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149), head `83525ae4086f82c4b72c6ddcfe7c0e4ec7b5fd7b`, merged the temporary-coordinate implementation as [`fa8919f391e75b162e017cca8a0251e0f306c3d5`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fa8919f391e75b162e017cca8a0251e0f306c3d5).

The wrapper saves the center pane's dock layer/row/position, temporarily sets those coordinates to (0,0,0), calls native `wxAuiPaneInfo::DefaultPane()`, then restores the saved coordinates before the caller's existing manager Update. It does not hand-write wxWidgets flag bits or replace native `DefaultPane()` semantics.

Exact-source PR run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) on KiCad source `984d9ebb915cfca766b15527c391174a8afaab23` and package `202612241626+984d9ebb91~194~ubuntu26.04.1` is terminal success. Both Eeschema and PCB Editor produced the same measured transition:

| Editor | CENTER before DEFAULT | DEFAULT after manager Update | DEFAULT | Advanced | AUI ops |
|---|---|---|---:|---:|---:|
| Eeschema | `0,0,1,0,4,0,0,1` | `0,1,1,1,4,0,0,1` | 1 | 1 | 1 |
| PCB Editor | `0,0,1,0,4,0,0,1` | `0,1,1,1,4,0,0,1` | 1 | 1 | 1 |

The eight tuple fields are toolbar, caption-visible, pane-border, close-button, dock direction, layer, row and position. The result confirms that the DEFAULT flags changed from toolbar=false/caption=false/border=true/close=false to toolbar=false/caption=true/border=true/close=true, while the manager-normalized center coordinates remained direction=4, layer=0, row=0, position=1. The raw CENTER and DEFAULT operation/update/details/native-state reads all returned positive values.

The same run also passed:
- matching wxWidgets 3.4 development build and runtime/metadata parity;
- original packaged KIFACE import preflight;
- both production KIFACE proxy builds and wx 3.2-only import rejection;
- live smoke-extension build and wx 3.4 runtime-link assertion;
- paired Eeschema and PCB Editor native smoke;
- native diagnostics validation and graceful KIFACE shutdown in both editors;
- Ubuntu/Windows/macOS adapter/ABI/installer matrix and Sway graceful-close integration.

The exact run uploaded [artifact #17841875188](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557/artifacts/17841875188), which contains both editor extension logs with the raw AUI tuples and successful shutdown records. The follow-up post-merge main CI run [#51764840764](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764840764) is also terminal success.

PR [#163](https://github.com/Uhrendoktor/kicad-unstable-api/pull/163) was closed without merge because the fluent-setter implementation did not bypass the native validity guard. Do not reuse that candidate.

### Remaining AUI follow-up and related lifecycle work

PR [#172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172) carries the unique regression-test improvement that requires positive DEFAULT preset/update/details/native-state-read results, all four expected flags, and final center direction/layer/row/position equal to the pre-DEFAULT CENTER snapshot after manager `Update()`. The test passed in both live editors, including diagnostics and graceful shutdown, in exact-source run [#51765312837](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51765312837) on the pre-rebase head `f690b030c2e4a354e1e4b566e0b6869b96c7a599`.

The owner has since rebased the follow-up onto current `main` (`e3614aa83ca5f68c3c023e4fc07ea5d4bc885a93`), removing the already-merged AUI implementation hunk. The current PR head is `7218c466337077bcca6de106bd4a4185ef8b8b5c`; its only changed file is `tests/native/real_smoke_aui.cpp`. The final-head PR-event run [#51768647880](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51768647880) is active; at the 2026-12-25 10:15 UTC snapshot its Linux exact-source job was still installing prerequisites (step 5), while Ubuntu/Windows/macOS adapter/ABI and Sway checks were green. Treat the pre-rebase exact-source pass as validation of the unchanged assertion semantics, but leave the test-only PR open until the rebased head's PR-event run is terminal and green.


PR [#144](https://github.com/Uhrendoktor/kicad-unstable-api/pull/144) remains a separate C++ wxWidgets lifecycle test. Its branch still carries the older KiCad `ea19b03c` / wxWidgets 3.2 workflow pin and needs to rebase onto the accepted current main toolchain before its live lifecycle run is meaningful. The separate KIFACE-shutdown fallback path also needs a controlled test with a live parent/panel; the post-clear `active_panels=0` field alone does not prove that fallback path executed.

**Current conclusion:** The wxWidgets 3.4 AUI DEFAULT-after-CENTER implementation is accepted for the pinned Linux production runtime: both live editors, diagnostics and graceful KIFACE shutdown passed on the exact candidate package/source. This does not close the separate native Windows/macOS full production-proxy build/load/signing gate, nor the other outstanding KiCad binding capabilities tracked in root issue #3.


## Shared-screen item resolver and explicit AUI geometry regression — final current-main acceptance (2026-12-25)

### Full KIID_PATH document-item resolver

PR [#143](https://github.com/Uhrendoktor/kicad-unstable-api/pull/143) merged as [`6df0fafdfd9b199b79a00ce5ad900227b13c97b0`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/6df0fafdfd9b199b79a00ce5ad900227b13c97b0). Exact-source run [#51767922684](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684) passed on the pinned KiCad `984d9ebb915cfca766b15527c391174a8afaab23` / wxWidgets 3.4.0 build.

The seven-path shared-screen fixture exercises the new KUA resolver itself, not only the independent upstream navigation control. It reports:
- `path_count=7`, `shared_child_paths=2`, `nested_child_paths=4`;
- `shared_screen=1`, `symbol=1`, `non_active_path=1`;
- `class=1`, `bounds=1` for the same symbol UUID queried through two distinct nested paths to one shared `SCH_SCREEN`;
- `not_found=1`, `invalid_path=1`, `read_only=1`.

The exact run passed Eeschema and PCB Editor smoke, diagnostics and graceful KIFACE shutdown, plus the Ubuntu/Windows/macOS adapter/ABI/installer matrix and Sway integration. Artifact [#17842323951](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684/artifacts/17842323951) contains the live path-control diagnostics. This closes the arbitrary-sheet-path item class/bounds lookup acceptance; explicit sheet navigation remains a separate unimplemented capability.

### AUI post-Update geometry assertion

PR [#172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172) merged as [`26d08809a18660bc3dbb50b50322d9ee6822ad83`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/26d08809a18660bc3dbb50b50322d9ee6822ad83). Exact-source run [#51768647880](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51768647880) on the rebased current-main head passed in both editors. The test verifies both the four DEFAULT flags and that the post-Update center direction/layer/row/position exactly equal the CENTER-before snapshot:
- CENTER-before: `0,0,1,0,4,0,0,1`;
- DEFAULT-after manager Update: `0,1,1,1,4,0,0,1`;
- native CENTER and DEFAULT operation/update/details/state reads all returned success; `default=1`, `advanced=1`, `aui_ops=1`.

This is test-only hardening on top of the accepted PR #149 implementation. It passed paired Eeschema/PCB smoke, native diagnostics and graceful KIFACE shutdown, and the complete portable validation matrix.

### Historical C++ wxWidgets parent lifecycle attempt — superseded by PR #195

PR [#144](https://github.com/Uhrendoktor/kicad-unstable-api/pull/144) was an early attempt to validate the borrowed-parent C++ wxWidgets lifecycle on the KiCad/wxWidgets 3.4 build baseline. Its exact run [#51770257276](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51770257276) is retained here as a **historical failed attempt**: matching wxWidgets setup, source metadata, KIFACE preflight, production proxy builds and wxWidgets 3.2-only import rejection passed, but the smoke extension failed to compile at `examples/cpp/wx_panel_extension.cpp:288` because `std::unordered_map::erase(iterator)` returns an iterator rather than an integer. That attempt never reached live-editor lifecycle validation.

This predecessor failure was superseded by [PR #195](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195). Its earlier exact-source run [#51801880167](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51801880167) on head `f887dd1acae8eaa8406a08be7529e20d5dfdd76d` passed both production proxy builds, wxWidgets import validation, live Eeschema/PCB C++ panel/button lifecycle, borrowed-parent teardown, the pre-close fallback Destroy()/weakref probe, native diagnostics and graceful KIFACE shutdown. PR #195 then advanced to tested head `d285b31f230a4f0e730b853993e284aa7a1d38e3`; exact-source run [#51805407024](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51805407024) on that head is terminal success across Ubuntu, Windows, macOS, Sway and exact-source. Both production proxies compiled; the C++ lifecycle example loaded in Eeschema and PCB Editor; panel/button interaction, borrowed-parent teardown, fallback Destroy()/weakref checks while the host parent remained live, diagnostics and graceful KIFACE shutdown passed. Eeschema Symbol Editor lifecycle records also passed. This result is valid for tested head `d285b31` only; it does not validate any later branch head. At the original validation snapshot, PR #195 targeted base `00acabd609f4c4f72eee8698df0c6c528fe519b0`, while `main` was at `2be094d37abe8d290fced1a5dfb6f9ad5fbb9cc3`. A follow-up status check on 2026-12-25 confirms PR #195 remains open with the same base commit and tested head `d285b31f230a4f0e730b853993e284aa7a1d38e3`, while current `main` has advanced to `3064d37e82f4afd1e75d2e8a2b03598053b879e0`. The successful [PR-event run #51805407024](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51805407024) therefore validates that recorded head, not integration against current `main`. Before merge, the owner-maintained feature branch must synchronize with current `main` and rerun the full PR and exact-source gates on its final head; this documentation update does not modify that branch. The original #144 compiler failure remains historical and is not an outstanding current gate.

At the time of the PR #144 attempt, the missing acceptance conditions were an observed `wxWindow::Destroy()` result, a deferred `wxWeakRef<wxPanel>`-null check, and a synthetic fallback parent liveness check kept distinct from the borrowed editor parent. Those conditions were subsequently implemented and exercised by PR #195 as documented above. The portable checks from the failed #144 attempt did not compensate for its missing compile/live-editor result.


## C11 child-panel shutdown ordering and cross-probe source audit — 2026-12-25

### C11 sample lifecycle correction

PR [#270](https://github.com/Uhrendoktor/kicad-unstable-api/pull/270) merged as
[`e98d627444d9246727796d8d87f03c0c4b4568c3`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/e98d627444d9246727796d8d87f03c0c4b4568c3).
It corrects the shutdown ordering in the C11 `notebook-pages`, `sizer-layout`
and `window-controls` examples:

- Normal `on_editor_reset` calls the shared `destroy_panel()` path while the
  editor window API is still available. That path unregisters the window
  observer before destroying the extension-owned panel.
- The editor-root `KUA_UI_WINDOW_DESTROYING` callback invalidates only the
  copied observer/panel handle fields for that root. It does not call another
  KUA UI function on a window already in destruction.
- Final `shutdown_extension` clears extension-local state only. It does not
  attempt panel destruction, unobserve, or any other KUA UI operation after
  normal callbacks have been disabled.

The new
`tests/test_c11_sample_shutdown_lifecycle.py` (retired source-inspection test; coverage is now compiled in `tests/native/test_c11_sample_lifecycle.cpp`)
checks all three samples for this ordering, the reset/frame-destroy/shutdown
split, observer registration before panel creation, and matching README
lifecycle documentation.

Final-head PR run
[#51832423125](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51832423125)
passed on PR head `c8296fc58fd5732662ca96f985f8a8c665bd10a0`. The Ubuntu,
Windows and macOS jobs each passed the pinned changed-range formatter,
KIFACE-vtable check, configure/build, adapter/ABI checks and installer tests;
the Ubuntu job log records 219 Python tests passing. The Sway graceful-close
and plugin test job also passed. The exact-source KiCad nightly/live-editor
job was **skipped by scope**. Post-merge main run
[#51832653726](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51832653726)
passed the Ubuntu/Windows/macOS, Sway and cleanup jobs; exact-source and
standalone formatting were likewise skipped for the example-only merge.

**Evidence boundary:** this validates the portable sample lifecycle contract
and its regression checks. It is not a new KUA ABI capability and does not
prove that these three example modules were loaded or exercised in a pinned
production Eeschema/PCB Editor run.

### Cross-probe transport source audit

PR [#271](https://github.com/Uhrendoktor/kicad-unstable-api/pull/271)
merged its source-only re-verification in
[`e375be14fd3829e442e452834941db66ed14254e`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/e375be14fd3829e442e452834941db66ed14254e).
The current contract and source references are in the
[native cross-probe proposal](native-integration-boundaries.md#native-cross-probe-and-net-highlight-boundary).

The audit distinguishes transport/request success from remote highlight
application: the standalone client checks the outer API response status, while
the project-manager KIWAY mail path does not return the receiving handler's
typed status to the sender. The native one-net highlight/empty-clear proposal
therefore describes transport-level success only. No KUA cross-probe operation
or paired live-editor acceptance is claimed by this documentation merge.

A subsequent upstream source-tip check found KiCad master at
[`f1071ac5732b8f95982ed0d2360ede483bc5fa6c`](https://github.com/KiCad/kicad-source-mirror/commit/f1071ac5732b8f95982ed0d2360ede483bc5fa6c),
one commit beyond the `0ddb26684c89ade26b0667bcb0920ddc01bd20d7` tip used
by PR #271. The one-commit comparison
[0ddb266...f1071ac](https://github.com/KiCad/kicad-source-mirror/compare/0ddb26684c89ade26b0667bcb0920ddc01bd20d7...f1071ac5732b8f95982ed0d2360ede483bc5fa6c)
contains six files, all in PCB generator/board-commit cleanup and QA. It
does not touch the cross-probe senders, receivers, generated protobuf schema
or cross-probe client. The PR #271 transport-result conclusions are therefore
unchanged by this upstream delta.

**Evidence boundary:** the latest-master check is source-only. The accepted
KUA production build pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; no newer KiCad source was built
or run as part of this audit. PR #145 remains the owner-controlled implementation
and paired live-editor validation path.

## Menu example ownership and popup lifecycle — 2026-12-25

### Temporary menu append cleanup

PR [#286](https://github.com/Uhrendoktor/kicad-unstable-api/pull/286) merged as
[`60db9e2f420da290d84fbf73189ee3d12bbec40b`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/60db9e2f420da290d84fbf73189ee3d12bbec40b).
It makes the selection-framing C11 example retain the temporary appended menu's
handle, owner menu bar and saved index through cleanup. If removal or destruction
fails, the frame watch is kept so reset/destruction can retry; the window observer
is not unregistered before the menu is reclaimed. Its regression tests assert
that the watch retains ownership until cleanup completes.

Final PR-event run
[#51837659875](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51837659875)
passed Ubuntu, Windows, macOS and Sway. The post-merge main run
[#51837850768](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51837850768)
also passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source KiCad/live-editor
and standalone formatting jobs skipped for the C11 example scope; the PR-event
matrix validated the changed example/tests and the pinned formatter where
applicable.

### Nested popup callback and deferred teardown

PR [#287](https://github.com/Uhrendoktor/kicad-unstable-api/pull/287) merged as
[`d5539d79889a77defb77fc4c975a2844f7b25c1e`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/d5539d79889a77defb77fc4c975a2844f7b25c1e).
The C11 menu-popup/replace example now stores the detached popup handle in its
frame-scoped watch before entering the native nested popup loop. If the root
frame is destroyed during that loop, its `DESTROYING` observer clears the
watch; when the popup call returns, the command callback checks the watch's
active state and generation before making any further host API call.

If editor reset is delivered inside the nested loop, the extension marks reset
pending and queues cleanup with `post_to_gui`. The host implementation in
`src/kiface_proxy.cpp::post_to_gui` uses `wxTheApp->CallAfter()`, so teardown
runs only after the current menu command callback has unwound. A generation-
tagged deferred context and a reserved watch slot prevent a stale queued cleanup
from acting on a later editor watch that reuses the same slot. Regression tests
cover reset during the nested popup, frame destruction before popup return and
slot reuse before deferred callback delivery.

Final PR-event run
[#51838264024](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838264024)
passed Ubuntu, Windows, macOS and Sway. The C source's pinned formatter check
passed on the immediately preceding implementation head
[#51838097177](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838097177);
the final run contains the test-helper pointer-return correction. Post-merge
main run [#51838514034](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838514034)
passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source/live-editor smoke
and separate formatting skipped by scope.

**Evidence boundary:** these PRs validate portable example ownership and callback
lifecycle contracts; they do not prove the modules were loaded or the popup was
interactively exercised in a pinned production Eeschema/PCB Editor run. No KUA
ABI operation or native capability status changed.

### Current-master source audits: PCB transaction and Symbol Editor dispatch

PR [#285](https://github.com/Uhrendoktor/kicad-unstable-api/pull/285) updated
`docs/native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary` against KiCad source mirror
`e3efa3e925e51ac46897204142e0c7146b124539`. It found that the latest field/URL
delta does not change `BOARD_COMMIT::Push()` generator cleanup or the native
transaction boundary. The audit remains source-only: KUA still needs a
KiCad-owned, in-process, frame/document transaction service rather than direct
construction of editor-private commit classes. Final PR-event run
[#51838047526](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838047526)
passed Ubuntu, Windows, macOS and Sway; exact-source/standalone-format skipped.

PR [#292](https://github.com/Uhrendoktor/kicad-unstable-api/pull/292) updated
`docs/native-integration-boundaries.md#native-symbol-editor-lifecycle-integration` against the same current KiCad master.
The live Symbol Editor handler remains registered with the process-wide socket
API server; Eeschema's KIFACE `HandleApiRequest()` still selects the primary
`FRAME_SCH` path or headless open handler, not `m_openSymbolHandler`. The
typed Symbol Editor requests therefore still need a KiCad-owned in-process
service that selects the exact live player and marshals to its GUI thread. This
is a source-only audit, not a KUA operation or runtime acceptance. PR-event run
[#51837974352](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51837974352)
passed Ubuntu, Windows, macOS and Sway; exact-source/standalone-format skipped.

Current main after these integrations is
`1a0ec938a1f0fdef05bba3b678297677f6488dcf`; post-merge run
[#51845033710](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51845033710)
passed Ubuntu, Windows, macOS, Sway and cleanup.

## C++ selection mutators and borrowed-window handle example (#296)

PR [#296](https://github.com/Uhrendoktor/kicad-unstable-api/pull/296) merged as
[`1a0ec93`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/1a0ec938a1f0fdef05bba3b678297677f6488dcf).
It adds `examples/cpp/selection-window-api`, which demonstrates the two selection
mutators using a copied full item identity and round-trips an extension-owned
`wxWindow*` through `ui_window_get_handle`/`ui_window_get_native_window`. The
sample keeps the editor root borrowed, tracks its owned child panel with
`wxWeakRef`, and invalidates local state on frame destruction.

The exact-source PR run
[#51842162595](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51842162595)
completed successfully against the pinned KiCad nightly
`984d9ebb915cfca766b15527c391174a8afaab23` and matching wxWidgets 3.4.0:
- The exact-source CMake graph generated the selection/window target using the
  exported wx build metadata.
- `[100%] Built target kua_cpp_selection_window_api` was recorded in the job log.
- The focused `test_example_builds_against_exact_source_wx_configuration_when_available`
  passed, and the complete Python suite reported **260 tests passed**.
- The same run compiled both production KIFACE proxies and completed the generic
  real Eeschema/PCB smoke, native diagnostics, graceful KIFACE shutdown and
  artifact upload.

The sample module itself was **not** staged or loaded in the live Eeschema/PCB
smoke; the artifact contains the generic smoke extension only. Therefore this
proves exact-source compilation and the generic host smoke, not interactive
acceptance of the new selection/window sample. Root issue #3 remains 67/75
checked with eight native/platform gates open; consumer issue #31 remains
33/59 checked with 26 open.

An independent source scan of all eight public capability tables now confirms
**188/188 operation-level `@example` or `@see` links**. The final three links
cover `ui_selection_set_item_selected`, `ui_selection_clear` and
`ui_window_get_handle`; this documentation inventory does not imply that every
public type/field has complete Doxygen prose or that the native APIs are
accepted for every use.

## Native preview renderer and ownership boundary — current KiCad master (`d51e9b`)

PR [#297](https://github.com/Uhrendoktor/kicad-unstable-api/pull/297) merged as
[`3594e50`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/3594e5077c64306fb72ccc83af33c64290a89d2b).
It refreshes [the native preview renderer proposal](native-ui-platform-audits.md#native-preview-renderer-and-ownership-boundary)
to KiCad source mirror master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`.
The accepted production source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; no KUA source pin changed.

The audit records 69 commits / 191 changed files between the accepted production pin
and current master, and three commits / 33 changed files since the preceding
`0ddb26684c89ade26b0667bcb0920ddc01bd20d7` audit. The newest commit after
`e3efa3e` changes only `pcbnew/generators/pcb_via_stack.h`; no preview-related
widget, panel, renderer, KIFACE factory or CMake source path changes in the
three-commit delta.

The only exported preview C++ seam remains `FOOTPRINT_PREVIEW_PANEL_BASE`.
It exposes native C++/wx/KiCad types and is not an extension ABI; a KUA adapter
must keep it inside the exact-build host and expose only opaque handles and
copied values. Symbol and schematic preview widgets remain internal to Eeschema
and require a KiCad-owned factory/service. This is a source-only boundary audit
for consumer issue #31 section 2; no KUA preview API, ABI, runtime behavior or
root #3 / consumer #31 acceptance checkbox changes.

PR-event run [#51847855288](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51847855288)
passed Ubuntu, Windows, macOS and Sway. Exact-source and standalone formatter
checks skipped because this PR changed only the audit document and its regression
test. Post-merge main run [#51848062214](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51848062214)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
and standalone formatting checks skipped for this documentation/test-only PR.

## Current-master sheet-navigation source audit and integration-index refresh — 2026-12-25

PR [#301](https://github.com/Uhrendoktor/kicad-unstable-api/pull/301) refreshed
`docs/native-integration-gates.md` against main `f56c3a0`, recalculating the
six owner-controlled implementation PR divergences and preserving the root and
consumer acceptance boundaries. Its PR-event run
[#51854162134](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854162134)
passed the applicable Sway graceful-close job. Adapter/ABI, exact-source and
formatting jobs were skipped by the docs-only path.

PR [#302](https://github.com/Uhrendoktor/kicad-unstable-api/pull/302) merged as
[`55840738e9ff8709543a35fbdefd23ada774da25`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/55840738e9ff8709543a35fbdefd23ada774da25).
It refreshes the sheet-navigation proposal from KiCad upstream master
`f1071ac5732b8f95982ed0d2360ede483bc5fa6c` to
`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The two-commit/27-path delta
does not touch the schematic API schemas, Eeschema navigation handlers or
resolver, KIWAY request path, or legacy navigation receiver. The prior source
conclusions remain current: KIAPI `FocusOnItems` changes the sheet only when a
valid item is supplied and then zoom-fits; its typed handler remains on the
separate API-server registry; the in-process KIFACE hook still has no path-only
route; and filename-based legacy mail remains ambiguous for repeated instances.
A KiCad-owned, frame-scoped, GUI-thread service accepting a canonical full
`KIID_PATH` and invoking native `SCH_ACTIONS::changeSheet` is still required.

PR-event run
[#51854171232](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854171232)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51854347614](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854347614)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
and standalone formatting jobs skipped because this was a docs/test-only change.

PR [#300](https://github.com/Uhrendoktor/kicad-unstable-api/pull/300) remains
open but its source-audit prose duplicates the merged #302 update; it also has
a standalone regression test not present in #302. No action was taken on that
owner branch. The owner can port the test separately or close #300 as
superseded. Neither branch changes the KUA source pin, API/ABI, runtime, or
root/consumer checklist state.

Current main after the integrations is
`55840738e9ff8709543a35fbdefd23ada774da25`. The final post-merge run
[#51854347614](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854347614)
is terminal success on Ubuntu, Windows, macOS, Sway and cleanup.

## Current-master action dispatch, PCB transaction, cross-probe and GAL audits — 2026-12-25

PR [#304](https://github.com/Uhrendoktor/kicad-unstable-api/pull/304) merged as
[`fd2090fb7a51bee90e5d40284bf904da8616ef14`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fd2090fb7a51bee90e5d40284bf904da8616ef14).
It refreshes four source proposals against KiCad master
`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`, preserving the accepted KUA
production/runtime pin `984d9ebb915cfca766b15527c391174a8afaab23`.

- **Native action/interactive move dispatch:** board `RunAction` and
  `InteractiveMoveItems` remain in the socket/API-server handler path, not a
  stable KUA extension route. Eeschema does not gain a corresponding general
  action/move route in this delta. The in-process `KIFACE::HandleApiRequest`
  hook and `KIWAY::ProcessApiRequest` remain separate. KUA still needs a
  KiCad-owned frame-scoped GUI-thread dispatch service, with native tool and
  commit lifetime retained.
- **PCB transaction/generator cleanup:** the latest `d51e9b` commit adds
  `PCB_VIA_STACK::RequiresMembers()` in
  `pcbnew/generators/pcb_via_stack.h`. Native `BOARD_COMMIT::Push()`
  already removes generators requiring members when their final member is
  removed (unless they are in edit mode), including native selection
  bookkeeping. This does not expose `BOARD_COMMIT` or create a KUA transaction
  operation.
- **Cross-probe result semantics:** standalone `SendToFrame()` success still
  reports the outer API envelope, not necessarily
  `HighlightNetsResponse.status`. The project-manager `KIWAY::ExpressMail`
  route is synchronous on the default route but receiver handlers discard
  the typed result; no sender-visible acknowledgement of
  `CPS_DISABLED`, missing nets or application failure exists. The Eeschema
  receiver still reads only `net_name(0)`, while PCB iterates repeated net
  names.
- **GAL topmost picking:** the audited upstream delta does not change
  `VIEW::Query()`, renderer/scene ordering, per-item hidden state, layer
  order, clipping or editor selection-tool point-query paths. The ordinary
  `HIDDEN` bit and same-layer painter order remain unavailable through a
  public stable per-item query result. A KiCad-owned native view service is
  still required.

The PR added regression guards to the four corresponding proposal tests. Its
first PR-event run
[#51855786698](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51855786698)
failed two GAL test-harness assertions on all desktop platforms because their
literal expectations did not match the wording already present in the new
proposal section. The proposal text was correct; the owner aligned the two
test strings in the final head.

Corrected final-head PR-event run
[#51856102020](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51856102020)
passed Ubuntu, Windows, macOS and Sway; each desktop job ran **276 Python
tests**. Exact-source, standalone formatting and branch cleanup skipped by
the documentation/test-only scope. Post-merge main run
[#51856381258](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51856381258)
passed Ubuntu, Windows, macOS, Sway and cleanup; exact-source and standalone
formatting likewise skipped.

Current main after the merge is
`fd2090fb7a51bee90e5d40284bf904da8616ef14`. No KUA ABI/runtime, accepted
production pin, capability status, root #3 or consumer #31 checkbox changed.

PR [#300](https://github.com/Uhrendoktor/kicad-unstable-api/pull/300) was
closed by its owner as superseded by #302. Its unique regression test was not
ported; no change from that duplicate branch was merged.

## Current-master library-browser/provider source audit — 2026-12-25

PR [#306](https://github.com/Uhrendoktor/kicad-unstable-api/pull/306) merged as
[`815cf276368de17b5817e23595b93bf0308033fb`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/815cf276368de17b5817e23595b93bf0308033fb).
It refreshes `docs/native-ui-platform-audits.md#native-library-browser-integration-point` against KiCad master
`d51e9b12d9b4faa595033c7013ee7b1300b05f2f`; the accepted KUA production
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The upstream compare from `0ddb26684c89ade26b0667bcb0920ddc01bd20d7` to
`d51e9b` contains three commits / 33 changed paths, none touching the native
library tree/model adapters, library API handler/protobuf, Eeschema symbol
chooser/tree/preview, PCB footprint chooser/tree, or design-block chooser
provider sources. The library API handler continues to register
`GetLibraryItems`, `GetLibraryStatuses`, `ReloadLibrary` and
`GetItemsFromLibrary`; the design-block dispatcher registers native
library-table management operations. The protobuf `SearchLibraries` message
remains declared but has no `registerHandler<SearchLibraries>` and no handler
implementation. A message declaration is not a callable native command.

The exported `LIB_TREE_ITEM` remains a C++ metadata mix-in exposing native
C++ types; it does not own provider registration, model lifetime or provider
unregistration. The native `LIB_TREE_MODEL_ADAPTER`, `LIB_TREE`,
symbol/footprint chooser and design-block tree/chooser classes still lack an
extension-facing provider callback table. The separate footprint preview
base remains a C++ preview seam, not a provider registry.

KiCad must own an authoritative provider registry, chooser/search/tree
presentation, preview/action lifecycle and multi-provider/project/editor
cleanup. KUA may bridge this only with opaque handles and copied values once a
stable host-side provider contract exists. Do not equate library-table CRUD,
native IO-format plugins or configured-LIB_ID placement with extension-owned
browser-provider registration.

PR-event run
[#51857057118](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51857057118)
passed Ubuntu, Windows, macOS and Sway after retrying a Windows-only HTTP 503
from `verify_kiface_abi.py` (the pinned source fetch had returned
`Backend.max_conn reached`; the retry completed ABI verification, CMake
build, adapter checks and 281 Python tests). No proposal or implementation
change was made to address the transient 503. Post-merge main run
[#51857775513](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51857775513)
passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source and standalone
formatting jobs skipped by the docs/test-only scope.

This audit remains consumer scope #31 section 7, not a root #3 capability
gate. It adds no KUA operation/ABI/runtime and changes no root or consumer
acceptance checkbox. Current main is
`815cf276368de17b5817e23595b93bf0308033fb`.

## Supervisor integration-index refresh after library-browser provider audit — 2026-12-25

PR [#307](https://github.com/Uhrendoktor/kicad-unstable-api/pull/307) merged as
[`978536ff881356981b790ea0026b462138f4e5a2`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/978536ff881356981b790ea0026b462138f4e5a2).
It refreshes the mainline baseline and six owner-PR divergence counts in
`docs/native-integration-gates.md`, and records the #306 library-browser
provider source audit in this history page.

PR-event run
[#51859052811](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51859052811)
passed Ubuntu, Windows, macOS and Sway. Exact-source and standalone formatting
skipped by docs-only scope. Post-merge main run
[#51859322341](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51859322341)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. No ABI/runtime,
source pin, capability status, root issue #3 or consumer issue #31 checkbox
changed.

Current main after the refresh is
`978536ff881356981b790ea0026b462138f4e5a2`. Open owner implementation
comparisons were refreshed as #195 36/59, #201 62/60, #223 1/39, #138
32/147, #145 3/143 and #139 85/147 (ahead/behind). The library-browser
provider requirement remains consumer scope #31 section 7, not a root #3
capability operation.


## Current-master GAL/collision and Windows/macOS source audits — 2026-12-25

PR [#310](https://github.com/Uhrendoktor/kicad-unstable-api/pull/310) merged as
[`2330ededff0ab6977a5683fcb1041138fb67e289`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/2330ededff0ab6977a5683fcb1041138fb67e289).
It refreshes the GAL hit-test proposal against KiCad source-mirror master
`c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`, five commits / 14 changed paths
after `d51e9b`. The upstream delta adds `CheckItemCollisions` plus DRC geometry
classification/enumeration in PCB API code; it does not change GAL view,
renderer or point-selection sources. The new command has no cursor/screen
point or viewport context. Its model-level `PCB_FIELD::IsVisible()` filter
does not reveal private `VIEW_ITEM_DATA::HIDDEN` state, clipping/viewport
visibility or same-layer painter order. The GAL hit-test service therefore
remains a KiCad-owned upstream dependency; no KUA operation or runtime
capability is added.

PR-event run
[#51860345046](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860345046)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51860489255](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860489255)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting skipped because this was a docs/test-only
change.

PR [#311](https://github.com/Uhrendoktor/kicad-unstable-api/pull/311) merged
as [`c4f84dab4a646464c251ce778878131cbd6cece3`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/c4f84dab4a646464c251ce778878131cbd6cece3).
It refreshes the Windows/macOS production-validation audit against the same
KiCad master `c00f0ef`, while preserving the accepted KUA production/runtime
pin `984d9ebb915cfca766b15527c391174a8afaab23`. The five-commit/14-path
delta adds the PCB collision translation unit to the PCB target but does not
change Windows/macOS CI runner definitions, wxWidgets finding, signing,
KIFACE routing or the Eeschema/GAL CMake target boundaries. It also records
the post-pin MSVC fix adding `#include <footprint.h>` to
`pcbnew/api/footprint_context.cpp`; a build at the older accepted pin must
test that translation unit without silently mixing in later upstream source.
The full Windows/macOS native production-proxy build, binary audit, editor
load and live smoke remain outstanding; the source audit is not platform
acceptance.

PR-event run
[#51860479284](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860479284)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51860646282](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860646282)
passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source smoke and
standalone formatting skipped by docs/test-only scope.

## Supervisor integration-index refresh against main c4f84da — 2026-12-25

The integration index was refreshed from main `978536f` to
`c4f84dab4a646464c251ce778878131cbd6cece3`, recording PRs #310 and #311
and recalculating the six owner-controlled PR divergence counts. This update
changes documentation only; it does not alter ABI/runtime or any acceptance
checkbox. Root issue #3 remains 67/75 checked (8 open), and consumer issue
#31 remains 33/59 checked (26 open).

Owner PR ahead/behind counts against main `c4f84da` are: #195 36/63,
#201 62/64, #223 1/43, #138 32/151, #145 3/147 and #139 85/151. Their
branches and the shared native-loader workflow remain owner-controlled.


## Canvas-event Doxygen comment cleanup (#309) — 2026-12-25

PR [#309](https://github.com/Uhrendoktor/kicad-unstable-api/pull/309)
merged as
[`982cfcb`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/982cfcbda824635993ef5adafe66877a681d86ac).
It removed an orphaned Doxygen block that described a nonexistent
`KUA_UiCanvasInputEvent::size` member and added
`tests/test_canvas_input_event_documentation.py`. The regression verifies the
12 actual event-snapshot fields, declaration order, and one directly attached
Doxygen `@brief` comment per field. No field, struct size, layout, or ABI
member was added or changed.

Final PR-event run
[#51860251617](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860251617)
passed Ubuntu, Windows, macOS and Sway; the desktop suites passed 282 Python
tests with one pre-existing skip. The subsequent successful mainline run
[#51860489255](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860489255)
is a descendant containing the #309 merge (and the following #310 source
audit merge); it passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup.
Exact-source and standalone-formatting jobs were skipped for these docs/test-only
changes. This improves header-documentation correctness without changing the
public API/ABI, runtime behavior, or any root #3 / consumer #31 acceptance gate.


## Public callback and ABI type documentation coverage — 2026-12-25

Current main after the documentation-coverage and integration-index updates is
`f7d180bd392af152a5c501d845956a32f356bd32`. These merges improve public
contract documentation and regression enforcement only; they add no KUA
operation, ABI layout, native runtime behavior or acceptance checkbox.

### Callback typedef contracts (#314)

PR [#314](https://github.com/Uhrendoktor/kicad-unstable-api/pull/314)
merged as
[`88a8baa`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/88a8baa33927b8719a0954a30903ba9720875ecf).
It adds direct buildable-example links and parameter/return documentation to
the GUI-dispatch, window-observer, selection-observer, canvas-input and module
entry-point callback typedefs; clarifies that the selection callback returns
no value and receives sampled/coalesced snapshots rather than individual
TOOL_MANAGER messages; and adds
`tests/test_public_callback_documentation.py` for all seven public callback
typedefs. The final PR-event run
[#51861169265](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861169265)
passed Ubuntu, Windows, macOS and Sway; the desktop suites passed **292 Python
tests**. The successful post-merge descendant main run
[#51861462281](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861462281)
passed Ubuntu, Windows, macOS, Sway and cleanup.

### Canvas event documentation cross-reference correction (#315)

PR [#315](https://github.com/Uhrendoktor/kicad-unstable-api/pull/315)
merged as
[`30fd9a6`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/30fd9a6161cab72440850ad22070cff200a9cd55).
It carries forward the unique PR #309 validation-history entry for removing
the orphaned `KUA_UiCanvasInputEvent::size` Doxygen block and the 12-field
regression test, and corrects the native library-browser/provider cross-
reference to consumer issue #31 section 7. The previous overlap PR #312 was
closed as superseded after #313 had merged the #310/#311 source-audit refresh.

Final PR-event run
[#51861292640](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861292640)
passed Ubuntu, Windows, macOS and Sway; desktop suites passed **290 Python
tests**, with the Sway 65-test subset and graceful-close integration green.
Post-merge main run
[#51861462281](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861462281)
passed all applicable Ubuntu, Windows, macOS, Sway and cleanup jobs.

### Public ABI type and data-field comment coverage (#316)

PR [#316](https://github.com/Uhrendoktor/kicad-unstable-api/pull/316)
merged as
[`f7d180b`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/f7d180bd392af152a5c501d845956a32f356bd32).
It adds the standalone regression
`tests/test_public_abi_type_documentation.py` without modifying the public
header. The test enforces an attached Doxygen `@brief` on all **16 public
struct types / 94 fixed-layout data fields**, **16 named enums / 80 named
enumerator values**, the **one anonymous AUI flag enum / 18 values**, and the
two public ABI macros (`KUA_EXTENSION_ABI_V1` and the conditional
`KUA_EXTENSION_EXPORT` block).

The final PR-event run
[#51861660907](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861660907)
passed Ubuntu, Windows, macOS and Sway. The three new inventory tests are
explicitly `ok` in each desktop log; each desktop suite ran **295 Python
tests**. Sway passed the 65-test subset and graceful close. Post-merge main
run [#51861851868](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861851868)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
and standalone-format jobs skipped for test-only scope.

### Coverage boundary

The public-header documentation regression suite now has separate guards for
capability operation example/reference links (#298), the seven callback
typedef contracts (#314), canvas-event data-field attachment (#309), and the
public struct/data-field/enum/ABI-macro `@brief` inventory (#316). The 188/188
operation-link count and attached-comment inventories do **not** by themselves
prove that every type/field comment explains all semantic details such as
units, ownership, range, side effects and lifetime. Full-Doxygen semantic depth
for every public C and C++ declaration remains open in Issue #117.

Root issue #3 remains **67/75 checked (8 open)**; consumer issue #31 remains
**33/59 checked (26 open)**. These documentation/test-only merges change no
native capability or acceptance checkbox.


## Lifecycle descriptor examples and library-provider history reference correction — 2026-12-25

PR [#319](https://github.com/Uhrendoktor/kicad-unstable-api/pull/319)
merged its index refresh against main `f7d180b`, recording PRs #314–#316,
refreshing the six owner-controlled PR divergence counts and correcting the
current library-browser status row and source-proposal link to consumer issue
#31 section 7. The preview-renderer link remains correctly at section 2.
Two older validation-history paragraphs in the #306 audit and #307 index
refresh still contained the wrong section number; those historical references
are corrected in this update as well.

PR [#320](https://github.com/Uhrendoktor/kicad-unstable-api/pull/320)
merged as
[`24b7fff`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/24b7fff3858145cda224371a2d4b4a311615cb4f).
It adds buildable-example links to the four `KUA_ExtensionApi` lifecycle
callback fields (initialize, editor-window-created, editor-reset and shutdown)
and a regression test for callback names, return types, parameter ordering,
Doxygen contracts, example implementation and CMake registration. It changes
documentation and tests only; no ABI layout or runtime code changed. Final
PR-event run
[#51862363505](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862363505)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51862554702](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862554702)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting skipped for this docs/test-only change.

The current integration index baseline and owner-PR divergence counts are
refreshed against main
`a009e04be567860d310803251b3c120d3fa387ea`: #195 36/70, #201 62/71,
#223 1/50, #138 32/158, #145 3/154 and #139 85/158 (ahead/behind). Root issue
#3 remains 67/75 checked (8 open), and consumer issue #31 remains 33/59 checked
(26 open). No native capability, ABI/runtime or acceptance checkbox changes.


## PCB collision API-server boundary and current-main integration refresh — 2026-12-25

PR [#321](https://github.com/Uhrendoktor/kicad-unstable-api/pull/321) merged as
[`a009e04`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/a009e04be567860d310803251b3c120d3fa387ea).
It carries forward the PCB `CheckItemCollisions` source audit originally
proposed on PR #317, which was closed without merge after the owner moved the
work to #321. The audit is against KiCad source mirror master
`c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`, while the accepted KUA
production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

The typed command is registered on KiCad's board API-server handler map and
uses DRC/model geometry (`DRC_PROVIDER`, `GetEffectiveShape`, `DRC_RTREE`).
It is not registered in the PCB KIFACE in-process allow-list, which still
handles only `GenerateNetlistRequest` and `RelinkFootprintsRequest`. Its
collision distance/position is not cursor-point picking, rendered visibility,
viewport clipping or painter-order/topmost identity. This is source-only:
it adds no KUA operation, ABI/runtime or root/consumer acceptance.

PR-event run
[#51862709884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862709884)
passed Sway; the platform adapter/ABI, exact-source and standalone-format jobs
were skipped by the docs/test-only scope. Post-merge main run
[#51863087979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863087979)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting skipped for this docs/test-only merge.

Current main after the audit is
`a009e04be567860d310803251b3c120d3fa387ea`. Owner-controlled implementation
branch divergence against this main is #195 36/70, #201 62/71, #223 1/50,
#138 32/158, #145 3/154 and #139 85/158 (ahead/behind). Root issue #3 remains
67/75 checked (8 open); consumer issue #31 remains 33/59 checked (26 open).
No API, ABI/runtime or capability acceptance checkbox changed.


## DRC exclusion-marker source refresh and latest-main integration baseline — 2026-12-25

PR [#323](https://github.com/Uhrendoktor/kicad-unstable-api/pull/323)
merged as
[`36ea52b`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/36ea52b7d351a1f2db2255968e4efe33252168a5).
It re-verifies the native collision-query/action-dispatch source boundary from
KiCad master `c00f0ef` to `b720909` (five commits / nine changed paths).
The relevant DRC fix changes `PCB_MARKER::FromProto()` to restore every
repeated associated item UUID rather than reading only four fixed fields;
regression coverage verifies markers with more than four associations.

The intervening upstream changes do not modify the `CheckItemCollisions`
request/protobuf or handler, DRC geometry provider/R-tree, PCB KIFACE internal
allow-list, GAL renderer/visibility or point-selection collectors. The typed
collision query remains on the board API-server route, not a KUA extension
entry point; it still does not expose cursor-point picking, viewport visibility
or painter-order/topmost identity. This is a source-only audit, not a KUA
runtime change or live test of the newer KiCad revision.

Final PR-event run
[#51863618505](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863618505)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51863860181](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863860181)
passed Ubuntu, Windows, macOS, Sway and branch cleanup. Exact-source smoke and
standalone formatting skipped by docs/test-only scope.

Current main after the source audit is
`36ea52b7d351a1f2db2255968e4efe33252168a5`. Updated owner-controlled
implementation branch divergence is #195 36/71, #201 62/72, #223 1/51,
#138 32/159, #145 3/155 and #139 85/159 (ahead/behind). Root issue #3 remains
67/75 checked (8 open), and consumer issue #31 remains 33/59 checked
(26 open). No KUA capability or acceptance checkbox changed.


## Public API Doxygen payload guard — PR #324 — 2026-12-25

PR [#324](https://github.com/Uhrendoktor/kicad-unstable-api/pull/324)
merged as
[`1bf534f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/1bf534f0bcfdd716951917443d3927076a0043c3).
It extends `tests/test_api_documentation.py` so all **188 capability
operations** require nonempty explanatory payloads for `@brief`, each
`@param` and `@return` Doxygen tag, including multiline descriptions.
The accompanying source scan found 188 briefs, 634 parameter descriptions
and 188 return descriptions with no empty payloads.

PR-event run
[#51865048604](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51865048604)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51865311593](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51865311593)
reached terminal success.

This is a mechanical non-empty-documentation guard. It does **not** prove
that each operation's comment fully specifies units, ranges, nullability,
ownership/lifetime, thread/context, side effects, errors or shutdown
semantics. The broader semantic-depth gate in Issue #117 remains open.
There is no ABI, runtime, capability or root/consumer acceptance change.

## Sheet-navigation source re-verification — PR #325 — 2026-12-25

PR [#325](https://github.com/Uhrendoktor/kicad-unstable-api/pull/325)
merged as
[`8370557`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/8370557ebaeee173576b94ebe2755ae0538db73e).
The source-only audit compares KiCad source-mirror master
`d51e9b12d9b4faa595033c7013ee7b1300b05f2f` through
`b720909b6cf1e733af35e37b4d6fc0b513bb8731` (10 commits / 22 paths).
Those paths are limited to PCB API/collision/DRC, PCB calculator/toolbar and
3D-preview changes. No Eeschema sheet-hierarchy/navigation handler,
KIFACE/KIWAY dispatch route, legacy schematic mail receiver or TOOL_MANAGER
navigation source changed.

KIAPI `FocusOnItems` remains exact-path focus only when at least one valid
item is supplied, and it zoom-fits. It is not a path-only operation and
cannot navigate to an empty sheet. A KiCad-owned, frame-scoped, GUI-thread
bridge to the native `SCH_ACTIONS::changeSheet` transaction remains an
upstream dependency. The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; this audit does not claim a
build or live test of the newer KiCad revision.

Final PR-event run
[#51865609325](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51865609325)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51866264857](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51866264857)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. A later
duplicate post-merge attempt was cancelled during Sway dependency setup;
it is not counted as a pass and does not supersede the successful run.

The current-main integration index is refreshed against the exact parent
`8370557ebaeee173576b94ebe2755ae0538db73e`. Owner-controlled PR divergence
against that parent is #195 36/74, #201 62/75, #223 1/54, #138 32/162,
#145 3/158 and #139 85/162 (ahead/behind). Root issue #3 remains 67/75
checked (8 open); consumer issue #31 remains 33/59 checked (26 open).
No KUA API/runtime or root/consumer acceptance checkbox changed.


## GAL hit-test source re-verification — PR #326 — 2026-12-25

PR [#326](https://github.com/Uhrendoktor/kicad-unstable-api/pull/326)
merged as
[`6004b9f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/6004b9fb0b90fb36d86ba7f7dd36a0b948edc05c).
The source-only audit advances from KiCad source-mirror master
`c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` to
`b720909b6cf1e733af35e37b4d6fc0b513bb8731` (five commits / eight paths).
None of the changed paths touches GAL `VIEW::Query()`, renderer/draw-priority
implementation, or the Eeschema/PCB point-selection collectors.

The DRC marker fix in `PCB_MARKER::FromProto()` preserves the full repeated
protobuf item-KIID vector rather than restoring only four fixed positions.
The regression covers a marker with more than four associations. This repairs
DRC exclusion identity round-tripping; it does not expose rendered visibility,
cursor-point hit testing, viewport clipping or actual painter order. The
KiCad-owned visible/topmost GAL hit-test helper remains an upstream
dependency.

The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`. This is a source-only audit;
it does not claim that KUA has built or live-tested KiCad master `b720909`.
Final PR-event run
[#51866457385](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51866457385)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51866629329](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51866629329)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting skipped for this docs/test-only update.

The current-main integration index is refreshed against exact main parent
`dfc791c9cdbbf826446d62d79a5d3566b54047fc`. Owner-controlled PR divergence
against that parent is #195 36/76, #201 62/77, #223 1/56, #138 32/164,
#145 3/160 and #139 85/164 (ahead/behind). Root issue #3 remains 67/75
checked (8 open), and consumer issue #31 remains 33/59 checked
(26 open). No KUA API/runtime or root/consumer acceptance checkbox changed.


## Native GAL layer-ID contract correction — PR #327 — 2026-12-25

PR [#327](https://github.com/Uhrendoktor/kicad-unstable-api/pull/327)
merged as
[`3ca33ab`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/3ca33ab282d18df54912081185d466975f06234f).
It corrects the Doxygen and API-reference contract for
`ui_view_set_layer_visible` and `ui_view_set_layer_display_only`:
`layer` is a native GAL layer ID passed unchanged to
`KIGFX::VIEW::SetLayerVisible` / `SetLayerDisplayOnly`, not an AUI docking
layer index. The Boolean argument is exactly `0` or `1`; KiCad ignores
unknown native layer IDs. The reference now describes the native setter's
refresh and return semantics, and a focused regression checks both operation
contracts, adapter forwarding and reference rows.

Final PR-event run
[#51866882164](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51866882164)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51867060182](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867060182)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting skipped because this change is documentation
and regression coverage only. No runtime, ABI layout or acceptance checkbox
changed.

The supervisor integration index is refreshed against exact main parent
`3ca33ab282d18df54912081185d466975f06234f`. Owner-controlled PR divergence
against that parent is #195 36/77, #201 62/78, #223 1/57, #138 32/165,
#145 3/161 and #139 85/165 (ahead/behind). Root issue #3 remains 67/75
checked (8 open), and consumer issue #31 remains 33/59 checked
(26 open). No KUA capability or acceptance checkbox changed.


## Native preview renderer latest-master re-verification — PR #330 — 2026-12-26

PR [#330](https://github.com/Uhrendoktor/kicad-unstable-api/pull/330)
merged as
[`49af490`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/49af4903adc91b612e2271896bca83375a0c64e5).
It re-verifies the preview renderer/ownership proposal from KiCad source-mirror
master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f` to
`b720909b6cf1e733af35e37b4d6fc0b513bb8731` (10 commits / 22 changed paths).
The intervening Windows shell `IPreviewHandler` change renders a 3D model file
in a host-provided native HWND; the board 3D-rendering change corrects a
plug/Z-fighting condition. Neither adds a reusable Eeschema Symbol Editor
preview factory, schematic 2D preview panel or PCB footprint 2D preview
factory. Existing KiCad preview classes remain hidden/internal or C++-ABI
specific, and no KUA preview context, handle or C ABI is added. This remains
consumer issue #31 section 2, not a root #3 capability.

The accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`. PR-event run
[#51867023022](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867023022)
passed Ubuntu, Windows, macOS and Sway. Its immediate post-merge main run
[#51867448769](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867448769)
was cancelled after the subsequent #331 merge. Descendant main run
[#51868028703](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868028703)
later passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source smoke and
standalone formatting were skipped for this docs/test-only change. No KUA
preview capability or acceptance checkbox changed.

## Integration-gate index continuation — PR #331 — 2026-12-26

PR [#331](https://github.com/Uhrendoktor/kicad-unstable-api/pull/331)
merged as
[`94a1478`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/94a14784eafc56aefea9c944d6832d60768c0241).
It refreshes `docs/native-integration-gates.md` against exact parent
`3ca33ab282d18df54912081185d466975f06234f`, incorporates the #326 GAL
hit-test source audit and #327 native GAL layer-ID contract correction, and
recalculates the owner-controlled implementation-PR divergence table.
Final PR-event run
[#51867289586](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867289586)
and post-merge main run
[#51867456438](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867456438)
passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source KiCad smoke and
standalone formatting were skipped by path filtering for the docs/test-only
change. Root #3 remains 67/75 checked (8 open), consumer #31 remains 33/59
checked (26 open); no capability or acceptance checkbox changed.

## PCB transaction boundary latest-master re-verification — PR #328 — 2026-12-26

PR [#328](https://github.com/Uhrendoktor/kicad-unstable-api/pull/328)
merged as
[`7c363c6`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/7c363c63a3aff68c4201525fb62c956f0402cb34).
It re-verifies the native PCB transaction/commit boundary against KiCad
source-mirror master `b720909`. The `BOARD_COMMIT::Push()` generator cleanup
remains native and editor-owned, including via-stack member removal; the new
`CheckItemCollisions` command is a DRC/model-geometry query, not a PCB KIFACE
in-process transaction endpoint. A KiCad-owned frame/document transaction
service remains required; no KUA commit API is added.

Final-head PR-event run
[#51867396369](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867396369)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51867630510](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867630510)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
KiCad smoke and standalone formatting were skipped for the docs/test-only
change. Root #3 / consumer #31 transaction acceptance remains open.

## Native action/toolbar/transaction boundary latest-master re-verification — PR #334 — 2026-12-26

PR [#334](https://github.com/Uhrendoktor/kicad-unstable-api/pull/334)
merged as
[`0c91d42`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/0c91d42234186e9630d8284e2f549a24e9cf3d1d).
It re-verifies KiCad source-mirror master `d51e9b` to `b720909` (10 commits /
22 changed paths). `CheckItemCollisions` is registered only in the normal
board API-server handler map, not the PCB KIFACE in-process allow-list.
Removing Barcode from the default PCB toolbar is a layout edit, not an
extension toolbar-mutation service. TOOL_MANAGER dispatch, KIFACE/KIWAY
request routing, Eeschema/PCB internal allow-lists and commit implementation
files are unchanged by this delta. The in-process action/transaction bridge
therefore remains an upstream dependency.

Final PR-event run
[#51867676793](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867676793)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51867832215](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867832215)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
KiCad smoke and standalone formatting were skipped for the docs/test-only
change. No KUA ABI/runtime capability or root/consumer acceptance checkbox
changed.

## GAL coordinate conversion contract clarification — PR #332 — 2026-12-26

PR [#332](https://github.com/Uhrendoktor/kicad-unstable-api/pull/332)
merged as
[`66fe0d5`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/66fe0d5e0c49b140621feeed7c9c148fa6d0990b).
It clarifies `ui_view_to_world` and `ui_view_to_screen` direction and units:
screen-pixel input to world-IU output, and the inverse; exact `absolute`
values `0`/`1`; null/non-finite validation; and output preservation on error.
This is Doxygen/reference/test coverage only, not new runtime behavior or an
ABI change.

Final PR-event run
[#51867738960](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867738960)
passed Ubuntu, Windows, macOS and Sway. Post-merge main run
[#51868028703](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868028703)
passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
smoke and standalone formatting were skipped for this docs/test-only change.
No KUA ABI/runtime capability or root/consumer acceptance checkbox changed.


## Native GAL view contract documentation — PR #333 — 2026-12-26

PR [#333](https://github.com/Uhrendoktor/kicad-unstable-api/pull/333)
merged as
[`7e0a58c8c16bfaf2c4c185794baeda62fc007c4c`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/7e0a58c8c16bfaf2c4c185794baeda62fc007c4c).
It clarifies the native semantics of `ui_view_get_scale`,
`ui_view_get_center`, `ui_view_get_screen_pixel_size`,
`ui_view_get_viewport` and `ui_view_refresh`, including native units,
output buffer rules and refresh side effects. A focused regression checks
Doxygen, adapter and reference mappings. Final-head PR run
[#51868563080](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868563080)
passed Ubuntu, Windows, macOS and Sway. This documentation/test change adds no
new GAL capability; exact-source smoke and standalone formatter skipped by
path filters.

## Capability catalogue and integration-index synchronization — PR #335 — 2026-12-26

PR [#335](https://github.com/Uhrendoktor/kicad-unstable-api/pull/335)
merged as
[`cab51c9febc891f8ea3d2fe886c2b56fbb6f5de4`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/cab51c9febc891f8ea3d2fe886c2b56fbb6f5de4).
It corrects the native GAL layer-ID contract in the catalogue, carries forward
the #330 preview boundary audit, refreshes the integration-gate index and
validation history through #332/#334, and recalculates owner-branch divergence
against exact main `66fe0d5`. Final-head PR run
[#51868551340](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868551340)
passed Ubuntu, Windows, macOS and Sway. It changes no capability count or
root/consumer acceptance state.

## Symbol Editor dispatch boundary re-verification — PR #337 — 2026-12-26

PR [#337](https://github.com/Uhrendoktor/kicad-unstable-api/pull/337)
merged as
[`d9cbd9a014a076190637ec9d689b66b119101867`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/d9cbd9a014a076190637ec9d689b66b119101867).
The source-only audit compares KiCad master
`e3efa3e925e51ac46897204142e0c7146b124539` to
`b720909b6cf1e733af35e37b4d6fc0b513bb8731` (11 commits / 23 paths).
The KIFACE in-process hook remains on the primary Eeschema frame and does
not dispatch to a Symbol Editor player; `API_HANDLER_SYMBOL` remains on the
process-wide socket API server. A KiCad-owned frame-scoped, GUI-thread
service with player identity remains required. Corrected final-head PR run
[#51868689103](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868689103)
passed Ubuntu, Windows, macOS and Sway; post-merge main run
[#51868839470](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868839470)
passed Ubuntu, Windows, macOS, Sway and cleanup. No Symbol Editor API or
acceptance capability is claimed.

## Exact Eeschema sheet-instance navigation re-verification — PR #338 — 2026-12-26

PR [#338](https://github.com/Uhrendoktor/kicad-unstable-api/pull/338)
merged as
[`cac6e1aab2a37d978e0adfc87db428bfcdfa8e86`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/cac6e1aab2a37d978e0adfc87db428bfcdfa8e86).
The end-to-end source comparison from KiCad master
`f1071ac5732b8f95982ed0d2360ede483bc5fa6c` to
`b720909b6cf1e733af35e37b4d6fc0b513bb8731` contains 12 commits / 49 paths.
The nine Eeschema changes are field/property presentation paths; none touches
the navigation, schematic API handler, KIAPI/KIFACE/KIWAY route or
TOOL_MANAGER. `FocusOnItems` still requires a valid item on the target path
and zoom-fits its bounds; no path-only/empty-sheet in-process service exists.
The legacy `MAIL_SCH_NAVIGATE_TO_SHEET` receiver remains filename-first.
The corrected exact-head PR run
[#51868774525](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868774525)
passed Ubuntu, Windows, macOS and Sway; the push/Sway run
[#51868769975](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868769975)
passed. Post-merge main run
[#51869011259](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869011259)
passed Ubuntu, Windows, macOS, Sway and cleanup. This is source-only; the
navigation gate remains open.

## Cross-probe result and transport boundary re-verification — PR #340 — 2026-12-26

PR [#340](https://github.com/Uhrendoktor/kicad-unstable-api/pull/340)
merged as
[`30114e3aba400b4cf9da94a9b2a9a9cb40582bba`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/30114e3aba400b4cf9da94a9b2a9a9cb40582bba).
It re-verifies KiCad master `d51e9b` to `b720909` (10 commits / 22 paths).
None of the changed paths touches the cross-probe schema, senders/receivers,
standalone client, KIWAY route or KIFACE internal allow-list. The result
contract remains outer-envelope-only in standalone mode and synchronous but
result-less on the default project KIWAY route; Eeschema still reads only
`net_name(0)`, while PCB handles repeated names. Final-head PR run
[#51869142334](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869142334)
passed Ubuntu, Windows, macOS and Sway; push/Sway run
[#51869138517](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869138517)
passed. Post-merge main run
[#51869311583](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869311583)
passed Ubuntu, Windows, macOS, Sway and cleanup. This is source-only; no KUA
cross-probe API or runtime capability is claimed.

## Current-main integration index refresh — PR #341 — 2026-12-26

The integration-index branch was initially prepared against main
`30114e3aba400b4cf9da94a9b2a9a9cb40582bba`, then synchronized after PR #339
merged as `7f3c8af187ecfa7ae783ea83d1311a5847e86d16`. The current snapshot
includes source-only audits #338/#340, documentation/audit merges #333/#335/#337,
PR #339's Boolean-contract documentation, and the updated owner-branch
divergence figures. It changes no KUA capability or acceptance checkbox.
Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open).


## Explicit native wx Boolean flag contracts — PR #339 — 2026-12-26

PR [#339](https://github.com/Uhrendoktor/kicad-unstable-api/pull/339)
merged as
[`7f3c8af187ecfa7ae783ea83d1311a5847e86d16`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/7f3c8af187ecfa7ae783ea83d1311a5847e86d16).
It replaces generic Boolean wording with the exact native zero/nonzero mapping
for seven public operations: window show, checkbox state, window enable, menu
enable/check, AUI pane show and AUI perspective update. The regression checks
each public parameter description against the corresponding adapter call and
native method argument. Final-head PR run
[#51869309819](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869309819)
passed Ubuntu, Windows, macOS and Sway; push/Sway run
[#51869303483](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869303483)
passed. Post-merge main run
[#51869523274](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869523274)
passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source KiCad smoke and
standalone formatting were skipped for this docs/Python-test-only change. No
KUA runtime, ABI layout or acceptance checkbox changed.


## Post-merge validation and current-main integration-index correction — PR #341 — 2026-12-26

PR [#341](https://github.com/Uhrendoktor/kicad-unstable-api/pull/341)
merged as
[`26f3daccd06140ef9e143c25325bf02c1277ee44`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/26f3daccd06140ef9e143c25325bf02c1277ee44).
The final-head PR run
[#51869859809](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869859809)
passed Ubuntu, Windows, macOS and Sway. Its post-merge main run
[#51870035071](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870035071)
reached terminal success on Ubuntu, Windows, macOS, Sway and merged-branch
cleanup. Exact-source KiCad smoke and standalone C/C++ formatting were
skipped by path filters because the change modifies only integration
index/history Markdown.

The follow-up index cleanup labels the older `66fe0d5` and `30114e3`
divergence tables as historical, sets the current baseline to
`26f3dacc`, and records exact owner-branch divergence against that commit:
#195 36/89, #201 62/90, #223 1/69, #138 32/177, #145 3/173 and #139
85/177. The last branch remains the superseded duplicate of #201. No KUA
capability, ABI/runtime or root/consumer acceptance checkbox changed.

At this checkpoint PR #336 (non-finite GAL overlay rejection) remains separate
from the docs-only integration-index work. Its portable matrix/formatter is
green, but exact-source validation has not yet passed the matching wxWidgets
3.4 development build, production proxy compilation, paired live-editor smoke
or graceful-shutdown validation. No native acceptance is inferred from those
pending steps.


## Windows/macOS production-build boundary re-verification — PR #342 — 2026-12-26

PR [#342](https://github.com/Uhrendoktor/kicad-unstable-api/pull/342)
merged as
[`3d2f7692c4eebd8cbdc45eb3ab61efbb6e5f353f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/3d2f7692c4eebd8cbdc45eb3ab61efbb6e5f353f).
The source-only audit compares KiCad master `c00f0ef` to `b720909`
(5 commits / 8 paths), finding no changes to the platform CI runner,
toolchain, wxWidgets discovery, signing, KIFACE/CMake targets, KIWAY or KUA
native build/smoke route. It does not claim Windows/macOS production-proxy
or live-editor validation.

The final-head PR run
[#51870613759](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870613759)
passed Ubuntu, Windows, macOS and Sway; push run
[#51870608797](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870608797)
passed. Post-merge main run
[#51870793286](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870793286)
reached terminal success on `3d2f769`: Ubuntu, Windows, macOS, Sway and
merged-branch cleanup passed. Exact-source KiCad smoke and standalone
C/C++ formatting were skipped because the change modifies only source-audit
documentation and its regression test.

Current owner-branch divergence against exact main `3d2f769` is #195 36/91,
#201 62/92, #223 1/71, #138 32/179, #145 3/175 and #139 85/179. Root issue
#3 remains 67/75 checked (8 open); consumer issue #31 remains 33/59 checked
(26 open). No implementation capability or acceptance checkbox changed.


## Menu command-ID contract clarification — PR #345 — 2026-12-26

PR [#345](https://github.com/Uhrendoktor/kicad-unstable-api/pull/345)
merged as
[`fed48710a143b357651b5d185dbd3a245a2778b0`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/fed48710a143b357651b5d185dbd3a245a2778b0).
It clarifies, and regression-tests, which menu API operations assign command
IDs to new items, resolve existing items, search submenu hierarchies or only
bind `wxEVT_MENU` callbacks. The final-head PR run
[#51870873459](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870873459)
passed Ubuntu, Windows, macOS and Sway. An earlier Windows run reported an
HTTP 503 from the upstream source lookup; the final-head retry passed.
The post-merge main run
[#51871373477](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51871373477)
reached terminal success on Ubuntu, Windows, macOS, Sway and merged-branch
cleanup. Exact-source KiCad smoke and standalone formatting were skipped
for this documentation/header-comment/Python-test-only change. No runtime
or ABI behavior changed.

Current owner-branch divergence against exact main `fed4871` is #195 36/92,
#201 62/93, #223 1/72, #138 32/180, #145 3/176 and #139 85/180. Root issue
#3 remains 67/75 checked (8 open); consumer issue #31 remains 33/59 checked
(26 open).


## Non-finite GAL overlay input rejection — PR #336 — 2026-12-26

PR [#336](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336)
merged as
[`c05f94199101b507069c90892ae4bc9d308d4a14`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/c05f94199101b507069c90892ae4bc9d308d4a14).
It adds finite-number guards before overlay lookup for RGBA/width style values,
line geometry, circle center/radius and rectangle geometry; NaN and ±infinity
are rejected with `-1` without mutating native overlay state. The live smoke
tries each non-finite class for every affected parameter and validates
rejection plus overlay clear/destroy cleanup.

The final-head PR run
[#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087)
reached terminal success on head `f6a9ac3a7046bc8c3b444946df0b20283af58d0c`.
It passed the platform formatter/KIFACE adapter/ABI/installer matrix and
Sway, matched the packaged KiCad source and wxWidgets 3.4 runtime metadata,
compiled both production KIFACE proxies, rejected wxWidgets 3.2-only imports,
built and linked the live smoke extension, exercised real Eeschema and PCB
Editor, validated native diagnostics, completed graceful KIFACE shutdown,
symbolicated the load stack and uploaded artifact `17882093930`. Both editor
records include `overlay_numeric=1` and `input_ok=1`.

Post-merge main run
[#51873226866](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51873226866)
reached terminal success on `c05f941`: Ubuntu, Windows, macOS, Sway and
merged-branch cleanup passed. The main push workflow skipped its
exact-source job by workflow condition; the final-head PR run above is the
accepted live-editor evidence.

The change hardens existing operations; it adds no new native capability
and changes no root/consumer acceptance checkbox. Root issue #3 remains
67/75 checked (8 open); consumer issue #31 remains 33/59 checked (26 open).

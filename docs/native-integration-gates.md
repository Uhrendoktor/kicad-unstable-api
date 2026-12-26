# Outstanding native integration gates

**Status:** supervisor integration index, refreshed against current main `94a51f4060d0ff1bd8211aaf38a49344aa97a64a` on 2026-12-26. This document consolidates the remaining acceptance boundaries for [root issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3). It is not an implementation proposal for a new KUA-owned framework and does not mark any unmerged API as accepted.

**Audit starting point:** main at `94a51f4060d0ff1bd8211aaf38a49344aa97a64a` (2026-12-26). The detailed source audits linked below have their own pinned KiCad revisions; consult each proposal before using source line references.

## Scope and status rules

KUA is an experimental, in-process extension host. The extension boundary is the versioned C ABI exposed by `KUA_HostApi`; KiCad and wxWidgets C++ objects remain inside the host adapter. Plugin-owned UI, workflows, persistence and business logic remain with the consuming plugin.

Use these statuses consistently:

- **Implemented and accepted:** merged API plus the required exact-source, live-editor and lifecycle evidence exists.
- **In progress:** an implementation is on an open owner-controlled PR. A declaration, unit test or successful partial workflow is not acceptance.
- **Upstream bridge required:** the useful native behavior exists, but KiCad does not expose a safe extension-facing entry point for KUA to call it.
- **Not implemented / not in KUA scope:** broad functionality remains planned, or belongs in a separate transport or plugin layer.

The [capability catalogue](api-capability-catalog.md) is the function-level inventory for merged API. This page is the remaining integration-gate index; it intentionally does not repeat the complete reference.

## Current gates

| Capability | Current KUA position | Missing contract / dependency | Acceptance boundary |
|---|---|---|---|
| Exact Eeschema sheet-instance navigation | **Upstream bridge required.** KUA can enumerate complete sheet-instance KIID paths and address item data using an explicit path, including non-displayed instances. It cannot yet switch to an arbitrary exact path. The current-master re-verification [#338](https://github.com/Uhrendoktor/kicad-unstable-api/pull/338) covers `f1071ac` → `b720909` (12 commits / 49 paths) and confirms that none of the changed paths touches the schematic navigation, KIAPI/KIFACE/KIWAY or TOOL_MANAGER route. | KiCad must accept a value-only full KIID path inside Eeschema, resolve it against the current hierarchy, and execute the native sheet-navigation transaction. A filename or shared-screen match is insufficient. | Switch between two instances sharing one screen and a nested sheet; preserve native Back/Forward, zoom and tool-cancel semantics; reject wrong-root/missing paths without partial state changes; verify unchanged document-modified state and clean shutdown. `FocusOnItems` remains item-bearing and zoom-fits; the legacy mail receiver remains filename-first. See [sheet-navigation proposal](native-integration-boundaries.md#native-eeschema-sheet-navigation-and-active-path-switching). |
| Native action dispatch and toolbar mutation | **Upstream bridge required.** Read-only action descriptors are available; executing actions and mutating native toolbar state are not. The merged source-only re-audit [#334](https://github.com/Uhrendoktor/kicad-unstable-api/pull/334) confirms that `CheckItemCollisions` remains a board API-server command and the default-toolbar edit adds no extension mutation service. | KiCad must expose a supported, per-build dispatch service for a live editor/tool manager with typed action parameters and explicit result semantics. Do not call non-exported `TOOL_MANAGER::doRunAction()` / `ACTION_MANAGER` internals or synthesize wx events as a substitute. | Execute a bounded set of real actions in both primary editors; verify GUI-thread and frame scoping, invalid-action/parameter handling, native state changes and graceful close. Toolbar mutation needs its own native ownership/update proof. See [tool-dispatch proposal](native-integration-boundaries.md#native-action-discovery-dispatch-and-commit-boundary). |
| Interactive placement and undoable commits | **Upstream bridge required.** KUA must not stage editor model pointers or reproduce KiCad's snapping, cursor, cancel and undo state machines. | A separate document-scoped KiCad service must hand schematic objects and their commit to the native `SCH_ACTIONS::move` path and use PCB's native interactive-move path. `SCH_COMMIT` and `BOARD_COMMIT` must stay inside their owning editor module. The latest PCB transaction audit [#328](https://github.com/Uhrendoktor/kicad-unstable-api/pull/328) and dispatch audit #334 leave this in-process transaction bridge requirement unchanged. | Live Eeschema and PCB placement follows native cursor/grid/magnetic snapping, confirm, Escape rollback and one-step undo; busy/re-entrant cases fail without partial edits; document identity and lifecycle are verified. See [tool-dispatch proposal](native-integration-boundaries.md#native-action-discovery-dispatch-and-commit-boundary) and [document-operations proposal](native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary). |
| Broad document, object, project and analysis APIs | **Partially implemented; broader bridge required.** KUA has copied item class/bounds lookups keyed by document UUID, item UUID and full schematic sheet path. Built-in-field and net-class snapshots remain owner-controlled work on stale open PRs #138 and #201; neither is accepted on current main. These narrow slices do not constitute a general object or project API. | KiCad should provide a frame/document-scoped, GUI-thread dispatch service to existing typed native handlers. KUA should map approved operations to versioned, fixed-layout value DTOs. The current `HandleApiRequest` hook is synchronous and narrowly allow-listed; it is not the socket server's handler registry or a generic handler bridge. Do not tunnel arbitrary protobuf `Any` payloads. | For each exposed DTO: specify identity/scope, missing-vs-empty semantics, units, ownership, size/version rules and no-write behavior; test Eeschema full sheet-path disambiguation (including shared screens), PCB board/item identity, invalid inputs, parity against native values and graceful shutdown. Add setters/commits only with explicit native transactions. See [document-operations proposal](native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary) and [KIFACE request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary). |
| Native Symbol Editor library-item dispatch | **Upstream bridge required; C11 player open/reuse is separate and accepted as example coverage only.** The C11 window-hierarchy inspector calls `ui_symbol_editor_open` and enumerates its opaque root, but does not load or edit a library symbol. | The merged [Symbol Editor dispatch audits #292 and #337](https://github.com/Uhrendoktor/kicad-unstable-api/pull/337) and latest upstream-master re-verification [#395](https://github.com/Uhrendoktor/kicad-unstable-api/pull/395) confirm the boundary through KiCad master `1ed62b5` (18 commits / 37 paths since `b720909`): `API_HANDLER_SYMBOL` remains registered with the process-wide socket API server, while the Eeschema KIFACE internal hook still targets the primary `FRAME_SCH` route and does not select `FRAME_SCH_SYMBOL_EDITOR`. The Symbol Editor frame, handler, command schema, API-server dispatch and KIWAY/KIFACE routing files are unchanged in that upstream interval. A KUA implementation needs a KiCad-owned in-process service with explicit player identity, GUI-thread dispatch and copied result semantics; do not call hidden `SYMBOL_EDIT_FRAME` methods. | Prove open/load by exact `LIB_ID`, save/save-copy/revert results, busy/read-only handling, project-switch isolation and unchanged main-document state in a live Symbol Editor. Keep this separate from the already-merged C11 open/reuse example. See [Symbol Editor lifecycle proposal](native-integration-boundaries.md#native-symbol-editor-lifecycle-integration).
| Native library-browser provider registration | **Not implemented; consumer scope #31 section 7, not a root #3 capability gate.** Configured library tables, native IO-format plugins and exported `LIB_TREE_ITEM` metadata do not provide an extension-owned browser-provider registry. | KiCad must own the authoritative provider registry, chooser/search/tree presentation, preview and action lifecycle, and multi-provider/project/editor cleanup contract. Extension-supplied result records must cross through copied values/opaque lifetime tokens; native tree/chooser C++ classes remain inside KiCad. | Register and unregister an extension provider; verify search/tree results, exact LIB_ID selection/preview/action, coexistence with configured tables and other providers, project/editor switch, provider unload, cancellation and graceful close. Do not equate library-table CRUD, IO plugins or configured-LIB_ID placement with provider registration. See [library-browser provider proposal](native-ui-platform-audits.md#native-library-browser-integration-point) and consumer issue #31 section 7. |
| Exact visible/topmost GAL item hit-test | **Upstream bridge required.** The existing unique geometric-candidate query is deliberately conservative; it does not promise the pixel-visible topmost item. The merged [source re-audit #326](https://github.com/Uhrendoktor/kicad-unstable-api/pull/326) (five commits / eight paths from `c00f0ef` to `b720909`) confirms that the DRC marker UUID-vector correction does not change `VIEW::Query()`, GAL draw-priority ordering, or the Eeschema/PCB point-selection collectors; the visible/topmost hit-test dependency therefore remains open. | KiCad needs a view-owned hit-test helper that filters per-item hidden state and applies actual draw ordering within layers. Public `VIEW::Query()` plus `EDA_ITEM::HitTest()` alone does not establish that ordering. | Overlapping items, hidden items, display-only layers and multiple render layers must return the actual visible topmost model item; return copied identity/bounds/layer only and preserve selection/document state. See [GAL hit-test proposal](native-ui-platform-audits.md#native-gal-item-hit-test-and-hover-contract). |
| Cross-probe net highlight / clear | **Proposed on stale owner PR #145; not implemented or validated on current main.** The first slice remains single-net highlight and empty-name clear, not selection synchronization or a generic multi-net framework. Merged source-only re-verification [#340](https://github.com/Uhrendoktor/kicad-unstable-api/pull/340) compares `d51e9b` → `b720909` (10 commits / 22 paths) and confirms the cross-probe schema, senders, receivers, standalone client and KIWAY route are unchanged. | Preserve standalone IPC versus project-manager KIWAY routing and native preferences. Standalone `SendToFrame()` success reports the outer API envelope, not the embedded `CPS_*` response; project-mode `ExpressMail()` is synchronous on the default route but discards the receiver result. Eeschema still reads only `net_name(0)`, while PCB iterates repeated names. A KUA result can therefore report dispatch/request success only, not remote application. | Require final-head bidirectional highlight and clear in Eeschema and PCB Editor; unchanged selection and modified state; stale-handle rejection and graceful KIFACE shutdown. Do not call the project-manager dispatch result “highlighted”. See [cross-probe proposal](native-integration-boundaries.md#native-cross-probe-and-net-highlight-boundary) and [PR #145](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145). |
| Full native Windows and macOS production proxies | **Outstanding validation gate.** The three-platform adapter/ABI/installer matrix is not a full production-proxy build or live editor load. Linux remains the exact-source production baseline. The native Windows wx metadata exporter is implemented, but has not been validated inside KiCad's native MSVC/vcpkg build environment. | Build each proxy in the matching upstream KiCad platform toolchain with the same source, generated headers, compiler/runtime and wx configuration. Verify platform module naming, import/link dependencies, native loader path and signing/bundle policy. | On each platform build and load both complete KIFACE proxies in the actual editor, run both editor smokes and diagnostics, close normally, verify stale handles and restore original modules. Treat Windows signature verification only when enabled by the target build; distinguish macOS ad-hoc local loading from Developer ID/notarization. See [cross-platform validation proposal](native-ui-platform-audits.md#native-windows-and-macos-production-proxy-validation) and [platform-loader guide](platform-loader.md). |

## Historical active implementation snapshot — main 7a57e71 (superseded)

The table below is retained as a dated snapshot from main `7a57e71dbbad952a716b0b30505083c7bc8d1974`. Its branch heads, ahead/behind counts and workstream notes are historical only; use the **Current PR integration gates** section near the end of this file and the live Issues #3/#31/#117 for current state. Do not use this table to decide merge readiness.

**Audit starting point:** main `7a57e71dbbad952a716b0b30505083c7bc8d1974` (2026-12-26). Every open-PR result below is head-specific; successful checks on an older head do not validate a stale or subsequently changed branch. These are owner-controlled branches: preserve append-only ABI order, shared-file ownership and the #195 loader/runner boundary.

| PR | Current head / original merge base | State and remaining gate |
|---|---|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | `d285b31f230a4f0e730b853993e284aa7a1d38e3` / `00acabd609f4c4f72eee8698df0c6c528fe519b0`; **36 ahead / 122 behind** main | Owns `.github/workflows/native-loader.yml`, `tools/smoke_real_kicad.py`, shared diagnostics and live runner. Exact-source success [#51805407024](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51805407024) applies to this old head only. Rebase to current main and rerun full matrix plus final-head Eeschema/PCB lifecycle smoke. #195 must stage the RAII module/manifest and deterministic observer stimulus for #223; no other PR should change its shared runner. |
| [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | `a3b2e75263ab48a47c8396c10b83fb0f7e3e7bcb` / `ccf1ee3d33f2d243a24fe7191016b3b059752ca3`; **62 ahead / 123 behind** main | Current replacement for #139 but not merge-ready. Before rebase, add the short-name output-buffer sentinel and explicit zero-result/no-write wording to function Doxygen and canonical reference. Then preserve the append-only Editor ABI order, synchronize and rerun full platform plus exact-source Eeschema/PCB validation on the final head. Its old exact-source run [#51806366166](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51806366166) is historical evidence only. Preserve the merged C11 Symbol Editor catalogue entry. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | `a3286ddff964cc6b38dfd60d5ad9db5641f15223` / `29b44c05e240b7bbf1e9ef018472b75b2a79ddcf`; **1 ahead / 102 behind** main | Exact-source run [#51827820356](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51827820356) passed production proxies and generic Eeschema/PCB smoke on this old head. The inspected artifact stages only the generic smoke extension; it contains no RAII module/manifest or RAII callback/self-unsubscribe records. Requires #195-owned live module staging, deterministic selection stimulus, correlated lifecycle validation, rebase and final-head rerun. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | `9bd92692a5dbe1fba672ec2f4ebd18a40740a5f0` / `85c41bf2a57a4662257af49d4d41fe06deb3f882`; **32 ahead / 210 behind** main | Downstream of #201's three net-class Editor callbacks. Current review requires the full-path resolver for non-active sheet identities (or an explicitly narrower active-sheet-only contract) and live parity checks for Reference/Description on both placed-item kinds, or narrower supported-field documentation. No current-head acceptance exists. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | `acc743caa597961d69152a6e9bf7c6514bd467d4` / `2e9a43632cc4e392f2b278e1f51e99466f416e26`; **3 ahead / 206 behind** main | Downstream of #201 then #138. Port the protobuf include/type to `api/internal` / `kiapi::internal::HighlightNets`, repair prior paired-smoke/format blockers, then prove bidirectional highlight/clear on the final head. Its result contract must report dispatch/request success only: standalone IPC checks the outer envelope, while KIWAY delivery has no receiver acknowledgement. No current-head validation exists. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | `0e502fd07b4099e1690eafeb7af5446943d08a4e` / `85c41bf2a57a4662257af49d4d41fe06deb3f882`; **85 ahead / 210 behind** main | Superseded duplicate of #201 and still open in GitHub; do not merge. The owner should close it after #201 is accepted as its replacement. |

**Integration order:** #195 retains shared runner ownership. #201's contract repair and acceptance precede #138's built-in-field append, which precedes #145's cross-probe append. #223's live module proof is sequenced through #195. #139 is not a competing merge path.

**Duplicate audit PR:** #300 was closed by its owner as superseded by #302. Its unique regression test was not ported; the merged #302 source audit and evidence remain on main.

## Recent merged example, lifecycle and audit work (historical snapshot through main 66fe0d5)

- [#276](https://github.com/Uhrendoktor/kicad-unstable-api/pull/276) merged the indexed menu append/insert/delete example coverage; [#280](https://github.com/Uhrendoktor/kicad-unstable-api/pull/280) repaired temporary append-probe failure cleanup. [#283](https://github.com/Uhrendoktor/kicad-unstable-api/pull/283) completed the C11 menu replace/popup example and links, bringing Menus to 29/29 operation-level examples. Its nested popup lifecycle was subsequently corrected by [#287](https://github.com/Uhrendoktor/kicad-unstable-api/pull/287).
- [#286](https://github.com/Uhrendoktor/kicad-unstable-api/pull/286) merged retryable temporary-menu owner tracking: the frame watch retains menu ownership and observer state until detach/destroy completes. Final-head run [#51837659875](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51837659875) passed Ubuntu, Windows, macOS and Sway.
- [#287](https://github.com/Uhrendoktor/kicad-unstable-api/pull/287) merged as `d5539d7`. It tracks the detached popup handle, avoids KUA UI calls after frame destruction, defers reset cleanup through `post_to_gui` until the menu callback unwinds, and protects queued cleanup with a generation token and reserved watch slot. Final PR run [#51838264024](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838264024) passed Ubuntu, Windows, macOS and Sway; post-merge main run [#51838514034](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51838514034) passed the same platform/Sway/cleanup matrix. Exact-source smoke was skipped for these example-only changes.
- [#296](https://github.com/Uhrendoktor/kicad-unstable-api/pull/296) merged as `1a0ec93`, adding the C++ selection/window-handle example and operation-level links for the final three capability members. The final header inventory is **188/188** links across all eight tables. Exact-source run [#51842162595](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51842162595) built `[100%] Built target kua_cpp_selection_window_api`, passed the focused exact-wx build test and all 260 Python tests, and completed the generic Eeschema/PCB smoke with diagnostics and graceful KIFACE shutdown. The sample itself was compile-validated but was not staged/loaded for live interaction; this does not add a native capability or close a root acceptance gate.
- [#270](https://github.com/Uhrendoktor/kicad-unstable-api/pull/270) corrected C11 notebook/sizer/window-controls shutdown ordering; [#262](https://github.com/Uhrendoktor/kicad-unstable-api/pull/262) corrected the AUI sample. In both, owned child cleanup occurs during normal editor reset, frame destruction invalidates local state only, and final extension shutdown makes no KUA UI calls.
- [#265](https://github.com/Uhrendoktor/kicad-unstable-api/pull/265) added the opt-in C11 Symbol Editor open/reuse example; it does not load/save library symbols. [#269](https://github.com/Uhrendoktor/kicad-unstable-api/pull/269) linked that example from the capability catalogue. [#256](https://github.com/Uhrendoktor/kicad-unstable-api/pull/256) added the C11 GAL overlay/view example. These are documentation/example coverage, not new host capabilities.
- [#273](https://github.com/Uhrendoktor/kicad-unstable-api/pull/273) refreshed this supervisor index; stale #235 was closed as superseded. [#279](https://github.com/Uhrendoktor/kicad-unstable-api/pull/279) refreshed it again for the earlier menu/lifecycle work, and [#294](https://github.com/Uhrendoktor/kicad-unstable-api/pull/294) refreshed it against the post-menu/audit main. This section now includes the later C++ selection/window example integration in #296.

- [#299](https://github.com/Uhrendoktor/kicad-unstable-api/pull/299) merged as `f56c3a0`, refreshing this integration index and the validation-history record against main `3594e50`, linking the preview renderer audit under consumer issue #31 section 2, and updating the six owner-controlled PR divergence counts. PR-event run [#51848573996](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51848573996) and post-merge main run [#51848786088](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51848786088) passed Ubuntu, Windows, macOS, Sway and cleanup; exact-source/standalone-format checks skipped for the documentation-only change. The merge changed no capability or acceptance checkbox.
- [#301](https://github.com/Uhrendoktor/kicad-unstable-api/pull/301) merged the owner-PR divergence refresh to main `f56c3a0` as `dd71263`. Its docs-only PR run [#51854162134](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854162134) passed the applicable Sway job; formatting, adapter/ABI and exact-source jobs skipped by scope.
- [#302](https://github.com/Uhrendoktor/kicad-unstable-api/pull/302) re-verifies the sheet-navigation proposal against KiCad master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The two-commit/27-path upstream delta does not touch the schematic API schemas, Eeschema navigation handlers/resolver, KIWAY route or legacy navigation receiver. The earlier `f1071ac` findings remain current: typed `FocusOnItems` can switch only with a valid item and zoom-fits; the in-process KIFACE hook still has no path-only route; legacy mail remains filename-first. A KiCad-owned full-KIID-path GUI-thread service is still required. This is source-only; the navigation gate remains open.
- PR #302 PR-event run [#51854171232](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854171232) passed Ubuntu, Windows, macOS and Sway. The final post-merge main run [#51854347614](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51854347614) passed Ubuntu, Windows, macOS, Sway and cleanup; exact-source and standalone formatting skipped because the merged change is documentation-only.
- [#304](https://github.com/Uhrendoktor/kicad-unstable-api/pull/304) refreshes the native action/transaction, cross-probe and GAL hit-test source audits against KiCad master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The audit confirms that RunAction/InteractiveMoveItems remain API-server routes rather than a KUA extension dispatch API; PCB via-stack orphan cleanup remains inside native `BOARD_COMMIT::Push()` through `RequiresMembers()`; cross-probe outer-envelope/receiver-result asymmetry remains; and `VIEW::Query()` still does not expose ordinary `HIDDEN` state or same-layer painter order. The source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`. This is source-only; no KUA operation or root/consumer gate closes.
- [#306](https://github.com/Uhrendoktor/kicad-unstable-api/pull/306) re-verifies the library-browser provider boundary against master `d51e9b`. The three commits/33 changed paths since `0ddb266` do not touch the native library tree/model adapters, library API handler/protobuf, chooser implementations or provider CMake sources. `SearchLibraries` is still declared but not registered; `LIB_TREE_ITEM` remains exported C++ metadata, not an extension provider registry. The library-browser/provider capability is still unimplemented and remains consumer scope #31 section 7; no root #3 capability is added.
- PR #304 corrected two stale literal expectations in its GAL regression test after the first PR-event run failed those two subtests on all desktop platforms. The corrected final-head run [#51856102020](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51856102020) passed Ubuntu, Windows, macOS and Sway; each desktop suite ran 276 tests. Exact-source, standalone formatting and merged-branch cleanup skipped by docs/test-only scope. Post-merge main run [#51856381258](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51856381258) passed U/W/M/Sway and cleanup; exact-source/format skipped.
- PR #306 PR-event run [#51857057118](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51857057118) passed Ubuntu, Windows, macOS and Sway after a Windows-only HTTP 503 source-fetch retry; the retry passed pinned ABI verification, CMake build, adapter tests and 281 Python tests. Post-merge main run [#51857775513](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51857775513) passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source and standalone formatting skipped because the change is docs/test-only.

- PR [#317](https://github.com/Uhrendoktor/kicad-unstable-api/pull/317) was closed without merge after the owner continued its PCB `CheckItemCollisions` audit in follow-up [PR #321](https://github.com/Uhrendoktor/kicad-unstable-api/pull/321). PR #321 is merged as `a009e04`; the current KiCad master `c00f0ef` audit now records the typed DRC/model-geometry request contract, board API-server registration and distinct PCB KIFACE in-process allow-list. The new command is not a KUA extension call or a screen-point GAL/topmost hit-test service. Its PR-event run [#51862709884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862709884) passed Sway; the desktop adapter/ABI, exact-source and standalone formatter jobs were skipped for the docs/test-only scope. Post-merge main run [#51863087979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863087979) passed Ubuntu, Windows, macOS, Sway and cleanup. The general KIFACE in-process dispatch bridge remains an upstream dependency.
## Recent source-boundary audits (source-only; no capability implementation)

- [#271](https://github.com/Uhrendoktor/kicad-unstable-api/pull/271) clarifies cross-probe result semantics: standalone `SendToFrame()` success is the outer API envelope, not the embedded `CPS_*` status; project-mode `KIWAY::ExpressMail()` is synchronous on its default route but discards the receiver's typed result.
- [#274](https://github.com/Uhrendoktor/kicad-unstable-api/pull/274) recorded the earlier exact Eeschema sheet-path focus/navigation boundary against KiCad master `f1071ac`; its findings are now reverified at `d51e9b` by [#302](https://github.com/Uhrendoktor/kicad-unstable-api/pull/302). A full path can switch only via existing item-bearing `FocusOnItems`, while path-only/empty-sheet switching still needs a KiCad-owned native bridge.
- [#275](https://github.com/Uhrendoktor/kicad-unstable-api/pull/275) refreshes C11 lifecycle and cross-probe source audits. [#278](https://github.com/Uhrendoktor/kicad-unstable-api/pull/278) confirms raw stored field values remain distinct from URI-resolved presentation.
- [#285](https://github.com/Uhrendoktor/kicad-unstable-api/pull/285) re-verifies the PCB `BOARD_COMMIT::Push()` transaction/generator-cleanup boundary against latest KiCad master. It is source-only; KUA still needs a KiCad-owned in-process frame/document transaction service.
- [#292](https://github.com/Uhrendoktor/kicad-unstable-api/pull/292) re-verifies Symbol Editor dispatch against latest KiCad master: `API_HANDLER_SYMBOL` remains registered with the process-wide socket API server, while the in-process Eeschema KIFACE hook still targets the primary `FRAME_SCH` route and does not select `FRAME_SCH_SYMBOL_EDITOR`. A KiCad-owned in-process service with explicit player identity and GUI-thread dispatch remains required.
- [#297](https://github.com/Uhrendoktor/kicad-unstable-api/pull/297) refreshes the native preview renderer/ownership audit against KiCad master `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`. The accepted production pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; the 69-commit/191-file baseline delta includes no preview-related source path, and the three commits since the prior preview audit (33 files) do not change a preview widget/factory. The exported `FOOTPRINT_PREVIEW_PANEL_BASE` remains a same-build C++ seam that must be wrapped inside KUA; Eeschema symbol/schematic preview factories remain internal. This is consumer scope #31 section 2 and a source-only audit, not a KUA preview implementation or root #3 acceptance gate.
- [#293](https://github.com/Uhrendoktor/kicad-unstable-api/pull/293) adds these menu lifecycle and latest KiCad source audit results to `docs/native-validation-history.md`; it changes no ABI, host behavior or capability status.
- [#268](https://github.com/Uhrendoktor/kicad-unstable-api/pull/268) reconfirms that public GAL query results do not provide authoritative hidden-state and render-order information for exact topmost picking.
- [#304](https://github.com/Uhrendoktor/kicad-unstable-api/pull/304) re-verifies native tool dispatch, PCB transaction, cross-probe result semantics and GAL hit-testing against KiCad master `d51e9b`. The three-commit/33-path delta since `0ddb266` does not expose a KUA in-process `TOOL_MANAGER` route or change the separate API-server command registry. `InteractiveMoveItems` still uses KiCad-owned commit lifetime; `PCB_VIA_STACK::RequiresMembers()` lets native `BOARD_COMMIT::Push()` remove orphaned generators; `HighlightNetsResponse.status` remains unavailable as an acknowledgement on the sender path; and geometric `VIEW::Query()` candidates still lack per-item hidden-state and same-layer painter ordering. A KiCad-owned dispatch/transaction/hit-test bridge remains required. Source-only; no KUA ABI/runtime or acceptance checkbox changes.
- [#306](https://github.com/Uhrendoktor/kicad-unstable-api/pull/306) re-verifies the library-browser/provider boundary against master `d51e9b`. `SearchLibraries` remains a declared protobuf message without a registered handler; library-table CRUD and configured-library content queries remain separate from any extension provider registry. Exported `LIB_TREE_ITEM` is a C++ metadata mix-in, not provider registration or an extension ABI. Native chooser/tree/model adapters still provide no extension-facing provider callback table. KiCad must own provider registry, search/tree/preview/action and multi-provider/project/editor lifetime; this remains consumer scope #31 section 7, source-only, not a root #3 acceptance gate.
- [#310](https://github.com/Uhrendoktor/kicad-unstable-api/pull/310) re-verifies GAL topmost-picking semantics through KiCad master `c00f0ef`. Its five-commit/14-path delta adds a PCB model-collision command backed by DRC geometry enumeration, with no view/cursor/viewport or renderer-order inputs. Model-level `PCB_FIELD::IsVisible()` does not expose private GAL `VIEW_ITEM_DATA::HIDDEN`; same-layer painter ordering remains unavailable. Source-only; no KUA GAL hit-test operation or acceptance.
- [#311](https://github.com/Uhrendoktor/kicad-unstable-api/pull/311) re-verifies Windows/macOS production source boundaries through KiCad master `c00f0ef`. It records the new PCB collision source in the PCB target and the post-pin `footprint_context.cpp` include fix for MSVC, while preserving the distinction between the accepted production pin and later upstream source. The runner/toolchain/signing/KIFACE/CMake boundary remains unchanged. This is source-only; full native Windows/macOS proxy build, binary audit, editor load and live smoke remain outstanding.

**Documentation/example inventory:** current main has **188 public capability operations / 188 operation-level `@example` or `@see` links / 0 unlinked** across Core 1/1, Dispatch 1/1, Editor 21/21, Windows 42/42, Menus 29/29, Docking 26/26, Properties 41/41 and Graphics 27/27. The final three links were added by #296; the current recount is in [Issue #117 comment #8075990999](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117#issuecomment-8075990999). This is operation-level example coverage, distinct from full Doxygen coverage of every public type/field and from live-editor acceptance.

- [#307](https://github.com/Uhrendoktor/kicad-unstable-api/pull/307) merged as `978536f`, adding the library-browser/provider boundary to the integration index and recording #306's source audit and validation. PR-event run [#51859052811](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51859052811) passed Ubuntu, Windows, macOS and Sway; exact-source/format skipped for docs-only scope. Post-merge main run [#51859322341](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51859322341) passed Ubuntu, Windows, macOS, Sway and cleanup.

- [#310](https://github.com/Uhrendoktor/kicad-unstable-api/pull/310) merged as `2330ede`, refreshing the GAL hit-test source boundary against KiCad master `c00f0ef`. The new `CheckItemCollisions` command and DRC geometry iterator are model collision operations, not screen-point GAL picking; they do not expose the ordinary GAL `HIDDEN` state or same-layer painter order. Regression guards were added. PR-event run [#51860345046](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860345046) and post-merge run [#51860489255](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860489255) passed Ubuntu, Windows, macOS and Sway; post-merge cleanup passed. Exact-source smoke and standalone formatter skipped for docs/test-only scope.

- [#311](https://github.com/Uhrendoktor/kicad-unstable-api/pull/311) merged as `c4f84da`, refreshing the Windows/macOS production-validation audit against KiCad master `c00f0ef`. It records the five-commit/14-path delta, confirms that CI runner, wxWidgets finder, signing, KIFACE routing and relevant CMake boundaries were not changed, and calls out the post-pin MSVC include correction as a separate source-provenance check—not platform acceptance. PR-event run [#51860479284](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860479284) and post-merge run [#51860646282](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51860646282) passed Ubuntu, Windows, macOS and Sway; post-merge cleanup passed. Exact-source smoke and standalone formatter skipped for docs/test-only scope.
- [#314](https://github.com/Uhrendoktor/kicad-unstable-api/pull/314) merged as `88a8baa`, completing Doxygen contracts for all seven public callback typedefs and adding `tests/test_public_callback_documentation.py` for parameter order, details, return behavior, buildable examples and callback API usage. Its final PR run [#51861169265](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861169265) passed Ubuntu, Windows, macOS and Sway; desktop jobs passed 292 Python tests. Post-merge main validation passed on descendant `30fd9a6` in [#51861462281](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861462281).
- [#315](https://github.com/Uhrendoktor/kicad-unstable-api/pull/315) records the unique #309 canvas-event Doxygen cleanup validation and fixes the library-browser/provider cross-reference to consumer issue #31 section 7. Its PR run [#51861292640](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861292640) passed Ubuntu, Windows, macOS and Sway; the desktop suites passed 290 Python tests. The same successful descendant main run [#51861462281](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861462281) includes this merge.
- [#316](https://github.com/Uhrendoktor/kicad-unstable-api/pull/316) adds `tests/test_public_abi_type_documentation.py`, enforcing Doxygen `@brief` presence on 16 public structs / 94 data fields, 16 named enums / 80 values, one anonymous AUI flag enum / 18 values and both public ABI macros. The final PR run [#51861660907](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861660907) passed Ubuntu, Windows, macOS and Sway; each desktop suite ran 295 Python tests and the three new tests passed explicitly on all platforms. Post-merge main run [#51861851868](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51861851868) passed Ubuntu, Windows, macOS, Sway and cleanup. This enforces comment presence/attachment, not full semantic depth for every public type or field.

- [#320](https://github.com/Uhrendoktor/kicad-unstable-api/pull/320) merged as `24b7fff`, links all four `KUA_ExtensionApi` lifecycle function-pointer fields to the buildable C11 sizer-layout example and adds a focused contract/example/build-registration test. It changes no ABI layout, signatures or native runtime. PR-event run [#51862363505](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862363505) passed Ubuntu, Windows, macOS and Sway; post-merge main run [#51862554702](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862554702) passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source smoke and standalone formatter skipped for the docs/test-only change.
- [#321](https://github.com/Uhrendoktor/kicad-unstable-api/pull/321) merged as `a009e04`, re-verifying the PCB `CheckItemCollisions` command on KiCad master `c00f0ef`. It documents the request/result contract, DRC/model-geometry implementation, process-wide board API-server registration and separation from the narrow PCB KIFACE in-process allow-list. This does not add a KUA API or close the GAL hit-test/action-dispatch gates. PR-event run [#51862709884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51862709884) passed Sway; platform adapter/ABI, exact-source and standalone-format jobs were skipped by docs/test-only scope. Post-merge main run [#51863087979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863087979) passed Ubuntu, Windows, macOS, Sway and cleanup.
- [#323](https://github.com/Uhrendoktor/kicad-unstable-api/pull/323) merged as `36ea52b`, refreshing the dispatch/collision source audit from KiCad master `c00f0ef` to `b720909`. The five-commit/nine-path delta fixes DRC exclusion-marker restoration so `PCB_MARKER::FromProto()` preserves all repeated associated item UUIDs, not just four fixed fields. The delta does not touch the `CheckItemCollisions` handler/protobuf, DRC geometry/R-tree, PCB KIFACE internal allow-list or GAL renderer/visibility route. This is source-only and changes no KUA API or acceptance gate. PR-event run [#51863618505](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863618505) passed Ubuntu, Windows, macOS and Sway; post-merge main run [#51863860181](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51863860181) passed those platform/Sway checks and cleanup. Exact-source smoke and standalone formatter skipped for docs/test-only scope.

**Historical checklist snapshot at this section's audit point:** root issue #3 was **67 checked / 8 unchecked** and consumer issue #31 was **33 checked / 26 unchecked**. These totals predate the checklist-format conversion and are retained only as historical context; the current live issue bodies are the acceptance source of truth.

## Earlier accepted API/example slices (historical context)

The item-class/bounds API for explicit non-active sheet paths was merged in [PR #143](https://github.com/Uhrendoktor/kicad-unstable-api/pull/143) as [`6df0faf`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/6df0fafdfd9b199b79a00ce5ad900227b13c97b0); its exact-source paired-editor validation is recorded in [run #51767922684](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684). It closes a specific identity/bounds slice, not whole-document enumeration or generic field access. [PR #219](https://github.com/Uhrendoktor/kicad-unstable-api/pull/219) subsequently merged a C11 selection-identity inspector example for `ui_document_get_item_class`, including the length-query/bounded-copy path, Doxygen example link, reference/catalogue/index updates and regression mapping. PR-event run [#51795930851](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51795930851) passed Ubuntu, Windows, macOS and Sway; post-merge main run [#51796105287](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51796105287) also passed. This is documentation/example coverage of the existing accepted API, not a new native capability or general item enumeration.

- [PR #221 — inspect native control state in the C11 window hierarchy example](https://github.com/Uhrendoktor/kicad-unstable-api/pull/221) merged to `main` as [`a729c1f`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/a729c1f9232752c612c75cbde64d386661b77edb). It extends the existing read-only C example to inspect wxNotebook, wxChoice, wxTextCtrl and wxCheckBox state using bounded copied text and no mutators. Final-head PR-event run [#51796335130](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51796335130) passed Ubuntu, Windows and macOS adapter/ABI checks and Sway integration; exact-source smoke was skipped appropriately for the documentation/example-only change. Post-merge main run [#51796576115](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51796576115) reached terminal success: Ubuntu, Windows and macOS adapter/ABI checks, Sway integration and merged-branch cleanup all passed; exact-source smoke and the standalone formatting job were skipped as expected for this example/documentation change. This adds example/documentation coverage, not new runtime capabilities.

- [PR #224 — focus a single item in the C11 selection-framing example](https://github.com/Uhrendoktor/kicad-unstable-api/pull/224) merged as [`9196a26`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/9196a2681c065091b7d372ccc0ad63e9a943e53d). It extends the existing selection-framing example with the singular item-focus operation while retaining the plural focus operation for multi-selection; push validation [#51797981704](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51797981704) passed before the merge.
- [PR #226 — inspect native menu item snapshots in the C11 selection-framing example](https://github.com/Uhrendoktor/kicad-unstable-api/pull/226) merged as [`c45c42c`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/c45c42c01981d83e2e20b4f65873401e61f60aad). It demonstrates menu item count and bounded item-details reads, fixes the count return text, and adds Doxygen and regression coverage. Final-head PR run [#51798369052](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51798369052) passed Ubuntu, Windows, macOS and Sway; post-merge main run [#51798589248](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51798589248) passed all applicable jobs and merged-branch cleanup.

The wxWidgets 3.4 AUI Default-pane behavior is accepted: [PR #149](https://github.com/Uhrendoktor/kicad-unstable-api/pull/149) supplies the production fix, and the post-Update geometry regression assertion merged in [PR #172](https://github.com/Uhrendoktor/kicad-unstable-api/pull/172). The final exact-head run [#51768647880](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51768647880) passed in both Eeschema and PCB Editor. The remaining cross-platform production-proxy gate is separate.

## Shared rules for adding a capability

A new KUA operation should cross the boundary only when the following are defined:

1. **Native owner:** identify which KiCad module/service owns the behavior and executes the operation. Do not infer exportability from a public header declaration.
2. **Identity and scope:** validate the live editor frame, root document UUID and (for Eeschema) the full sheet-instance path. A filename or screen UUID alone is not sufficient where instances can share a screen.
3. **Value contract:** use a versioned KUA DTO with fixed-width fields, bounded UTF-8 copies, explicit units and explicit missing/empty/ambiguous results. Never expose KiCad/wxWidgets pointers, C++ containers, `std::string` references, `COMMIT*` or borrowed handler/tool objects.
4. **Thread and lifetime:** document GUI-thread requirements, synchronous versus queued results, callback lifetime, re-entrancy, close/reset behavior and shutdown revocation.
5. **No-write guarantee:** read operations and rejected operations must leave selection, camera, modified flag and document contents unchanged where applicable.
6. **Native semantics:** interactive behavior must reuse KiCad's navigation, tool, placement and transaction paths rather than creating a parallel KUA state machine.
7. **Proof:** test exact pinned source/build, both Eeschema and PCB Editor where applicable, invalid inputs and lifecycle cleanup. A synthetic adapter test or compile-only check does not prove a live native API.

## Validation evidence and non-goals

The repository's canonical [native validation history](native-validation-history.md), [platform loader guide](platform-loader.md) and [capability catalogue](api-capability-catalog.md) retain detailed evidence. This page should be updated when a gate changes state, not used as a second function-by-function API reference.

Do not describe the following as complete:

- a generic out-of-process Python/Rust IPC/RPC server or typed wire protocol;
- generic KIAPI handler dispatch or a raw protobuf tunnel through `KIFACE::HandleApiRequest`;
- a generic object-field/property system, complete project settings, library and analysis API, or commit API based only on native declarations;
- exact sheet-instance navigation from filename-based mail or a direct current-sheet setter;
- exact pixel-visible/topmost picking from spatial candidates alone;
- native Windows/macOS production support from adapter-only or portable exporter tests;
- full rendering, visible hover or pass-through guarantees without their own rendering/input acceptance evidence.

## Source proposals

- [Action discovery, dispatch and native commit boundary](native-integration-boundaries.md#native-action-discovery-dispatch-and-commit-boundary)
- [Document operations, project state and analysis dispatch](native-integration-boundaries.md#native-document-operations-project-state-and-analysis-dispatch-boundary)
- [Exact Eeschema sheet-instance navigation](native-integration-boundaries.md#native-eeschema-sheet-navigation-and-active-path-switching)
- [Cross-probe and net highlight](native-integration-boundaries.md#native-cross-probe-and-net-highlight-boundary)
- [Visible/topmost GAL hit-testing](native-ui-platform-audits.md#native-gal-item-hit-test-and-hover-contract)
- [Native KIFACE request-boundary audit](native-integration-boundaries.md#kiface-internal-api-request-boundary)
- [Windows/macOS production-proxy validation](native-ui-platform-audits.md#native-windows-and-macos-production-proxy-validation)
- [Native symbol, schematic and footprint preview renderer boundary](native-ui-platform-audits.md#native-preview-renderer-and-ownership-boundary) — consumer scope #31 section 2; source-only, no KUA preview API implemented.
- [Native library-browser/provider registration boundary](native-ui-platform-audits.md#native-library-browser-integration-point) — consumer scope #31 section 7; source-only, no KUA provider API implemented.


## Mainline continuation — prior checkpoint main 66fe0d5 (2026-12-26)

This index is refreshed against exact main `66fe0d5e0c49b140621feeed7c9c148fa6d0990b`.
The recent source-only merges below update source evidence and audit baselines; none
adds a KUA runtime capability or closes a root/consumer acceptance gate.

- [PR #330](https://github.com/Uhrendoktor/kicad-unstable-api/pull/330) merged as
  `49af490`. The KiCad `d51e9b` to `b720909` audit found no reusable Eeschema or
  PCB footprint 2D preview factory. This remains consumer issue #31 section 2,
  not a KUA preview API. PR run [#51867023022](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867023022)
  passed Ubuntu, Windows, macOS and Sway. Its immediate main run was cancelled
  when follow-up changes landed; descendant main run #51868028703 passed.
- [PR #331](https://github.com/Uhrendoktor/kicad-unstable-api/pull/331) merged as
  `94a1478`, refreshing the integration index against parent `3ca33ab` and
  recording the #326 GAL hit-test / #327 layer-ID contract audits. PR run
  [#51867289586](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867289586)
  and post-merge run [#51867456438](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867456438)
  passed the applicable Ubuntu/Windows/macOS/Sway and cleanup matrix.
- [PR #328](https://github.com/Uhrendoktor/kicad-unstable-api/pull/328) merged as
  `7c363c6` after final-head run
  [#51867396369](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867396369)
  passed Ubuntu, Windows, macOS and Sway. It re-verifies the PCB commit
  boundary through KiCad master `b720909`: `BOARD_COMMIT::Push()` remains the
  native owner of board/selection cleanup; `CheckItemCollisions` is not a
  transaction endpoint. Post-merge main run
  [#51867630510](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867630510)
  passed Ubuntu, Windows, macOS, Sway and cleanup.
- [PR #334](https://github.com/Uhrendoktor/kicad-unstable-api/pull/334) merged as
  `0c91d42`, re-verifying the native action/toolbar/transaction boundary from
  KiCad master `d51e9b` to `b720909` (10 commits / 22 paths). The new collision
  query remains on the normal board API-server route; removing Barcode from
  the default toolbar is only a layout change; dispatch and commit bridge
  implementation files remain unchanged. PR run
  [#51867676793](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867676793)
  and main run [#51867832215](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867832215)
  passed Ubuntu, Windows, macOS, Sway and cleanup.
- [PR #332](https://github.com/Uhrendoktor/kicad-unstable-api/pull/332) merged as
  `66fe0d5`, clarifying `ui_view_to_world` / `ui_view_to_screen`: pixel inputs
  versus world-IU outputs, exact `absolute` values, null/non-finite rejection
  and preservation of output buffers on failure. This was documentation/test
  coverage only, not a new runtime capability. PR run
  [#51867738960](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51867738960)
  and post-merge main run
  [#51868028703](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868028703)
  passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source smoke and
  standalone formatter were skipped for docs/test-only scope.

Historical owner-controlled implementation-branch divergence at main
`66fe0d5e0c49b140621feeed7c9c148fa6d0990b` (superseded by the current snapshot below):

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| #195 | 36 / 82 | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
| #201 | 62 / 83 | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
| #223 | 1 / 62 | RAII selection; live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
| #138 | 32 / 170 | Built-in field snapshots; downstream of #201 and lacking current-head acceptance. |
| #145 | 3 / 166 | Cross-probe; downstream of #201 then #138 and lacking current-head acceptance. |
| #139 | 85 / 170 | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). No native capability, ABI/runtime or acceptance
checkbox changed in these documentation and source-audit merges.


## Mainline continuation — prior checkpoint main 30114e3 (2026-12-26)

This index is refreshed against exact main
`30114e3aba400b4cf9da94a9b2a9a9cb40582bba`. The current KiCad source
mirror master remains `b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the
accepted KUA production/runtime pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`.

Recent source and documentation work since the prior `66fe0d5` checkpoint:

- [#333](https://github.com/Uhrendoktor/kicad-unstable-api/pull/333)
  merged as `7e0a58c`, documenting native GAL view getter units/state and
  refresh side effects with source-backed regression coverage. Its exact-head
  run [#51868563080](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868563080)
  passed Ubuntu, Windows, macOS and Sway. This does not add a GAL operation.
- [#335](https://github.com/Uhrendoktor/kicad-unstable-api/pull/335)
  merged as `cab51c9`, synchronizing the capability catalogue and integration
  gate index through the #330/#331/#332/#334 audits. Its exact-head run
  [#51868551340](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868551340)
  passed Ubuntu, Windows, macOS and Sway. It changed no capability count or
  root/consumer acceptance state.
- [#337](https://github.com/Uhrendoktor/kicad-unstable-api/pull/337)
  merged as `d9cbd9a`, re-verifying the Symbol Editor dispatch boundary from
  KiCad source `e3efa3e` to `b720909` (11 commits / 23 paths). The accepted
  in-process hook still targets the primary Eeschema frame and does not route
  to a Symbol Editor player. Final PR run
  [#51868689103](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868689103)
  and post-merge main run
  [#51868839470](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868839470)
  passed Ubuntu, Windows, macOS, Sway and cleanup. This is source-only; no
  Symbol Editor API is claimed.
- [#338](https://github.com/Uhrendoktor/kicad-unstable-api/pull/338)
  merged as `cac6e1a`, re-verifying exact sheet navigation from KiCad master
  `f1071ac` to `b720909` (12 commits / 49 paths). None of the changed paths
  touches Eeschema navigation, KIAPI/KIFACE/KIWAY routing or TOOL_MANAGER.
  The item-bearing `FocusOnItems` and filename-first legacy mail limitations
  remain. Corrected exact-head PR run
  [#51868774525](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51868774525)
  passed Ubuntu, Windows, macOS and Sway; post-merge main run
  [#51869011259](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869011259)
  passed Ubuntu, Windows, macOS, Sway and cleanup.
- [#340](https://github.com/Uhrendoktor/kicad-unstable-api/pull/340)
  merged as `30114e3`, re-verifying cross-probe from KiCad master
  `d51e9b` to `b720909` (10 commits / 22 paths). The protobuf, Eeschema/PCB
  senders/receivers, standalone client and KIWAY mail route are unchanged.
  Standalone result remains outer-envelope only; project-mode KIWAY is
  synchronous but result-less; Eeschema still reads only the first net name.
  Exact-head PR run
  [#51869142334](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869142334)
  passed Ubuntu, Windows, macOS and Sway; push/Sway run
  [#51869138517](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869138517)
  passed. Post-merge main run
  [#51869311583](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869311583)
  passed Ubuntu, Windows, macOS, Sway and cleanup. No KUA cross-probe
  capability is implemented by this source audit.

Historical owner-controlled implementation-branch divergence at main
`30114e3aba400b4cf9da94a9b2a9a9cb40582bba` (superseded by the current snapshot below):

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 87** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
| [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 88** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 67** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 175** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 171** | Downstream of #201 then #138; stale base, protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 175** | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). The source-only audits and documentation updates
above add no native capability, ABI/runtime behavior or accepted root/consumer
functionality. Do not treat skipped exact-source or formatter jobs as passes.


## Historical mainline continuation — main 7f3c8af (2026-12-26; superseded by PR #341)

This snapshot was refreshed against exact main
`7f3c8af187ecfa7ae783ea83d1311a5847e86d16`, before PR #341. It is retained
as historical evidence; the current-main integration update follows.

- [#339](https://github.com/Uhrendoktor/kicad-unstable-api/pull/339)
  merged as `7f3c8af`, defining exact zero/nonzero mappings for the public wx
  Boolean flag operations and adding a Doxygen-to-native-adapter regression.
  Final-head PR run
  [#51869309819](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869309819)
  passed Ubuntu, Windows, macOS and Sway; push/Sway run
  [#51869303483](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869303483)
  passed. Post-merge main run
  [#51869523274](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869523274)
  passed the Ubuntu, Windows, macOS, Sway and cleanup jobs. The exact-source
  KiCad and standalone-format jobs were skipped by path filtering because the
  change is documentation and Python regression coverage only.
- Owner-controlled implementation-branch divergence against exact main
  `7f3c8af187ecfa7ae783ea83d1311a5847e86d16` is now #195 36/88, #201 62/89,
  #223 1/68, #138 32/176, #145 3/172 and #139 85/176 (ahead/behind). #139
  remains superseded by #201 and must not be merged as a competing path.

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). PR #339 changes no host runtime, ABI layout,
capability count or root/consumer acceptance checkbox.


## Historical mainline continuation — main 26f3dacc (2026-12-26; superseded by PR #342)

This historical snapshot records exact main
`26f3daccd06140ef9e143c25325bf02c1277ee44`, before PR #342 merged. The
current KUA source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`,
and the audited KiCad master remains `b720909b6cf1e733af35e37b4d6fc0b513bb8731`.

- [PR #341](https://github.com/Uhrendoktor/kicad-unstable-api/pull/341)
  merged as `26f3dacc`, correcting the integration-gate index baseline,
  adding the PR #339 Boolean-contract merge evidence, and synchronizing the
  six owner-branch divergence counts. Final PR run
  [#51869859809](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869859809)
  passed Ubuntu, Windows, macOS and Sway. Post-merge main run
  [#51870035071](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870035071)
  passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source and standalone
  formatting were skipped for the docs-only change.
- Current owner-controlled implementation-branch divergence against exact
  main `26f3daccd06140ef9e143c25325bf02c1277ee44` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 89** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 90** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 69** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 177** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 173** | Downstream of #201 then #138; stale base, protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 177** | Superseded duplicate of #201; do not merge. |

- [PR #336 — reject non-finite GAL overlay inputs](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336)
  is an active supervisor hardening change, not a new capability. Its
  final-head Ubuntu/Windows/macOS formatter, adapter/ABI/installer matrix and
  Sway checks pass on head `f6a9ac3a7046bc8c3b444946df0b20283af58d0c`.
  Exact-source validation [#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087)
  has passed the official PPA and exact KiCad nightly package installation,
  and is still building the matching wxWidgets 3.4 development package.
  Production proxy compilation, Eeschema/PCB live smoke, diagnostics and
  graceful KIFACE shutdown have not yet run; this change is not accepted
  until that exact-head job reaches terminal success.
- The active narrow-implementation table above is the current-head snapshot;
  the tables retained in the historical #335/#340 sections are explicitly
  labeled as historical.

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). No capability, ABI/runtime or acceptance checkbox
changed in the documentation-index refresh.


## Historical mainline continuation — main 3d2f769 (2026-12-26; superseded by PR #345)

This historical snapshot records exact main
`3d2f7692c4eebd8cbdc45eb3ab61efbb6e5f353f`, before PR #345 merged. The
current KUA production source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`,
and the upstream source boundary is audited through KiCad master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`.

- Mainline capability-catalogue synchronization commit
  `2e94216f21bca7ea2ab03d40bcdf5813184576fb` updated the catalogue against
  the latest native audits. Its post-merge main run
  [#51870522001](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870522001)
  reached terminal success.
- [PR #342](https://github.com/Uhrendoktor/kicad-unstable-api/pull/342)
  merged as `3d2f769`, re-verifying the Windows/macOS production-build
  boundary from KiCad master `c00f0ef` to `b720909` (5 commits / 8 paths).
  The delta is confined to 3D viewer / Windows shell preview rendering, PCB
  Calculator layout, PCB toolbar layout and DRC exclusion restoration. It
  does not alter Windows/macOS CI runners, toolchains, wxWidgets discovery,
  signing, KIFACE/CMake targets, KIWAY or the KUA native builder/live-smoke
  path. Final-head PR run
  [#51870613759](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870613759)
  and push run
  [#51870608797](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870608797)
  passed. Post-merge main run
  [#51870793286](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870793286)
  passed Ubuntu, Windows, macOS, Sway and cleanup. This is a source-only
  audit and does not provide production-proxy or live-editor acceptance on
  Windows/macOS.
- Current owner-controlled implementation-branch divergence against exact
  main `3d2f7692c4eebd8cbdc45eb3ab61efbb6e5f353f` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 91** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 92** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 71** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 179** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 175** | Downstream of #201 then #138; stale base, protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 179** | Superseded duplicate of #201; do not merge. |

- [PR #336 — reject non-finite GAL overlay inputs](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336)
  is an active supervisor hardening change, not a new capability. Its
  final-head Ubuntu/Windows/macOS formatter, adapter/ABI/installer matrix and
  Sway checks pass on head `f6a9ac3a7046bc8c3b444946df0b20283af58d0c`.
  Exact-source validation [#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087)
  has passed the official PPA and exact KiCad nightly package installation,
  and is still building the matching wxWidgets 3.4 development package.
  Production proxy compilation, Eeschema/PCB live smoke, diagnostics and
  graceful KIFACE shutdown have not yet run; this change is not accepted
  until that exact-head job reaches terminal success.
- The active narrow-implementation table above is the current-head snapshot;
  the tables retained in the historical #335/#340 sections and the prior
  #341 continuation are explicitly historical checkpoints.

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). The #342 source audit changes no native capability,
ABI/runtime or root/consumer acceptance checkbox.


## Historical mainline continuation — main fed4871 (2026-12-26; superseded by PRs #352–#354)

This index is refreshed against exact main
`c05f94199101b507069c90892ae4bc9d308d4a14`. The current KUA production
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`, and the
upstream source boundary is audited through KiCad master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`.

- [PR #345](https://github.com/Uhrendoktor/kicad-unstable-api/pull/345)
  merged as `fed4871`, clarifying command-ID semantics for the menu API
  against the native adapter. Append/insert assign IDs to new items; delete
  resolves an existing item in the menu/submenu hierarchy; enable/check and
  label/state operations resolve existing items; binding a command ID to
  `wxEVT_MENU` does not find or create an item; submenu attachment assigns a
  new ID and rejects duplicates in the parent hierarchy. Final-head PR run
  [#51870873459](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51870873459)
  passed Ubuntu, Windows, macOS and Sway. The earlier Windows HTTP 503 did
  not recur on the successful final-head run. Post-merge main run
  [#51871373477](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51871373477)
  passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
  KiCad smoke and standalone formatting were skipped for this
  documentation/header-comment/Python-test-only change.
- Current owner-controlled implementation-branch divergence against exact
  main `c05f94199101b507069c90892ae4bc9d308d4a14` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 92** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 93** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 72** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 180** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 176** | Downstream of #201 then #138; stale base, protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 180** | Superseded duplicate of #201; do not merge. |

- [PR #336 — reject non-finite GAL overlay inputs](https://github.com/Uhrendoktor/kicad-unstable-api/pull/336)
  merged as [`c05f941`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/c05f94199101b507069c90892ae4bc9d308d4a14).
  It rejects NaN and positive/negative infinity in all RGBA channels and
  line width, and in all coordinate/radius inputs to the legacy GAL line,
  circle and rectangle primitives. The final-head Ubuntu/Windows/macOS
  adapter/ABI/installer matrix, Sway integration and pinned formatting passed
  on `f6a9ac3a7046bc8c3b444946df0b20283af58d0c`. Exact-source PR run
  [#51869469087](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087)
  passed all 28 steps: matching KiCad nightly and wxWidgets 3.4 validation,
  both Linux production KIFACE proxy builds, rejection of wxWidgets 3.2-only
  imports, live-smoke extension build/link, real Eeschema and PCB Editor
  non-finite overlay smoke, diagnostics, graceful shutdown, symbolication,
  artifact upload and cleanup. The smoke injected NaN, +infinity and
  -infinity into every affected numeric parameter; the aggregate canvas-input
  smoke passed in both editors. Artifact
  [17882093930](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51869469087).
  Post-merge main run
  [#51873226866](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51873226866)
  passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. The exact
  production-proxy/live-editor evidence is Linux-specific; this does not
  close the separate Windows/macOS production build/signing boundary. The
  change adds no new KUA capability and changes no root/consumer acceptance
  checkbox.
- The active narrow-implementation table above is the current-head snapshot;
  the tables retained in the historical #335/#340 sections and prior
  #341/#342 continuations are explicitly historical checkpoints.

Root issue #3 remains 67/75 checked (8 open); consumer issue #31 remains
33/59 checked (26 open). The #345 documentation change adds no native
capability, ABI/runtime behavior or accepted root/consumer functionality.


## Historical mainline continuation — main 7219d9c (2026-12-26; superseded by PR #356)

This index is refreshed against exact main
`7219d9cb133d655f057639d116906c92890e2963`. The accepted production
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`, and the
upstream source audit pin remains KiCad master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`.

- [PR #347](https://github.com/Uhrendoktor/kicad-unstable-api/pull/347)
  merged as `f5f6cd5`, keeping Linux window-control helpers in their owning
  module rather than compatibility re-exports. Final-head run
  [#51871324591](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51871324591)
  passed Ubuntu, Windows, macOS and Sway. This is a Python module-boundary
  refactor; no native capability or acceptance checkbox changed.
- [PR #352](https://github.com/Uhrendoktor/kicad-unstable-api/pull/352)
  merged as `8cb08d6`, synchronizing the capability catalogue and history
  with the accepted finite-input/no-mutation contracts for legacy GAL overlay
  style, line, circle and rectangle operations. Final-head run
  [#51874297956](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51874297956)
  passed Ubuntu, Windows, macOS and Sway. Documentation-only; the exact
  production behavior and live-editor evidence are from #336.
- [PR #353](https://github.com/Uhrendoktor/kicad-unstable-api/pull/353)
  merged as `cf02a8d`, restoring declaration-driven public API documentation
  and ABI inventory validation without assertions over private adapter
  implementation text or private C++ layout. It checks all eight capability
  tables/188 operations, parameter names/order and Doxygen payloads,
  reference/example links, public structs/fields/enums, callbacks/lifecycle
  fields, ABI macros, C++ SDK/plugin macro declarations and semantic contracts.
  Final-head run [#51875623146](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51875623146)
  passed the 73-test plugin suite and Sway.
- [PR #354](https://github.com/Uhrendoktor/kicad-unstable-api/pull/354)
  merged as `7219d9c`, compiling the original sizer-layout, notebook-pages
  and window-controls C sources into three standalone CTest executables and
  invoking their exported lifecycle callbacks against a deterministic fake
  KUA host. The tests verify observer-before-create, reset isolation,
  unobserve-before-destroy, normal UI operations, parent DESTROYING
  invalidation without UI calls, and no UI calls during final shutdown.
  Final-head run [#51877633748](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51877633748)
  passed clang-format, CMake build and CTest on Ubuntu, Windows and macOS;
  Sway graceful-close passed. Post-merge main run
  [#51878020392](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51878020392)
  passed Ubuntu, Windows, macOS, Sway and cleanup. This does not replace the
  distinct AUI pane-profile cleanup contract.
- [PR #346](https://github.com/Uhrendoktor/kicad-unstable-api/pull/346)
  remains open and owner-controlled. Its current head
  `e305262eb5568a5f6a24543c0fb0e33f08f68403` passes final-head run
  [#51917416250](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917416250)
  on Ubuntu, Windows, macOS and Sway; the earlier stale-link failure was
  corrected. However, the deletion of
  `tests/test_c11_aui_shutdown_contract.py` still removes the only direct
  guard for the AUI sample's reset/unobserve/detach/destroy/frame-destroy/
  final-shutdown lifecycle. The #354 CTest covers three other C samples,
  not AUI. Keep the AUI guard or add compiled fake-host lifecycle coverage
  before merging #346. Other example-specific test deletions also require
  deliberate disposition; green reduced-suite CI alone is not proof of
  equivalent contract coverage.
- Current owner-controlled implementation-branch divergence against exact
  main `7219d9cb133d655f057639d116906c92890e2963` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 100** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 101** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 80** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 188** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 184** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 188** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). No capability, ABI/runtime or acceptance checkbox changed by
  these test/documentation/refactor merges.


## Historical mainline continuation — main d537f3f (2026-12-26; superseded by PR #361)

This index is refreshed against exact main
`d537f3f399f859f2c70449dd3b416f6eefd7fc66`. The accepted production
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`, and the
upstream source audit pin remains KiCad master
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`.

- [PR #356](https://github.com/Uhrendoktor/kicad-unstable-api/pull/356)
  merged as `d537f3f`, adding compiled lifecycle coverage for the actual
  `examples/c/aui-pane-profile/aui_pane_profile.c` source. The fake-host
  CTest invokes the exported reset/frame-destroy/shutdown callbacks and checks
  wrong-editor reset isolation, unobserve-before-detach/destroy, stale-manager
  child ownership and no UI calls during parent destruction/final shutdown.
  Final-head PR run
  [#51917722235](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917722235)
  passed Ubuntu, Windows, macOS and Sway; each desktop CTest passed the AUI
  lifecycle test. Post-merge main run
  [#51917963589](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917963589)
  passed Ubuntu, Windows, macOS, Sway and cleanup. Together with #354, the
  AUI plus sizer/notebook/window-controls C sample lifecycle contracts now
  have compiled callback coverage.
- [PR #346](https://github.com/Uhrendoktor/kicad-unstable-api/pull/346)
  remains open and owner-controlled at head
  `e305262eb5568a5f6a24543c0fb0e33f08f68403`, based on `7219d9c`.
  Its current-head PR run
  [#51917416250](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917416250)
  passed Ubuntu, Windows, macOS and Sway after the stale history link was
  corrected. Public declaration/documentation inventory is replaced by #353;
  the sizer/notebook/window-controls lifecycle checks by #354; and the AUI
  lifecycle check by #356. The remaining deleted GUI-dispatch, menu
  ownership/popup, Symbol Editor, C++ example, schematic-fixture and
  canvas-input contract checks still need explicit retention, replacement,
  or documented rationale before the broad cleanup can be treated as
  equivalent. Do not equate green reduced-suite CI with proof that these
  example-specific contracts are covered.
- Current owner-controlled implementation-branch divergence against exact
  main `d537f3f399f859f2c70449dd3b416f6eefd7fc66` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 103** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 104** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 83** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 191** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 187** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 191** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). PR #356 adds regression evidence only; it changes no KUA
  capability or root/consumer acceptance checkbox.


## Historical mainline continuation — main 573f040 (2026-12-26; superseded by PR #364)

This index is refreshed against exact main
`573f04083617dce8dc5f53e993e08de2d31fa925`. The accepted production KiCad pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #360](https://github.com/Uhrendoktor/kicad-unstable-api/pull/360)
  merged as `573f040`, re-auditing 23 KiCad master commits / 45 changed
  paths since `c00f0ef`. The new Eeschema group transform, move and wire
  trimming helpers remain internal; no KIFACE action/transaction bridge was
  added. The sheet no-connect lookup changed, but navigation/request/mail
  files did not. The action/commit and exact-path navigation conclusions
  remain unchanged. This is source-only master evidence, not validation of
  the accepted production pin.
- [PR #356](https://github.com/Uhrendoktor/kicad-unstable-api/pull/356)
  merged as `d537f3f`, providing compiled AUI sample lifecycle coverage.
  Final-head run [#51917722235](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917722235)
  and post-merge run [#51917963589](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917963589)
  passed their applicable platform and Sway/cleanup matrices.
- [PR #346](https://github.com/Uhrendoktor/kicad-unstable-api/pull/346)
  remains open and owner-controlled at head
  `e305262eb5568a5f6a24543c0fb0e33f08f68403`, still based on `7219d9c`.
  Its reduced-suite CI is green, and the deleted public API inventory plus
  the four C sample lifecycle guards are now covered by #353, #354 and #356.
  Other deleted GUI-dispatch, menu ownership/popup, Symbol Editor, C++
  example, schematic-fixture and canvas-input contracts still require
  retention, replacement or documented rationale before the broad cleanup
  can be considered equivalent.
- Current owner-controlled implementation-branch divergence against exact
  main `573f04083617dce8dc5f53e993e08de2d31fa925` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 106** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 107** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 86** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 194** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 190** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 194** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). PR #360 is source-documentation only; no KUA capability or
  root/consumer acceptance checkbox changed.


## Historical mainline continuation — main d71ac94 (2026-12-26; superseded by PR #366)

This index is refreshed against exact main
`d71ac949b2cff3bf880b98fb40603ba8aba17f42`. The accepted production KiCad pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #362](https://github.com/Uhrendoktor/kicad-unstable-api/pull/362)
  merged as `0a2c129`, replacing the GUI-dispatch source-inspection guard
  with a compiled CTest that executes the real `gui_dispatch.c` callbacks.
  It checks queued-not-inline delivery, pending-state protection, normal
  completion, rejected queue handling and safe callback suppression after
  shutdown. Final-head run
  [#51919382374](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51919382374)
  and post-merge run
  [#51919602930](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51919602930)
  passed Ubuntu, Windows, macOS and Sway.
- [PR #363](https://github.com/Uhrendoktor/kicad-unstable-api/pull/363)
  merged as `d71ac94`, replacing menu-popup source-order checks with a
  compiled CTest that executes the real `menu_popup_replace.c` callbacks.
  It checks reset deferral during a nested popup, ordered menu cleanup,
  frame destruction during popup without post-return UI calls, and rejected
  deferred-post fallback. Final-head run
  [#51919862540](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51919862540)
  and post-merge run
  [#51920059720](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51920059720)
  passed Ubuntu, Windows, macOS and Sway.
- PR #353/#354/#356 remain the merged public API inventory and four other C
  sample lifecycle replacements. Together with #362/#363, the GUI-dispatch
  and menu-popup gaps in owner PR #346 are also replaced on main.
- [PR #346](https://github.com/Uhrendoktor/kicad-unstable-api/pull/346)
  remains open and owner-controlled at head
  `e305262eb5568a5f6a24543c0fb0e33f08f68403`, still based on `7219d9c`.
  Remaining deleted checks include menu ownership/append-insert semantics,
  Symbol Editor, graphics/canvas-input event contracts, C++ selection/window
  and wxWidgets example checks, and schematic fixture assertions. These
  still require retention, behavioral replacement or documented rationale.
- Current owner-controlled implementation-branch divergence against exact
  main `d71ac949b2cff3bf880b98fb40603ba8aba17f42` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 109** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 110** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 89** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 197** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 193** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 197** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). PR #362/#363 add regression coverage only; they change no KUA
  capability or root/consumer acceptance checkbox.


## Historical mainline continuation — main e5f1851 (2026-12-26; superseded by PR #381)

This index is refreshed against exact main
`e5f18518c332794eb6c2ab59b426a6e12d89e4e9`. The accepted production KiCad pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #346](https://github.com/Uhrendoktor/kicad-unstable-api/pull/346)
  merged as `a422f8d`. Its final revision removes source-inspection-only
  Python assertions, keeps compiled C-sample lifecycle replacements already
  merged on main, preserves the C++ example build and schematic fixture
  integrity checks, and removes the stale Markdown link to the retired C11
  lifecycle test. Final-head [#51917416250](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51917416250)
  and post-merge [#51924856292](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51924856292)
  passed Ubuntu, Windows, macOS and Sway; post-merge cleanup passed.

- [PR #367](https://github.com/Uhrendoktor/kicad-unstable-api/pull/367)
  merged as `51f410f`, adding `kua_c11_symbol_editor_open_test` over the
  actual C11 window-hierarchy inspector. It verifies the Eeschema frame is
  passed to `ui_symbol_editor_open`, only the returned opaque Symbol Editor
  root is enumerated, and a failed/zero open is not enumerated. Final-head
  [#51921982334](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51921982334)
  and post-merge [#51922181979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51922181979)
  passed Ubuntu, Windows, macOS and Sway. This is open/reuse example coverage,
  not library-symbol load/save dispatch.

- [PR #368](https://github.com/Uhrendoktor/kicad-unstable-api/pull/368)
  merged as `3193f10`. It removed the remaining overlay implementation-
  fragment assertion and removed the declaration/documentation inventory test
  plus its plugin-CI wrapper. Final-head [#51924999550](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51924999550)
  passed Ubuntu, Windows, macOS and Sway; post-merge [#51925261831](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51925261831)
  passed Sway while platform and exact-source jobs were skipped. PR #336 still
  supplies exact-source live-editor evidence for NaN/±infinity rejection.

- [PR #373](https://github.com/Uhrendoktor/kicad-unstable-api/pull/373)
  merged as `665ecc6`, removing the last public-header text assertion from
  schematic sheet-navigation proposal tests while retaining proposal-document
  checks. Final-head [#51925551434](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51925551434)
  and post-merge [#51925818098](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51925818098)
  passed Ubuntu, Windows, macOS and Sway. This was test hygiene only.

- The documentation-inventory removal in #368 is materially different from
  private source-fragment cleanup. The Python suite no longer checks the
  188-operation public declaration inventory, Doxygen parameter/return
  coverage, exact-once API-reference mapping, or canonical example links.
  No generated-Doxygen-XML or API-manifest replacement is present on main.
  The automated documentation-coverage item in SDK issue #117 remains open.
  This PR corrects `docs/api/README.md`; a future validator should consume
  generated Doxygen XML or a reviewed explicit manifest rather than inspect
  private source fragments.

- [PR #370](https://github.com/Uhrendoktor/kicad-unstable-api/pull/370)
  merged as `e20bfe6`, adding `kua_c11_graphics_overlay_view_test`.
  It compiles and executes the real `graphics_overlay_view.c` callbacks
  against a deterministic fake host: capability validation, editor-frame
  observation, view sampling/transforms, overlay primitives, fit/restore,
  duplicate notifications, reset cleanup, frame-destruction invalidation,
  failure cleanup and shutdown. Final-head [#51925610404](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51925610404)
  and post-merge [#51925830264](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51925830264)
  passed Ubuntu, Windows, macOS and Sway; post-merge cleanup passed.

- [PR #375](https://github.com/Uhrendoktor/kicad-unstable-api/pull/375)
  merged as `1a97c29`, adding `kua_c11_graphics_overlay_view_layer_state_test`
  alongside the default-off CTest. The second build sets
  `KUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE=1` and
  `KUA_GRAPHICS_EXAMPLE_LAYER_ID=42`; it checks one visible call with value
  1 and one display-only call with value 0 for that frame/layer. Final-head
  [#51926181660](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51926181660)
  passed Ubuntu, Windows, macOS and Sway. The post-merge run
  [#51926443845](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51926443845)
  passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. The exact-source
  live-editor and formatting jobs were skipped. PR #377 was closed as a
  duplicate after its first run failed on Ubuntu, Windows and macOS; no
  duplicate changes were merged.

- [PR #376](https://github.com/Uhrendoktor/kicad-unstable-api/pull/376)
  merged as `e5f1851`, replacing the deleted CMake wxWidgets metadata-consumer
  source-fragment check with a behavioral fixture. It generates metadata for
  the active toolchain, configures a real consumer, compiles and links a probe
  using the metadata-supplied include/library paths and compile/link options,
  runs CTest, and checks rejection of malformed schema, compiler/path/system/
  architecture/port mismatches, static runtime metadata and missing or empty
  dependency paths. Final-head [#51926407141](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51926407141)
  passed Ubuntu, Windows, macOS and Sway. Post-merge
  [#51926809676](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51926809676)
  passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. The exact-source
  and formatter jobs were skipped by workflow conditions. This validates the
  CMake metadata consumer behavior;
  it does not claim a live KiCad C++ wx editor module or cross-platform native
  production-proxy acceptance.

- Canvas-input and geometric-candidate behavior remains exercised by
  `tests/native/real_smoke_canvas_input.cpp` and
  `tests/native/real_smoke_canvas_item_candidate.cpp`: event coordinates,
  enter/leave/move, pass-through versus consumption, popup/key delivery,
  unsubscribe/stale-token behavior, native candidate parity, ambiguous
  no-write and invalid-input handling. The candidate query is geometric only;
  exact visible/topmost hit testing still needs a KiCad-owned render-order
  bridge. Event-field docs are part of the unautomated documentation gap above.

- Shared/nested schematic hierarchy fixtures feed the native document-view
  smoke and pinned hierarchy checks; exact-path navigation to an arbitrary
  empty sheet remains unavailable. The removed Python fixture guard was
  structural, not proof of such navigation.

- The C++ selection/window target has an earlier exact-source build record
  [#51842162595](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51842162595),
  but that evidence compiled the target and did not stage/load it in both
  editors. PR #195 still owns the shared loader/runner and its C++ wx parent
  lifecycle smoke; PR #223's RAII selection module needs live staging and
  deterministic callback/self-unsubscribe evidence through #195. Both remain
  owner-controlled and untouched. The wx metadata build configuration has
  exact-source workflow coverage, but Windows/macOS full production-proxy/live
  editor acceptance remains separate.

- Current owner-controlled implementation-branch divergence against exact
  main `e5f18518c332794eb6c2ab59b426a6e12d89e4e9` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 119** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 120** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 99** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 207** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 203** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 207** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). PRs #346, #367, #368, #370, #373, #375 and #376 change
  tests/documentation coverage only; they add no accepted KUA capability or
  change to these issue acceptance counts.


## Current mainline continuation — main 7a57e71 (2026-12-26)

This index is refreshed against exact main
`7a57e71dbbad952a716b0b30505083c7bc8d1974`. The accepted production KiCad pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #378](https://github.com/Uhrendoktor/kicad-unstable-api/pull/378)
  merged as `5bea33b`, strengthening the #376 CMake wx metadata consumer
  fixture. The test now explicitly checks that metadata wx compile options,
  runtime ABI compile options and link options are present on the target,
  rather than inferring forwarding solely from a successful link. Final-head
  run [#51927605446](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51927605446)
  passed Ubuntu, Windows, macOS and Sway. Post-merge
  [#51927999419](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51927999419)
  passed Sway; desktop matrix and exact-source/formatting jobs were skipped
  by push-workflow conditions.
- [PR #379](https://github.com/Uhrendoktor/kicad-unstable-api/pull/379)
  merged as `7a57e71`, removing the regex/source-text KIFACE ABI guard,
  its Python retry/parser tests and its workflow invocation. The compiled
  `kiface_adapter_forwarding` CTest still exercises adapter forwarding
  against the test projection, and the exact-source production job compiles
  the complete proxy against matching KiCad headers. The research/docs text
  now makes that distinction explicit; regex-derived vtable assertions are
  not claimed as runtime evidence. Final-head
  [#51927674854](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51927674854)
  and post-merge
  [#51927921161](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51927921161)
  passed Ubuntu, Windows, macOS and Sway; post-merge branch cleanup passed.
- The CMake wx metadata consumer contract from #376 remains covered by
  actual configure/build/CTest and negative metadata cases; #378 adds
  explicit compile/link option-property assertions. This does not claim
  full native production-proxy or live C++ wx editor acceptance on Windows
  and macOS.
- Current owner-controlled implementation-branch divergence against exact
  main `7a57e71dbbad952a716b0b30505083c7bc8d1974` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 122** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 123** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 102** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 210** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 206** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 210** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open); consumer issue #31
  remains 33/59 checked (26 open); SDK issue #117 remains 14/35 checked
  (21 open). PRs #378/#379 are validation/test-harness changes only; they
  add no accepted KUA capability or change to these issue acceptance counts.


## Current mainline continuation — main 51b0a8d (2026-12-26)

This entry supersedes the older mainline checkpoints above. Current main is
`51b0a8d781a343fb0afa149130c69fb97941e0ee`.

- [PR #381](https://github.com/Uhrendoktor/kicad-unstable-api/pull/381)
  merged as `51b0a8d`, restoring a structured public C-ABI documentation
  audit without private implementation-fragment assertions. The validator
  parses the eight capability tables into a C AST and checks all 188
  operations for a Doxygen brief, exact parameter names/order and non-empty
  parameter descriptions, a return description, and existing canonical
  example paths. It compares the extracted operation set with the API
  reference function index and published operation count. The parser blanks
  comments only in its parser-input copy, preserving line positions and
  string/character literals.
- Final rebased PR matrix
  [#51929043919](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51929043919)
  and post-merge main run
  [#51929299515](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51929299515)
  passed Ubuntu, Windows, macOS and Sway; post-merge branch cleanup passed.
  Exact-source KiCad smoke and formatting jobs were skipped by their workflow
  conditions for this docs/test-only change.
- **Coverage remains partial:** #381 does not inventory public structs and
  fields, enum values, callback typedefs, lifecycle descriptor fields, C++
  SDK declarations or plugin/ABI macros. SDK issue #117's broad documentation
  automation checkbox and the distinct all-operations semantic-depth
  requirement therefore remain open. No issue acceptance checkbox or
  capability count changes as a result of #381.
- A broader generated-Doxygen-XML candidate remains off main at
  `test/doxygen-xml-api-contract-inventory-20261226`
  (`a107cc6978b8c79b98ba6f35543e2147670955fe`). It covers the additional
  public type/callback/C++/macro categories, but is 26 commits ahead and 7
  behind this mainline and changes the shared
  `.github/workflows/native-loader.yml`, public headers and documentation.
  PR #195 owns that shared loader/runner. Treat the candidate as a coordination
  and rebase item; do not merge its workflow changes or transplant them into
  #195 without the owner's review.
- Read-only tree curation on this mainline found 216 tracked files, 61
  Markdown/text-like paths under the repo-entropy extension filter, no
  duplicate Git blob contents for files up to 2 MB, and 19 README.md files
  (mostly intentional example-specific guides). The workspace `repo-entropy`
  script was not run locally in this environment; its root-relative link
  resolver misclassifies nested relative links as broken. The repository's
  source-relative Markdown navigation test is the reliable link-integrity
  gate. Historical audit/proposal documents remain intentional records, not
  deletion candidates based only on age or legacy wording.
- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 14/35 checked
  (21 open). PR #381 changes documentation validation only; it adds no
  accepted KUA capability or issue acceptance checkbox.

## Current mainline continuation — main 88a96c8 (2026-12-26)

This entry supersedes the earlier mainline snapshots above. Current main is
`88a96c8c26c5efdf70178f240de9e26725019e61`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #382](https://github.com/Uhrendoktor/kicad-unstable-api/pull/382)
  merged as `65b049f`. It reverified the native integration boundaries from
  KiCad source mirror `b720909` to `1ed62b5` (18 commits / 37 changed
  paths). The upstream Eeschema group move/rotate/mirror and connectivity
  changes do not add a KUA/KIFACE action-dispatch or document-transaction
  service. Cross-probe transport/acknowledgement, GAL hidden-state/painter
  ordering, and Windows/macOS production build/signing/proxy boundaries
  remain unchanged. This is source-only re-verification, not new KUA
  capability or production acceptance.

- [PR #385](https://github.com/Uhrendoktor/kicad-unstable-api/pull/385)
  merged as `88a96c8`, extending the pycparser AST-based public API
  documentation validator restored by #381. The inventory now checks all
  188 capability operations across eight tables and the reference function
  index, plus 16 public structs / 94 data fields, 16 named enums and one
  anonymous enum / 98 enumerators, seven callback typedefs, four lifecycle
  callback fields, two plugin registration macros and one ABI-version macro.
  Macro parsing handles function-like plugin macros and the object-like ABI
  version define, associates each with its immediately preceding Doxygen
  block, and validates parameter order and canonical example/see targets.
  `docs/api/README.md` now describes the actual automated C coverage.
  Final-head [#51933207941](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51933207941)
  passed Ubuntu, Windows, macOS and Sway; the desktop Python suite passed
  211 tests (one skipped). The post-merge main run
  [#51933442229](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51933442229)
  subsequently reached terminal success on Ubuntu, Windows, macOS, Sway and
  merged-branch cleanup. Exact-source live-editor and changed-C/C++ formatter
  jobs were skipped by workflow conditions.
  C++ SDK declaration-documentation coverage and semantic-depth validation
  remain open in SDK issue #117; this validator is documentation coverage,
  not proof that declarations are implemented or behave correctly.

- PR #384 was closed unmerged as stale-base work; it contributed no code to
  main. PR #385 is the current-main integration candidate that replaced it.

- The earlier generated-Doxygen-XML prototype remains off-main and is not
  needed for the merged C declaration coverage above. Its shared
  `.github/workflows/native-loader.yml` changes remain unmerged; PR #195
  continues to own the shared loader/runner. The C++ SDK docs and semantic
  depth still need an explicit, reviewed approach.

- Current owner-controlled implementation-branch divergence against exact
  main `88a96c8c26c5efdf70178f240de9e26725019e61` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 131** | Owns the shared loader/runner; final-head lifecycle and #223 live-module proof remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 132** | Net-class snapshots; short-buffer no-write sentinel and final-head acceptance remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 111** | Live module/manifest, deterministic callback and self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 219** | Downstream of #201; full-path/field parity and current-head acceptance remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 215** | Downstream of #201 then #138; protobuf namespace port, paired smoke/format repairs and final-head acceptance remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 219** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 14/35 checked
  (21 open). PRs #382 and #385 change source-boundary documentation and
  documentation validation only; they add no accepted KUA capability or
  issue acceptance checkbox.


## Previous mainline continuation — main 76fcb8a (2026-12-26)

This historical entry recorded the mainline snapshot at that point. Main then was
`76fcb8a582fa3cf9f75144f91e7316e188bd555f`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #388](https://github.com/Uhrendoktor/kicad-unstable-api/pull/388)
  merged as `76fcb8a`. It reverified the EDA preview and library-browser
  provider boundaries against KiCad source mirror master
  `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`, comparing
  `b720909` to `1ed62b5` (18 commits / 37 changed paths). None of those
  paths changes the exported footprint-preview factory, Eeschema internal
  preview widgets, KIFACE preview factories, library tree/model/provider
  registration, library handler/schema, or provider CMake paths. The adjacent
  CLI symbol-library load fix is distinct from extension-owned browser
  provider registration. PR-head [#51934024756](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51934024756)
  and post-merge [#51934249841](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51934249841)
  reached terminal success on Ubuntu, Windows, macOS and Sway; post-merge
  merged-branch cleanup passed. Exact-source live-editor and changed-C/C++
  formatter jobs were skipped by docs-only path filters. This is source-boundary
  documentation only; it adds no KUA capability or acceptance.

- The post-merge #388 run also confirms current-main CI after #386/#388 is
  green. The public C declaration inventory remains limited to declaration
  coverage; C++ SDK declaration auditing and semantic-depth validation remain
  open in SDK issue #117.

- Current owner-controlled implementation-branch divergence against exact
  main `76fcb8a582fa3cf9f75144f91e7316e188bd555f` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 133** | Exact-source wx lifecycle evidence exists on its tested head, but the live fallback probe leaves its hidden `probe_parent` untracked/undestroyed; owner review required before runner handoff. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 134** | Older exact-source readback passed; short-buffer no-write sentinel and matching Doxygen/reference wording remain, followed by current-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 113** | Dedicated module/manifest, deterministic selection stimulus, callback and self-unsubscribe live proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 221** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 217** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 221** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PR #388 changes source-boundary documentation only; no native
  capability, ABI/runtime behavior or root/consumer acceptance checkbox changed.

- No owner-controlled implementation branch or shared
  `.github/workflows/native-loader.yml` file was modified by this index refresh.


## Previous mainline continuation — main 3816bd4 (2026-12-26)

This historical entry recorded the mainline snapshot at that point. The index is now refreshed against exact main
`bc7d745320ef0b5fa4ef5fa31577e13108a5b98a`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #391](https://github.com/Uhrendoktor/kicad-unstable-api/pull/391)
  merged as `f23fc85`. It adds a structured documentation inventory for the
  currently merged `kua::borrowed_wx_window` class and five public callables,
  including signature/qualifier, parameter, return, Doxygen association and
  canonical example checks plus mutation tests. Final-head
  [#51934776302](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51934776302)
  passed Ubuntu, Windows, macOS and Sway; each desktop suite ran 216 Python
  tests (one skipped). Post-merge main run
  [#51935060828](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935060828)
  passed Ubuntu, Windows, macOS, Sway and cleanup. Exact-source live-editor
  and changed-C/C++ formatting jobs were skipped for docs/test-only scope.
  The inventory does not yet include the separate `selection_subscription`
  surface or its `=default`/`=delete` special members in owner-controlled
  PR #223; extend it when that API is integrated. Semantic-depth requirements
  remain open in SDK issue #117.
- [PR #395](https://github.com/Uhrendoktor/kicad-unstable-api/pull/395)
  merged as `3816bd4`. It re-verifies the Symbol Editor/player dispatch
  boundary against KiCad master `1ed62b5` (18 commits / 37 changed paths
  since `b720909`) and adds regression guards for the Symbol Editor and
  schematic-navigation source audits. The Symbol Editor frame/handler,
  command schema, API-server dispatch and KIWAY/KIFACE routes remain unchanged;
  the typed socket-server handler still lacks a frame-scoped, extension-callable
  in-process service. Final-head PR run
  [#51935167585](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935167585)
  passed Ubuntu, Windows, macOS and Sway. Post-merge main run
  [#51935367253](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935367253)
  was still pending/in progress when this index refresh was prepared; verify
  terminal status before treating post-merge validation as complete. Exact-source
  live-editor and formatter jobs were skipped by documentation/test-only filters.
- The latest mainline public declaration coverage is therefore 188 capability
  operations/reference index, 16 C structs / 94 fields, 16 named plus one
  anonymous enum / 98 values, seven callback typedefs, four lifecycle callback
  fields, two registration macros, one ABI macro, and the current C++ borrowed
  window wrapper plus five public callables. PR #396 is a separate open
  conditional-export-macro inventory follow-up; it is not merged evidence.
- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PRs #391 and #395 add documentation/source-audit evidence only:
  no KUA native capability, ABI/runtime behavior or root acceptance checkbox
  changed.
- Historical owner-controlled implementation-branch divergence against exact
  main `3816bd48211603eb06d019a986ed1515e2c54896` was:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 136** | Owns shared loader/runner. Live smoke on its tested head passed, but the fallback probe leaves its hidden extension-created `probe_parent` untracked/undestroyed; owner repair and current-main revalidation remain. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 137** | Short-buffer sentinel and explicit zero-result/no-write Doxygen/reference wording remain, followed by final-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 116** | New `selection_subscription` SDK surface and lifecycle tests exist on its owner branch; dedicated module/manifest, deterministic selection stimulus and live callback/self-unsubscribe proof remain sequenced through #195. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 224** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 220** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 224** | Superseded duplicate of #201; do not merge. |

These owner-controlled implementation branches and the shared
`.github/workflows/native-loader.yml` were not modified by this continuation.


## Previous mainline continuation — main bc7d745 (2026-12-26)

This historical entry recorded the mainline snapshot at that point. Main then was
`bc7d745320ef0b5fa4ef5fa31577e13108a5b98a`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #393](https://github.com/Uhrendoktor/kicad-unstable-api/pull/393)
  merged as `bc7d745`, adding native module-loader regression coverage for
  preserved-module path mapping, invalid symbol names, and failed/empty
  replacement cleanup. Final-head PR run
  [#51935284074](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935284074)
  passed Ubuntu, Windows, macOS and Sway. The immediate post-merge push run
  [#51935499544](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935499544)
  was cancelled by subsequent mainline activity; this is test coverage only,
  not a capability or acceptance change.
- The merged #391 C++ borrowed-window SDK declaration audit and #395 Symbol
  Editor source-boundary re-audit remain as recorded in the previous
  `3816bd4` snapshot above. #395 final-head run
  [#51935167585](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935167585)
  passed Ubuntu, Windows, macOS and Sway. Its post-merge run
  [#51935367253](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935367253)
  is terminal success on Ubuntu, Windows, macOS, Sway and merged-branch cleanup.
  Exact-source live-editor and changed-C/C++ formatting jobs were skipped by
  docs/test-only path filters.
- [PR #396](https://github.com/Uhrendoktor/kicad-unstable-api/pull/396) is an
  open conditional export-visibility macro inventory follow-up. It extends
  validation for `KUA_EXTENSION_EXPORT` across Windows/non-Windows
  preprocessor branches. Its code and tests are not mainline evidence until
  merged; current main's macro inventory remains bounded by #385.
- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PR #393 changes tests only; PR #395 changes source-boundary
  documentation and regression guards; neither adds a KUA capability or
  root acceptance checkbox.
- Current owner-controlled implementation-branch divergence against exact
  main `bc7d745320ef0b5fa4ef5fa31577e13108a5b98a` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 137** | Owns shared loader/runner. Tested-head lifecycle evidence exists, but hidden fallback `probe_parent` cleanup remains an owner repair; keep #223 live-module proof sequenced through this runner. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 138** | Short-buffer sentinel and explicit zero-result/no-write Doxygen/reference wording remain, followed by final-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 117** | Dedicated module/manifest and deterministic callback/self-unsubscribe live proof remain; its new `selection_subscription` SDK declarations are not yet in main or the #391 validator. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 225** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 221** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 225** | Superseded duplicate of #201; do not merge. |

These owner-controlled implementation branches and the shared
`.github/workflows/native-loader.yml` were not modified by this continuation.


## Previous mainline continuation — main a1dcc90 (2026-12-26)

This historical entry recorded the mainline snapshot at that point. Main then was
`a1dcc9017a37bf573a0b5d43bf4cf8133de74980`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #396](https://github.com/Uhrendoktor/kicad-unstable-api/pull/396)
  merged as `a1dcc90`. It extends the public C documentation validator to
  inventory the conditional `KUA_EXTENSION_EXPORT` macro and its exact
  platform mapping: Windows `__declspec(dllexport)`, non-Windows
  `__attribute__((visibility("default")))`. Negative cases reject a missing
  conditional definition, missing group documentation, Windows `dllimport`,
  and swapped platform replacements. Final-head
  [#51935761354](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935761354)
  passed Ubuntu, Windows, macOS and Sway; Ubuntu ran 224 Python tests (one
  skipped). Exact-source live-editor and standalone changed-C/C++ formatting
  jobs were skipped by documentation-only path filters.
- The immediate post-merge main run
  [#51936098119](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936098119)
  was cancelled on two attempts amid overlapping repository workflow activity.
  Its applicable jobs were cancelled rather than failed. Do not treat this as
  post-merge all-platform success; the exact PR-head run above is the completed
  validation. This PR changes test/documentation coverage only and adds no
  KUA runtime capability or acceptance checkbox.
- [PR #397](https://github.com/Uhrendoktor/kicad-unstable-api/pull/397)
  merged as `d8e6535`, refreshing this index against `bc7d745` and recording
  the merged #391/#393/#395 audits plus current owner-branch divergence.
  Its post-merge run
  [#51935903433](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935903433)
  was cancelled during subsequent mainline activity. The later PR #396 merge
  advances main to `a1dcc90`, which is the current index baseline here.
- [PR #398](https://github.com/Uhrendoktor/kicad-unstable-api/pull/398)
  was closed unmerged as a superseded duplicate of #397. Its one-file
  integration-index snapshot stopped at `3816bd4`; do not merge or reuse it
  over the newer current-main index.
- PR #395 remains a merged source-boundary re-audit, with exact-head run
  [#51935167585](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935167585)
  and post-merge run
  [#51935367253](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935367253)
  terminal success on Ubuntu, Windows, macOS, Sway and cleanup. PR #393's
  exact-head run [#51935284074](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935284074)
  passed Ubuntu, Windows, macOS and Sway; its immediate post-merge run was
  cancelled. PR #391 remains integrated, with exact-head and descendant-main
  validation successful; its C++ SDK inventory covers the existing
  `borrowed_wx_window` surface only.
- PR #223 remains owner-controlled. Its `selection_subscription` SDK class,
  special members and live lifecycle proof are not in main. Host shutdown
  revokes selection-observer tokens before extension shutdown callbacks, so a
  still-owned wrapper receives the documented stale-token result from
  `reset()`; the sample's shutdown diagnostic and validator still need to
  distinguish host-side revocation from successful explicit unsubscription.
  Preserve the PR #391 C++ documentation audit and extend it to
  `selection_subscription` and `=default`/`=delete` special members when
  #223 is reconciled. PR #195 owns the shared loader/live-runner path.
- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PR #396 adds declaration-test coverage only; no capability,
  runtime behavior or acceptance checkbox changed.
- Current owner-controlled implementation-branch divergence against exact
  main `a1dcc9017a37bf573a0b5d43bf4cf8133de74980` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 139** | Owns shared loader/runner. Tested-head lifecycle evidence exists, but hidden fallback `probe_parent` cleanup remains an owner repair; keep #223 live-module proof sequenced through this runner. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 140** | Short-buffer sentinel and explicit zero-result/no-write Doxygen/reference wording remain, followed by final-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 119** | Dedicated module/manifest and deterministic callback/self-unsubscribe live proof remain; also fix shutdown reporting for host-revoked outstanding tokens. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 227** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 223** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 227** | Superseded duplicate of #201; do not merge. |

These owner-controlled implementation branches and the shared
`.github/workflows/native-loader.yml` were not modified by this continuation.


## Previous mainline continuation — main fdca84d (2026-12-26)

This historical entry recorded the mainline snapshot at that point. Main then was
`fdca84dd3ce3f0af2b5868be4511d81ec164a69f`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #400](https://github.com/Uhrendoktor/kicad-unstable-api/pull/400)
  merged as `fdca84d`. It refreshes this integration index after PR #396's
  conditional export-visibility macro inventory. Exact-head run
  [#51936447753](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936447753)
  passed Ubuntu, Windows, macOS and Sway. Post-merge main run
  [#51936648769](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936648769)
  is terminal success on attempt 2: Ubuntu, Windows, macOS, Sway and merged
  branch cleanup passed. Exact-source live-editor and standalone changed-C/C++
  formatter jobs were skipped by documentation-only path filters.
- PR #396's post-merge main run
  [#51936098119](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936098119)
  is terminal success on attempt 6: Ubuntu, Windows, macOS, Sway and cleanup
  passed. Its exact-head run
  [#51935761354](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935761354)
  also passed all four platform/Sway lanes. PR #396 is documentation/test
  coverage only and does not add a runtime capability or change ABI behavior.
- PR #397 merged as `d8e6535`. Its post-merge run
  [#51935903433](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935903433)
  reached attempt 5; Ubuntu, Windows, macOS and Sway all passed, while only
  the optional merged-branch cleanup was cancelled. PRs #398 and #399 were
  closed unmerged as superseded duplicate index-refresh attempts; #400 is the
  canonical index update after #396.
- Main's public declaration inventory covers the 188 capability operations,
  16 C structs / 94 data fields, 16 named plus one anonymous enum / 98 values,
  seven callback typedefs, four lifecycle callback fields, two registration
  macros, one ABI-version macro and one conditional export-visibility macro.
  The C++ SDK documentation validator still covers only the mainline
  `borrowed_wx_window` class and five public callables. PR #223's unmerged
  `selection_subscription` class and `=default` / `=delete` special members
  remain outside that inventory. Documentation coverage does not establish
  semantic-depth completeness or live-editor behavior.
- PR #223 has two unresolved selection-observer lifecycle edges:
  - At KIFACE shutdown, the host disables callbacks and clears
    `g_selection_observers` before invoking extension shutdown. An outstanding
    RAII token therefore becomes stale before `selection_subscription::reset()`
    runs; its documented -1 is not an observer leak, but the sample currently
    reports it as shutdown failure. Track host revocation distinctly and test
    shutdown with no prior selection callback.
  - At frame close-begin, `src/kiface_proxy.cpp` clears the observer map and
    calls `event.Skip()` from its `wxEVT_CLOSE_WINDOW` handler. KiCad may
    subsequently veto the close, leaving the frame alive with its selection
    token revoked. The public selection contract says the still-open frame
    must re-subscribe, but public window notifications expose only SHOWN,
    HIDDEN and DESTROYING; no close-veto outcome is available to an extension.
    Resolve this by a KiCad/KUA close-outcome notification, host-side observer
    restoration after a veto, or a public contract that can be guaranteed.
    See PR #223 review comments
    [#8090880828](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8090880828)
    and
    [#8091168115](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8091168115).
- PR #195 retains ownership of the shared native-loader/live-runner workflow.
  Its tested head has exact-source C++ wx parent lifecycle evidence, but the
  hidden fallback `probe_parent` cleanup finding remains unresolved. Do not
  add the #223 selection module to the shared runner without #195 owner
  coordination.
- Current owner-controlled implementation-branch divergence against exact
  main `fdca84dd3ce3f0af2b5868be4511d81ec164a69f` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 140** | Owns shared loader/runner. Hidden fallback `probe_parent` cleanup remains an owner repair; keep #223 live-module proof sequenced through this runner. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 141** | Short-buffer sentinel and explicit zero-result/no-write Doxygen/reference wording remain, followed by final-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 120** | Dedicated module/manifest and deterministic callback/self-unsubscribe live proof remain; also fix host-revoked shutdown diagnostics and define a close-veto recovery path. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 228** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 224** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 228** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PRs #396/#400 change documentation/test coverage only; no KUA
  capability, ABI/runtime behavior or root/consumer acceptance checkbox changed.

These owner-controlled implementation branches and the shared
`.github/workflows/native-loader.yml` were not modified by this continuation.


## Previous mainline continuation — main 956855d (2026-12-26)

This historical entry recorded the mainline snapshot at that point. Main then was
`956855d0efb434eba7a5c603f00bcdbfd5976357`. The accepted production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`; the latest upstream master
source audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- [PR #401](https://github.com/Uhrendoktor/kicad-unstable-api/pull/401)
  merged as `956855d`. It refines the integration index after PR #400,
  records PR #396/#400's terminal post-merge CI, and documents the C-ABI
  close-veto limitation for selection observers. Exact-head run
  [#51937388629](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51937388629)
  passed Ubuntu, Windows, macOS and Sway; Windows ran 224 Python tests
  (one skipped). Post-merge run
  [#51937602400](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51937602400)
  is terminal success on Ubuntu, Windows, macOS, Sway and merged-branch
  cleanup. Exact-source live-editor and standalone changed-C/C++ formatting
  jobs were skipped by Markdown-only path filters.
- [PR #402](https://github.com/Uhrendoktor/kicad-unstable-api/pull/402)
  was closed unmerged as a competing single-file refresh of the same
  `fdca84d` snapshot. It added no unique implementation or acceptance change;
  #401 is the canonical current index.
- PR #400's exact-head run
  [#51936447753](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936447753)
  and its post-merge run
  [#51936648769](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936648769)
  both passed Ubuntu, Windows, macOS, Sway and cleanup (post-merge attempt 2).
  PR #396's exact-head run
  [#51935761354](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935761354)
  and post-merge run
  [#51936098119](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51936098119)
  also passed all four platform/Sway lanes; post-merge attempt 6 passed cleanup.
  PR #397's post-merge run
  [#51935903433](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51935903433)
  reached attempt 5 with Ubuntu, Windows, macOS and Sway successful; only
  optional merged-branch cleanup was cancelled. PRs #398 and #399 were closed
  unmerged as superseded index duplicates.
- Main's public C declaration validator inventories 188 operations across
  eight capability tables; 16 C structs / 94 data fields; 16 named enums
  plus one anonymous AUI enum / 98 enumerators; seven callback typedefs;
  four lifecycle callback fields; two registration macros; the ABI-version
  macro; and the conditional export-visibility macro. The C++ SDK validator
  covers only the mainline `borrowed_wx_window` class and five public
  callables; #223's unmerged `selection_subscription` API and its
  `=default` / `=delete` special members remain outside that inventory.
  Declaration coverage does not establish semantic-depth completeness or
  live-editor behavior.
- PR #223 retains two separate selection-observer lifecycle questions:
  - At KIFACE shutdown, the host disables callbacks and clears
    `g_selection_observers` before invoking extension shutdown. An outstanding
    RAII token is therefore stale before `selection_subscription::reset()`
    runs; its documented -1 is not an observer leak, but the sample currently
    reports it as shutdown failure. Track host revocation distinctly and test
    shutdown with no prior selection callback.
  - **C-ABI close-veto contract:** `src/kiface_proxy.cpp` clears the
    frame's selection observers at `wxEVT_CLOSE_WINDOW` before calling
    `event.Skip()`. KiCad may then veto the close, leaving the frame alive
    with its observer revoked. The selection-observer documentation says the
    still-open frame must re-subscribe, but the public C window-event API only
    exposes SHOWN, HIDDEN and DESTROYING; it has no close-begin or close-veto
    outcome callback. This is a C-ABI contract gap. KUA C++ also exposes a
    borrowed `wxWindow*`, so a direct wx close-event binding is technically
    investigable, but the SDK documents direct wx usage for plugin-owned UI
    and does not guarantee handler order, final veto observation or safe
    post-dispatch frame lifetime on a KiCad-owned editor window. Do not treat
    that raw hook as a validated recovery contract without an exact-wx-build
    regression test. Prefer a KUA-owned close-outcome callback, host-side
    subscription restoration after veto, or a lifecycle contract the ABI can
    guarantee.
  - Preserve the stale-token return contract; do not claim a failed
    `ui_selection_unobserve` call removed a token. Related review comments:
    [#8090880828](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8090880828),
    [#8091168115](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8091168115),
    and C++ interop qualification
    [#8091304303](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8091304303).
- PR #195 remains owner of the shared native-loader/live-runner workflow.
  Its tested head has exact-source C++ wx parent lifecycle evidence, but the
  hidden fallback `probe_parent` cleanup finding remains unresolved. Do not
  add the #223 selection module to the shared runner without #195 owner
  coordination.
- PR #201 remains owner-controlled. Its invalid net-class-index implementation
  returns before writing, but the short-buffer no-write assertion and matching
  Doxygen/reference guarantee remain outstanding. PR #138/#145 remain
  downstream of #201/#138; #139 remains the superseded duplicate of #201.
- Current owner-controlled implementation-branch divergence against exact
  main `956855d0efb434eba7a5c603f00bcdbfd5976357` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 141** | Owns shared loader/runner. Hidden fallback `probe_parent` cleanup remains an owner repair; keep #223 live-module proof sequenced through this runner. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 142** | Short-buffer sentinel and explicit zero-result/no-write Doxygen/reference wording remain, followed by final-head validation. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 121** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and a documented close-veto recovery path remain. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 229** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 225** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 229** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PRs #396/#400/#401 change documentation and declaration-test
  coverage only; no KUA native capability, runtime behavior or acceptance
  checkbox changed.

These owner-controlled implementation branches and the shared
`.github/workflows/native-loader.yml` were not modified by this continuation.

## Previous mainline continuation — main de8a880 (2026-12-26)

This entry refreshes the integration record against exact main
`de8a880b2ce6c261560008683c1071378c303e57`. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; the latest
upstream source-mirror master remains
`1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

### Recent merged source, test and documentation evidence

- [PR #404](https://github.com/Uhrendoktor/kicad-unstable-api/pull/404)
  merged as `b518d8d`. It extracts the pure `output_ranges_overlap`
  predicate into a dependency-free header and adds a native CTest with
  deterministic boundary cases plus 20,000 seeded property comparisons.
  Linux and macOS compile/link it with ASan+UBSan; Windows runs the same
  portable test without sanitizer flags. Exact-head run
  [#51938107390](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51938107390)
  passed Ubuntu, Windows, macOS and Sway; descendant-main run
  [#51938379058](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51938379058)
  passed the same lanes and merged-branch cleanup. This is coverage for one
  pure boundary validator, not full fuzz coverage or pointer-safety proof.
- [PR #406](https://github.com/Uhrendoktor/kicad-unstable-api/pull/406)
  merged as `89e5ed6`. It adds the source-backed
  `native-integration-boundaries.md#selection-observer-lifecycle-close-begin-veto-and-shutdown` and focused tests.
  Exact-head run
  [#51938816111](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51938816111)
  and post-merge run
  [#51939165585](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939165585)
  passed Ubuntu, Windows, macOS, Sway and cleanup. The proposal records the
  KUA-before-KiCad close-handler ordering, host revocation before shutdown,
  and the absence of a reliable C ABI close-cancelled event. It adds no
  public ABI member, runtime restoration behavior or live-editor acceptance.
- [PR #410](https://github.com/Uhrendoktor/kicad-unstable-api/pull/410)
  merged as `ebadd33`. It refactors the close-veto proposal guards to check
  the documentation claims rather than infer runtime behavior from source
  string positions. Exact-head run
  [#51939604982](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939604982)
  passed. Its immediate post-merge run
  [#51939907659](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939907659)
  was cancelled during overlapping mainline pushes; the later descendant
  main run for `de8a880` is tracked below.
- [PR #403](https://github.com/Uhrendoktor/kicad-unstable-api/pull/403)
  merged as `5636c6c`, adding direct tests for UTF-8 output byte counts,
  termination, exact-buffer no-write failures and multibyte values. Its
  exact-head run [#51938493527](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51938493527)
  and post-merge run
  [#51938838304](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51938838304)
  passed the platform/Sway matrix and cleanup. The tests exposed the need
  for a separate mid-code-point truncation case; raw byte-prefix truncation
  could otherwise emit malformed UTF-8.
- [PR #407](https://github.com/Uhrendoktor/kicad-unstable-api/pull/407)
  merged as `c5017fb`. It adds
  `utf8_complete_prefix_size()` and applies it to both truncated output
  writers, ensuring copied data ends on a complete UTF-8 code-point
  boundary while `write_utf8_with_length()` still reports the full
  required byte count. Regression cases cover truncation inside two-byte
  and four-byte sequences. Corrected-head run
  [#51939214677](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939214677)
  and post-merge run
  [#51939487356](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939487356)
  both passed Ubuntu, Windows, macOS and Sway; the post-merge run also passed
  cleanup. Exact-source live-editor smoke was skipped because this helper
  change does not alter KiCad editor integration.
- [PR #408](https://github.com/Uhrendoktor/kicad-unstable-api/pull/408)
  merged as `900c15e`. Its isolated native CTest covers the internal
  `UiHandleRegistry`: zero/null invalidity, kind-checked lookup, monotonic
  token allocation, duplicate registration preserving established frame
  and owner identity (including a conflicting later owner), stale lookup
  after erasure, and non-reuse for replacement registrations. Exact-head
  run [#51939848496](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939848496)
  passed Ubuntu, Windows, macOS and Sway. This remains partial internal
  registry coverage, not acceptance of every public handle/resource
  lifetime, foreign-context or wrong-thread contract.
- [PR #412](https://github.com/Uhrendoktor/kicad-unstable-api/pull/412)
  merged as `d1cb1e4`. It qualifies the close-veto proposal: a C++ extension
  can technically attach a borrowed-wx event handler, but no supported or
  validated guarantee currently proves that such a hook can distinguish
  veto from accepted close without lifetime races. Treat that route as an
  experiment requiring exact-build real-editor evidence, not as the
  supported recovery mechanism. Exact-head run
  [#51939793669](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939793669)
  passed. Its immediate post-merge runs were cancelled by the subsequent
  #411 push during Windows build; the descendant-main run below is the
  cumulative validation candidate.
- [PR #411](https://github.com/Uhrendoktor/kicad-unstable-api/pull/411)
  merged as `de8a880`. It adds positive-fit assertions proving both
  truncated writers preserve a complete four-byte UTF-8 code point when
  the payload plus NUL fits. Corrected exact-head run
  [#51939942136](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51939942136)
  passed Ubuntu, Windows, macOS and Sway.
- Descendant-main push run
  [#51940184995](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51940184995)
  validates the combined #408/#412/#411 tree at `de8a880` and is terminal
  **success on attempt 3**. Ubuntu, Windows, macOS, Sway and merged-branch
  cleanup all passed. Attempts 1 and 2 were superseded amid overlapping
  mainline activity; this final attempt supersedes the earlier cancelled
  post-merge runs for #408, #410 and #412. Exact-source live-editor smoke
  and the standalone formatting job were skipped by path conditions;
  the desktop formatter-check steps passed.

### Current implementation handoffs

The owner-controlled feature branches remain distinct from the test and
documentation changes above. Their current divergence against exact main
`de8a880b2ce6c261560008683c1071378c303e57` is:

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 150** | Owns the shared loader/live runner. The tested child/editor-parent lifecycle evidence exists; hidden fallback `probe_parent` cleanup remains an owner repair. |
| [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 151** | Short-buffer before/after sentinel and matching zero-result/no-write Doxygen/reference guarantee remain, followed by final-head validation. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 130** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics, and a real supported close-veto recovery contract remain. #406/#412 document the gap; they do not implement recovery. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 238** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 234** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 238** | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
(20 open). PRs #404/#406/#407/#408/#410/#411/#412 add source documentation,
focused test coverage or helper-level correctness only. They do not deliver
the remaining KiCad-owned editor hooks, full live-editor acceptance,
complete cross-platform production proxy proof or broad SDK semantic
contracts. No root/consumer/SDK acceptance checkbox is changed by this
index update.

These owner-controlled feature branches and the shared
`.github/workflows/native-loader.yml` were not modified by this update.

## Previous mainline continuation — main 2ca854d (2026-12-26)

This index reflects exact main
`2ca854d6f25c0546a7297b14fe34eb3dc9056d4e`. PR #413 merged as
`4eb9836` and the subsequent commit `2ca854d` aligned the index's
historical heading and previous baseline. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; KiCad
source-mirror master remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

- PR #413's exact-head run
  [#51940852638](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51940852638)
  passed Ubuntu, Windows, macOS and Sway. Its post-merge run
  [#51941109836](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51941109836)
  is terminal success on Ubuntu, Windows, macOS, Sway and merged-branch
  cleanup. The documentation-only index update did not require exact-source
  live-editor smoke; standalone formatter and editor-smoke jobs were skipped
  by path conditions.
- Current owner-controlled implementation-branch divergence against exact
  main `2ca854d6f25c0546a7297b14fe34eb3dc9056d4e` is:

  | PR | Ahead / behind | Current disposition |
  |---|---:|---|
  | [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 152** | Owns the shared loader/live runner. Tested child/editor-parent lifecycle evidence exists; hidden fallback `probe_parent` cleanup remains an owner repair. |
  | [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 153** | Short-buffer before/after sentinel and matching zero-result/no-write Doxygen/reference guarantee remain. |
  | [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 132** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and supported close-veto recovery remain unresolved. |
  | [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 240** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
  | [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 236** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
  | [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 240** | Superseded duplicate of #201; do not merge. |

- Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
  33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
  (20 open). PR #413 and the baseline/heading correction are documentation
  only; no native API, capability, ABI/runtime behavior or accepted
  checklist item changed. Owner-controlled implementation branches and
  `.github/workflows/native-loader.yml` remain untouched.


## Previous mainline continuation — main 537eb775 (2026-12-26)

This index is refreshed against exact main
`537eb775b0d19167f5b1b17b2f39e5f574c261df`. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; KiCad
source-mirror master remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.
The current native integration gates and their required upstream service
contracts are unchanged.

- [PR #416](https://github.com/Uhrendoktor/kicad-unstable-api/pull/416)
  merged as `e72f829`. It extends UTF-8 output-writer regression coverage
  with three-byte scalar truncation and positive-fit cases for both writers.
  Exact-head run
  [#51941957816](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51941957816)
  and post-merge run
  [#51941949576](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51941949576)
  passed. The change is test coverage only; the production truncation
  correction remains the earlier merged #407.
- [PR #417](https://github.com/Uhrendoktor/kicad-unstable-api/pull/417)
  merged as this main commit. It removes hand-built CMake JSON serializers
  from the wx build-config probe and consumer fixture: CMake exports typed
  `KUA_PROBE_*` cache values and Python's standard-library `json` module
  emits the JSON documents. The cache helper keeps strict compiler/source
  checks for real KiCad build caches while allowing metadata-only synthetic
  fixtures to use parser-only mode. Final-head run
  [#51942620255](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51942620255)
  passed Ubuntu, Windows, macOS and Sway. Descendant-main run
  [#51942881787](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51942881787)
  is terminal success on this exact main: Ubuntu, Windows, macOS, Sway and
  merged-branch cleanup passed. Exact-source live-editor and standalone
  changed-C/C++ formatting jobs were skipped by their path conditions.
  This is build-tool simplification, not a KUA runtime or capability change.
- [PR #418](https://github.com/Uhrendoktor/kicad-unstable-api/pull/418)
  remains open at head `4004743`, currently **7 commits ahead / 3 behind**
  exact main. Its CommonMark link-parser exact-head run
  [#51942187028](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51942187028)
  passed Ubuntu, Windows, macOS and Sway. The diff also changes
  `.github/workflows/native-loader.yml`, which PR #195 owns for the live
  runner; the requested owner handoff/approval is not recorded. Do not merge
  until that shared-workflow ownership boundary is resolved and the PR is
  synchronized to current main.
- [PR #419](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419)
  remains open at head `87aa273`, currently **3 commits ahead / 1 behind**
  exact main. It introduces a separate Sphinx plugin-author site and does
  not modify the native-loader workflow or public ABI. Its docs build
  [#51942747614](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51942747614)
  fails strict Sphinx due to missing extra paths, invalid/duplicate C
  declarations, and unresolved MyST source references. Its push matrix
  [#51942747561](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51942747561)
  fails the same three generated-`.rst` link checks on Ubuntu, macOS and
  Windows; these are Python documentation-link assertions, not installer
  transaction failures. The validation findings are recorded in PR comment
  [#8092201976](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419#issuecomment-8092201976).
  The branch remains owner-controlled and was not modified here.

### Current implementation handoffs

The owner-controlled feature branches remain separate from this index and
from the helper/documentation work above. Their exact divergence against
main `537eb775b0d19167f5b1b17b2f39e5f574c261df` is:

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 155** | Owns the shared loader/live runner. Tested child/editor-parent lifecycle evidence exists; hidden fallback `probe_parent` cleanup remains an owner repair. |
| [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 156** | Short-buffer before/after sentinel and matching zero-result/no-write Doxygen/reference guarantee remain. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 135** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and supported close-veto recovery remain unresolved. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 243** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 239** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 243** | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open), consumer issue #31 remains
33/59 checked (26 open), and SDK issue #117 remains 15/35 checked
(20 open). PRs #416/#417 add test coverage or build-tool simplification;
PRs #418/#419 remain unmerged tooling/documentation work. None of these
changes supplies the remaining KiCad-owned editor hooks, full live-editor
acceptance, cross-platform production proxy proof or the outstanding SDK
semantic contracts. No root/consumer/SDK capability checkbox is changed
by this index update.

These owner-controlled feature branches and the shared
`.github/workflows/native-loader.yml` were not modified by this update.


## Previous mainline continuation — main ee835d87 (2026-12-26)

This index is refreshed against exact main
`ee835d8768e6f4e5a8fd4b97e5889b0132f6166a`. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; KiCad
source-mirror master remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.
The eight root integration gates remain unchanged.

### Merged work since the prior index snapshot

- [PR #423](https://github.com/Uhrendoktor/kicad-unstable-api/pull/423)
  merged as `c347b4f`, improving wxWidgets CMake metadata fidelity. The
  remaining source-boundary caveat is recorded in review comment
  [#8092412315](https://github.com/Uhrendoktor/kicad-unstable-api/pull/423#issuecomment-8092412315):
  the accepted KiCad finder does not expose `wxWidgets_LINK_FLAGS`, so the
  raw link-flag field remains unavailable for that native build. Synthetic
  tests of a supplied value do not establish that the pinned source provides
  one. This does not add a KUA editor capability or satisfy a root gate.
- [PR #424](https://github.com/Uhrendoktor/kicad-unstable-api/pull/424)
  merged as `ee835d8`. It adds header-only `kua::opaque_handle<Tag>`
  wrappers and distinct aliases for the 14 public resource/subscription
  token domains. The wrapper's zero value is invalid; construction and
  unwrapping are explicit; wrappers are non-owning and do not claim
  liveness; host entry points continue to validate stale/foreign tokens,
  editor scope and thread. It adds no C ABI layout change and is not an
  RAII release layer. PR-head validation
  [#51944485961](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944485961)
  passed Ubuntu, Windows, macOS and Sway. Descendant-main run
  [#51944929843](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944929843)
  passed the same four lanes and merged-branch cleanup; formatter and
  exact-source editor jobs were skipped by the header-only change scope.
  SDK issue #117 now records the specific opaque-handle checklist item as
  complete, moving that issue to 16/35 checked. Broader typed-resource RAII,
  `KUA_Status`, callback lifetime and exception-containment work remains open.

### Current owner-controlled implementation and docs PRs

- [PR #421 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/421)
  remains open at head `8cb514c`, currently **16 commits ahead / 2 behind**
  exact main. Its latest PR run
  [#51944624115](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944624115)
  has terminal success for Ubuntu, Windows, macOS and Sway. The exact-source
  KiCad nightly job is still building the matching wxWidgets 3.4 development
  packages from the KiCad PPA; it has not yet reached production proxy
  compilation or live Eeschema/PCB smoke. The earlier manifest schema,
  Doxygen-comment adjacency and declaration-inventory-count issues were
  corrected on this head. Do not advance the net-class capability or root
  checklist until the current branch is synchronized to main and final-head
  exact-source live-editor evidence passes in both editors.
- [PR #419 — Doxygen/m.css plugin site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419)
  remains open at head `0ce8024`, **28 ahead / 2 behind** main. Its
  cross-platform adapter/Sway matrix
  [#51945557898](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945557898)
  passed Ubuntu, Windows, macOS and Sway. Its separate Doxygen/m.css site
  workflow [#51945557889](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945557889)
  failed in the generated-site verification: the page-content check for
  `borrowed_wx_window` was not found in `build/plugin-docs/html`. The
  Doxyfile includes `kua.hpp`, so inspect the generated artifact/XML to
  establish why the documented C++ helper is omitted or rendered without
  that symbol. The run logs also warn that the renderer skips Markdown XML
  inputs; verify the actual guide navigation rather than treating those
  inputs as published pages. The finding is recorded in PR comment
  [#8092620520](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419#issuecomment-8092620520).
- [PR #422 — Doxygen Awesome plugin site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422)
  remains open at head `03202e2`, **16 ahead / 2 behind** main. The
  Doxygen site build [#51945738705](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945738705)
  failed on an unresolved `\\ref` to
  `docs/native-integration-boundaries.md#native-action-discovery-dispatch-and-commit-boundary` from
  `examples/c/action-inventory/README.md:32`; that maintainer proposal is
  not part of the curated Doxygen input list. The general matrix
  [#51945738746](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945738746)
  has Ubuntu and macOS failures on local source-link assertions for
  `docs/api/python-plugin-bootstrap.md` (target resolves under
  `docs/api/docs/api/`) and the generated `files.html` link in
  `docs/index.md` (source audit resolves to nonexistent `docs/files.html`);
  Windows was still in its installer step at last poll and Sway passed.
  The current-head findings are recorded in
  [#8092655954](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422#issuecomment-8092655954).
- [PR #418 — CommonMark link parser](https://github.com/Uhrendoktor/kicad-unstable-api/pull/418)
  remains **7 ahead / 6 behind** main and changes
  `.github/workflows/native-loader.yml`, still owned by PR #195. The
  earlier exact-head matrix passed on a stale base; there is no recorded
  handoff from the shared-runner owner. Do not merge until that boundary
  is explicitly resolved and the PR is synchronized.

### Current implementation handoffs

The owner-controlled feature branches remain separate from this index.
Their divergence against exact main
`ee835d8768e6f4e5a8fd4b97e5889b0132f6166a` is:

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 158** | Owns the shared loader/live runner. Tested child/editor-parent lifecycle evidence exists; hidden fallback `probe_parent` cleanup remains an owner repair. |
| [#201 — predecessor project net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 159** | Superseded by current-main transplant #421; do not merge. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 138** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and supported close-veto recovery remain unresolved. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 246** | Downstream of project settings/net-class integration; active-sheet path limit and Reference/Description readback parity remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 242** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 246** | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open), consumer issue #31
remains 33/59 checked (26 open), and SDK issue #117 is now 16/35 checked
(19 open). PR #424 advances one narrow SDK value-type item; it does not
complete resource RAII, fixed status returns or callback lifecycle semantics.
PR #421 remains unaccepted pending synchronized final-head exact-source
Eeschema/PCB smoke. PRs #419/#422 remain unmerged docs-site work with
independent site-build/link defects. No root or consumer capability checkbox
changed.

These owner-controlled feature branches and the shared
`.github/workflows/native-loader.yml` were not modified by this update.


## Previous mainline continuation — main 911c52cd (2026-12-26)

This index is refreshed against exact main
`911c52cd2d1026fd870765d6fb45ffaf77fecdec`. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; KiCad
source-mirror master remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.
The eight root integration gates remain unchanged.

- Main commit [`911c52c`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/911c52cd2d1026fd870765d6fb45ffaf77fecdec)
  adds the header-only `kua::window_client` facade over the existing v1
  `KUA_WindowsApi` C table. The client wraps `ui_window_create`,
  `ui_window_show`, `ui_window_destroy` and `ui_window_set_text`, using
  the strong `window_handle`, `std::optional` and
  `window_operation_result`; it does not own windows, queue work or create
  a separate runtime. The contract is documented in
  [window-client.md](api/window-client.md), with mock-table
  forwarding/result coverage in
  [test_kua_window_client.cpp](../tests/native/test_kua_window_client.cpp).
  Post-commit run
  [#51946147989](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51946147989)
  passed Ubuntu, Windows, macOS, Sway and merged-branch cleanup. Exact-source
  live-editor and changed-C/C++ formatting jobs were skipped by this
  header-only/client-test scope. This is the first capability-specific
  C++ client slice, not a complete facade for every table.
- SDK issue #117 is now 17/35 checked (18 open). The two latest narrow
  completions are the 14-domain opaque-handle value types from #424 and the
  initial Windows C++ client from this commit. The broad aggregate requirement
  for resource RAII, fixed `KUA_Status`, callback lifecycle and
  exception-contained callbacks remains unchecked.
- The previous index refresh [PR #426](https://github.com/Uhrendoktor/kicad-unstable-api/pull/426)
  was based on `ee835d8` and became stale when this commit advanced main.
  Its PR-event run
  [#51946081675](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51946081675)
  passed Ubuntu, Windows, macOS and Sway; formatter and exact-source jobs
  were skipped for its Markdown-only scope. It is superseded by this
  current-main refresh and will be closed unmerged.

### Current owner-controlled implementation and docs PRs

- [PR #421 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/421)
  remains open at head `8cb514c`, currently **16 commits ahead / 3 behind**
  exact main. Its latest PR run
  [#51944624115](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944624115)
  has terminal success for Ubuntu, Windows, macOS and Sway. The exact-source
  KiCad nightly job has progressed through wxWidgets 3.4 development-package
  preparation and is now configuring source metadata without compiling KiCad;
  production proxy compilation and live Eeschema/PCB smoke have not yet
  occurred. The earlier manifest schema, Doxygen-comment adjacency and
  declaration-inventory-count issues were corrected on this head. Rebase
  onto current main and final-head exact-source live-editor evidence are
  still required before acceptance.
- [PR #419 — Doxygen/m.css plugin site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419)
  remains open at head `0ce8024`, **28 ahead / 3 behind** main. Its
  cross-platform adapter/Sway matrix
  [#51945557898](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945557898)
  passed Ubuntu, Windows, macOS and Sway. Its separate Doxygen/m.css site
  workflow [#51945557889](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945557889)
  failed in its final generated-site assertion: the
  `borrowed_wx_window` symbol was not found in `build/plugin-docs/html`
  although `kua.hpp` is a Doxygen input. Review comment
  [#8092620520](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419#issuecomment-8092620520)
  records the artifact/output investigation and Markdown-rendering warnings.
  The owner previously indicated the Sphinx/MyST variant was superseded by a
  separate Doxygen site effort; keep this branch separate from #422's
  Doxygen Awesome proposal until one documented site path is selected.
- [PR #422 — Doxygen Awesome plugin site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422)
  remains open at head `03202e2`, **16 ahead / 3 behind** main. Its
  Doxygen site build
  [#51945738705](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945738705)
  failed on an unresolved `\\ref` to
  `docs/native-integration-boundaries.md#native-action-discovery-dispatch-and-commit-boundary` from
  `examples/c/action-inventory/README.md:32`; that maintainer proposal is
  not part of the curated Doxygen input list. The general matrix
  [#51945738746](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51945738746)
  is terminal failure on Ubuntu, Windows and macOS: local Markdown links in
  `docs/api/python-plugin-bootstrap.md` resolve to
  `docs/api/docs/api/README.md`, and the generated `files.html` link in
  `docs/index.md` resolves to nonexistent `docs/files.html`; Sway passed.
  Exact-source/formatter jobs were skipped by docs-only scope. Current-head
  findings are recorded in
  [#8092655954](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422#issuecomment-8092655954).
- [PR #418 — CommonMark link parser](https://github.com/Uhrendoktor/kicad-unstable-api/pull/418)
  remains **7 ahead / 7 behind** main and changes
  `.github/workflows/native-loader.yml`, still owned by PR #195. Its
  earlier exact-head matrix passed on a stale base; there is no recorded
  handoff from the shared-runner owner. Do not merge until that boundary
  is explicitly resolved and the PR is synchronized.

### Current implementation handoffs

The owner-controlled feature branches remain separate from this index.
Their divergence against exact main
`911c52cd2d1026fd870765d6fb45ffaf77fecdec` is:

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 159** | Owns the shared loader/live runner. Tested child/editor-parent lifecycle evidence exists; hidden fallback `probe_parent` cleanup remains an owner repair. |
| [#201 — predecessor project net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 160** | Superseded by current-main transplant #421; do not merge. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 139** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and supported close-veto recovery remain unresolved. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 247** | Downstream of project settings/net-class integration; active-sheet path limit and Reference/Description readback parity remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 243** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 247** | Superseded duplicate of #201; do not merge. |

Root issue #3 remains 67/75 checked (8 open), consumer issue #31
remains 33/59 checked (26 open), and SDK issue #117 is now 17/35 checked
(18 open). PR #424 and main commit #911 advance two narrow SDK milestones;
they do not complete resource RAII, fixed status returns or callback
lifecycle semantics. PR #421 remains unaccepted pending synchronized
final-head exact-source Eeschema/PCB smoke. PRs #419/#422 remain unmerged
docs-site work with independent site-generation/link defects. No root or
consumer capability checkbox changed.

These owner-controlled feature branches and the shared
`.github/workflows/native-loader.yml` were not modified by this update.

## Current mainline continuation — main 8b3c8c4 (2026-12-26)

This index reflects exact main
`8b3c8c45d043dbf7a9b3d1e6ac9bc6bf197226af`. The accepted production KiCad
source pin remains `984d9ebb915cfca766b15527c391174a8afaab23`; KiCad
source-mirror master remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.
The eight root integration gates remain unchanged.

### Merged client and callback increments

- [PR #423](https://github.com/Uhrendoktor/kicad-unstable-api/pull/423)
  merged as `c347b4f`, correcting the native CMake metadata exporter to
  transport raw wx flag strings separately from tokenized option arrays.
  **Source-boundary qualification:** the pinned KiCad
  `cmake/FindwxWidgets.cmake` defines `wxWidgets_CXX_FLAGS` but does not
  define `wxWidgets_LINK_FLAGS`. Consequently the real native finder path
  can preserve the C++ flag string, but it does not supply an original raw
  linker-flag string. Do not infer one from resolved library names. The
  round-trip fixture for a supplied linker string is only a parser/cache
  test, not evidence that the pinned finder provides it. Post-merge run
  [#51944489523](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944489523)
  passed Ubuntu, Windows, macOS, Sway and cleanup.
- [PR #424](https://github.com/Uhrendoktor/kicad-unstable-api/pull/424)
  merged as `ee835d8`, adding zero-invalid, explicit construction/unwrapping,
  non-owning `kua::opaque_handle<Tag>` aliases for 14 token domains.
  It adds no C ABI layout change, native ownership or RAII destruction.
  Exact-head run
  [#51944485961](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944485961)
  and descendant-main run
  [#51944929843](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51944929843)
  passed Ubuntu, Windows, macOS and Sway; the latter also passed cleanup.
- [PR #425](https://github.com/Uhrendoktor/kicad-unstable-api/pull/425)
  merged as `911c52c`, adding the header-only
  `kua::window_client` over `KUA_WindowsApi` for creation, show/hide,
  destruction and text operations. Its mock-table tests and post-merge
  main run [#51946147989](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51946147989)
  passed Ubuntu, Windows, macOS and Sway, plus cleanup.
- [PR #427](https://github.com/Uhrendoktor/kicad-unstable-api/pull/427)
  merged as `3381083`, adding the non-owning header-only C++ menu client
  for detached menu creation, item append, command binding/unbinding,
  popup and explicit destruction. Exact-head run
  [#51946761299](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51946761299)
  and main push runs
  [#51947075443](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51947075443)
  and
  [#51947288501](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51947288501)
  passed their configured lanes.
- [PR #429](https://github.com/Uhrendoktor/kicad-unstable-api/pull/429)
  merged as `50a2dd6`, adding the header-only AUI/docking client for
  manager lookup, pane enumeration and add/detach/show/layout operations.
  [PR #430](https://github.com/Uhrendoktor/kicad-unstable-api/pull/430)
  merged as `8ca4cb1` to align the wrapper with the exact operation-specific
  return contracts: add/detach map 1/0/-1; show/update accept only 1 and
  treat other results as error. PR #430 run
  [#51948275575](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51948275575)
  passed pinned formatting, C++ build/tests, installer matrix and Sway.
- [PR #432](https://github.com/Uhrendoktor/kicad-unstable-api/pull/432)
  merged as `8b3c8c4`, adding the stable-address C++ GUI callback adapter.
  Its `noexcept` C trampoline catches extension-callable exceptions and
  retains the first `std::exception_ptr` for explicit retrieval after the
  callback returns. It is not a general RAII subscription owner, does not
  make concurrent calls safe, and does not replace host-side exception
  containment. Exact-head run
  [#51948538822](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51948538822)
  and post-merge run
  [#51948854131](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51948854131)
  passed Ubuntu, Windows, macOS, Sway and cleanup.
- SDK issue #117 now records **18/35 checked, 17 open**. The first typed
  facade milestone is checked for Windows, Menus and Docking only. The
  Properties client (#431) is not merged, and Core, Dispatch, Editor and
  Graphics still lack equivalent clients. Fixed `KUA_Status`, broad
  resource/subscription RAII, callback lifetime/reentrancy/cancellation and
  full status/error consistency remain open.

### Current documentation and C++ SDK PRs

- [PR #422 — Doxygen Awesome developer site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422)
  is open at head `75e364a`, based directly on this main
  (`1 ahead / 0 behind`). The strict Doxygen site workflow
  [#51949387861](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949387861)
  passed, and the portable Ubuntu/Windows/macOS/Sway matrix
  [#51949387837](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949387837)
  also passed. The exact-source and C/C++ formatter jobs were skipped
  because this is documentation-only. This is the currently validated
  Doxygen Awesome proposal; keep it distinct from #419 until its author
  selects one canonical site PR and merges it.
- [PR #419 — Rustdoc-style Doxygen API reference](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419)
  remains open at head `f194d2a`, **85 ahead / 8 behind** exact main.
  Its latest Doxygen generator run
  [#51949902041](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949902041)
  generates and uploads the HTML artifact, but fails the final contract
  assertion because `ui_selection_observe` is absent from
  `structKUA__EditorApi.html` even though the public header still declares
  it with a Doxygen block. The current review
  [#6514532139](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419#pullrequestreview-6514532139)
  asks the author to inspect the generated artifact/XML and resolve the
  extraction/layout mismatch without weakening `HIDE_UNDOC_MEMBERS` or
  the public API validator. The independent portable matrix
  [#51949902026](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949902026)
  fails Ubuntu, Windows and macOS pinned clang-format at
  `extension_api.h:100`; Sway passed. No full green run exists on this head.
- [PR #431 — Properties C++ client](https://github.com/Uhrendoktor/kicad-unstable-api/pull/431)
  remains open at head `caacee5`, **6 ahead / 2 behind** main. Its first
  portable run [#51948317314](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51948317314)
  fails the pinned formatter on the two new C++ files before build/tests.
  Review also identified a return-contract mismatch: append/string/unbind
  methods documented as 1/-1 only must map an unexpected zero to error,
  whereas typed get/set uses zero for type mismatch and delete uses zero
  for absent property. The CMake registration
  `cpp_sdk_properties_client` is not in the exact-source build target list;
  PR #431 has been asked to put its test registration behind the same
  `NOT KUA_SMOKE_WITH_WX` condition used for portable-only C++ clients.
  No C++ compile or Properties behavior test has passed on this branch yet.

### Exact-source runner handoff

The failure diagnosed in the closed duplicate net-class PR #421 was a
CTest-registration/build-list mismatch, not eleven failing test assertions:
the exact-source command builds a deliberate subset of native test targets
but CTest discovered the full portable registry, reporting unbuilt
executables as `Not Run` and stopping before Eeschema/PCB startup.

- [PR #433 — align exact-source CTest registry](https://github.com/Uhrendoktor/kicad-unstable-api/pull/433)
  is open at synchronized head `56a181c`, **2 ahead / 0 behind** exact
  main. It conditionally registers standalone C++ clients, output-range
  and C11 lifecycle tests only when `KUA_SMOKE_WITH_WX=OFF`, while
  retaining the full portable CTest suite. Original-head PR-event run
  [#51948442183](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51948442183)
  is terminal success on Ubuntu, Windows, macOS, Sway and exact-source.
  The exact-source lane passed pinned KiCad nightly and wxWidgets 3.4
  setup, metadata/runtime ABI checks, original KIFACE import checks,
  both production proxy builds, wxWidgets 3.2-only import rejection,
  smoke-extension build/link validation, all seven selected CTest
  registrations, real Eeschema and PCB Editor GAL smoke, diagnostics,
  graceful KIFACE shutdown, stack symbolication and artifact upload.
  This confirms the CMake registry correction on that PR head.
- The owner then synchronized the branch with exact main using commit
  `56a181c`; synchronized-head PR run
  [#51950924599](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51950924599)
  is in progress and remains the final merge gate. The merged #432
  callback-adapter executable is now retained as a target but its
  standalone CTest registration is placed in the portable-only group.
  The Properties client in #431 is not in the exact-source target list
  and must likewise keep `cpp_sdk_properties_client` portable-only
  unless that workflow build list is deliberately expanded. The shared
  `.github/workflows/native-loader.yml` remains #195-owned and was not
  modified by #433.
- [PR #421](https://github.com/Uhrendoktor/kicad-unstable-api/pull/421)
  is closed unmerged as a duplicate of canonical owner branch #201.
  Its exact-source attempt compiled both production proxies but stopped
  at CTest before launching either editor. Do not revive #421 or advance
  its capability acceptance; synchronize and validate #201 after #433
  completes and the runner owner supplies final-head evidence.

### Current owner-controlled implementation handoffs

The owner-controlled feature branches remain separate from this index.
Their divergence against exact main
`8b3c8c45d043dbf7a9b3d1e6ac9bc6bf197226af` is:

| PR | Ahead / behind | Current disposition |
|---|---:|---|
| [#195 — C++ wx parent lifecycle and shutdown fallback](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195) | **36 / 164** | Owns the shared loader/live runner. Tested child/editor-parent evidence exists; hidden fallback `probe_parent` cleanup and final synchronized validation remain. |
| [#201 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201) | **62 / 165** | Canonical owner branch; short-buffer sentinel/no-write proof and final synchronized Eeschema/PCB smoke remain. |
| [#223 — C++ RAII selection subscriptions](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223) | **1 / 144** | Dedicated module/manifest, deterministic callback/self-unsubscribe, host-revoked shutdown diagnostics and supported close-veto recovery remain unresolved. |
| [#138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138) | **32 / 252** | Downstream of #201; active-sheet path limit and Reference/Description readback parity remain. |
| [#145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145) | **3 / 248** | Downstream of #201 then #138; protobuf namespace migration, paired-smoke repairs and current-head validation remain. |
| [#139 — predecessor net-class branch](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139) | **85 / 252** | Superseded duplicate of #201; do not merge. |
| [#418 — CommonMark link parser](https://github.com/Uhrendoktor/kicad-unstable-api/pull/418) | **7 / 12** | Test-parser change is behind main and modifies the shared native-loader workflow owned by #195; no explicit owner handoff/approval is recorded. Do not merge until coordinated and synchronized. |
| [#433 — exact-source CTest registry](https://github.com/Uhrendoktor/kicad-unstable-api/pull/433) | **2 / 0** | Original exact-source run passed both live editors, CTest, diagnostics and graceful shutdown. Synchronized-head run #51950924599 is still pending. |

Root issue #3 remains **67/75 checked (8 open)**; consumer issue #31
remains **33/59 checked (26 open)**; SDK issue #117 is
**18/35 checked (17 open)**. The clients and callback adapter are
incremental SDK improvements only. They do not close any of the eight root
gates: native KiCad-owned dispatch, broad document/object access,
full-path sheet navigation, confirmed cross-probe acknowledgement,
native move/undo handoff, authoritative GAL picking, production
Windows/macOS proxy validation, or broad live-editor acceptance.

The accepted C ABI/runtime source pin is unchanged. No owner-controlled
feature branch or shared workflow was modified by this update; no root or
consumer acceptance checkbox changed.


## Current mainline revalidation — main 4c0708e (2026-12-26)

This section supersedes the older PR #433, #421 and #419 status notes above.
Exact current main is
`4c0708e1a27b6be12b734dcb7433a9acb1d7bbc6`. The current accepted
production KiCad source pin remains
`984d9ebb915cfca766b15527c391174a8afaab23`, and the KiCad source-mirror
master audit remains `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`.

### Exact-source CTest registry fix is merged

- [PR #433](https://github.com/Uhrendoktor/kicad-unstable-api/pull/433)
  merged as `4c0708e`. Its only changed file was `CMakeLists.txt`.
  It keeps the full portable CTest registry when `KUA_SMOKE_WITH_WX=OFF`,
  and registers only the deliberately built native test targets for the
  pinned exact-source configuration. It did not modify
  `.github/workflows/native-loader.yml`, the shared runner target list,
  test assertions or acceptance criteria.
- Synchronized-head run
  [#51950924599](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51950924599)
  is terminal success on head `56a181c`: Ubuntu, Windows, macOS and Sway
  passed. The pinned exact-source lane built both production KIFACE
  proxies, verified the KiCad/wxWidgets 3.4 boundary, ran **7/7 selected
  CTest tests**, passed real Eeschema and PCB Editor GAL smoke, validated
  diagnostics and graceful shutdown, and uploaded the reports. The
  Eeschema and PCB Editor readiness records both passed; shutdown
  invalidation and original KIFACE restoration were confirmed.
- This resolves the CTest-registration/build-target sequencing blocker
  found on the closed duplicate net-class PR #421. It validates the shared
  smoke harness, not the net-class API feature: the #433 CMake patch does
  not contain the #421 implementation or emit its
  `project-netclass-ready` diagnostic.
- [PR #421](https://github.com/Uhrendoktor/kicad-unstable-api/pull/421)
  is closed unmerged. [PR #201](https://github.com/Uhrendoktor/kicad-unstable-api/pull/201)
  remains the canonical owner-controlled net-class implementation branch.
  It is stale against current main and still requires its own synchronized
  exact-source test with both editor-specific net-class readiness events.
  Do not mark the project-settings/net-class capability accepted based on
  #433's generic live-editor smoke.
- [PR #195](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195)
  remains owner of the shared loader and native smoke workflow. Its branch
  remains stale/dirty; no edit to that branch or workflow was made by #433.

### Current docs and SDK branch status

- [PR #422 — Doxygen Awesome developer site](https://github.com/Uhrendoktor/kicad-unstable-api/pull/422)
  remains open at head `75e364a`, based on the prior main
  (`1 ahead / 0 behind` relative to `8b3c8c4`). Its strict Doxygen site
  run [#51949387861](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949387861)
  and portable platform/Sway run
  [#51949387837](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51949387837)
  both passed. The exact-source and C/C++ formatting jobs were skipped
  because it is documentation-only. The #433 merge is CMake-only; recheck
  mergeability against current main before merging the docs proposal.
- [PR #419 — Rustdoc-style Doxygen API reference](https://github.com/Uhrendoktor/kicad-unstable-api/pull/419)
  remains open at latest head `5ceb8c3`, currently **106 ahead / 8 behind**
  exact main `4c0708e`. The immediately preceding head
  `40e880f` PR run
  [#51953285911](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51953285911)
  failed Ubuntu, Windows and macOS compile/tests because the stale branch
  lacks newer public API declarations used by current main (including
  `KUA_UiActionDescriptor`, `KUA_HostApi` and
  `KUA_EditorContext`); Sway passed. The owner has since pushed
  `5ceb8c3`, but no PR-event run was returned for that head at this
  checkpoint. Earlier docs runs on preceding heads also exposed
  Doxygen member extraction/layout issues for the function-pointer tables
  (`ui_selection_observe` missing from generated struct pages),
  source-link checks for generated HTML, and missing page-index
  assertions. Treat those earlier failure logs as history, not as a
  verdict on the unvalidated `5ceb8c3` head. The branch must be
  synchronized with current main and produce a final clean Doxygen site and
  portable matrix before merging.
- [PR #431 — Properties C++ client](https://github.com/Uhrendoktor/kicad-unstable-api/pull/431)
  remains open at head `afde903`, **12 ahead / 2 behind** main
  `8b3c8c4` (it is now three commits behind `4c0708e`). Its push
  run [#51953201650](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51953201650)
  passed, but no PR-event run is available on this head. The operation-
  specific result mapping correction is present: methods documented as
  1/-1 only treat zero as error; typed bool/int/float get/set preserve
  zero for type mismatch; delete preserves zero for a valid absent name.
  However, `cpp_sdk_properties_client` remains registered unconditionally
  despite its executable not being built by the exact-source target list,
  and the branch lacks the merged #432 GUI-callback adapter CMake
  target/registration. Synchronize with current main, move its test
  registration into the portable-only group while keeping the portable
  test, transplant the #432 CMake additions, and rerun the PR-event matrix.
  No edit to this branch or shared workflow was made here.
- [PR #433](https://github.com/Uhrendoktor/kicad-unstable-api/pull/433)
  is merged as described above; its earlier open-PR status in the previous
  subsection is superseded.

Root issue #3 remains **67/75 checked (8 open)**; consumer issue #31
remains **33/59 checked (26 open)**; SDK issue #117 remains
**18/35 checked (17 open)**. The #433 runner correction advances no
native API capability. The #424 typed handles, #425 Windows client,
#427 Menus client, #429/#430 Docking client and #432 GUI callback adapter
remain the only newly merged narrow SDK increments in this range; none
completes broad resource RAII, fixed `KUA_Status`, callback lifetime/
reentrancy/cancellation, or every-table C++ client coverage.

No root/consumer acceptance checkbox changed. No owner-controlled feature
branch or shared workflow was modified by this revalidation.



## Current mainline revalidation — main 5260fd7 (2026-12-26)

This section supersedes the immediately preceding current-queue snapshot above.
Earlier dated checkpoints and their commit/run identifiers remain historical
records, not current PR status. Main is
`5260fd70e74dc698e1560962736fa3a458773203`, which includes the latest
maintainer integration-index refresh from PR #440.

### Recently integrated
- **#418 CommonMark link parser** merged as
  `91f088bb881b4fefe9d60e886475ccebc88c746e`. Its exact PR-head portable/Sway
  checks passed, and post-merge main run
  [#51963111446](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51963111446)
  passed the Ubuntu/Windows/macOS/Sway lanes.
- **#439 Core API identity metadata** merged as `a527e482`. Exact synchronized
  PR run
  [#51960584863](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51960584863)
  passed the platform matrix, matching KiCad/wxWidgets 3.4 production proxy
  builds, paired Eeschema/PCB GAL smoke, Core identity diagnostics and graceful
  shutdown.
- **#440 native integration index** merged as
  `5260fd70e74dc698e1560962736fa3a458773203`. Its exact PR-head native-loader
  matrix and Doxygen site runs
  [#51964391959](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964391959)
  and
  [#51964391994](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964391994)
  passed. The post-merge Doxygen run
  [#51964825397](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964825397)
  passed; post-merge native-loader run
  [#51964825372](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964825372)
  subsequently completed successfully on main. The post-merge mainline native-loader run #51964825372 and Doxygen run #51964825397 both passed their applicable jobs.

### Current PR integration gates

Current comparison target: main `8cabd08358b9875e362b13b552669dcf32642e0b` (2026-12-26). Ahead/behind counts below are from `main...PR-head` at this checkpoint; they do not imply acceptance. **Six native-binding/lifecycle PRs remain open**, plus separate WIP CPython-subinterpreter proposal #454 (seven open PRs total). The supervisor integration index PR #448 and source-only documentation PR #443 are merged.

- **#443 source-only Doxygen migration — merged.** Merged as `f1e5ad3e73959b29c82d9aa0474a30b7d27a4000` on current main `8cabd08`. Final PR-event native [#51971808540](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51971808540) and Doxygen [#51971808587](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51971808587) passed. This integrates the source-comment-only Doxygen input set, C/C++ example pages, Canvas client page, typed-handle source contract/validator, maintainer-record preservation, duplicate-example cleanup and repaired catalogue links. Strict Doxygen generation and generated-page assertions passed on the final head. One non-blocking related-type quality follow-up remains: the generated `borrowed_wx_window` page asserts the native `wxWindow` type but no longer verifies the real `KUA_WindowsApi` relationship, even though the implementation stores that table and calls `ui_window_get_native_window`. See review comments #8097244838 and #8097248320; restore `@see KUA_WindowsApi` and the precise generated-page assertion in a follow-up without weakening the site test.

- **#195 wx parent lifecycle and shared native-loader runner — synchronized, exact-source pending.** Current head `127493d6276a47e279c900ece352b5df3342a6e0`, base current main `8cabd08`, **46 ahead / 0 behind**. Owner retains `.github/workflows/native-loader.yml`, smoke runner and diagnostics; #418's `.[test]` dependency install remains in both Python test stages. Current PR-event Doxygen [#51972467437](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972467437) passed. Current PR-event native [#51972467364](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972467364) has Ubuntu, Windows, macOS and Sway complete successfully; exact-source job `160690273301` is active in the matching wxWidgets 3.4 development-package build. It has not yet reached proxy builds or paired lifecycle smoke on this synchronized head. The preceding head `bfe4f3e` passed all 25 exact-source steps, including both proxies, paired Eeschema/PCB smoke, borrowed-parent/child teardown, diagnostics, graceful shutdown, stack symbolication and artifact [#17921150840](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51968044957/artifacts/17921150840), but that is not final synchronized-head acceptance. Require the exact-source job to finish on `127493d` before integration. Do not edit the owner-controlled workflow or fixtures without handoff.

- **#201 project net-class snapshots — owner branch stale.** Current head `935a010ff89d831cbacd6c96054d43dcde4bd3f1`, **69 ahead / 186 behind** main; GitHub reports dirty and there is no PR-event run on this head. The functional no-write evidence is now in place: the public declaration states that an out-of-range index/unavailable project settings returns 0 and leaves a supplied buffer unchanged; the C test snapshots the two-byte short-name output after a valid truncated read and compares it after the invalid-index call. The compiled example source contains the `kua_project_netclass_inspector` page, and the previous per-example Markdown guide is reduced to a source-reference stub. Latest push run [#51972125286](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972125286) ran Sway only; platform, formatting and exact-source jobs were skipped. Sync to current main while preserving appended Editor ABI order, #437/#443 documentation/source changes and merged example links, then run current-head PR-event Native, Doxygen and paired Eeschema/PCB exact-source validation. This remains the predecessor for #138 and #145.

- **#445 typed Graphics C++ client — owner branch still on retired Canvas base.** Head `21868fa6f990483769dd348f007b795cd4353f70`, base retired Canvas head `4bb8046cb19b4178120ec2b3264564a0f08aa726`, **39 ahead / 12 behind** main; GitHub reports dirty. Positive source contract: `graphics_client.hpp` has `@page kua_graphics_client` and documents the persistent `polyline()` style side effect (`stroke=true`, `fill=false`, prior flags not restored). Old-head Doxygen [#51965544670](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51965544670) and native [#51965544650](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51965544650) passed before the source-only site and #437 integration. Owner has been asked in PR comment #8097373246 to sync to `8cabd08`, keep both Canvas and Graphics generated-page assertions, use the merged source-only Doxyfile without Markdown inputs, and correct the lifetime sentence ordering from review #8096131903. Rerun PR-event Doxygen and the full portable/Sway matrix on the synchronized head; exact-source remains skipped by design for this header-only wrapper.

- **#223 C++ RAII selection subscriptions — stale and sequenced after #195.** Head `a3286ddff964cc6b38dfd60d5ad9db5641f15223`, **1 ahead / 165 behind** main; dirty. Existing checks are not current-head acceptance and did not stage/load its RAII module or prove callback/self-unsubscribe behavior. It remains sequenced through #195's live module/manifest staging, deterministic selection stimulus and lifecycle validator. Keep close-veto/revocation semantics explicit; a borrowed wx event hook is not an accepted workaround without exact-build lifetime/order proof. Reconcile after #195 is validated and rerun the full matrix.

- **#138 built-in document field snapshots — stale downstream of #201.** Head `9bd92692a5dbe1fba672ec2f4ebd18a40740a5f0`, **32 ahead / 273 behind** main; dirty. Keep active-sheet-only path limitations explicit unless using the full-path resolver. Either prove Reference/Description reads for both placed-item kinds or narrow the documented field set. No current-head final validation exists. Sync after #201's ABI tail is accepted.

- **#145 cross-probe highlight — stale downstream of #138.** Head `acc743caa597961d69152a6e9bf7c6514bd467d4`, **3 ahead / 269 behind** main; dirty. Migrate the protobuf namespace/header to `api/internal` / `kiapi::internal::HighlightNets`, repair prior formatting and paired-smoke issues, and validate both highlight and empty-name clear on a final synchronized head. Report dispatch/request success only, not receiver acknowledgement.

- **#454 CPython subinterpreter prototype — separate WIP, outside this native-binding sequence.** Current head `8c7378331ba81183de871ab0afed7f291ffa639d`, base `010bc2d`, **38 ahead / 6 behind** main; GitHub reports mergeable, but it remains explicitly marked WIP. Track independently; do not count it as evidence for or against the native KiCad binding acceptance gates.

PR #139 is closed as a superseded duplicate of #201 and is not an open merge path. PRs #418, #437, #439, #440, #442, #443, #446, #447 and #448 are merged. The merged #442 Canvas client passed exact-source run [#51964141126](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51964141126), including both production proxies, paired Eeschema/PCB GAL smoke, diagnostics, graceful shutdown, stack symbolication and artifact upload. The merged #437 sheet/window slice passed exact-source run [#51965539810](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51965539810), including both proxies, paired editor smoke, observer reentrant-removal probe, diagnostics, graceful shutdown, stack symbolication and artifact upload; close-attempt cleanup remains a bounded documented limitation and is not close-veto recovery. The merged #443 source-only documentation run [#51971808587](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51971808587) and native matrix [#51971808540](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51971808540) passed. Mainline Native [#51972894086](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972894086) passed on current main. Combined exact-source validation of the merged Canvas + sheet/window implementation is still active on the temporary validation branch in run [#51970642884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51970642884); its platform/Sway lanes passed, but the paired-editor job remains in wxWidgets 3.4 build. The current #195 synchronized-head run is the newer exact-source acceptance path for its own lifecycle changes.

The live Issues #3/#31/#117 remain acceptance sources of truth. No root, consumer or SDK acceptance checkbox is advanced by this index refresh. In particular, Issue #117 still lists cancellation, reentrancy, in-flight work, queued-work cleanup and close-veto recovery as an incomplete partial-lifecycle contract.
 
### Acceptance boundary
The live issue bodies are the acceptance source of truth:
[root #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3),
[consumer #31](https://github.com/Uhrendoktor/kicad-unstable-api/issues/31),
and [SDK #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117).
Their current disposition uses explicit prose for upstream dependencies,
owner-controlled validation and outstanding platform gates; the absence of
unchecked task boxes is a tracking-format change, not a blanket acceptance
claim. Do not copy historical checklist totals into a current status summary.
No capability acceptance is advanced by this index refresh.


## Current mainline revalidation — main 94a51f4 (2026-12-26)

This section supersedes the older current-queue snapshots above. Historical
commit, head and check identifiers remain evidence for the revisions they
actually tested; they are not current-head acceptance. The current mainline
head at this checkpoint is
`94a51f4060d0ff1bd8211aaf38a49344aa97a64a`.

### Newly integrated and combined-runtime evidence

- **#458 borrowed-window API relationship** merged as
  `ea1d52dbcdd72c426bb416b51536724a637d3aa9`. The source-authored
  `@see KUA_WindowsApi` relationship and generated-page assertion restore
  the wrapper-to-capability link.
- **#459 maintainer integration index refresh** merged as
  `7cb150d25cddd73b74c15aa4eccc8fe1ccd88d62`; it does not accept an API.
- **#461 borrowed-window relationship regression guard** merged as
  `390d5fe2e3495cfcc40c70308e057d2f91e19fc1`.
- **#195 C++ wx parent/child teardown** merged on main as
  `14f9e28cd7c1ab76ac1cd8c70f7684fb0ffdd695`. Its synchronized exact-head
  Native run [#51972467364](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972467364)
  and Doxygen run
  [#51972467437](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972467437)
  passed. The exact-source job built both production KIFACE proxies,
  rejected wxWidgets 3.2-only imports, built and linked the wxWidgets 3.4
  smoke extension, passed paired real Eeschema/PCB Editor lifecycle smoke,
  validated diagnostics, graceful KIFACE shutdown and stack symbolication,
  and uploaded artifact
  [#17922722551](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51972467364/artifacts/17922722551).
  This accepts the bounded borrowed-parent/child teardown test slice; it
  does not accept #223's separate RAII selection subscription, close-veto
  recovery, cancellation or full callback-lifecycle semantics.
- **#462 typed C++ Core capability client** merged as current main
  `94a51f4060d0ff1bd8211aaf38a49344aa97a64a`. Its final exact-head Native
  PR run [#51975158461](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975158461)
  passed the native C++ Core client test, all 247 Python unit tests, the
  Ubuntu/Windows/macOS adapter and ABI lanes, and Sway. The facade is a
  non-owning header-only wrapper over the existing Core table; it adds no
  C ABI operation and is not an exact-source runtime feature. Strict
  generated-site validation was unavailable on that final head because
  the Doxygen workflow had been deleted; this index refresh restores that
  workflow and adds an explicit Core client source-page assertion.
- The combined merged #437/#442 runtime validation is terminal success:
  [run #51970642884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51970642884)
  on temporary validation commit
  `247c20692a4e86bbd018221c0caf29fa89c7bae3`. Ubuntu, Windows, macOS,
  Sway and exact-source KiCad/Eeschema/PCB validation passed. Both editors
  loaded the production proxies, passed seven unique sheet-instance paths,
  Core identity/UI diagnostics, canvas candidate diagnostics,
  observer/window/AUI/menu/PropertyGrid cleanup, Symbol Editor root cleanup,
  stale-handle checks and graceful KIFACE shutdown. Artifact:
  [#17921189960](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51970642884/artifacts/17921189960).
  This closes the combined-tree exact-source gap for merged #437/#442 only.
- Main Native run
  [#51975881307](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975881307)
  for `94a51f4` completed successfully. Treat it as mainline portable
  validation; the ordinary main-push policy skipped exact-source and
  changed-C/C++ formatting jobs. It does not replace the exact-source
  evidence cited above or the open-PR checks below.

### CI and documentation gate status

Commit `6af3c5bfe3adb147a9b2654882303ebabd3944d8` removed
`.github/workflows/docs-site.yml`, leaving only the native-loader workflow.
That removed the only automated path for the public API source validators,
strict Doxygen generation and generated-page assertions. The repository
entry instructions still require source-comment documentation and describe
that workflow as the generated-site check.

This supervisor PR restores the existing path-filtered
`Plugin developer documentation` workflow rather than adding a second
native-loader workflow. It preserves the previous narrow pull-request/main
path filters, pinned Doxygen theme, strict warnings-as-errors build,
source-contract validators, generated-page assertions and artifact upload.
It also adds a generated-page assertion for the newly merged
`core_client.hpp` source page. The restored workflow's PR-event result is
pending until this branch's check completes; do not report Doxygen as
revalidated before that result is terminal success. The native-loader
workflow is not modified.

### Current owner-controlled PR gates

- **#201 project net-class snapshots** — current owner head
  `24807aaaa687eb7edbe226ebee222a054ce4b50d`, based on
  `14f9e28` and one mainline commit behind current main. The public
  `KUA_NetClassProperties` type, append-only Editor callbacks, Default-first
  enumeration, raw IU values, unset `-1` sentinel, bounded UTF-8 name
  copying and no-write error contract are present. Its current Native PR
  run [#51975734191](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975734191)
  remains in progress: Sway passed, the three desktop jobs report one
  remaining changed-range `clang-format==23.1.5` violation at
  `tests/native/test_extension_api_c.c:243:92`, and the exact-source job
  has not reached a terminal result. Push run
  [#51975729163](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975729163)
  passed but does not replace PR-event acceptance. No current-head Doxygen
  run exists since the workflow deletion. Keep #138 and #145 downstream
  of this accepted ABI tail.
- **#463 window getter overlapping-output rejection** — current head
  `2f97d323b640a0f6957d61aad652d90cee5f335d`, based on
  `14f9e28` and one mainline commit behind current main. This is a narrow
  independent hardening slice for `ui_window_get_size` and
  `ui_window_get_position`: reject aliased/partially overlapping outputs
  before native-window resolution and leave caller storage unchanged.
  Its paired-editor fixture checks sentinel preservation. Native PR run
  [#51975903278](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975903278)
  is still in progress; Ubuntu/macOS have passed, while Windows, Sway and
  the exact-source KiCad live-editor job are not terminal. Do not merge or
  count the fix as accepted until the final-head matrix and paired-editor
  smoke pass.
- **#445 typed Graphics C++ client** remains stacked on retired Canvas base
  `4bb8046cb19b4178120ec2b3264564a0f08aa726` and is not mergeable against
  current main. Its older checks predate the merged #437/#442 runtime tree
  and restored source-only documentation CI. Owner synchronization must
  preserve both Canvas and Graphics client generated-page checks, the
  persistent polyline style side effect contract and all CMake test target
  registrations. Exact-source remains skipped by design for this
  header-only wrapper.
- **#223 C++ RAII selection subscriptions** remains stale on head
  `a3286ddff964cc6b38dfd60d5ad9db5641f15223`. The #195 shared runner
  prerequisite is now merged; #223 still needs a synchronized head that
  stages and loads its own module/manifest and proves callback delivery,
  self-unsubscription, absence of later callbacks, shutdown revocation and
  retryable stale-token recovery. Close-veto recovery remains a separate
  unresolved host lifecycle contract; do not claim that a borrowed wx event
  hook is a supported substitute.
- **#138 built-in document field snapshots** remains stale on head
  `9bd92692a5dbe1fba672ec2f4ebd18a40740a5f0` and downstream of #201.
  Preserve the active-sheet/full-path distinction; either prove Reference
  and Description for both placed-item kinds or narrow the documented field
  set. No current-head final validation exists.
- **#145 cross-probe highlight** remains stale on head
  `acc743caa597961d69152a6e9bf7c6514bd467d4` and downstream of #201/#138.
  It still requires the internal protobuf namespace/header migration,
  formatting repair and final paired bidirectional highlight/clear proof.
  The result contract is request/dispatch success only, not receiver
  acknowledgement.
- **#454 embedded CPython subinterpreter experiment** remains a separate
  WIP, outside the native-binding acceptance sequence.
- **#465 subinterpreter-safe Python SDK foundation** is a separate draft
  WIP stacked on #454. Its imports and copied-value host facade are outside
  the in-process native C ABI acceptance gates; neither Python PR changes
  native KiCad binding acceptance.

### Remaining upstream and SDK acceptance boundaries

No new KUA capability acceptance follows from this index refresh. Root #3,
consumer #31 and SDK #117 remain the acceptance sources of truth. The
upstream typed action/toolbar dispatch service, full-path native sheet
navigation, authoritative visible/topmost GAL picking, reusable preview
contexts/rendering, native Eeschema move/commit handoff, document-scoped
SCH_COMMIT/BOARD_COMMIT, Symbol Editor library-item dispatch and native
library-browser provider registry remain outside the delivered KUA contract.
Preserve those KiCad-owned service boundaries and require a supported
in-process contract plus exact live-editor proof rather than private KiCad
symbols or KUA-owned state-machine substitutes.

The full Windows/macOS production-proxy build-and-load gate remains
outstanding. Cross-platform adapter/ABI checks are not equivalent to loading
both production proxies inside each platform's actual KiCad build.

Issue #117 also retains the partial callback/resource lifecycle contract:
fixed `KUA_Status`, cancellation, reentrancy, in-flight work, queued-work
cleanup, resource RAII and close-veto recovery are not all implemented.
No root, consumer or SDK acceptance checkbox is advanced by this refresh.



## Supervisor continuation — current main 749cb0b (2026-12-26)

Current main is
`749cb0b75050c3c19d7f125ed2f36a4b352286a4`, following the #466 Dispatch
client merge, the #470 Core-client catalogue update and the #471 generated
Dispatch-page assertion. This section supersedes earlier current-queue
snapshots for the mainline head shown above. Historical PR heads and check
identifiers remain evidence only for the revisions they actually validated.

### Newly merged SDK and lifecycle slices

- **#466 typed C++ Dispatch client** merged as
  `7512c943aa060eee14486293fc4c2640988c4cac`. Its header-only `kua::dispatch_client` wraps the existing
  ABI-v1 `KUA_DispatchApi`, distinguishes `queued`, `rejected`,
  `unavailable` and defensive `unexpected_status`, and documents queue
  acceptance versus callback completion, non-owning `user_data` lifetime
  and shutdown suppression. Final-head Native matrix
  [#51977063082](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51977063082)
  passed Ubuntu, Windows, macOS and Sway; strict Doxygen
  [#51977063077](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51977063077)
  passed. Exact-source was skipped by design because this wrapper adds no
  host runtime operation or C ABI member. It does not provide cancellation,
  queued-work cleanup or callback/resource RAII.
- **#468 borrowed wx parent lifecycle wording** merged as
  `811c0af3a9ec3036ed3469f4036c76c93c544036`. Its focused Native
  [#51976829667](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976829667)
  and Doxygen
  [#51976829691](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976829691)
  PR-event checks passed. This is a source-comment/test-only correction,
  not a runtime change.
- **#437 sheet identity/window callback lifetime** and **#442 typed Canvas
  candidate client** are merged. Combined-tree exact-source validation
  [#51970642884](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51970642884)
  passed the paired Eeschema/PCB production-proxy smoke, including seven
  sheet-instance paths, active selection/sheet identity, callback revocation,
  canvas candidate diagnostics, stale-handle checks and graceful shutdown.
  Artifact:
  [#17921189960](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51970642884/artifacts/17921189960).
  This does not add active sheet navigation or authoritative pixel-visible /
  topmost GAL picking.

### CI state on this mainline

- **#467 restored the existing Plugin developer documentation workflow**
  and refreshed the integration index. Post-merge main Doxygen
  [#51976807519](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976807519)
  passed source-contract validation, C++ SDK documentation validation,
  strict Doxygen generation with warnings-as-errors, generated-page
  assertions and artifact upload
  [#17923675339](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51976807519/artifacts/17923675339).
- The main Native push on `4d587a0`,
  [#51977440251](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51977440251),
  passed Ubuntu, Windows, macOS and Sway. Its exact-source KiCad and
  changed-C/C++ formatter jobs were skipped by path conditions; this is
  portable/ABI validation, not a production-proxy live-editor pass. The
  later main push after #466 was cancelled on Windows in
  [#51977311503](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51977311503).
  The current `749cb0b` main Native run
  [#51977837554](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51977837554)
  is still in progress and must reach a terminal result before this head is
  described as fully validated. The final PR-event matrix for #466 above
  is green.

### Current owner-controlled implementation gates

- **#201 project net-class snapshots** — owner head
  `24807aaaa687eb7edbe226ebee222a054ce4b50d`, based on
  `14f9e28`, not yet synchronized to this mainline. Native PR run
  [#51975734191](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975734191)
  still fails the pinned `clang-format==23.1.5` changed-range check at
  `tests/native/test_extension_api_c.c:243:92`; Sway passed. Its exact-source
  job remains in progress at the matching wxWidgets 3.4 build. No final-head
  paired-editor result or acceptance exists. Keep #138 and #145 downstream.
- **#463 window getter overlapping-output rejection** — owner head
  `2f97d323b640a0f6957d61aad652d90cee5f335d`, also based on
  `14f9e28`. Native PR run
  [#51975903278](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975903278)
  has passed Ubuntu, Windows, macOS and Sway; exact-source validation is
  still building the matching wxWidgets 3.4 environment and has not reached
  paired live-editor smoke. Do not accept or integrate before that job is
  terminal on the current head.
- **#223 C++ RAII selection subscriptions** remains open on stale head
  `a3286ddff964cc6b38dfd60d5ad9db5641f15223`. The #195 shared runner
  prerequisite is merged, but #223 still needs a synchronized owner head
  that stages its own module/manifest and proves callback delivery,
  self-unsubscription, no later callbacks, shutdown revocation and
  retryable stale-token recovery. Close-veto recovery remains unresolved.
- **#138 built-in document field snapshots** and **#145 cross-probe
  highlight** remain stale owner PRs downstream of #201; neither has
  synchronized final-head acceptance. #138 still needs the declared
  active-sheet/full-path field scope and native parity proof. #145 still
  needs the internal protobuf namespace migration and paired bidirectional
  highlight/clear proof.
- **#445 typed Graphics C++ client** remains owner-controlled and
  unmergeable against current main; preserve its Canvas/Graphics generated
  page and client-test registrations during owner synchronization.
- **#470 capability-catalogue update** merged as
  `4d587a07087bcdde96ac76c1929165ad6b3ed0fd`. It records the already-merged
  C++ Core client in the catalogue; it adds no host runtime operation.
- **#471 generated C++ Dispatch page assertion** merged as
  `749cb0b75050c3c19d7f125ed2f36a4b352286a4`. It extends the existing
  Doxygen workflow to assert the `gui_callback_adapter.hpp` source page and
  `kua_cpp_gui_dispatch.html` output, without changing runtime/API code.
  The later main-head Doxygen validation
  [#51980397769](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51980397769)
  passed. Native loader push runs
  [#51980397747](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51980397747),
  [#51980670215](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51980670215)
  and
  [#51981208380](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981208380)
  also completed successfully on main through `f429ad1`.
- **#476 typed C++ Editor document context client** merged as
  `3d69d102ff9dde34c6fc60da1bc77e3d3c0fd438`. The header-only
  `kua::editor_document_client` wraps existing read-only Editor ABI-v1
  callbacks for active document path, root UUID, modified state and active
  Eeschema sheet-instance path. The final-head Native matrix and strict
  Doxygen validation passed; this adds no C ABI member or native runtime
  operation and had no separate live-editor smoke.
- **#481 typed C++ Editor sheet-path snapshot facade** merged as
  `15df3df33dba09bf2335772daa8d51b2802b568a`. It adds C++ wrappers for the
  already-implemented sheet-path count/index snapshot operations; the C++
  facade adds no C ABI member, native runtime operation or navigation
  behavior. The exact-head Native matrix and Doxygen workflow passed in
  [#51981349716](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981349716)
  and
  [#51981349674](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981349674).
  Keep the snapshot-vs-navigation boundary; this wrapper does not advance a
  root native-capability acceptance gate.
- **#469 maintainer README consolidation** merged as
  `18dd3fb468c77ed99c2f6972c1c5da037dc799c0`. It replaces the agent-only
  root stub with a human-facing project guide, keeps `AGENTS.md` as the
  maintainer/agent instruction entrypoint, consolidates eleven maintainer
  audit/proposal documents into two canonical volumes, and reduces Markdown
  files under `docs/` from 28 to 19. Post-merge Native and Doxygen
  validation on main passed; see runs
  [#51980397747](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51980397747)
  and
  [#51980397769](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51980397769).
- **#454/#465 CPython subinterpreter/runtime and Python SDK work** remain
  separate WIP proposals, not accepted native-binding slices.

### Remaining upstream and platform acceptance boundaries

The KiCad-owned typed action/toolbar dispatch service, full-path native
sheet-navigation service, authoritative hidden-state/render-order GAL
picking, reusable preview contexts/rendering, native Eeschema move/commit
handoff, document-scoped `SCH_COMMIT`/`BOARD_COMMIT`, Symbol Editor
library-item dispatch and library-browser provider registry remain outside
the delivered KUA contract. Do not substitute private KiCad symbols or a
KUA-owned state machine for these services.

Full Windows/macOS production-proxy compilation, load and paired live-editor
smoke also remain outstanding; adapter/ABI checks are not equivalent.
Issue #117 retains the incomplete `KUA_Status`, cancellation, reentrancy,
in-flight/queued-work cleanup, callback/resource RAII and close-veto
contracts.

No additional root, consumer or SDK capability acceptance follows from this
checkpoint. Only merged, exact-head-validated behaviour is accepted.



## Supervisor continuation — current main \`8b5d0ba\` (2026-12-26)

This checkpoint supersedes the older current-head snapshots above. It
records merged, check-verified slices and the current owner-controlled
validation state. Skipped exact-source jobs and older/superseded heads are
not production live-editor acceptance.

Current main:
\`8b5d0ba84c57bde55e2503338c02b6193f967e5c\`.

### Newly merged, bounded SDK and documentation slices

- **#483 typed C++ Window controls facade** merged as
  \`0a1fc51b1896ef84ece015794c40f497880d9b7f\`. It extends the existing
  header-only \`kua::window_client\` with \`enable()\`, \`raise()\`,
  \`set_focus()\`, \`set_size()\` and \`set_position()\` wrappers over
  existing \`KUA_WindowsApi\` callbacks. Fake-table tests cover capability
  and zero-handle rejection, argument forwarding and native 1/-1 result
  mapping. No C ABI member or native host operation was added. Final-head
  Native [#51981751726](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981751726)
  and Doxygen [#51981751744](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981751744)
  passed. Post-merge main Native
  [#51982088382](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982088382)
  passed Ubuntu, Windows, macOS, Sway and cleanup; its exact-source and
  changed-C/C++ formatter jobs were skipped by path conditions. Post-merge
  Doxygen [#51982088269](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982088269)
  passed.
- **#484 post-merge SDK navigation and ledger docs** merged as
  \`8b5d0ba84c57bde55e2503338c02b6193f967e5c\`. It exposes the merged
  \`kua::editor_document_client\` alongside Core in the README's C++ helper
  index and refreshes the historical ledger entries for #469, #476 and
  #481. It changes no API, runtime, C ABI or shared workflow. Exact-head
  Native [#51981997410](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981997410)
  passed Ubuntu, Windows, macOS and Sway; Doxygen
  [#51981997450](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981997450)
  passed. Post-merge main Native
  [#51982403091](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982403091)
  passed all four lanes and branch cleanup; exact-source/formatter jobs
  were skipped for this docs-only change. Post-merge main Doxygen
  [#51982403066](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982403066)
  passed.
- **#481 typed C++ Editor sheet-path snapshot facade** merged as
  \`15df3df33dba09bf2335772daa8d51b2802b568a\`. Its wrappers expose the
  existing sheet-path count/index snapshot callbacks and preserve their
  result domains; they do not navigate or switch the active sheet.
  Post-merge Native [#51981689919](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981689919)
  and Doxygen [#51981689976](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981689976)
  passed.
- **#476 typed C++ Editor document-context client** merged as
  \`3d69d102ff9dde34c6fc60da1bc77e3d3c0fd438\`; it wraps existing
  read-only Editor ABI-v1 callbacks. **#479** added the generated Editor
  page, catalogue entry and return-contract assertion. Both are already
  recorded in the historical checkpoint above; neither adds a native
  runtime operation or C ABI member.
- **#475 Dispatch exception-inspection thread contract** and **#469
  maintainer README/audit consolidation** are merged and recorded above.
  The generated Doxygen workflow restored by #467 and Dispatch/Editor
  generated-page assertions added by #471/#479 remain present on main.

### Current owner-controlled implementation and validation queue

- **#201 read-only project net-class snapshots** — owner head
  \`9d721b9b790a76e940184549910410b7195e1816\`, based on
  \`ac540237024cccafe8d39c9c7b2eed9e6ece1086\` and behind current main.
  Strict Doxygen [#51978644988](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644988)
  passed. Native [#51978644979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644979)
  is terminal failure: Ubuntu, Windows, macOS and Sway adapter lanes passed;
  exact-source built both production proxies and the smoke extension, then
  CTest reported \`cpp_sdk_core_client\` as \`Not Run\` because
  \`kua_core_client_test\` was omitted from the explicit
  \`KUA_SMOKE_WITH_WX=ON\` target list (7/8 tests passed). Eeschema/PCB smoke
  and net-class diagnostics did not run. Artifact
  [#17925196052](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644979/artifacts/17925196052)
  preserves build outputs. This is the shared CTest target mismatch, not
  evidence against net-class behavior. The owner must sync to current main,
  coordinate the target fix with #445/#145, and rerun final-head
  Native/Doxygen/exact-source validation.
- **#223 C++ RAII selection subscriptions** — owner head
  \`7f553a0dc58942861d28125f52ba613ada956cc0\`, based on
  \`15df3df33dba09bf2335772daa8d51b2802b568a\` and behind current main.
  Strict Doxygen [#51982309717](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982309717)
  passed. Native [#51982309763](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982309763)
  remains in progress: Sway passed; Ubuntu and macOS failed; Windows is
  still running; exact-source job \`160721627713\` is active. The pinned
  formatter job was skipped on this head; the desktop failures are Python
  source/contract tests, including a selection-lifecycle validator rejection
  (\`eeschema shutdown did not disarm its RAII subscription\`), a stale
  negative-test message expectation, missing Doxygen comments before the
  deleted copy-assignment operator and \`observe_selection()\`, a missing
  \`@see KUA_EditorApi\` relationship, and a runner source test that expects
  an explicit validator-script reference although the runner imports and
  calls the validator directly. Details are in PR comment
  [#8099013187](https://github.com/Uhrendoktor/kicad-unstable-api/pull/223#issuecomment-8099013187).
  The exact-source run must reach terminal paired Eeschema/PCB proof for
  actual callback delivery, self-unsubscribe, no subsequent callbacks,
  shutdown revocation and stale-token recovery. Its current build target
  list still omits \`kua_core_client_test\` while the wx-enabled CTest
  config registers \`cpp_sdk_core_client\`; coordinate that shared harness
  fix with #445/#145. Close-veto recovery remains a separately required
  live regression.
- **#463 overlapping window getter outputs** — owner head
  \`c586a45e1a425aaa7567ce9ff40ec7ad9697b750\`, based on
  \`15df3df33dba09bf2335772daa8d51b2802b568a\` and behind current main.
  Native [#51981902785](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981902785)
  passed Ubuntu, Windows, macOS and Sway; strict Doxygen
  [#51981902782](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981902782)
  passed. Exact-source was skipped because the current PR lacks
  \`full-editor-validation\`. Its earlier labeled exact-source attempt
  [#51975903278](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975903278)
  built both production proxies and the smoke extension but stopped at the
  same registered-but-unbuilt Core-client CTest before launching either
  editor. Do not accept the no-write/sentinel behavior until the shared
  target is corrected and a labeled exact-head Eeschema/PCB run passes.
- **#445 typed Graphics C++ client** remains stacked on retired Canvas
  base \`4bb8046cb19b4178120ec2b3264564a0f08aa726\`; its previous checks
  predate current main. Preserve Canvas/Graphics generated-page assertions,
  CMake test registrations and the persistent polyline stroke/fill
  side-effect contract during owner synchronization.
- **#145 cross-probe highlight** remains stale on old base
  \`2e9a43632cc4e392f2b278e1f51e99466f416e26\`; its prior Native run
  \`49666702323\` ended \`action_required\`. The branch owns the shared
  Native loader workflow and still needs ABI-v1 namespace/build repair
  plus bidirectional highlight/clear proof.
- **#138 built-in document field snapshots** remains downstream of #201
  and unmergeable on its older base. Preserve active-sheet/full-path scope
  and sequence its ABI additions after the accepted net-class ABI tail.
- **#454/#465 CPython subinterpreter/runtime and Python SDK work** remain
  separate WIP proposals, outside the production native-binding sequence.

### Shared CTest/workflow ownership and acceptance boundary

The \`cpp_sdk_core_client\` registered-but-unbuilt failure is reproduced
on #201 and #463, and may also stop #223's exact-source run. Supervisor
PR #477 was closed without merging after the ownership check: #445 owns
\`CMakeLists.txt\`, and #145 owns
\`.github/workflows/native-loader.yml\`. Coordinate the minimal fix with
those owners; do not make a competing CMake/workflow change in this
supervisor slice. Keep the Core-client test enabled in portable CI.

No root #3, consumer #31 or SDK #117 acceptance checkbox is advanced by
these incremental C++ facade or documentation merges. The upstream
KiCad-owned typed action/toolbar dispatch service, full-path native sheet
navigation, authoritative visible/topmost GAL picking, preview
contexts/rendering, native Eeschema move/commit handoff, document-scoped
\`SCH_COMMIT\`/\`BOARD_COMMIT\`, Symbol Editor library-item dispatch and
library-browser provider registry remain outside the delivered KUA
contract pending supported KiCad-owned in-process services and paired
live-editor proof. Full Windows/macOS production-proxy build/load plus
paired live-editor smoke remains outstanding; portable adapter/ABI checks
are not equivalent. This checkpoint is a maintainer record, not a blanket
completion statement.


## Supervisor continuation — current main 8b5d0ba (2026-12-26)

This checkpoint supersedes the `0a1fc51` owner-queue details above.
Historical PR heads remain evidence only for the revisions they actually
validated. Current main is
`8b5d0ba84c57bde55e2503338c02b6193f967e5c`.

### Newly merged and post-merge validated

- **#483 typed C++ window-controls facade** merged as
  `0a1fc51b1896ef84ece015794c40f497880d9b7f`. It extends the existing
  header-only `kua::window_client` with `enable()`, `raise()`,
  `set_focus()`, `set_size()` and `set_position()` wrappers over
  existing `KUA_WindowsApi` callbacks. Fake-table tests cover
  capability/function/zero-handle rejection, argument forwarding, and
  mapping only host status 1 to `applied`. No C ABI member or native host
  operation was added. Final-head Native PR
  [#51981751726](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981751726)
  and Doxygen
  [#51981751744](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981751744)
  passed. Post-merge main Native
  [#51982088382](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982088382)
  and Doxygen
  [#51982088269](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982088269)
  passed.
- **#484 post-merge SDK navigation/ledger refresh** merged as
  `8b5d0ba84c57bde55e2503338c02b6193f967e5c`. It updates the README's
  C++ helper navigation to identify the typed Editor document client and
  refreshes maintainer integration records. Final-head PR Native
  [#51981997410](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981997410)
  and Doxygen
  [#51981997450](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981997450)
  passed. Post-merge main Native
  [#51982403091](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982403091)
  passed Ubuntu, Windows, macOS and Sway; exact-source/formatting were
  skipped by path filtering. Post-merge Doxygen
  [#51982403066](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982403066)
  passed.
- **#481 typed Editor sheet-path snapshot facade** merged as
  `15df3df33dba09bf2335772daa8d51b2802b568a`. Its post-merge main Native
  [#51981689919](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981689919)
  and Doxygen
  [#51981689976](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981689976)
  passed. The wrappers expose existing read-only sheet-path count/index
  snapshot callbacks; they add no C ABI member or active-sheet navigation.
- Merged #475/#476/#479/#469 work remains as detailed in the preceding
  checkpoint: GUI-thread-only callback exception inspection, typed
  read-only Editor document context, its generated-page/catalogue/return
  contract and README/maintainer document consolidation. Their exact-head
  and applicable post-merge Native/Doxygen evidence remains valid for the
  commits those runs tested.
- The strict Doxygen workflow restored by #467 and generated Core,
  Dispatch and Editor page assertions remain on main. These are non-owning
  C++ convenience facades over existing C ABI operations; they add no
  native capability acceptance.

### Current owner-controlled implementation gates

- **#201 read-only project net-class snapshots** — owner head
  `9d721b9b790a76e940184549910410b7195e1816`, based on
  `ac540237024cccafe8d39c9c7b2eed9e6ece1086` and behind current main.
  Doxygen
  [#51978644988](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644988)
  passed. Native
  [#51978644979](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644979)
  is terminal failure: portable Ubuntu/Windows/macOS/Sway passed, but the
  exact-source job built both production proxies and the smoke extension
  before CTest reported `cpp_sdk_core_client` as `Not Run`. The
  executable `kua_core_client_test` was not in the exact-source explicit
  build-target list (7/8 CTests passed); paired Eeschema/PCB smoke and
  net-class diagnostics did not execute. Artifact
  [#17925196052](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51978644979/artifacts/17925196052)
  preserves the proxies and diagnostics. This is a shared CTest/workflow
  prerequisite, not a result about net-class values or behavior. The owner
  must sync to current main, coordinate the target fix with #445/#145, and
  rerun paired-editor validation before acceptance.
- **#223 C++ RAII selection subscriptions** — current owner head
  `7f553a0dc58942861d28125f52ba613ada956cc0`, based on `15df3df` and
  behind current main. Doxygen
  [#51982309717](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982309717)
  passed. Native
  [#51982309763](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51982309763)
  remains active: Sway passed; Ubuntu/macOS failed installer tests and
  Windows remained in that stage; exact-source was still building matching
  wxWidgets 3.4 packages. Five Python source-contract failures include:
  a no-callback shutdown error-message expectation mismatch; missing
  Doxygen for the deleted copy-assignment operator; missing
  `@see KUA_EditorApi` and Doxygen for `observe_selection()`; and a
  runner-source assertion that does not find the lifecycle validator path
  in `smoke_real_kicad.py`. Repair these without weakening lifecycle
  expectations.
  
  The #223 branch changes owner-controlled
  `.github/workflows/native-loader.yml` to stage its own module. Its
  explicit exact-source build list still omits `kua_core_client_test`,
  while wx-enabled CTest registers `cpp_sdk_core_client`; the same
  registered-but-unbuilt test stopped #201 and #463 before editor smoke.
  If not corrected before CTest, this exact-source run will hit the same
  blocker. Require paired Eeschema/PCB proof of registration, callback
  delivery, self-unsubscribe, no later callbacks, shutdown revocation and
  stale-token recovery. No supervisor edit to the owner workflow was made.
- **#463 overlapping window getter outputs** — owner head
  `c586a45e1a425aaa7567ce9ff40ec7ad9697b750`, based on `15df3df` and
  behind current main. Doxygen
  [#51981902782](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981902782)
  passed; Native
  [#51981902785](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51981902785)
  passed Ubuntu, Windows, macOS and Sway. Current PR lacks the
  `full-editor-validation` label, so that run skipped exact-source.
  Earlier labeled attempt
  [#51975903278](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51975903278)
  built both production proxies and the smoke extension, then stopped at
  the same `cpp_sdk_core_client` executable omission (7/8 CTests); neither
  editor's getter sentinel probes ran. Do not accept until the owner syncs
  to current main, coordinates the CTest fix, restores the label and gets
  paired live-editor no-write/sentinel evidence.
- **#445 typed Graphics C++ client** remains stacked on retired Canvas
  base `4bb8046cb19b4178120ec2b3264564a0f08aa726`; its previous checks
  predate the current Editor/Window SDK and Doxygen tree. Preserve
  Canvas/Graphics generated-page assertions, CMake test registrations and
  the persistent polyline stroke/fill side-effect contract during sync.
- **#145 cross-probe highlight** remains stale on an older base and owns
  the shared Native loader workflow. It still needs ABI-v1 namespace/build
  repair and paired bidirectional highlight/clear proof; dispatch acceptance
  is not receiver acknowledgement.
- **#138 built-in document field snapshots** remains downstream of #201
  and on an older base. Preserve active-sheet/full-path scope and append
  its callback only after the accepted net-class ABI tail.
- **#454/#465 CPython subinterpreter/runtime work** remains separate WIP,
  outside production native-binding acceptance.

### Shared CTest/workflow ownership and remaining boundaries

The exact-source `cpp_sdk_core_client` registered-but-unbuilt failure is
confirmed by #201 and #463. Proposal #477 was closed without merging:
#445 owns root `CMakeLists.txt`, and #145 owns
`.github/workflows/native-loader.yml`. #223 is now editing its own runner
branch, but its latest explicit build list also omits
`kua_core_client_test`. The allowed repairs are owner-coordinated:
add that executable to the explicit exact-source build list, or register
that fake-table CTest only in the non-wx portable configuration. Keep
the Core test in the portable matrix. No competing supervisor CMake or
workflow edit is present on main.

The upstream typed action/toolbar service, full-path native sheet navigation,
authoritative visible/topmost GAL picking, reusable preview contexts/rendering,
native Eeschema move/commit handoff, document-scoped SCH_COMMIT/BOARD_COMMIT,
Symbol Editor library-item dispatch and library-browser provider registry
remain outside the delivered KUA contract. Full Windows/macOS production
proxy build/load and paired live-editor proof remain outstanding. Issue
#117 still has incomplete fixed KUA_Status, cancellation, reentrancy,
in-flight/queued-work cleanup, callback/resource RAII and close-veto
contracts.

No root #3, consumer #31 or SDK #117 acceptance checkbox is advanced by
these incremental SDK merges or this maintainer ledger refresh.

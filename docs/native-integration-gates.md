# Outstanding native integration gates

**Status:** supervisor integration index, audited 2026-12-25. This document consolidates the remaining acceptance boundaries for [root issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3). It is not an implementation proposal for a new KUA-owned framework and does not mark any unmerged API as accepted.

**Audit starting point:** main at `07c60be0ff8ad79220fd45bc97af827a53e72f67` (2026-12-25 11:43 UTC). The detailed source audits linked below have their own pinned KiCad revisions; consult each proposal before using source line references.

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
| Exact Eeschema sheet-instance navigation | **Upstream bridge required.** KUA can enumerate complete sheet-instance KIID paths and address item data using an explicit path, including non-displayed instances. It cannot yet switch to an arbitrary exact path. | KiCad must accept a value-only full KIID path inside Eeschema, resolve it against the current hierarchy, and execute the native sheet-navigation transaction. A filename or shared-screen match is insufficient. | Switch between two instances sharing one screen and a nested sheet; preserve native Back/Forward, zoom and tool-cancel semantics; reject wrong-root/missing paths without partial state changes; verify unchanged document-modified state and clean shutdown. See [sheet-navigation proposal](native-schematic-sheet-navigation-proposal.md). |
| Native action dispatch and toolbar mutation | **Upstream bridge required.** Read-only action descriptors are available; executing actions and mutating native toolbar state are not. | KiCad must expose a supported, per-build dispatch service for a live editor/tool manager with typed action parameters and explicit result semantics. Do not call non-exported `TOOL_MANAGER::doRunAction()` / `ACTION_MANAGER` internals or synthesize wx events as a substitute. | Execute a bounded set of real actions in both primary editors; verify GUI-thread and frame scoping, invalid-action/parameter handling, native state changes and graceful close. Toolbar mutation needs its own native ownership/update proof. See [tool-dispatch proposal](native-tool-dispatch-proposal.md). |
| Interactive placement and undoable commits | **Upstream bridge required.** KUA must not stage editor model pointers or reproduce KiCad's snapping, cursor, cancel and undo state machines. | A separate document-scoped KiCad service must hand schematic objects and their commit to the native `SCH_ACTIONS::move` path and use PCB's native interactive-move path. `SCH_COMMIT` and `BOARD_COMMIT` must stay inside their owning editor module. | Live Eeschema and PCB placement follows native cursor/grid/magnetic snapping, confirm, Escape rollback and one-step undo; busy/re-entrant cases fail without partial edits; document identity and lifecycle are verified. See [tool-dispatch proposal](native-tool-dispatch-proposal.md) and [document-operations proposal](native-document-operations-proposal.md). |
| Broad document, object, project and analysis APIs | **Partially implemented; broader bridge required.** KUA has copied item class/bounds lookups keyed by document UUID, item UUID and full schematic sheet path. Narrow built-in-field and net-class slices are being developed on open PRs; these do not constitute a general object or project API. | KiCad should provide a frame/document-scoped, GUI-thread dispatch service to existing typed native handlers. KUA should map approved operations to versioned, fixed-layout value DTOs. The current `HandleApiRequest` hook is synchronous and narrowly allow-listed; it is not the socket server's handler registry or a generic handler bridge. Do not tunnel arbitrary protobuf `Any` payloads. | For each exposed DTO: specify identity/scope, missing-vs-empty semantics, units, ownership, size/version rules and no-write behavior; test Eeschema full sheet-path disambiguation (including shared screens), PCB board/item identity, invalid inputs, parity against native values and graceful shutdown. Add setters/commits only with explicit native transactions. See [document-operations proposal](native-document-operations-proposal.md) and [KIFACE request-boundary audit](native-kiface-api-request-boundary.md). |
| Exact visible/topmost GAL item hit-test | **Upstream bridge required.** The existing unique geometric-candidate query is deliberately conservative; it does not promise the pixel-visible topmost item. | KiCad needs a view-owned hit-test helper that filters per-item hidden state and applies actual draw ordering within layers. Public `VIEW::Query()` plus `EDA_ITEM::HitTest()` alone does not establish that ordering. | Overlapping items, hidden items, display-only layers and multiple render layers must return the actual visible topmost model item; return copied identity/bounds/layer only and preserve selection/document state. See [GAL hit-test proposal](native-gal-hit-test-proposal.md). |
| Cross-probe net highlight / clear | **In progress on PR #145.** The proposed first slice is a single-net request and empty-name clear, not selection synchronization or a generic multi-net framework. | Preserve KiCad's standalone IPC versus project-manager KIWAY routing and native preferences. Project-manager mail is fire-and-forget: acceptance can mean dispatched, not remotely applied. | Require exact-head bidirectional highlight and clear in Eeschema and PCB Editor; unchanged selection and modified state; stale-handle rejection and graceful KIFACE shutdown. Do not call the project-manager dispatch result “highlighted”. See [cross-probe proposal](native-cross-probe-proposal.md) and [PR #145](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145). |
| Full native Windows and macOS production proxies | **Outstanding validation gate.** The three-platform adapter/ABI/installer matrix is not a full production-proxy build or live editor load. Linux remains the exact-source production baseline. The native Windows wx metadata exporter is implemented, but has not been validated inside KiCad's native MSVC/vcpkg build environment. | Build each proxy in the matching upstream KiCad platform toolchain with the same source, generated headers, compiler/runtime and wx configuration. Verify platform module naming, import/link dependencies, native loader path and signing/bundle policy. | On each platform build and load both complete KIFACE proxies in the actual editor, run both editor smokes and diagnostics, close normally, verify stale handles and restore original modules. Treat Windows signature verification only when enabled by the target build; distinguish macOS ad-hoc local loading from Developer ID/notarization. See [cross-platform validation proposal](native-cross-platform-validation-proposal.md) and [platform-loader guide](platform-loader.md). |

## Active narrow implementation slices

As of this audit (2026-12-25 11:43 UTC), these open PRs are owner-controlled work and must remain separate from unrelated changes:

- [PR #195 — live C++ wx parent lifecycle and shutdown-fallback probe](https://github.com/Uhrendoktor/kicad-unstable-api/pull/195): a test-hardening slice for the borrowed-parent/panel ownership contract, not a new public ABI capability. Current head is `5e4d9910eadb5e1210ca1252e9ff7995164b57f4`; exact PR run [#51779355008](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51779355008) is active at step 8 (matching wxWidgets 3.4 development-package build). Ubuntu/Windows/macOS adapter/ABI/installer and Sway gates are green, but Eeschema/PCB smoke and shutdown diagnostics have not run yet. The code checks the native `Destroy()` boolean and polls a `wxWeakRef` for deferred panel destruction. Before acceptance, the runner must explicitly wait for the `cpp-wx-shutdown-fallback-probe` diagnostic before requesting editor close, and the `borrowed_parent_alive_before` snapshot must be read from its weak reference before cleanup (not from a saved raw pointer after cleanup). These review points are tracked in PR comments #8064922710 and #8064925588. Do not mark parent teardown accepted until a final-head exact-source run completes both editors and the validator.
- [PR #139 — project net-class snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/139): a narrow read-only net-class settings snapshot. It does not expose assignments, inherited/effective values, general project settings or mutations. Its current branch still uses an old base and contains sheet-path changes already merged by #143; rebase after #195 and retain only the netclass append.
- [PR #138 — built-in document field snapshots](https://github.com/Uhrendoktor/kicad-unstable-api/pull/138): a narrow raw-field reader for selected built-in field kinds on placed Eeschema symbols / PCB footprints. It is not custom-field enumeration, substituted instance values or a generic field/property model. Its current schematic path handling is active-sheet-only despite accepting an explicit `sheet_path`; on rebase it should reuse the accepted #143 full-path item resolver and test a valid non-active/shared-screen path, or document the active-sheet restriction. Keep this table append after #139.
- [PR #145 — cross-probe highlight](https://github.com/Uhrendoktor/kicad-unstable-api/pull/145): a single-net highlight/clear slice. Its live paired-editor acceptance remains the gate described above. Rebase after #139/#138; port the accepted KiCad internal protobuf namespace, keep the one-empty-net-name clear request, correct paired-modal skip validation and the live netlist assertion, and require bidirectional editor smoke without claiming KIWAY fire-and-forget mail is an acknowledgement.

The item-class/bounds API for explicit non-active sheet paths was merged in [PR #143](https://github.com/Uhrendoktor/kicad-unstable-api/pull/143) as [`6df0faf`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/6df0fafdfd9b199b79a00ce5ad900227b13c97b0); its exact-source paired-editor validation is recorded in [run #51767922684](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51767922684). It closes a specific identity/bounds slice, not whole-document enumeration or generic field access.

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

- [Action discovery, dispatch and native commit boundary](native-tool-dispatch-proposal.md)
- [Document operations, project state and analysis dispatch](native-document-operations-proposal.md)
- [Exact Eeschema sheet-instance navigation](native-schematic-sheet-navigation-proposal.md)
- [Cross-probe and net highlight](native-cross-probe-proposal.md)
- [Visible/topmost GAL hit-testing](native-gal-hit-test-proposal.md)
- [Native KIFACE request-boundary audit](native-kiface-api-request-boundary.md)
- [Windows/macOS production-proxy validation](native-cross-platform-validation-proposal.md)

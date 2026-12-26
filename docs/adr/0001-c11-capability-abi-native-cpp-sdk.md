# ADR 0001: C11 capability ABI, C++ SDK and wxWidgets interop

- **Status:** Accepted target architecture; implementation and feasibility gates remain open.
- **Date:** 2026-12-15; revised to keep KiCad C++ integration inside KUA and allow direct wxWidgets use by C++ extensions.
- **Tracking:** [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117), under [project issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3).

## Context and scope

KUA is an in-process native extension runtime loaded through KiCad's KIFACE modules. The extension boundary must remain usable from C11 and must not expose KiCad's volatile C++ implementation as a dependency for extension authors. C++ extensions also need a practical native UI path without KUA recreating wxWidgets.

The current flat KUA_HostApi is an unreleased prototype. No third-party extension consumes it. The redesigned capability-table contract is therefore the first supported ABI v1 and replaces the prototype in place. There is no v2 migration or legacy-layout compatibility requirement for this redesign.

This ADR defines the target architecture. It does not claim that the ABI migration, wxWidgets interop path or cross-platform build integration is complete.

## Decisions

### 1. Keep KiCad C++ integration inside KUA

- Use the KUA C ABI for KiCad functionality that is internal, high-churn or needs stable KUA-level semantics. This is the default and the supported SDK must not require KiCad headers or libraries.
- A direct extension dependency on KiCad is an explicit exception, not categorically forbidden. Consider it only for a documented, explicitly exported public API whose semantics and change history demonstrate low churn across supported releases, where a real extension use justifies the dependency and the extension deliberately accepts exact-build compiler/runtime/library coupling. Such dependencies must be isolated and recorded in the native-to-KUA mapping ledger; do not make them part of a general KiCad C++ SDK.
- The per-build KUA/KIFACE host adapter is the general KiCad C++ integration layer for internal and volatile APIs. It is compiled against the exact KiCad source/build it proxies. The narrowly reviewed direct-dependency exception above remains opt-in and does not become a general SDK surface.
- KUA exposes a curated semantic surface that shields extension authors from volatile KiCad method names, class layouts, symbol visibility and behavior changes. Do not mechanically export every native method. The native-to-KUA mapping ledger records API volatility and any evidence justifying an exceptional direct dependency.
- The native callability audit applies to the host adapter: prove whether the adapter can invoke a native implementation through an exported symbol, inline code, public virtual dispatch, a documented KIFACE service/hook or another legitimate host-side route.
- Prefer using KiCad's real implementation from the adapter. A KUA-defined helper may compose simple, deterministic native operations when that provides useful semantics. Never approximate tool dispatch, selection state machines, commits/undo, snapping, connectivity or event-routing invariants. If there is no legitimate host-side route, document the gap and leave the operation unavailable or pursue an upstream hook.
- Do not use an extension-facing KiCad C++ binding as a workaround for host-side symbol visibility or missing integration seams.

### 2. Allow direct wxWidgets use from C++ extensions

C++ extensions may use wxWidgets directly for plugin-owned UI: windows, controls, sizers, event binding, menus, AUI, notebooks, PropertyGrid and custom drawing. KUA must not recreate or wrap wxWidgets functionality for C++ callers.

The extension needs a native parent window. Provide one explicit, lifetime-aware C++ interop path that obtains a borrowed wxWindow* from a KUA editor/window context or handle. It must expose no KiCad C++ object types. Ordinary C callers continue to use opaque KUA handles and the C window API; they do not manipulate wxWidgets pointers.

The borrowed parent remains host-owned. The accessor does not transfer ownership or extend lifetime. Its validity and invalidation on parent destruction must be documented and tested. Native wx event handlers, timers and callbacks installed by an extension must be disconnected or otherwise made harmless before extension-owned state is released during shutdown. Native module images remain pinned through process teardown.

wxWidgets' source/API stability does not guarantee a universal C++ binary ABI. An extension that passes or manipulates native wx objects must match the wxWidgets version, port/toolkit, Unicode/debug configuration and compiler/runtime ABI loaded by KiCad. Use the wxWidgets runtime already loaded by KiCad; do not bundle or load a second copy.

For the default C ABI plus wxWidgets path, the extension's C++ standard need not match KiCad's internal standard; it must satisfy the KUA SDK and selected wxWidgets headers/toolchain. An extension that takes an explicitly approved direct KiCad dependency must instead match the exact KiCad compiler, runtime, headers, definitions and library configuration. The KUA proxy itself always uses the exact KiCad build configuration.

### 3. Use a fixed C ABI v1 with named capability tables

The module entry point, extension descriptor and host tables use C-compatible declarations. No KiCad C++ class, STL type, exception, reference, vtable or compiler-specific layout crosses the ABI. The dedicated wx interop accessor is the sole pointer exception: its C declaration returns an opaque pointer, which the C++ SDK presents as a borrowed wxWindow*. C callers use KUA handles and never interpret that pointer.

Replace the flat function table with a small root descriptor and fixed, named capability tables grouped by coherent domain and lifecycle.

Initial candidate domains are:

1. **Core / diagnostics** — host metadata and logging.
2. **Dispatch** — worker-to-GUI scheduling/cancellation, only where needed.
3. **Editor** — editor context, document identity/query, selection and supported editor integration.
4. **Windows** — C-facing window/control, sizer and notebook operations.
5. **Menus** — menus, menu bars and command subscriptions.
6. **Docking** — AUI manager and pane operations.
7. **Properties** — PropertyGrid operations and event subscriptions.
8. **Graphics** — GAL overlays, view operations and canvas-input observation.

Keep only domains justified by current or near-term extension use. The final grouping follows ownership and lifecycle, not source-file layout or function-count targets.

The root descriptor contains the ABI version, host/editor metadata and named capability-table pointers. Each table has a fixed layout under ABI v1. A NULL table means the capability is unavailable; a non-NULL table provides all members defined for that table in v1. A present capability may still return NOT_APPLICABLE for an editor/context where an operation does not apply.

ABI version is the compatibility gate and selects the complete fixed layout. Do not add a struct_size field to every table and structure or require boilerplate size checks before ordinary field access. A size field may be used for a specific type only when a genuine variable/prefix-sized contract is needed independently of ABI version; justify and test that exception. Buffer capacities, array counts and string lengths remain explicit because they describe the caller's data, not ABI layout compatibility.

Use one ABI version for the root and all capability tables. Do not add independent table versions, string-keyed lookup, a dynamic interface registry, IDL or code generation without a concrete compatibility requirement. Since the current prototype is unused, replace it in place as the first supported ABI v1; do not build a v2 migration shim.

### 4. Make C ABI contracts explicit

The C ABI protects correct callers from logical misuse; it is not a security sandbox and cannot make arbitrary in-process C code memory-safe. Callers must pass readable/writable memory valid for the duration of a call. The host validates API state and arguments it can safely validate before mutating native state.

**Types and results**

- Use fixed-width integer types for ABI-visible scalar, status and boolean representations.
- Host operations return a documented fixed-width KUA_Status; return data through explicit output parameters or caller-owned structures.
- Do not overload an operation return to mean status in one case and count, index, boolean or string length in another.
- Callback return values that make a decision (for example event consumption or edit acceptance) are not host-operation statuses and must be documented as such.
- Define stable results for success, invalid argument, invalid handle, wrong thread, unsupported capability, not applicable, not found, insufficient buffer, cancelled, shutting down and internal failure as required by the actual operations.
- Missing/absent data is distinct from failure. Document output initialization and partial-output behavior.

**Strings, arrays and structures**

- Use a UTF-8 input string-view contract (pointer plus byte length), not implicit strlen scans at the boundary.
- Use one output-buffer convention with capacity and required/written byte count. Define terminator handling, whether capacity includes NUL, size-query behavior, truncation and insufficient-capacity results.
- Validate pointer/length combinations, nullability, overflow, array counts and maximum accepted sizes.
- Fixed ABI structures are laid out by ABI v1; do not add size fields reflexively. Document initialization and reserved-field behavior for each type that needs it.
- Never return pointers to temporary C++ strings, vectors or KiCad objects.

**Handles and ownership**

- Use distinct opaque handle types for editor, document, window, menu, sizer, overlay, subscription, task and other resource domains as needed. Handles are tokens, never native KiCad pointers.
- Define invalid values, reuse/generation rules, parent-child invalidation, stale/foreign-handle behavior and which side owns/destroys each resource.
- Distinguish borrowed host-owned resources from extension-created resources. Destroying a C++ wrapper or releasing a borrowed handle must never destroy a host-owned resource.
- The ordinary C ABI must not expose PGM_BASE, KIWAY, editor frames, GAL views/canvases or other KiCad C++ pointers. The only native C++ object intentionally made available to a C++ extension is the borrowed wxWidgets window through the dedicated wx interop path; its C declaration remains opaque and ordinary C callers use KUA handles.

**Callbacks and threading**

- Define callback signature, execution thread, synchronous/asynchronous behavior, reentrancy, user-data ownership, cancellation, in-flight behavior and shutdown behavior.
- If the host owns a callback context, provide exactly-once destruction and define its order relative to in-flight callbacks. Use typed subscription/task handles.
- Define queued-work lifetime for execution, rejection, cancellation and shutdown. Never queue extension-owned user data without a defined cleanup path.
- Put callbacks in the capability/resource domain they observe, not in a generic catch-all callback table.
- Every operation documents its thread policy. The host enforces GUI-thread affinity and lifecycle state at the actual entry point.
- Catch all host exceptions before returning through the C ABI. Extension callback trampolines also contain all exceptions and apply a documented fallback result.

### 5. Keep the C++ SDK a small facade over the C ABI

The SDK is extension-side and delegates KUA-specific operations to the canonical C ABI/host implementation. It does not create a separately versioned C++ runtime ABI or host state.

Its responsibilities are limited to:

- strongly typed KUA handles and borrowed/owned distinctions;
- RAII for extension-owned KUA resources and callback/subscription registrations;
- safe callback trampolines that catch exceptions before returning through the C ABI;
- consistent mapping from KUA_Status to one documented kua::Error type and std::optional for genuine absence;
- the explicit borrowed wxWindow* accessor described above;
- a small number of KUA-specific convenience compositions where the C ABI semantics are improved for C++ authors.

Do not expose KiCad C++ classes through the general SDK. Any approved direct KiCad dependency is optional and extension-specific, not a general KUA facade. Do not wrap wxWidgets methods, widgets, layout, events, menus, docking or drawing. A borrowed wx window remains a wxWidgets object with wxWidgets lifetime rules; the SDK does not own it or extend its lifetime. Do not claim arbitrary C++ or wxWidgets code is memory-safe.

Prefer a header-only or extension-compiled SDK. Do not add a separate C++ runtime ABI, a second registry or duplicate host business logic.

### 6. Keep the public documentation complete and normative

The public C ABI declarations and public C++ SDK headers are the normative source for their respective contracts. Every public declaration must have complete Doxygen documentation.

For each public operation, comments must explain purpose and intended use; every argument's meaning, units, valid range, nullability, ownership and lifetime; return type and all possible results/errors; thread/context requirements; side effects; callback and shutdown behavior where relevant; and must contain either a concise usage example or a Doxygen link to a canonical buildable example. Document all public types, enum values, struct fields, callback typedefs and macros as well.

The API reference and examples must stay synchronized with the headers. Automated tests should check declaration coverage, every parameter, return contracts and example/reference links. Do not use “see the reference” as a substitute for documenting the contract at the declaration.

## Native behavior examples

These are implementation examples for the host adapter, not permission for extensions to link KiCad directly:

| KiCad behavior | Host-side observation | KUA-facing policy |
|---|---|---|
| KIGFX::VIEW::SetScale / GetScale | VIEW is GAL_API; the setter is public virtual/out-of-line and the getter is inline. The adapter can use the native implementation against the matching build. | Expose the useful view operation through the KUA ABI. Do not make extension authors depend on KIGFX::VIEW. |
| EDA_DRAW_FRAME::FocusOnItem | Public virtual method with editor-specific overrides; virtual dispatch is a possible host-side route when a valid live frame/item is available. | Audit whether the native behavior meets KUA's documented item/document/sheet semantics. Prefer the native implementation inside the adapter when it does. |
| PCB_BASE_FRAME::FocusOnItems | Public, non-virtual and out-of-line; no obvious exported-class annotation. Its body includes brightening and viewport-obscuration behavior. | Do not assume an external adapter can link the symbol, and do not clone the full behavior. A separately named KUA fit-bounds operation may provide a useful narrower contract. |
| TOOL_MANAGER::PostAPIAction / PostAction | Public inline wrappers depend on private out-of-line dispatch code and complex tool/commit state. | Do not recreate tool dispatch. Require a legitimate native hook or leave the operation unavailable. |
| Native selection-tool operations | Selection includes editor-specific tool state and event delivery beyond selection-container membership. | Keep narrow low-level selection mutation distinct from full native selection actions. |

## Compatibility and lifecycle

The redesigned C ABI v1 is the first supported extension contract. No third-party extension has consumed the current prototype; replace it in place and do not retain the old flat layout solely for compatibility.

The KUA host adapter is rebuilt for the exact KiCad source/build. Extension modules do not link against that KiCad C++ ABI. C++ extensions that use wxWidgets must match the wxWidgets binary configuration loaded by KiCad; extensions that use only the C ABI do not need KiCad's C++ compiler/runtime configuration.

KUA shutdown and native module unloading are separate events. The current runtime keeps successfully initialized extension module images mapped through process teardown because native code/RTTI references may outlive shutdown. Preserve that module-pinning behavior. Revoke KUA callbacks/resources and clean extension-owned wx event/state registrations deterministically; do not introduce arbitrary dlclose/FreeLibrary behavior.

## Non-goals

- An extension-facing KiCad C++ binding or a stable KiCad C++ ABI.
- A KUA copy of wxWidgets or wrappers around wxWidgets functionality for C++ callers.
- A second widget toolkit, event loop, drawing API, layout system or generic callback registry.
- Reimplementing KiCad tool dispatch, selection state machines, commits/undo, snapping, connectivity or event routing.
- Passing KiCad C++ classes, STL types, exceptions, references or vtables through the C ABI.
- A dynamic string-keyed interface registry, IDL or code-generation framework without demonstrated need.
- A v2 compatibility/migration layer for the unused prototype.
- Arbitrary extension module unloading.
- Expanding Rust bindings while the C/C++ foundation is unsettled.
- Plugin workflows, UI designs, persistence or business logic owned by extensions.

## Required gates

Before broad API migration:

1. Inventory the current flat host table and classify each operation for retention, redesign or removal.
2. Replace the old KiCad-internal umbrella header; confirm no supported extension example links KiCad C++ internals.
3. Prove the wx interop vertical slice: obtain the borrowed editor wxWindow*, create an extension-owned wx panel/control/sizer, bind an event and clean up correctly on parent destruction and KUA shutdown.
4. Prove the matching wxWidgets build description and runtime compatibility check. Do not link or include KiCad internals from the extension.
5. Implement one capability-table C11 slice and one C++ SDK slice over it, with complete Doxygen comments, examples, contract tests and live-editor smoke.
6. Migrate remaining capability domains incrementally and update the native-to-KUA mapping ledger with every domain.

## Repository evidence reviewed

- include/kicad_unstable_api/extension_api.h: current flat prototype, including raw KiCad pointer fields and redundant structure-size checks to audit.
- include/kicad_unstable_api/kicad_sdk.hpp: tentative umbrella that includes KiCad internal headers and should be retired.
- docs/api-capability-catalog.md: existing native behavior catalogue to evolve into the native-to-KUA mapping ledger.
- docs/research.md and KiCad Doxygen/source references: host-side symbol visibility, GAL exports, inline dependencies, virtual dispatch and native editor behavior.
- src/extension_runtime.cpp and src/kiface_proxy.cpp: extension initialization, callback/resource ownership and KIFACE integration.
- src/module_loader.h and docs/platform-loader.md: successfully initialized native modules remain loaded through process teardown.
- cmake/KuaExtension.cmake: current extension helper to redesign around the supported C ABI and matching wxWidgets configuration, not KiCad C++ headers.

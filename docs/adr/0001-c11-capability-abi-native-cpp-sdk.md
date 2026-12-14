# ADR 0001: C11 capability ABI and native C++ extension architecture

- **Status:** Accepted target architecture; implementation and feasibility gates remain open.
- **Date:** 2026-12-14; refined native callability and selective-emulation policy on 2026-12-15
- **Tracking:** [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117), under [project issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3).

## Context and scope

KUA is an in-process native extension runtime loaded through KiCad's KIFACE modules. It needs a low-level contract usable from C11 and a C++ authoring surface that lets extensions use native wxWidgets and genuinely callable KiCad APIs without recreating them.

The current implementation exposes a large, flat `KUA_HostApi` function table. This ADR records the intended architecture that replaces that shape. It does not claim the migration, native callability audit, or C++ feasibility proof is complete. KIFACE, KiCad C++ classes and wxWidgets are build-coupled interfaces, not stable cross-version ABIs.

## Decisions

### 1. Keep one C-compatible module boundary, organized as capability tables

The exported extension entry point and descriptor remain C-compatible. C11 remains a supported low-level authoring language; the public ABI headers must compile as strict C11 and as C++.

Replace the flat host function table with a small root descriptor:

- ABI-major version and root `struct_size`;
- documented host/editor metadata;
- named pointers to the available capability tables.

The initial fixed capability set is:

1. **Core / diagnostics** — host metadata and logging.
2. **Dispatch** — only scheduling/cancellation operations shown to be necessary.
3. **Editor** — editor context, document identity/query, selection, Symbol Editor and action integration.
4. **Windows** — C-caller window/control, sizer and notebook operations.
5. **Menus** — menus, menu bars and their command subscriptions.
6. **Docking** — wxAUI manager and pane operations.
7. **Properties** — native PropertyGrid operations and event subscriptions.
8. **Graphics** — GAL view, overlays and canvas-input operations.

Each table begins with a documented `struct_size`, contains only operations belonging to its domain, and is host-owned, immutable and valid for its documented host lifetime. A named root pointer may be NULL when that capability is unavailable. Callers check that the root is large enough to contain the pointer, that the pointer is non-NULL, that the table is large enough to contain the requested member, and that the function pointer is non-NULL. A present capability may still return NOT_APPLICABLE for the active editor/context.

Use one root ABI-major version for incompatible changes and per-table `struct_size` for additive growth. Fields are append-only within a compatible major. Do not add independent table versions, string-keyed interface lookup, a dynamic interface registry, IDL or code generation without a concrete compatibility need. Group by domain and lifecycle ownership, not source-file layout or arbitrary function-count targets.

The public C declarations should be organized into domain headers (for example core, editor, windows, menus, docking, properties and graphics), with one umbrella extension header. The domain headers and their contract comments are the normative source for their tables.

### 2. Make C ABI contracts explicit and host-enforced

The C ABI protects correct callers from logical misuse; it is not a security sandbox and cannot make arbitrary C code memory-safe. Callers must pass readable/writable memory valid for the duration of a call. The host must validate API state and all checks it can make before dereferencing or mutating native state.

**Types and status**

- Use fixed-width integer types for ABI-visible scalar, status and boolean representations. Do not rely on implementation-defined enum or `bool` layout in public structures.
- Every operation returns one documented `KUA_Status`; return data through explicit output parameters or caller-owned output structures.
- Define stable statuses for success, invalid argument, invalid handle, wrong thread, unsupported capability, not applicable, not found, insufficient buffer, cancelled, shutting down and internal failure as required.
- Do not overload a return value to mean status in one case and count, index, boolean or required string length in another. Do not use ambient thread-local last-error state as the normative error contract.
- A missing value is distinct from a failed operation. Document output initialization and partial-output behavior; failures leave outputs in their documented state.

**Strings, arrays and structures**

- Use a UTF-8 input string-view contract (pointer plus byte length), not implicit `strlen` scans at the boundary.
- Use one output-buffer convention with capacity and required/written byte count. Define whether capacity includes the terminator, NUL termination, size-query behavior, truncation and the exact insufficient-capacity result.
- Validate pointer/length combinations, nullability, integer overflow and maximum accepted sizes before reading or writing. Define array pointer/count validation and maximum element counts.
- Never return pointers to temporary C++ strings, vectors or native objects.
- Extensible structures start with `struct_size`. Define initialization rules, minimum accepted size, field-presence checks and reserved-field behavior. Provide initialization helpers/macros where useful.
- Add compile-time `sizeof`/`offsetof` assertions for ABI layouts on supported architectures.

**Handles, ownership and native pointers**

- Use distinct opaque handle types for resource domains (editor, document, window, menu, sizer, overlay, subscription, task, and others as needed). In C, small structs containing an opaque fixed-width value can prevent accidental interchange of unrelated handle types.
- Handles are tokens, never native pointer values. On every operation the host validates handle type, generation, owner/editor scope, parent relationship and liveness. Define zero/invalid values, reuse rules, parent-child invalidation, stale/foreign-handle behavior and which side may destroy each resource.
- State who creates and owns every handle/resource and whether it is borrowed, transferred or extension-owned. Destroying a C++ wrapper or releasing a borrowed reference must never destroy a host-owned object.
- The ordinary C ABI must not expose raw pointers/layouts for KiCad internals such as `PGM_BASE`, `KIWAY`, editor frames, views or canvases. C callers receive typed KUA handles and copied scalar/value snapshots.
- Native wxWidgets access is a separate exact-build C++ interop facility; it does not turn the ordinary C ABI into a collection of native pointers.

**Callbacks, subscriptions, queued work and threads**

- Put callbacks beside the capability/resource they observe (for example, window notifications with windows, menu commands with menus, selection notifications with editor, and canvas input with graphics), not in a generic catch-all callback table.
- Define callback signature, execution thread, synchronous/asynchronous behavior, reentrancy, user-data ownership, cancellation, in-flight behavior and shutdown behavior.
- Use typed subscription/task handles. Specify whether the host borrows callback `user_data` or owns it; if it owns a context, define exactly-once destruction and its ordering relative to in-flight callbacks.
- Define cancellation/unsubscription semantics, including self-unsubscription and whether an operation waits for an in-flight callback.
- Resolve queued-work lifetime for execution, rejection, cancellation and shutdown. Never queue an extension-owned raw pointer without a defined completion/cancellation/destruction path. Reuse wxWidgets dispatch where possible; do not build a parallel event loop.
- Every operation documents its thread policy (GUI-thread-only, thread-safe or explicitly marshalled). The host enforces affinity and lifecycle at the actual entry point, not just in wrappers or examples.
- Validate arguments, structure sizes, handle types/generations, owner state, thread affinity and output capacity before mutation. Tests prove failed calls leave outputs and native state as documented.

### 3. Use native wxWidgets and callable KiCad APIs directly

C++ extensions use wxWidgets directly for their own UI: `wxWindow`, `wxPanel`, `wxDialog`, controls, sizers, event binding, menus, AUI, notebooks, PropertyGrid and custom drawing.

KUA must not provide a second widget toolkit, UI hierarchy, layout API, event system, menu/docking facade or drawing API for C++ callers. In particular, do not add KUA equivalents of `wxWindow`, controls, sizers, `Bind`/`Unbind`, `CallAfter`, AUI, PropertyGrid or drawing. Existing C ABI operations may remain useful to C clients; their existence is not a reason to wrap them again in C++.

“Callable” is broader than “has an exported non-inline symbol”, but it must be proven for the actual target build. Classify each proposed native operation:

1. **Exported shared-library API.** The class/member has the appropriate KiCad export annotation and its implementation is exported by a library loaded by the process. Example: `KIGFX::VIEW` is declared `GAL_API`, and `KIGFX::VIEW::SetScale(double, VECTOR2D)` is a public virtual method implemented in `view.cpp`. This is a real callable shared-library API when linked against the matching KiCad/GAL build.
2. **Header-inline/template API.** The implementation is compiled into the extension. Inspect the complete inline body and its dependencies: an inline wrapper that calls a hidden, non-exported out-of-line helper is not necessarily callable. Confirm with final link and runtime load/use tests.
3. **Public virtual API on a live native object.** A call through a public virtual method can dispatch through the live object's vtable to a KiCad override even when the override's symbol is hidden. Example: `EDA_DRAW_FRAME::FocusOnItem(EDA_ITEM*, bool)` is public virtual and editor-specific frame classes override it. This requires a valid object pointer, exact matching class/vtable layout, correct lifetime and correct thread. It is exact-build native access, not a stable cross-version ABI.
4. **Host/service/extension hook.** Use a documented KIFACE service, registered native action or explicit host hook when it is the supported route to behavior.
5. **No callable route.** A public-looking declaration, non-virtual out-of-line method or inline wrapper is not enough if its implementation depends on hidden symbols. Do not assume the KUA proxy bypasses KiCad symbol visibility. Do not depend on private object layout or undocumented state.

KiCad uses hidden C++ visibility in its build, so every direct native call must pass an actual compile, final-link and runtime load/use test against the exact target build. Record which callability route makes it possible. If there is no supported route, the method is not callable merely because the header is present.

### Native method versus KUA convenience

Do not apply a blanket “never wrap native APIs” rule. Ask whether the native API already gives extension authors the right abstraction and semantics:

- If an existing native method is cohesive, understandable and appropriate for extension authors, expose the native object and let authors call it directly. Do not add a one-to-one KUA wrapper. `KIGFX::VIEW::SetScale` is this case.
- If several native operations must be combined for a common extension task, or Eeschema and PCB expose different low-level details for one useful concept, a KUA convenience helper may be justified. It must add a demonstrable benefit (consistent semantics, fewer invalid intermediate states, correct owner/thread checks, or a useful cross-editor operation), not just different naming.
- If KiCad has a useful but non-callable internal helper, consider implementing a **KUA-defined compatibility helper** using only callable native APIs and lower-level KUA ABI operations. Keep it small, deterministic, documented and testable. It is not automatically a faithful clone of the KiCad helper.
- If the internal helper depends on editor state machines, hidden registries, commits/undo, snapping, selection bookkeeping, connectivity, event ordering, tool ownership or other non-trivial invariants, do not approximate it by mutating lower-level objects. Obtain a real native action/service/extension hook or leave the operation unavailable.

A KUA helper must be named and documented for what it actually guarantees. Do not impersonate a private KiCad API when semantics differ. If both C and C++ authors need the same composite behavior, implement it once behind the C ABI and let the C++ layer delegate. A C++-only inline helper is acceptable for genuinely C++ convenience composition, provided it has no second implementation or host state.

### Initial KiCad case studies

These are architecture examples to validate per supported KiCad build, not a claim that every KiCad version has identical exports:

| Operation | Callability / native behavior | Decision |
|---|---|---|
| `KIGFX::VIEW::SetScale` and `GetScale` | `VIEW` is `GAL_API`; `SetScale` is public virtual/out-of-line and `GetScale` is inline. | Call native `view->SetScale(...)` / `GetScale()` directly. No KUA C++ wrapper. |
| `EDA_DRAW_FRAME::FocusOnItem` | Public virtual method; concrete editor frames override it. Virtual dispatch through a valid live frame is a separate callability route. | Prefer native virtual behavior for a single item when UUID/document/sheet validation yields the correct native item and native semantics satisfy the contract. |
| `PCB_BASE_FRAME::FocusOnItems` | Declared public in `pcb_base_frame.h`, but non-virtual and defined out-of-line in `pcb_base_frame.cpp`. The class declaration has no obvious exported-class annotation, and KiCad uses hidden visibility; an external extension must not assume the symbol is linkable without checking the actual binary. Its body also manages brightening/unbrightening, child traversal and viewport areas obscured by dialogs; it is more than fitting a bounding rectangle. | This is not a private C++ access-control method; the likely barrier is exported-symbol availability. Do not assume it is directly callable or clone its full implementation. A simpler KUA-defined fit-bounds helper can be useful, but must be named/documented as a subset, not as native `FocusOnItems`. |
| `TOOL_MANAGER::PostAPIAction` / `PostAction` | Public inline methods call private out-of-line `doRunAction`; the inline declaration does not make that dependency linkable. Tool dispatch owns complex state, event and commit behavior. | Do not add a KUA wrapper or recreate the tool/action dispatcher. Use an actual KiCad hook/service or leave unavailable. |
| Native selection-tool operations | Selection semantics include editor-specific tool state, reference/anchor/group state and event delivery, not only membership in a `SELECTION` container. | A narrow low-level selection mutation may be useful, but document its limitations. Do not claim it is equivalent to native selection actions. |

The current KUA implementation illustrates why semantic review matters:

- `ui_view_fit_bounds` defines a simple, deterministic rectangle-to-viewport composition using native view geometry, `VIEW::SetScale` / `SetCenter` and canvas refresh. This is a plausible KUA convenience; C++ authors should still call `SetScale` directly when that is all they need.
- `ui_document_focus_items` currently resolves UUIDs, unions their native bounding boxes and fits the resulting rectangle. It is not equivalent to `PCB_BASE_FRAME::FocusOnItems`. Keep or rename it as an explicitly KUA-defined fit-bounds operation unless a safe native route is proven.
- `ui_document_focus_item` currently resolves an item and fits its bounds even though KiCad exposes public virtual `EDA_DRAW_FRAME::FocusOnItem`. Audit whether the host can use the native virtual after UUID/document/sheet validation. Prefer native semantics if they satisfy the intended contract; otherwise document why a separate KUA behavior is needed.
- `ui_selection_set_item_selected` and `ui_selection_clear` explicitly bypass parts of the native selection-tool event/state path. Preserve that distinction.



### 4. Maintain a native API mapping ledger

Extend `docs/api-capability-catalog.md` into the native API mapping ledger. For every current and proposed KUA operation record:

- corresponding KiCad/wxWidgets class, method, event, action or service, if one exists;
- declaring header and implementation source;
- callability route: exported, header-inline/template (including dependencies), virtual dispatch, service/hook, non-callable;
- the exact KiCad library/target that supplies the symbol where relevant;
- whether KUA provides native call-through, minimal boundary bridge, KUA-defined composition or no supported operation;
- why a KUA API/helper is useful from an extension author's perspective instead of direct native use;
- KUA-specific validation, ownership, lifetime, lifecycle or threading behavior;
- precise semantic differences from the corresponding internal KiCad behavior, including behavior deliberately not reproduced;
- exact-revision KiCad Doxygen/source links and the test proving the callability claim.

C++ SDK documentation leads with native KiCad/wxWidgets names, links to their documentation/source, and explains KUA's additional contract only. When the best interface is a native class/method, examples show that exact native call. When a KUA compatibility helper is justified, link the native helper it was inspired by and state exactly where semantics differ.

### 5. Keep the C++ SDK a small KUA safety/convenience layer plus direct native access

The SDK is extension-side and delegates to the canonical C ABI/host implementation where it uses KUA capabilities. It does not mirror all capability tables and does not rename native wxWidgets/KiCad methods.

Its responsibilities are:

- a small host/context entry point with correctly typed exact-build native access where that is part of the supported C++ contract;
- strongly typed KUA handle wrappers where a KUA handle is genuinely used;
- clear borrowed-versus-owned types and callback-scoped native object access;
- RAII for extension-owned KUA resources and callback/subscription registrations only;
- safe callback trampolines that catch all exceptions before returning through the C ABI;
- consistent mapping from `KUA_Status` to one documented `kua::Error` type, with `std::optional` for genuine absence/not-found;
- lifetime-aware access to native context where a KUA handle is required;
- a small curated set of KUA-specific composite helpers where the native equivalent is unavailable and composition adds a demonstrable benefit;
- no one-to-one wrappers around callable wxWidgets or KiCad methods.

For native UI, C++ authors use wxWidgets directly. For callable KiCad APIs, they use native classes and methods directly. The SDK may expose typed borrowed access to a native object (for example a live `KIGFX::VIEW&`) when that avoids forcing extensions to repeat unsafe casts from opaque context fields. It should not mirror that native class's methods. Do not add KUA equivalents for widgets, sizers, event binding, menus, AUI or drawing.

KUA-defined composite helpers must be named for the behavior they actually provide, use only callable native/KUA primitives, be implemented once, and document semantic differences from any private KiCad helper they resemble. Simple geometry/view compositions can be reasonable. Tool dispatch, selection state machines, commits/undo, snapping, connectivity and event-routing behavior must use a real native hook/service or remain unavailable; do not clone those state machines.

A borrowed native `wxWindow` reference is tied to the exact KiCad/wxWidgets build and native lifetime rules. Make borrowing and invalidation explicit; use wxWidgets' weak-reference mechanism where applicable (for example, `wxWeakRef`). A wrapper must not extend or own a host window's lifetime. Similar callback-scoped borrowing applies to non-wx native objects; never imply they outlive their owner. Native C++ access is not exposed as dereferenceable pointers to ordinary C callers.

C++ exceptions may be used inside extension code, but none crosses the C ABI. RAII cleanup is `noexcept` and never destroys host-owned native objects. This is safe-by-default KUA integration, not a claim that arbitrary C++ or wxWidgets code is memory-safe in the Rust sense.

Prefer a header-only or extension-compiled SDK. Do not add a separately versioned KUA C++ runtime, duplicate host state, a second registry or parallel business logic.

### 6. Match the exact KiCad build

A C++ extension using wxWidgets or KiCad APIs must match the target build's headers, generated configuration, compile definitions, wxWidgets version/patches, compiler/toolchain, C++ runtime and platform configuration. Do not silently find or bundle a second wxWidgets build. Do not claim compatibility with arbitrary system wxWidgets packages or other KiCad builds.

The C++ language standard must match the selected KiCad build; it must not be hard-coded independently. The current repository helper `cmake/KuaExtension.cmake` selects C++17, while current KiCad master uses C++20. Resolve this mismatch in the build integration: use the actual standard and native build configuration required by the exact target. Keep the C ABI independent of the C++ language standard.

The matching build helper must consume the exact KiCad/wxWidgets headers, compile definitions, libraries and runtime dependencies. It must fail rather than silently compile/link against a second wxWidgets runtime. Treat this as a build-coupled native interface, not a stable cross-version C++ ABI.

### 7. Preserve lifecycle boundaries

KUA shutdown and native module unloading are separate events. The current runtime disables queued GUI callbacks, revokes overlay state and invokes extension shutdown callbacks in reverse load order. Successfully initialized extension modules remain mapped until process teardown because native vtables/RTTI references may outlive the shutdown callback.

Preserve that module-pinning behavior. This ADR does not authorize `dlclose`/`FreeLibrary` after extension shutdown. Changing module pinning requires a separate design and validated lifecycle evidence.

## Compatibility and migration policy

The current implementation declares experimental ABI v1. The target design uses one root ABI-major version and per-table structure sizes; it does not assume the flat current table is the final architecture.

Audit real in-tree and external consumers, including shipped binaries and supported plugin integrations, before deciding whether migration can remain compatible or requires a clean successor. Because this is an experimental, unreleased authoring API, prefer a clean successor over preserving accidental legacy quirks when no supported external consumers depend on them. If a successor is needed, define root-major negotiation, compatibility behavior and consumer migration before implementation.

Never silently change a published contract within the same ABI major. Audit existing callback/context native pointer fields and known consumers as part of the migration; do not carry raw KiCad pointers into the redesigned general C ABI.

## Non-goals

- A new GUI toolkit, UI abstraction layer, widget/control wrappers, layout system, drawing API, event loop or generic callback framework.
- A C++ mirror of wxWidgets or KiCad methods already directly callable by extensions.
- Copying or reimplementing KiCad algorithms because a native implementation is hidden or unavailable.
- Passing C++/STL types, exceptions, vtables or native KiCad object layouts through the C ABI.
- A stable C++ ABI across different KiCad builds, compiler versions or wxWidgets configurations.
- A dynamic string-keyed interface registry, IDL, schema language or code-generation framework without a demonstrated requirement.
- A full rewrite of all existing functions in one patch.
- Changing module pinning or introducing arbitrary extension `dlclose`/`FreeLibrary` behavior.
- Expanding Rust bindings or adopting wxDragon while the C/C++ architecture is unsettled.
- Implementing plugin workflows, UI designs, persistence or business logic that belong to extensions.
- Implementing an external IPC/RPC transport or claiming the in-process C ABI is a wire protocol.

## Required gates

This ADR records the target architecture; it does not prove feasibility or mark the broader issue complete. Before generalizing the SDK:

1. Inventory the current flat host table and classify every operation in the native API mapping ledger.
2. Audit actual C ABI consumers and decide migration/version policy before incompatible edits.
3. Prove one exact-build C++ native vertical slice: obtain a live editor `wxWindow` parent through a supported path, create an extension-owned `wxPanel`, add native controls/sizers, bind a wx event and clean up on parent close.
4. Prove borrowed-parent invalidation and extension-owned child cleanup on editor close and shutdown without destroying host-owned windows.
5. Verify the exact wxWidgets/KiCad headers, definitions, libraries and runtime dependencies on each claimed platform.
6. Implement a small end-to-end C/C++ slice with buildable examples, contract tests and live-editor smoke where the exact build is available.

## Repository evidence reviewed

- `include/kicad_unstable_api/extension_api.h`: current flat C ABI v1 and callback context, including native `void*` fields that require consumer/pointer audit.
- `docs/api-capability-catalog.md`: existing capability catalogue to evolve into the native API mapping ledger.
- `docs/research.md` and the KiCad Doxygen/source references cited in Issue #117: symbol visibility, GAL exports, inline dependencies, virtual dispatch and native editor behavior.
- `src/extension_runtime.cpp`: extension initialization, queued-callback shutdown gate and reverse-order shutdown callback.
- `src/module_loader.h` and `docs/platform-loader.md`: successfully initialized native modules remain loaded through process teardown.
- `cmake/KuaExtension.cmake`: current C11/C++17 helper, which does not yet configure the exact KiCad/wxWidgets build and must not hard-code a C++ standard independent of the target.

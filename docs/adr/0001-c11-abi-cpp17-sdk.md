# ADR 0001: C11 ABI and C++17 extension SDK

- **Status:** Accepted as the target architecture. The feasibility and compatibility gates below remain open.
- **Date:** 2026-12-14
- **Tracking:** [Issue #117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117), under [project issue #3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3).

## Context

KUA is an in-process native extension runtime loaded through KiCad's KIFACE modules. Extensions need a usable low-level contract for C authors and a safer, more idiomatic authoring surface for C++ authors. At the same time, KIFACE, KiCad C++ classes and wxWidgets are build-coupled interfaces, not stable cross-version ABIs.

The SDK must therefore improve extension-side ergonomics without creating a second host implementation, making arbitrary KiCad internals public, or pretending that native C++ objects can safely cross a stable binary boundary.

## Decisions

### 1. Keep one C-compatible extension boundary

- The exported extension entry point, extension descriptor and host function table remain a C ABI: `KUA_GetExtension`, `KUA_ExtensionApi` and `KUA_HostApi`.
- C11 remains a supported low-level authoring language. The public header must compile as strict C11 and as C++17.
- The ABI uses fixed-width scalar values, C-layout structures, structure-size checks, opaque KUA handles and C-compatible function pointers. No C++ class, template, STL type, exception, compiler-specific object layout or language-specific string crosses this boundary.
- C remains a supported API, not a compatibility layer to be discarded when C++ conveniences are added. Preserve useful C operations unless an explicit compatibility decision establishes that they can be removed.
- The public declarations and their normative parameter, result, ownership, lifetime, thread and callback contracts live in `include/kicad_unstable_api/extension_api.h`. References and language guides explain that contract; they do not redefine it.

A C ABI operation reports status separately from returned data. The contract will use one documented fixed-width status type and named status values; counts, indices, booleans, lengths and valid zero values must not double as error codes. Missing data is distinct from failure. Output initialization and buffer-sizing behavior must be explicit.

### 2. Make C++17 a thin extension-side facade

- C++17 is the primary developer-facing API for C++ extensions, layered over the same C host table and host implementation used by C extensions.
- Prefer header-only or extension-compiled adapters. Do not add a separately versioned KUA C++ runtime, duplicate host state, a second registry, or parallel business logic.
- The normal C++ path uses domain-specific typed handles/references rather than raw numeric tokens, untyped pointers or direct function-table calls. The host remains authoritative for handle validation, owner scope, thread affinity and invalidation.
- Make ownership explicit. RAII may release only resources and registrations owned by the extension. A wrapper for a host-owned object is borrowed; destroying the wrapper must never destroy the host object. When the host object or editor is destroyed, later wrapper operations fail safely.
- Use `std::optional<T>` for genuine absence/not-found and one documented `kua::Error` exception type for failed KUA operations. Do not introduce a bespoke Result framework or require C++23.
- C++ exceptions may be used inside extension code, but every C ABI lifecycle/callback trampoline is `noexcept` and catches all exceptions before returning to the host. Host-side exceptions are also contained. The fallback for each callback category (for example, reject initialization, veto an edit, or log and continue) is documented and tested.

The C ABI remains the only KUA host boundary. The C++ facade is a source-level convenience and safety layer, not a promise of a stable KUA C++ ABI.

### 3. Use wxWidgets directly; do not mirror it

- C++ extensions use the real wxWidgets API for extension-owned UI: windows, controls, sizers, menus, event binding, AUI and custom drawing.
- KUA does not provide a parallel widget toolkit, layout system, drawing API, event-binding abstraction, event loop or one-to-one wrapper for wxWidgets classes and methods.
- KUA may provide the KiCad-specific integration wxWidgets does not supply: extension lifecycle, editor context, validated access to host-owned resources, KUA services/operations and a minimal native-parent borrowing bridge where proven necessary.
- A native wx parent is borrowed, never transferred. The extension owns the child windows it creates and follows normal wxWidgets parent/child ownership. The wrapper must not extend the parent's lifetime; parent/editor destruction invalidates the borrowed reference.

The native-parent bridge is a narrowly scoped **C++-only** facility for extensions built against the matching KiCad build. It may expose a typed borrowed wxWidgets reference to C++ code only after the feasibility slice proves how to obtain the live parent and how destruction is observed. C callers continue to treat any opaque representation as opaque; no wxWidgets or KiCad C++ type is added to the C ABI.

### 4. Require the exact KiCad/wxWidgets build

A C++ extension using wxWidgets must match the target KiCad build's headers, generated configuration, compile definitions, wxWidgets version and patches, compiler/toolchain, C++ runtime and platform configuration. Its build helper must consume that matching configuration and fail rather than silently find or bundle a second wxWidgets build.

This is an intentionally build-coupled native interface. It is not a stable cross-version C++ ABI. Do not claim compatibility with arbitrary system wxWidgets packages or other KiCad builds. The existing `cmake/KuaExtension.cmake` helper generates plugin identity metadata and sets the C11/C++17 language standards; it does not yet establish the exact KiCad/wxWidgets build configuration required by this decision.

### 5. Treat callback, thread and shutdown behavior as host contracts

Every KUA-owned handle, pointer, callback, buffer and resource must specify its creator, owner, borrow/transfer rules, invalidation event, cleanup responsibility and applicable thread. Callback contracts additionally specify execution thread, synchronous/asynchronous behavior, reentrancy, user-data ownership, cancellation, in-flight behavior and shutdown behavior. The host enforces GUI-thread-only operations even when the C++ facade makes misuse harder.

Extension shutdown and native module unloading are separate events. The current runtime disables queued GUI callbacks, revokes overlay state and invokes extension shutdown callbacks in reverse load order. Successfully initialized extension modules remain mapped until process teardown because native vtables/RTTI references may outlive the shutdown callback. This ADR preserves that behavior: it does not authorize `dlclose`/`FreeLibrary` after extension shutdown. Changing module pinning requires a separate design and validated lifecycle evidence.

### 6. Keep transport and plugin workflows outside this SDK

The in-process C ABI is not an IPC/RPC protocol. Socket/message transport, typed wire conversion and out-of-process Python/Rust clients are separate work. Extensions retain their own windows, workflows, models, metadata, persistence and business logic. Rust bindings are deferred until the C ABI contract and C++ authoring surface are coherent.

## Compatibility gate

The current header declares experimental ABI v1. This ADR does **not** declare that v1 may be changed incompatibly, nor that it must be frozen forever.

Before broad ABI cleanup or any removal/semantic change:

1. Inventory known in-tree and external consumers, including shipped binaries and supported plugin integrations.
2. Decide whether the work can remain append-only and compatible within v1 or requires an explicitly versioned successor.
3. If a successor is required, define version negotiation, compatibility behavior and consumer migration before implementation.

Never silently change a published contract within the same ABI version. The current callback context includes callback-scoped opaque `void*` fields for native context; those fields are part of the existing surface and must be included in the pointer/consumer audit. They are not permission to dereference KiCad or wxWidgets objects through the C ABI, and they are not a precedent for adding new native-pointer fields.

## Required feasibility and implementation gates

The architecture is not considered proven by this ADR alone. Before generalizing the C++ SDK:

1. Build a minimal C++17 extension against the exact KiCad build.
2. Obtain a live editor `wxWindow` parent through the supported callback/context path; create an extension-owned `wxPanel`, add native controls/sizers, bind a wx event and clean up on parent close.
3. Prove borrowed-parent invalidation and extension-owned child cleanup on editor close and extension shutdown, without destroying host-owned windows.
4. Verify the exact wxWidgets headers, compile definitions, libraries and runtime dependencies used by the extension build on each claimed platform. Record unsupported platform coverage accurately.
5. Audit the existing ABI and external consumers before selecting the v1 migration/versioning policy.
6. Implement one end-to-end vertical slice and validate it with buildable C11 and C++17 examples, contract tests and live-editor smoke where the exact KiCad build is available.

## Repository evidence reviewed

- `include/kicad_unstable_api/extension_api.h`: current C ABI version, host table, lifecycle descriptor and callback context.
- `docs/api/README.md` and `docs/api/reference.md`: current public-header/reference documentation contract.
- `src/extension_runtime.cpp`: extension initialization, callback shutdown gate and reverse-order shutdown callback.
- `src/module_loader.h` and `docs/platform-loader.md`: successful native modules remain loaded through process teardown.
- `cmake/KuaExtension.cmake`: current extension build helper and its present limits.

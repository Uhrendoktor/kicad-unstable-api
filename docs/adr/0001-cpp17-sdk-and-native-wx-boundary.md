# ADR 0001: C++17 SDK boundary and native wxWidgets parent interop

- Status: Accepted for the feasibility slice
- Date: 2026-12-14
- Issue: [#117](https://github.com/Uhrendoktor/kicad-unstable-api/issues/117)

## Context

KUA's extension entry point and host function table are C-compatible. The
runtime discovers modules, calls KUA_GetExtension, validates the
KUA_ExtensionApi descriptor and invokes lifecycle callbacks. The current
C++ host implementation and wxWidgets/KiCad object layouts are build-coupled;
there is no stable cross-KiCad C++ ABI.

The first useful C++ SDK step is therefore not a second host runtime or a
widget toolkit. It is the narrowest capability absent from the C++ author's
native wxWidgets environment: a validated way to obtain a live borrowed
wxWindow parent from the editor-ready callback without retaining the
callback snapshot or accidentally taking ownership of the editor frame.

## Decisions

### Binary boundary

1. C11 remains a supported low-level authoring API.
2. C++17 is the supported language baseline for the initial facade.
3. KUA_GetExtension, KUA_ExtensionApi and KUA_HostApi remain a C ABI.
   Their public declarations contain only C-compatible layouts and fixed-width
   types, opaque pointers/handles and C function pointers.
4. The C++ SDK is header-only or compiled into the extension. It delegates to
   the existing host and adds no separately versioned KUA C++ runtime.
5. C++ exceptions are contained by noexcept extension callbacks and the
   host's existing callback guard; no exception or C++ object crosses the C
   ABI.

### wxWidgets boundary

1. C++ extensions use wxWidgets directly for panels, controls, sizers, event
   binding, AUI, drawing and all other widget functionality.
2. KUA provides no duplicate widget toolkit, layout abstraction or event loop.
3. A native wxWidgets extension must use the exact KiCad build's compiler,
   C++ runtime, wxWidgets headers, compile definitions and dynamic libraries.
   This is a build-coupled C++ interface, not a stable ABI across KiCad builds.
4. The C ABI continues to describe KUA_EditorContext.frame as an opaque
   void*. Only the exact-build C++ helper may view it as the wxWidgets base
   class; C callers never dereference it and extensions must not cast it to a
   KiCad implementation class.
5. kua::BorrowedWindow stores a wxWeakRef<wxWindow>, checks GUI-thread
   access and refuses expired/deleting windows. It does not own, delete or
   prolong the host window. The callback snapshot itself is not retained.

### Lifecycle evidence

The source path was traced end to end:

- KIFACE_PROXY::CreateKiWindow delegates to the original KiCad KIFACE and
  calls notify_editor_window_created for the resulting window.
- The host registers the primary editor frame, stores its editor state, and
  queues the ready notification with wxWindow::CallAfter.
- The queued callback resolves a wxWeakRef<wxWindow>, checks deletion and
  shutdown state, then synchronously invokes extension
  on_editor_window_created on the GUI thread with a callback-scoped
  KUA_EditorContext.
- The C++17 example immediately captures a weak parent reference, creates an
  extension-owned child panel, composes native controls/sizer, binds and
  dispatches a native wx event, and records the child's destroy event.
- On shutdown it disables/hides and calls Destroy() on a still-live
  extension child. If the editor parent was already destroyed, the weak
  references are expired and no stale pointer is dereferenced. The host-owned
  parent is never destroyed by the extension.

Accepted modules are deliberately kept mapped through process teardown.
shutdown_extensions() destroys KUA overlays, disables normal KUA callbacks,
and invokes extension shutdown callbacks in reverse load order; it does not
call FreeLibrary/dlclose on successfully accepted modules. This PR
preserves that behavior. Extension shutdown must revoke callbacks and release
extension-owned resources; module unmapping is a separate, unproven design.

### wxWidgets build and runtime proof

The live example is compiled as C++17 against the wxWidgets development package
installed alongside the pinned KiCad nightly build. It does not include KiCad
implementation headers. The Linux full-editor workflow compares the resolved
wx shared-library paths from the sample module with those loaded by the exact
Eeschema executable before the real-editor smoke runs. The sample is installed
alongside the existing smoke extension in both Eeschema and PCB Editor processes.

This proves the dependency path for the pinned Linux build only. The repository
does not yet validate the production KiCad/wxWidgets interop build on Windows
or macOS; no cross-platform support claim is made by this slice.

### ABI v1 compatibility decision

The current ABI is explicitly experimental. The public GitHub releases endpoint
has no published releases. The available repository search for the
KUA_GetExtension entry point surfaced definitions and usages within this
repository; no external source consumer was identified through that search.
This is not proof that private or downstream binaries do not exist.

This slice therefore preserves every existing v1 structure, field order,
callback signature and runtime behavior; it does not require a v2 ABI. Future
compatible additions must have correct size-gated access. Any incompatible
contract or layout cleanup must be introduced as an explicitly negotiated
successor ABI, not silently reinterpreted as v1. The existing v1 loader's
descriptor-size checks must be part of that compatibility audit before any
append-only evolution is assumed safe.

## Consequences and non-goals

- C code continues to include only extension_api.h and treats native
  void* fields as opaque.
- The first C++17 helper solves one measured lifetime problem; it is not a
  general handle/error framework and does not wrap wxWidgets controls.
- The full C ABI inventory, normalized status convention, generic typed KUA
  handles, RAII registrations and broader C++ SDK remain open work under #117.
- The exact-build helper intentionally requires the matching wxWidgets
  installation. It must not silently find or bundle a second runtime.
- Native module pinning is unchanged. No general unload or hot-reload behavior
  is introduced.

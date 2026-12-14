# C++17 native wxWidgets parent feasibility example

This is a minimal, buildable C++17 KUA extension. It is intentionally tied to
the exact KiCad build into which it is loaded. It is not a cross-version C++
ABI example.

The extension uses the supported on_editor_window_created callback to obtain
a weak, borrowed wxWindow parent through kua::EditorContext::from(). It
creates a native child wxPanel, lays out a wxStaticText and wxButton with a
wxBoxSizer, binds wxEVT_BUTTON, and dispatches one native wx event as a smoke
assertion. The callback never stores the KUA_EditorContext pointer or a
strong/raw parent pointer.

The parent owns the panel using wxWidgets' normal parent/child semantics. The
extension stores only weak references. When the editor closes, the panel's
wxEVT_DESTROY callback records its destruction. If KUA shutdown begins while
the panel is still alive, the extension disables/hides it and calls Destroy();
it never destroys the borrowed host parent. Native module images remain
pinned by KUA after the shutdown callback.

## Build

Build this project only with the wxWidgets development package/runtime that
belongs to the matching KiCad installation:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel

The find_package(wxWidgets) call resolves the system development package.
Do not download, bundle or link another wxWidgets build. The pinned live-editor
workflow checks that the extension resolves the same wx shared-library paths
as the Eeschema executable before loading it.

The module is written to build/native/extensions/. The manifest's relative
module path matches this build location. For manual testing, copy the module
into the KUA extension directory beside the matching proxy, then start the
matching KiCad build. Only the pinned Linux build currently exercises this
example end to end; Windows and macOS native production interop remain
unvalidated.

## SDK boundary

The include/kicad_unstable_api/cpp17.hpp header is header-only. It adds one
concrete benefit: a copied editor context that contains a wxWeakRef<wxWindow>,
not a retained callback pointer or owning smart pointer. BorrowedWindow::get()
is GUI-thread only and returns null after destruction or from another thread.

Use wxWidgets directly for all widget, sizer and event work. The sample does
not expose KiCad implementation classes, create a second runtime, add a C++
export ABI, or wrap the wxWidgets API.

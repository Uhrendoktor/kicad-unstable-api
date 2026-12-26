@page example_c_sizer_layout Native sizer layout (C11)

# Native sizer layout (C11)

This sample creates an editor-parented panel, a static-text control and a
button. It creates a native one-column `wxFlexGridSizer` with an automatic
row count and a vertical gap, adds both controls, installs the sizer as the
panel's root layout and invokes native layout.

The example demonstrates that sizer-managed windows must be descendants of
the eventual root owner. The root sizer becomes owned by the panel after
`ui_window_set_sizer`; destroying the panel releases the native sizer tree and
invalidates its registered KUA handles. The extension destroys the panel from
the normal editor reset callback while UI APIs are enabled. If the editor frame
is destroyed first, a frame observer clears local handles and the parent frame
reclaims its child tree. The final shutdown callback only clears local state.

Sizer flags and border are zero, so the example does not need wxWidgets
headers or a second wx runtime. It uses only opaque KUA handles and existing
C ABI operations.

## Build

From the repository root:

```sh
cmake -S examples/c/sizer-layout -B build/sizer-layout -DCMAKE_BUILD_TYPE=Release
cmake --build build/sizer-layout --config Release --parallel
```

Install the generated module and manifest through the normal KUA plugin flow
in a disposable KiCad installation, then inspect the KiCad log for
`sizer-layout:` records.

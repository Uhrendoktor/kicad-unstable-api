@page example_c_window_controls C11 window controls example

# Native window controls (C11)

This sample demonstrates existing C ABI operations for native editor child
windows and controls. On editor creation it makes one extension-owned
`wxPanel` child, adds a static label, text control, checkbox and choice, sets
their pixel positions/sizes and updates their values using the KUA Windows
capability table.

It then reads the panel position/size, text value, checkbox state and selected
choice text into extension-owned output variables and logs one
`window-controls: ready` record. Text is copied into bounded UTF-8 buffers;
the sample retains opaque KUA handles only while its panel exists.

The sample invokes `ui_window_create`, `ui_window_destroy`,
`ui_window_show`, `ui_window_set_text`, text-control set/get, checkbox
set/get, choice append/clear/count/selection/text, enable/raise/focus, and
window size/position get/set operations. It uses no KiCad C++ type, native
pointer, wxWidgets header or wxWidgets linker dependency.

The panel is parented to the current editor frame. KUA owns native handle
validation and invalidates the child handles when the parent tree is destroyed.
Normal editor reset explicitly destroys the panel while UI APIs remain enabled.
If the frame is destroyed first, a DESTROYING observer clears local bookkeeping
and the parent frame reclaims the child panel. The final shutdown callback makes
no KUA UI calls because normal callbacks have already been disabled.

## Build

From the repository root:

```sh
cmake -S examples/c/window-controls -B build/window-controls -DCMAKE_BUILD_TYPE=Release
cmake --build build/window-controls --config Release --parallel
```

Install the generated module and manifest through the normal KUA plugin flow
in a disposable KiCad installation, then inspect the KiCad log for
`window-controls:` records.

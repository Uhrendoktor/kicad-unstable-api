@page example_c_notebook_pages Notebook pages (C11)

# Notebook pages (C11)

This sample creates a native `wxNotebook` beneath an extension-owned panel.
It creates two page panels as direct children of the notebook, appends one page,
inserts the other at index zero, copies the native page handles and reads the
current page count and selection.

The extension updates a page label and changes the selected index. It then
calls `ui_notebook_remove_page`, which detaches the page without destroying
its window or KUA handle, and appends that same page again. Finally it calls
`ui_notebook_delete_page` to destroy the other page. The notebook and panel
remain alive until editor reset. At reset, the extension destroys the parent
panel while KUA UI APIs are available. If the parent frame is destroyed first,
the frame observer invalidates local handles and the host reclaims the child
tree. Final shutdown only clears local state.

The example demonstrates the distinction between page removal and deletion.
Page handles are opaque KUA tokens; the sample does not dereference native
pointers or retain page handles after panel destruction.

## Build

From the repository root:

```sh
cmake -S examples/c/notebook-pages -B build/notebook-pages -DCMAKE_BUILD_TYPE=Release
cmake --build build/notebook-pages --config Release --parallel
```

Install the generated module and manifest through the normal KUA plugin flow
in a disposable KiCad installation, then inspect the KiCad log for
`notebook-pages:` records.

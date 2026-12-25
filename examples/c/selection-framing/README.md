# C11 selection framing example

This C11 extension adds a **KUA View → Frame selected items** menu command to
primary Eeschema and PCB Editor windows. It reads the current selection on
demand and calls `ui_document_focus_item` for a single selected item or
`ui_document_focus_items` to fit the union of multiple selected items' native
world-space bounds into the editor's GAL viewport.

The sample:

- uses copied selection identity values and opaque frame/menu/observer handles;
- verifies the original command's menu-item snapshot, then demonstrates indexed item insertion,
  check/enable state, bounded label read-back, separators, temporary item deletion and indexed submenu insertion;
- inserts the KUA menu-bar entry at the current end index, exercising native indexed insertion without changing its visible order;
- changes and reads back the attached menu-bar title through bounded UTF-8 output;
- requires all selected items to belong to the same root document and active
  Eeschema sheet instance (PCB uses an empty sheet path);
- uses single-item focus for one selected item, and the 1–256 item limit and all-or-nothing resolution behavior for multi-item focus;
- logs when the native focus result is not successful;
- verifies that the selection identities/count remain unchanged after the
  view operation;
- removes its menu binding and detaches/destroys its menu on editor reset, and
  forgets frame-scoped state when the primary editor frame begins destruction.

The example inserts a temporary command item and immediately deletes it, so the delete operation is covered without leaving an extra visible entry. The submenu is inserted at the current item count and the menu-bar entry is inserted at the current menu count, preserving append order while demonstrating indexed ownership transfer.

The menu snapshot is read-only and describes the extension-owned command
after creation; it does not expose a native `wxMenuItem*` or submenu pointer.
The framing operation changes only the active editor view. It does not select
items, modify the document or undo history, switch Eeschema sheets, or provide
an independent preview context. The extension preserves selection order and does
not infer hierarchy paths; ambiguous/missing identity is reported and the
focus request is not issued.

## Build

From the repository root:

    cmake -S examples/c/selection-framing -B build/selection-framing -DCMAKE_BUILD_TYPE=Release
    cmake --build build/selection-framing --parallel

The build produces a native module under
`build/selection-framing/native/extensions/`. Install the generated manifest
and module with the usual KUA extension deployment mechanism for a matching
KiCad build.

## Runtime use

Open a project in Eeschema or PCB Editor, select one or more items, then use
**KUA View → Frame selected items**. The command accepts up to 256 items.
If the selection is empty, the document/sheet identity is ambiguous, or any
item has no valid non-degenerate bounds, the sample logs the reason and leaves
the view unchanged.

The sample is intentionally C11-only; it does not include KiCad C++ headers or
link against KiCad implementation symbols.

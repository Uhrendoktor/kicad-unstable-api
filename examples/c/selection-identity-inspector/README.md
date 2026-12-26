@page example_c_selection_identity_inspector C11 selection identity inspector

# C11 selection identity inspector

This example is a C11 native KUA extension for primary Eeschema and PCB Editor.
It subscribes to `ui_selection_observe`, then reads a copied selection
snapshot when KiCad reports `KUA_UI_SELECTION_CHANGED`.

For each reported selected item it logs:

- the item UUID and runtime class name returned by selection identity;
- the root schematic/board document UUID;
- the full Eeschema sheet-instance KIID path (empty for PCB Editor);
- the runtime class name resolved independently by
  `ui_document_get_item_class` from the document UUID, sheet path and item UUID;
- the native selection bounding box in world-space internal units (IU), when
  that item has initialized geometry.

The document-class query first asks for the required UTF-8 byte length, then
copies the class name into a bounded buffer and compares it with the selection
snapshot. This demonstrates that an item can be resolved by explicit identity
without retaining a native item pointer. PCB Editor uses an empty sheet path.
The query does not switch sheets or change selection, view or document state.

The sample verifies that each item's document UUID matches the active root
document UUID. It uses only bounded C buffers and copied values; no
`EDA_ITEM*`, board/schematic object, or KiCad C++ layout crosses the ABI.

## Observer semantics and limitations

The native observer samples selected-item UUID/pointer identities and the
primary selected item every 100 ms while subscriptions are active. Changes
within one interval may be coalesced, and a change reverted before the next
sample may not be reported. This is a snapshot observer, not a stream of
individual mouse clicks or TOOL_MANAGER selection messages; it does not
distinguish point-selected, selected, unselected, cleared or modified events.

A shared Eeschema screen can have more than one hierarchy path. The current
selection identity API returns an error when the active screen's sheet-instance
path is missing or ambiguous; the sample reports that condition rather than
guessing a path. PCB Editor's sheet path is empty. Enumerating all repeated
sheet instances and switching the active sheet are separate capabilities.

The observer callback runs on the GUI thread. The example caps each report at
32 items to keep logging bounded, does not mutate selection or document state,
and returns immediately after reading the copied snapshot. It unregisters on
editor reset and clears its state on frame destruction. During plugin shutdown
it makes no further UI calls; the host revokes frame-scoped observers.

## Build

From the repository root:

```sh
cmake -S examples/c/selection-identity-inspector -B build/selection-identity-inspector -DCMAKE_BUILD_TYPE=Release
cmake --build build/selection-identity-inspector --config Release --parallel
```

The generated module and manifest are written beneath
`build/selection-identity-inspector/native/extensions/`. The standalone C11
target uses the repository's `kua_add_extension` helper and is built in the
Ubuntu/Windows/macOS KIFACE ABI matrix.

## Scope

This sample demonstrates read-only selection snapshots, document-scoped
UUID/path item-class and bounds lookup, and selection-change notification. It
does not expose a persistent native item handle, enumerate all document objects,
switch sheets, change selection, move items, start a native tool, or create a
preview.

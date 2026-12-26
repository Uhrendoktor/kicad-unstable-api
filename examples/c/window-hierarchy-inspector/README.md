@page example_c_window_hierarchy_inspector C11 window hierarchy inspector

# Native window hierarchy inspector (C11)

This sample inspects the windows associated with the current primary Eeschema or PCB Editor frame. By default it is read-only and enumerates only the primary editor roots. An opt-in build can also demonstrate opening/reusing the project's native Symbol Editor:

- `ui_symbol_editor_open` (opt-in, Eeschema only) opens or activates the project's native Symbol Editor and returns its stable opaque root handle. The sample then enumerates that root using the same generic window calls below.
- `ui_window_get_top_level_windows` returns the total number of top-level windows associated with the supplied KUA root and copies at most the supplied array capacity.
- `ui_window_get_children` returns a window's direct child count and copies at most the supplied array capacity.
- `ui_window_get_class_name`, `ui_window_get_size` and `ui_window_get_position` copy a window's class name and geometry into caller-owned buffers/values. For recognized `wxNotebook`, `wxChoice`, `wxTextCtrl` and `wxCheckBox` classes, it also reads notebook page labels/selection, choice item count/selection/text, text-control value or checkbox state.

The sample caps output at 32 top-level windows and 48 direct children per top-level window. It reports when the native count exceeds either capacity. Positions are in the parent's coordinate system and dimensions are in screen pixels. Every call is made synchronously in the editor-window-created GUI-thread callback.

The sample keeps only opaque KUA handles in its temporary stack arrays. It does not dereference native pointers, retain handles after the callback, modify controls, or take ownership of any native window. When the opt-in Symbol Editor mode is enabled, opening/raising that native player is the only intentional UI side effect. The child list is one level deep; it does not recursively traverse nested descendants. Notebook output is capped at 12 page labels, and text values are bounded to 159 UTF-8 bytes plus the terminating NUL. No selection or control value is changed.

Build the default read-only inspector from the repository root:

```sh
cmake -S examples/c/window-hierarchy-inspector -B build/window-hierarchy-inspector -DCMAKE_BUILD_TYPE=Release
cmake --build build/window-hierarchy-inspector --config Release
```

To opt into the Symbol Editor open/reuse demonstration, configure with:

```sh
cmake -S examples/c/window-hierarchy-inspector -B build/window-hierarchy-symbol-editor \
  -DKUA_WINDOW_HIERARCHY_OPEN_SYMBOL_EDITOR=ON
cmake --build build/window-hierarchy-symbol-editor --config Release
```

The opt-in path runs only for a primary Eeschema frame. It calls
`ui_symbol_editor_open`, then inspects the returned `KUA_EDITOR_SYMBOL_EDITOR`
root using opaque window handles. It does not load, select, edit, save or
otherwise modify a library symbol; those Symbol Editor content services remain
outside this operation's contract. The option defaults to OFF so the ordinary
window-inspector build does not open or focus another editor.

Load the generated extension through the normal KUA plugin manifest flow in a
disposable KiCad installation. Inspect the KiCad log for
`window-hierarchy:` records.

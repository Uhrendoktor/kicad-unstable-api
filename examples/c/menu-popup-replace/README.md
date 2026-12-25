# Menu replacement and popup example (C11)

This C11 extension demonstrates two native menu operations through KUA's
opaque-handle API:

- It appends a disposable menu to the current editor's menu bar, replaces
  that exact entry with an extension-owned menu using
  `ui_menu_bar_replace`, verifies the replacement handle and count, then
  destroys the displaced menu after the API returns its detached handle.
- Its **KUA Menus → Show popup menu** command creates a detached root menu,
  displays it with `ui_menu_popup` at the native default position, then
  destroys the popup menu after the synchronous popup call returns.

The replacement targets only a temporary menu created by this example. It
never replaces a built-in KiCad menu. The extension stores the attached menu,
binding, observer and any detached auxiliary menu in a frame-scoped watch so
reset cleanup can detach/destroy the correct objects. If cleanup cannot
complete while the frame is live, the watch remains until the root's
`DESTROYING` event invalidates its handles; the final shutdown callback makes
no KUA UI calls.

The popup parent is the borrowed editor root handle supplied in
`KUA_EditorContext`. The popup menu is always a detached KUA-owned root menu;
attached menus, borrowed menus and submenus are not passed to
`ui_menu_popup`. The call runs on the GUI thread and enters wxWidgets'
native popup loop. Dismissing the popup returns control to the extension.

The popup handle is tracked in the frame-scoped watch while that nested loop
is active. If editor reset arrives inside the loop, cleanup is deferred until
the popup call returns. If the root frame is destroyed while the popup is
open, the destruction observer invalidates the watch and the returning
callback makes no further KUA UI calls with the revoked handle. A generation
counter prevents that returning callback from acting on a watch slot reused
by a later editor.

The sample uses no KiCad C++ or wxWidgets types, no native pointers and no
direct KiCad implementation symbols.

## Build

From the repository root:

```sh
cmake -S examples/c/menu-popup-replace -B build/menu-popup-replace -DCMAKE_BUILD_TYPE=Release
cmake --build build/menu-popup-replace --config Release --parallel
```

Install the generated module and manifest beside the matching KUA proxy in a
disposable KiCad installation. Open Eeschema or PCB Editor, then use
**KUA Menus → Show popup menu**. The KiCad log records the replacement result,
popup result and cleanup status.

The example demonstrates the menu-handle and ownership contract. It does not
claim that menu replacement changes KiCad's built-in menus or that popup
display success means a command was selected.

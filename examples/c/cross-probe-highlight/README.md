# Cross-probe net highlight

This C11 example asks the counterpart primary editor to highlight the native net
named `GND` whenever an Eeschema or PCB Editor frame is created. Change
`KUA_CROSS_PROBE_NET` to a net name present in both documents.

The same operation clears the counterpart highlight when called with an empty
string:

```c
host->editor->ui_cross_probe_highlight_net(editor_frame, "");
```

A return value of `1` means the request was accepted by KiCad's standalone
cross-probe client or dispatched through the owning KIWAY. It is not proof that
the receiving editor applied the highlight; native net lookup and editor
preferences still control that. In standalone mode KiCad's API server must be
enabled in each editor's settings. The operation does not change selection,
document-modified state or undo history.

Build with the repository's normal CMake build:

```sh
cmake -S . -B build
cmake --build build --target kua_cross_probe_highlight
```

Run it with both editors open on corresponding documents containing the named
net. This example exercises highlight dispatch only; the paired exact-source
smoke is the repository's bidirectional highlight/clear integration test.

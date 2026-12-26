@page example_c_action_inventory C11 native action inventory

# C11 native action inventory

This C11 extension demonstrates the read-only native action-descriptor API in
primary Eeschema and PCB Editor. When each editor frame becomes available, it
calls `ui_action_get_count` and copies up to the first 32 action descriptors
with `ui_action_get_descriptor`.

For each copied action it logs:

- the action name and optional action group;
- native action scope and activation/notification flags;
- toolbar-state flags and icon identifier;
- native action/UI command identifiers and explicit-UI-ID state;
- current and default primary/alternate hotkey key codes.

The API filters null and repeated native action pointers before assigning
indices. Indices describe only the current filtered KIFACE action snapshot;
they are not persistent identifiers and must not be cached for later calls.
The sample copies strings and scalar fields immediately and retains no
`TOOL_ACTION*`, KIFACE pointer, or other native C++ object.

The output is capped at 32 descriptors per editor to avoid flooding the KiCad
log. A truncated output is informational, not an enumeration failure.

## Important limits

This is action discovery only. It does not execute actions, add/remove toolbar
buttons, bind menu commands to KiCad actions, or expose translated menu
labels/tooltips and native `ki::any` action parameters. The API's copied
toolbar-state metadata does not mutate a toolbar. Native action execution and
toolbar operations still require a KiCad-owned exported/virtual dispatch
service; see [the maintainer action-dispatch boundary note](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/native-tool-dispatch-proposal.md).

## Build

From the repository root:

    cmake -S examples/c/action-inventory -B build/action-inventory -DCMAKE_BUILD_TYPE=Release
    cmake --build build/action-inventory --parallel

The build produces a native module under
`build/action-inventory/native/extensions/`. Install the generated manifest
and module with the usual KUA extension deployment mechanism for a matching
KiCad build.

The sample is intentionally C11-only; it does not include KiCad C++ headers or
link against KiCad implementation symbols.

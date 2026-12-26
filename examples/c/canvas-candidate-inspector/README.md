@page example_c_canvas_candidate_inspector C11 canvas geometric-candidate inspector

# C11 canvas geometric-candidate inspector

This example is a C11 native KUA extension. It subscribes to native GAL canvas
pointer-move notifications in primary Eeschema and PCB Editor frames, then
calls `ui_canvas_query_unique_item_candidate` with the event's world-space IU
coordinates. It reports only state transitions to the KiCad log.

The sample is intentionally observational:

- It returns `0` from every canvas callback, so normal KiCad event handling is
  never consumed or replaced.
- It does not change selection, document contents, viewport, or undo state.
- It stores only an opaque editor-frame handle and subscription tokens. The
  borrowed `KUA_EditorContext.frame` pointer is used immediately to obtain the
  KUA handle and is never retained.
- It removes subscriptions on editor reset and uses the native window
  DESTROYING notification to forget a frame whose lifetime ends. During
  extension shutdown it does not call UI functions; the host tears down
  frame-scoped subscriptions as part of its normal lifecycle.

## Important hit-testing limitation

The API returns a **unique geometric candidate**, not the exact item visible at
the pointer. It does not promise pixel-visible or topmost draw order and cannot
reliably choose among overlapping items. The current public GAL query does not
expose per-item hidden-state filtering or a guaranteed same-layer render order.
A result from this sample must therefore not be treated as an authoritative
hover identity or used for destructive actions without a separate verification
step. See [the maintainer GAL hit-test boundary note](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/native-gal-hit-test-proposal.md).

Return values are handled strictly: `1` means the identity and bounds outputs
are valid, `0` means no candidate (the sample reads no output fields), `2`
means ambiguity (only the candidate count is read), and negative errors leave
outputs untouched. This is a demonstration of the current conservative C API,
not a replacement for KiCad's native tool manager.

## Build

From the repository root:

```sh
cmake -S examples/c/canvas-candidate-inspector -B build/canvas-candidate-inspector -DCMAKE_BUILD_TYPE=Release
cmake --build build/canvas-candidate-inspector --config Release --parallel
```

The generated module and matching manifest are placed under
`build/canvas-candidate-inspector/native/extensions/`. The target uses the
repository's `kua_add_extension` helper and generates the extension identity
header from the TOML manifest. The same source is compiled in the
Ubuntu/Windows/macOS KIFACE ABI matrix.

To load it, install the generated manifest and module in the KUA extension
directory beside the matching proxy, then start the matching KiCad build.
The example requires a host whose ABI table includes the candidate-query and
canvas-input callbacks.

## Scope

This sample covers pointer observation plus geometric candidate lookup only.
It does not implement native hover highlighting, exact topmost-item selection,
sheet switching, cross-probing, native tool dispatch, or item mutation.

@page example_c_graphics_overlay_view C11 GAL overlay and view example

# C11 GAL overlay and view example

This C11 extension runs in primary Eeschema and PCB Editor windows. It reads
the active GAL viewport, scale, center and canvas pixel size; round-trips the
viewport center through the screen/world transforms; creates a transient GAL
overlay; and draws a small set of native GAL primitives.

The example exercises all overlay operations, including style, line, circle,
rectangle, explicit-width segment, arc, polygon, polyline and bitmap text. It
also demonstrates viewport fitting, scale/center restoration, explicit canvas
refresh, and frame-scoped overlay cleanup. The initial viewport bounds and
camera values are sampled before fitting; the original scale and center are
then restored through the native setters.

The layer visibility/display-only calls are intentionally opt-in because the
ABI accepts a native GAL layer ID and does not expose a matching getter to
snapshot and restore an arbitrary layer's prior state. To exercise those two
setters, configure the project with a layer ID for the exact KiCad build:

~~~~sh
cmake -S examples/c/graphics-overlay-view -B build/graphics-overlay-view \
  -DKUA_GRAPHICS_EXAMPLE_APPLY_LAYER_STATE=ON \
  -DKUA_GRAPHICS_EXAMPLE_LAYER_ID=123
cmake --build build/graphics-overlay-view --config Release --parallel
~~~~

Replace 123 with a valid native GAL layer ID from the KiCad build under test.
That opt-in requests the selected layer to be visible and in normal display
mode. It does not claim that a numeric layer ID is portable across KiCad
versions or editor builds. Leave the option off for the default drawing-only
sample.

## Lifetime and ownership

The extension stores only a borrowed KUA editor-window handle, the returned
opaque overlay handle and a window-observer token. It does not retain KiCad,
GAL, canvas or wxWidgets pointers. It clears and destroys the overlay during
editor reset. When the editor root starts destruction, the callback only
forgets the frame-scoped handles; the host revokes the underlying resources as
part of native window teardown. The extension shutdown callback does not call
UI APIs after the host has disabled normal callbacks.

The drawing is centered on the current viewport and is intended as a visible
API demonstration, not an interactive drawing tool. It does not change the
document, selection, active tool or undo history.

## Build

From the repository root, the standalone target is `kua_graphics_overlay_view_example`:

~~~~sh
cmake -S examples/c/graphics-overlay-view -B build/graphics-overlay-view \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/graphics-overlay-view --config Release --parallel
~~~~

The generated module and matching manifest are placed under
build/graphics-overlay-view/native/extensions/. The same C source is
compiled as part of the top-level C11 example build and the cross-platform
adapter/ABI test matrix.

Install the generated module and manifest beside the matching KUA proxy in a
disposable KiCad installation built from the same source revision. The
example requires ABI v1 hosts that expose the complete Graphics capability
table.

## Scope

This sample demonstrates existing overlay and view operations only. It does
not add exact visible/topmost item hit-testing, native action/tool dispatch,
cross-probe/highlight, sheet navigation, document mutation or undoable move
semantics. The geometric candidate API remains a separate, weaker contract.

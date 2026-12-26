@page example_c_schematic_sheet_paths C11 Eeschema sheet-instance path enumerator

# C11 Eeschema sheet-instance path enumerator

This C11 example uses the Editor capability to read the active root schematic
UUID, count the full sheet-instance path snapshot, and log each indexed path.
It demonstrates the paired
`ui_schematic_get_sheet_path_count` and
`ui_schematic_get_sheet_path_at` operations.

The API reconstructs paths from native `SCH_SCREEN`/`SCH_SHEET` instance
records, preserving distinct paths when several sheet symbols reference one
shared screen. It follows KiCad's `GetSheets()` X/Y/UUID child traversal and
native page-number ordering. The KUA proxy does not call
`SCHEMATIC::Hierarchy()` or `SCH_SHEET_LIST` methods because they are not
exported across the KIFACE boundary. The result is a current snapshot, not a
durable set of indexes; query again after hierarchy edits.

The example copies every path into its own local buffer. It retains no KiCad
object pointers, sheet objects, or snapshot indexes after the callback. It runs
from the editor-window-created callback, so queries happen on the owning editor
GUI thread; PCB Editor emits an availability message and does not call the
Eeschema-only functions.

## Build

From the repository root:

    cmake -S examples/c/schematic-sheet-paths -B build/sheet-paths -DCMAKE_BUILD_TYPE=Release
    cmake --build build/sheet-paths --parallel

The build produces a native module under
`build/sheet-paths/native/extensions/`. Install the generated manifest and
module with the usual KUA extension deployment mechanism for a matching
KiCad build.

@page example_c_property_grid_profile C11 PropertyGrid profile example

# C11 PropertyGrid profile example

This buildable C11 extension demonstrates the existing `KUA_PropertiesApi` against the native Properties panel owned by the active Eeschema or PCB Editor frame.

## Demonstrated operations

The sample obtains the borrowed Properties panel and PropertyGrid handles, then adds a namespaced category and typed rows. It demonstrates:

- Appending root and category-owned string, Boolean, integer and floating-point properties.
- Reading and writing typed values, with bounded UTF-8 output buffers.
- Changing and reading property labels and help strings.
- Setting, reading and clearing string, Boolean, integer and floating-point wxVariant attributes.
- Inserting rows before an existing sibling, reading a row's sibling index, and deleting an existing or absent row.
- Receiving native changed notifications and vetoing edits to the example's integer limit unless the proposed value is an integer from 0 through 100.
- Unbinding the event tokens and removing the sample's rows on editor reset; KIFACE shutdown also unbinds remaining tokens.

The sample keeps only opaque KUA handles. It does not retain or expose a `wxPropertyGrid*`, a KiCad object pointer, or a native wxWidgets event pointer. Event property names and proposed values are callback-scoped UTF-8 and are not retained.

## Build

The parent CMake project includes this directory from `examples/c/CMakeLists.txt`. A normal C11 examples build therefore compiles `kua_property_grid_profile` and copies the manifest to the extension output directory.

## Scope

This is documentation and compile coverage for the existing C ABI. It does not add a new host operation, change the ABI layout, or claim that this example was loaded into a live editor by the generic smoke runner.

# Native extension examples

These are buildable examples for the fixed-layout KUA ABI v1.

- C11 capability client (c/): uses only the KUA C ABI for KiCad functionality.
- C++ wxWidgets client (cpp/): uses the small KUA C++ helper to obtain a borrowed
  editor wxWindow*, then uses wxWidgets directly for its own UI.

Build each example in its own directory:

    cmake -S examples/c -B build/examples-c
    cmake --build build/examples-c --config Release

    cmake -S examples/cpp -B build/examples-cpp \
      -DwxWidgets_ROOT_DIR=/path/to/the/wxWidgets/build-used-by-KiCad \
      -DwxWidgets_LIB_DIR=/path/to/the/wxWidgets/libraries \
      -DwxWidgets_INCLUDE_DIRS=/path/to/the/wxWidgets/include
    cmake --build build/examples-cpp --config Release

The C++ example must use the same wxWidgets version, port/toolkit, build options
and compiler/runtime ABI as the wxWidgets library loaded by the target KiCad.
Do not bundle or load another wxWidgets runtime. The C++ extension does not
include KiCad headers or link KiCad C++ libraries.

The build creates a kua-plugin.toml beside each build tree's generated module
directory. The repository's normal build compiles the C example; its
KUA_SMOKE_WITH_WX configuration also compiles the C++ example against the
configured wxWidgets runtime. Install the generated native module through the
normal KUA plugin manifest flow; do not copy it over a production KiCad
installation while testing.


CI compiles the C11 example in the native test configuration and compiles the C++ example in the exact KiCad wxWidgets configuration before running the live-editor smoke.

- [C11 sheet paths](c/schematic-sheet-paths/README.md): enumerate native Eeschema sheet-instance path snapshots.

- [C11 project net-class inspector](c/project-netclass-inspector/README.md): read copied project net-class names and explicit IU dimensions without exposing native settings pointers or writing project state.

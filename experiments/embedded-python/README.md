# Embedded CPython validation

The [native module helper](../../cmake/python_module.cpp) describes the mixed extension build.
The [Blocks selection example](examples/blocks/selection.cpp) and [Python hooks](examples/blocks/blocks.py)
are compiled and packaged by the same CMake helper as external plugins. The
[SDK declarations](include/kua_python_sdk.hpp) generate the bindings and
`kua.pyi`. The [host implementation](src/python_host.cpp) documents lifecycle order.

## Maintainer checks

Use a C++17 compiler, CMake 3.20 or newer and CPython 3.12 or 3.13 with
development files. From the repository root, run

```sh
python -m pip install -r experiments/embedded-python/requirements-codegen.txt
cmake -S experiments/embedded-python -B build/embedded-python -DCMAKE_BUILD_TYPE=Release
cmake --build build/embedded-python --config Release --parallel 2
ctest --test-dir build/embedded-python -C Release --output-on-failure
```

The native bridge test starts without a Python link dependency. The interpreter
test loads two modules, compares their runtime API with the generated stub and
checks event routing, reset, exception containment and teardown. Both use
fixture host tables. To exercise a Blocks checkout, install `platformdirs` in
the build interpreter and configure with `-DKUA_BLOCKS_SOURCE_DIR=/path/to/kicad-blocks`.
This additionally tests pin parsing, symbol generation and import isolation.

A push prefixed with `[full-editor-validation] [mixed-python]` opts into live
Eeschema and PCB Editor checks in the existing native loader workflow.

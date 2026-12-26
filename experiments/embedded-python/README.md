# Embedded CPython and subinterpreter feasibility probe

This is a standalone feasibility experiment for KUA issue #450. It does not
change the KUA runtime, C ABI, extension loader or production build.

The experiment asks whether one CPython runtime can host independent plugin
interpreters, each with a separate import path and module cache, and whether
native worker threads can enter the correct interpreter safely.

## What it tests

- One process-wide CPython runtime initialized and finalized through
  pybind11's `scoped_interpreter`.
- Two subinterpreters created from an explicit `PyInterpreterConfig`.
- Both legacy shared-GIL mode and isolated per-interpreter-GIL mode.
- Independent imports of the same Python module name from two plugin roots.
- Independent module globals and distinct CPython interpreter identifiers.
- A pybind11 embedded module explicitly tagged with
  `multiple_interpreters::per_interpreter_gil()`.
- Containment of a Python exception within the active interpreter scope.
- Native worker-thread activation using a `subinterpreter_thread_state`
  created, reused and destroyed on that same worker thread.
- Interpreter teardown before process-runtime teardown.

The fixture uses only the Python standard library. It is not a test of
third-party native wheels or KUA/wxWidgets callbacks.

## Prerequisites

- CPython 3.12 or newer, including its embedding/development headers and
  library.
- CMake 3.20 or newer.
- A C++17 compiler and standard library.
- Git/network access for the pinned pybind11 source, unless it is already
  installed or supplied through CMake FetchContent.

The project prefers an exact installed pybind11 3.1.0 package. Otherwise it
fetches upstream tag `v3.1.0`. To use a pre-populated local source tree in an
offline build, set `FETCHCONTENT_SOURCE_DIR_PYBIND11` to that directory.

## Build and run

From the repository root:

```sh
cmake -S experiments/embedded-python \
  -B build/embedded-python \
  -DCMAKE_BUILD_TYPE=Release

cmake --build build/embedded-python --config Release

ctest --test-dir build/embedded-python -C Release --output-on-failure
```

The executable can also be run directly:

```sh
build/embedded-python/kua_subinterpreter_probe
```

On multi-configuration generators, the executable may be placed under the
generator's configuration subdirectory.

## Lifecycle rules being tested

- The process-wide runtime outlives every plugin subinterpreter.
- No Python object is retained across interpreter boundaries.
- Every Python exception is handled while its owning interpreter is active.
- A worker thread uses its own interpreter-specific thread state and destroys
  that state on the same OS thread that created it.
- The main thread creates and destroys each subinterpreter. This preserves
  compatibility with CPython 3.12's subinterpreter destruction constraints.
- All worker threads must finish before the owning subinterpreter is
  destroyed.
- This is not a security sandbox. All interpreters and native libraries still
  share one process.

## Known gaps

Passing this probe would establish only a narrow runtime foundation. It would
not prove that arbitrary third-party native extensions are subinterpreter-safe.
The next feasibility gate must test real compiled dependencies, per-plugin
dependency installation, concurrent callbacks and KUA lifecycle integration.

No wxPython or replacement Python UI framework is involved. Native GUI
creation and wxWidgets event ownership remain C++ responsibilities.

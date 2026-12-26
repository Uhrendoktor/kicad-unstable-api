# Embedded CPython and subinterpreter feasibility probe

This is a standalone feasibility experiment for KUA issue #450. It does not
change the KUA runtime, C ABI, extension loader or production build.

The experiment asks whether one CPython runtime can host independent plugin
interpreters, each with a separate import path and module cache, and whether
native worker threads can enter the correct interpreter safely.

## What it tests

- One process-wide CPython runtime initialized and finalized through
  pybind11's `scoped_interpreter`, using CPython's isolated `PyConfig`.
- Startup with ambient environment variables, user site-packages and
  `sitecustomize` disabled.
- Two subinterpreters created from an explicit `PyInterpreterConfig`.
- Both shared-GIL mode and isolated per-interpreter-GIL mode.
- Independent imports of the same Python module name from two plugin roots.
- Independent module globals and distinct CPython interpreter identifiers.
- Containment of a Python exception within the active interpreter scope.
- Native worker-thread activation using a `subinterpreter_thread_state`
  created, reused and destroyed on that same worker thread.
- Release of the host/main interpreter GIL while the host waits for a worker
  callback. This is required for a worker using a shared-GIL subinterpreter.
- Interpreter teardown before process-runtime teardown.

The fixture uses only pure Python modules. It is not a test of third-party
native wheels, plugin-owned pybind11 modules or KUA/wxWidgets callbacks.

## Prerequisites

- CPython 3.12 or newer, including its embedding/development headers and
  library.
- CMake 3.20 or newer.
- A C++17 compiler and standard library.
- Git/network access for the pinned pybind11 source, unless it is already
  installed or supplied through CMake FetchContent.

The project prefers an exact installed pybind11 3.1.0 package. Otherwise it
fetches upstream tag `v3.1.0`. Version 3.1.0 is selected for its reusable
`subinterpreter_thread_state` API. To use a pre-populated local source tree in
an offline build, set `FETCHCONTENT_SOURCE_DIR_PYBIND11` to that directory.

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
- Startup uses `PyConfig_InitIsolatedConfig`; KUA must later configure the
  bundled standard-library/home paths explicitly.
- Plugin dependency directories are added per subinterpreter rather than
  inherited from ambient `PYTHONPATH` or user/system `site-packages`.
- No Python object is retained across interpreter boundaries.
- Every Python exception is handled while its owning interpreter is active.
- A worker thread uses its own interpreter-specific thread state and destroys
  that state on the same OS thread that created it.
- The host releases its main-interpreter GIL while waiting for worker callbacks.
- The main thread creates and destroys each subinterpreter. This preserves
  compatibility with CPython 3.12's subinterpreter destruction constraints.
- All worker threads must finish before the owning subinterpreter is
  destroyed.
- This is not a security sandbox. All interpreters and native libraries still
  share one process.

## Known gaps and observations

Passing this probe establishes only a narrow runtime foundation. It does not
prove that arbitrary third-party native extensions are subinterpreter-safe.
The next feasibility gate must test real compiled dependencies, plugin-owned
pybind11 modules, per-plugin dependency installation, concurrent callbacks and
KUA lifecycle integration.

The container used during initial implementation has PyTorch-vendored pybind11
3.0.1 headers, not the pinned 3.1.0 release. A local experiment with those
3.0.1 headers completed the shared-GIL and own-GIL operations but crashed
during process finalization after importing pure-Python modules into the
subinterpreters. The pybind11 3.0.2 changelog includes fixes to
interpreter-specific internals and shutdown handling, and 3.1.0 is the pinned
target. This 3.0.1 observation is therefore a compatibility warning, not a
result against the pinned version. Re-run the exact 3.1.0 build before treating
the pybind11 lifecycle as validated.

A raw CPython 3.13.5 C-API control probe completed the same two-interpreter,
two-GIL-mode import/destruction sequence successfully. This separates the
observed 3.0.1 failure from the underlying CPython subinterpreter operation.

No wxPython or replacement Python UI framework is involved. Native GUI
creation and wxWidgets event ownership remain C++ responsibilities.

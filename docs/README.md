# KUA plugin developer documentation map

Use this page to navigate the KUA guides and API material. The [site home](../index.md) gives the recommended quick start.

## Choose a path

| You want to… | Read |
| --- | --- |
| Understand the extension boundary and write a first native extension | [Develop a KUA native extension](api/README.md) |
| Define the identity shared by native C/C++ and Python | [Plugin manifest and CMake helper](api/plugin-manifest.md) |
| Install or update a native module from a Python IPC add-on | [Python plugin bootstrap](api/python-plugin-bootstrap.md) |
| Understand exact return values, handles, threading and operation limits | [Host API behavior reference](api/reference.md) |
| Browse the public C declarations | [Generated C ABI reference](api/generated-c-abi.rst) |
| Use the C++ borrowed-window convenience helper | [Generated C++ SDK reference](api/generated-cpp-sdk.rst) |
| Build a working sample | [Native extension examples](../examples/README.md) |
| Install KUA safely and understand platform constraints | [Deployment and compatibility mechanics](platform-loader.md) |

## Public extension documentation

- [Native extension guide](api/README.md) — ABI v1, module initialization, lifecycle, GUI-thread dispatch, callbacks, opaque handles, ownership and direct wxWidgets use.
- [Manifest and native build](api/plugin-manifest.md) — canonical TOML schema, generated identity header, CMake integration and module output paths.
- [Python IPC bootstrap](api/python-plugin-bootstrap.md) — safe KIFACE and extension-module installation transactions.
- [Host API behavior reference](api/reference.md) — normative operation-level return, ownership, context, threading and side-effect semantics.
- [Generated declarations](api/generated-c-abi.rst) — C structures, enums, callbacks and capability tables.
- [Plugin macros](api/generated-plugin-metadata.rst) and [C++ helper declarations](api/generated-cpp-sdk.rst).
- [Validation scope](api/validation-scope.md) — current compatibility assumptions and what the CI/live-editor checks prove.

The public [C ABI header](../include/kicad_unstable_api/extension_api.h) is authoritative for exact C signatures and fixed field order. The [C++ SDK header](../include/kicad_unstable_api/kua.hpp) is authoritative for its C++ declarations. The behavior reference and examples explain how to use those declarations; keep all three aligned when the public surface changes.

## Examples

The [examples guide](../examples/README.md) indexes each C11 and C++/wxWidgets project. Each walkthrough identifies the capabilities used, important semantic limits, build command and native ownership behavior.

## Validation and support boundaries

A passing portable CI matrix proves the KIFACE adapter, ABI layout, module loader and installer checks on the configured runners; it does not prove a full native proxy build in every operating system's KiCad installation. The complete production proxy and live editor smoke have pinned Linux validation. Equivalent Windows/macOS production build, load and signing checks remain outstanding. See [Validation scope](api/validation-scope.md) before relying on platform support.

## Build the documentation site

Install Python 3.12 or newer and Doxygen 1.9.2 or newer, then run these commands from the repository root:

```sh
python -m venv .venv-docs
. .venv-docs/bin/activate
python -m pip install -r docs/requirements.txt
doxygen docs/Doxyfile
sphinx-build -c docs -b html -W --keep-going . build/docs/html
```

Open `build/docs/html/index.html`. The same steps run in the repository's **Plugin developer documentation** GitHub Actions workflow, which uploads the generated site as a downloadable artifact.

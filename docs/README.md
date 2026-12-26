# KUA plugin developer documentation map

Use this page to navigate the KUA guides and API material. The [site home](../index.md) gives the recommended quick start.

## Choose a path

| You want to… | Read |
| --- | --- |
| Understand the extension boundary and write a first native extension | [Develop a KUA native extension](api/README.md) |
| Define the identity shared by native C/C++ and Python | [Plugin manifest and CMake helper](api/plugin-manifest.md) |
| Install or update a native module from a Python IPC add-on | [Python plugin bootstrap](api/python-plugin-bootstrap.md) |
| Understand exact return values, handles, threading and operation limits | [Host API behavior reference](api/reference.md) |
| Browse the public C declarations | [C ABI header](../include/kicad_unstable_api/extension_api.h) |
| Browse plugin metadata macros | [Plugin metadata header](../include/kicad_unstable_api/plugin_metadata.h) |
| Use the C++ borrowed-window convenience helper | [C++ SDK header](../include/kicad_unstable_api/kua.hpp) |
| Build a working sample | [Native extension examples](../examples/README.md) |
| Install KUA safely and understand platform constraints | [Deployment and compatibility mechanics](platform-loader.md) |

## Public extension documentation

- [Native extension guide](api/README.md) — ABI v1, module initialization, lifecycle, GUI-thread dispatch, callbacks, opaque handles, ownership and direct wxWidgets use.
- [Manifest and native build](api/plugin-manifest.md) — canonical TOML schema, generated identity header, CMake integration and module output paths.
- [Python IPC bootstrap](api/python-plugin-bootstrap.md) — safe KIFACE and extension-module installation transactions.
- [Host API behavior reference](api/reference.md) — normative operation-level return, ownership, context, threading and side-effect semantics.
- [Generated C declarations](../include/kicad_unstable_api/extension_api.h) — C structures, enums, callbacks and capability tables.
- [Plugin macros](../include/kicad_unstable_api/plugin_metadata.h) and [C++ helper declarations](../include/kicad_unstable_api/kua.hpp).
- [Validation scope](api/validation-scope.md) — current compatibility assumptions and what the CI/live-editor checks prove.

The public [C ABI header](../include/kicad_unstable_api/extension_api.h) is authoritative for exact C signatures and fixed field order. The [C++ SDK header](../include/kicad_unstable_api/kua.hpp) is authoritative for its C++ declarations. The behavior reference and examples explain how to use those declarations; keep all three aligned when the public surface changes.

## Examples

The [examples guide](../examples/README.md) indexes each C11 and C++/wxWidgets project. Each walkthrough identifies the capabilities used, important semantic limits, build command and native ownership behavior.

## Validation and support boundaries

A passing portable CI matrix proves the KIFACE adapter, ABI layout, module loader and installer checks on the configured runners; it does not prove a full native proxy build in every operating system's KiCad installation. The complete production proxy and live editor smoke have pinned Linux validation. Equivalent Windows/macOS production build, load and signing checks remain outstanding. See [Validation scope](api/validation-scope.md) before relying on platform support.

## Build the documentation site

Install Python 3.12 or newer, Doxygen and Graphviz, then run these commands from the repository root:

\`\`\`sh
python -m venv .venv-docs
. .venv-docs/bin/activate
python -m pip install -r docs/requirements.txt
git clone https://github.com/mosra/m.css.git build/m.css
git -C build/m.css checkout 0a460a7a9973a41db48f735e7b49e4da9a876325
python build/m.css/documentation/doxygen.py docs/mcss.conf.py
\`\`\`

Open \`build/plugin-docs/html/index.html\`. The same steps run in the repository's **Plugin developer documentation** GitHub Actions workflow, which uploads the generated site as a downloadable artifact.

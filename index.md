# KUA plugin developer documentation

KUA is an experimental, in-process native extension runtime for KiCad. It exposes a versioned C-compatible host API to native extension modules loaded inside the editor process. Python IPC add-ons can keep their existing UI and workflows and use the KUA bootstrap package only to deploy the small native module that needs editor-native functionality.

**Experimental integration:** KIFACE and KiCad's C++ ABI are not stable. Build native extensions and the proxy for the exact KiCad source/build used by the target installation. Test against a disposable KiCad installation or build tree.

## Start building

- **[Develop a native extension](docs/api/README.md)** — extension entry point, ABI v1, lifecycle, GUI-thread rules, handles, strings and callbacks.
- **[Plugin manifest and CMake helper](docs/api/plugin-manifest.md)** — one canonical identity shared by native C/C++ and Python deployment.
- **[Python IPC plugin bootstrap](docs/api/python-plugin-bootstrap.md)** — register, update and remove native modules from a Python IPC add-on.
- **[Host API behavior reference](docs/api/reference.md)** — exact operation results, ownership, context, threading and limits.
- **[Native extension examples](examples/README.md)** — buildable C11 and C++/wxWidgets projects.

## API declarations

The public headers are the source of truth for signatures and ABI layout. Doxygen builds a searchable HTML reference from those headers under the `/doxygen/` section of this site; the Sphinx portal links to the C ABI, plugin metadata and C++ header pages. The behavior reference explains how those operations behave at runtime.

- [C ABI and capability tables](docs/api/generated-c-abi.rst)
- [Plugin entry-point macros](docs/api/generated-plugin-metadata.rst)
- [C++ borrowed-window helper](docs/api/generated-cpp-sdk.rst)

## Deployment and compatibility

- [Deploying KUA safely](docs/platform-loader.md) explains the proxy installation transaction, backups, rollback and platform limitations.
- [Validation scope](docs/api/validation-scope.md) explains what portable CI, exact-source KiCad smoke tests and platform-production tests do—and do not—prove.

## About these docs

This site is the plugin-author documentation, not the internal architecture tracker. Source audits, unimplemented native service proposals, capability roadmaps and coordination issues remain in the repository's [maintainer documentation map](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/maintainer-index.md). A proposal or declaration is not a supported capability: use only behavior documented in the API reference and confirmed by the current validation evidence.

```{toctree}
:hidden:
:maxdepth: 3

docs/README
docs/api/README
docs/api/plugin-manifest
docs/api/python-plugin-bootstrap
docs/api/reference
docs/api/validation-scope
docs/api/generated-c-abi
docs/api/generated-plugin-metadata
docs/api/generated-cpp-sdk
docs/platform-loader
examples/README
```

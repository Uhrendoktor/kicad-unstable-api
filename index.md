# KUA plugin developer documentation

KUA is an experimental, in-process native extension runtime for KiCad. It exposes a versioned C-compatible host API to native extension modules loaded inside the editor process. Python IPC add-ons can keep their existing UI and workflows and use the KUA bootstrap package only to deploy the small native module that needs editor-native functionality.

**Experimental integration:** KIFACE and KiCad's C++ ABI are not stable. Build native extensions and the proxy for the exact KiCad source/build used by the target installation. Test against a disposable KiCad installation or build tree.

## Start here

- [Native extension guide](docs/api/README.md) — extension entry point, ABI v1, lifecycle, GUI-thread rules, handles, strings and callbacks.
- [Plugin manifest and CMake helper](docs/api/plugin-manifest.md) — one canonical identity shared by native C/C++ and Python deployment.
- [Python IPC plugin bootstrap](docs/api/python-plugin-bootstrap.md) — register, update and remove native modules from a Python IPC add-on.
- [Host API behavior reference](docs/api/reference.md) — exact operation results, ownership, context, threading and limits.
- [Native extension examples](examples/README.md) — buildable C11 and C++/wxWidgets projects.

## API at a glance

The public C ABI is rooted at [KUA_HostApi](structKUA__HostApi.html). Its non-NULL capability pointers link to eight documented tables:

| Capability | Type | What it contains |
| --- | --- | --- |
| Core diagnostics | [KUA_CoreApi](structKUA__CoreApi.html) | ABI provenance and host logging |
| GUI dispatch | [KUA_DispatchApi](structKUA__DispatchApi.html) | Deferred work on the editor GUI thread |
| Editor and selection | [KUA_EditorApi](structKUA__EditorApi.html) | Editor/document context, selection and editor actions |
| Windows and controls | [KUA_WindowsApi](structKUA__WindowsApi.html) | Native windows, controls, sizers and notebooks |
| Menus and commands | [KUA_MenusApi](structKUA__MenusApi.html) | Menus, menu bars and command items |
| Docking and panes | [KUA_DockingApi](structKUA__DockingApi.html) | wxAUI manager and pane operations |
| Properties grid | [KUA_PropertiesApi](structKUA__PropertiesApi.html) | Native Properties panel and wxPropertyGrid |
| Graphics and canvas input | [KUA_GraphicsApi](structKUA__GraphicsApi.html) | GAL overlays, view operations and input subscriptions |

The extension lifecycle is described by [KUA_ExtensionApi](structKUA__ExtensionApi.html); editor callbacks carry [KUA_EditorContext](structKUA__EditorContext.html). C++ plugins can use [kua::borrowed_wx_window](classkua_1_1borrowed__wx__window.html) to resolve a borrowed native window through the Windows capability table.

## Browse the generated reference

- [Public API overview](group__kua__public__api.html) — top-level types and lifecycle groups.
- [Capability tables](group__kua__capabilities.html) — linked Core, Dispatch, Editor, Windows, Menus, Docking, Properties and Graphics groups.
- [All data types](annotated.html) — alphabetic overview of structs and C++ classes.
- [All class members](functions.html) — searchable index of public members and their brief descriptions.
- [Header index](files.html) — declarations grouped by public header.
- [Buildable examples](examples.html) — source examples extracted from the repository.

Each class or struct page starts with its purpose and related types, then shows a concise member overview with brief descriptions and links into full member contracts. Doxygen generates collaboration graphs from the real field and type relationships. C ABI capability tables are grouped under the KUA_HostApi root and cross-linked to the types that own or consume their handles. The class hierarchy index appears when the API contains real C++ inheritance; it is currently empty because the public C++ helper has no base class.

There is currently one small C++ SDK class, kua::borrowed_wx_window, and it has no base class or implemented C++ interface. Its page links to the related C ABI types instead of inventing an inheritance or trait relationship. As additional public C++ classes and real interfaces are added, Doxygen will populate the class hierarchy and interface sections from their actual declarations/documentation.

## Deployment and compatibility

- [Deploying KUA safely](docs/platform-loader.md) explains the proxy installation transaction, backups, rollback and platform limitations.
- [Validation scope](docs/api/validation-scope.md) explains what portable CI, exact-source KiCad smoke tests and platform-production tests do—and do not—prove.

## About these docs

This site is generated directly from Doxygen comments in the public C and C++ headers and the existing Markdown guides. Doxygen provides the declaration/member indexes, class and collaboration relationships, source cross-references, and searchable HTML. Doxygen Awesome supplies the responsive sidebar, modern styling and automatic light/dark theme. API signatures and member contracts are not duplicated in hand-maintained reference pages.

This is the plugin-author documentation, not the internal architecture tracker. Source audits, unimplemented native service proposals, capability roadmaps and coordination issues remain in the repository's [maintainer documentation map](docs/maintainer-index.md). A proposal or declaration is not a supported capability: use only behavior documented in the API reference and confirmed by the current validation evidence.

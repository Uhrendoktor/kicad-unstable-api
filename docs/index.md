# KUA Plugin Developer Documentation {#mainpage}

KUA is an experimental, in-process native extension interface for KiCad. This reference combines the public C ABI, the small C++ convenience SDK, and the practical guides needed to build and deploy an extension.

The public headers are the declaration-level source of truth. Doxygen extracts their comments into linked type and member pages; this overview explains how the pieces fit together.

> [!warning]
> KIFACE, KiCad C++ object layouts and wxWidgets internals are not stable ABIs. Build against the exact KiCad source/build matching the target installation. KUA is experimental and its proxy replaces installed KIFACE modules; use a disposable KiCad installation or build tree and preserve a rollback path.

## At a glance

| Surface | Reference |
| --- | --- |
| Native ABI | 188 operations across eight capability tables in ABI v1 |
| Root host descriptor | \ref KUA_HostApi |
| Extension entry and lifecycle descriptor | \ref KUA_ExtensionApi |
| C++ convenience type | \ref kua::borrowed_wx_window |
| Source headers | extension_api.h, plugin_metadata.h, kua.hpp |

## How the API fits together

1. **The host supplies one root descriptor.** The host passes a process-lifetime pointer to \ref KUA_HostApi during extension initialization.
2. **The descriptor points to capability tables.** Each table is host-owned and immutable. A NULL pointer means that capability is unavailable.
3. **The module exports its lifecycle descriptor.** \ref KUA_ExtensionApi declares initialization, editor-ready/reset notifications and shutdown.
4. **Operations use scoped handles and explicit contracts.** Handles are opaque and owner-scoped. Most editor/UI calls are GUI-thread-only. Return values are operation-specific; an integer is not automatically a Boolean status.

The [API behavior reference](api/reference.md) explains the exact return conventions, output-buffer rules, handle lifetime, threading and side effects.

## Capability modules

The API is organized like a set of modules. Each group page describes the purpose and boundaries of its table and provides a linked member index.

- \ref kua_core_api — host identity and diagnostic logging.
- \ref kua_dispatch_api — deferred callbacks on the editor GUI thread.
- \ref kua_editor_api — editor/document/view/selection operations and action metadata.
- \ref kua_windows_api — native windows, controls, sizers and notebooks.
- \ref kua_menus_api — native menus and menu-bar ownership.
- \ref kua_docking_api — AUI managers, pane creation and docking state.
- \ref kua_properties_api — PropertyGrid values, attributes and event callbacks.
- \ref kua_graphics_api — GAL overlays, view state, canvas input and geometry queries.

See the full [API catalog and capability overview](api/capability-groups.md).

## Types and relationships

The generated type pages are intended to be browsed like Rustdoc struct pages: start with the type description, scan the declaration/member overview, then open a member for its full contract.

| Type | Role | Related types |
| --- | --- | --- |
| \ref KUA_HostApi | Root descriptor containing the eight capability-table pointers | \ref KUA_CoreApi, \ref KUA_DispatchApi, \ref KUA_EditorApi, \ref KUA_WindowsApi, \ref KUA_MenusApi, \ref KUA_DockingApi, \ref KUA_PropertiesApi, \ref KUA_GraphicsApi |
| \ref KUA_ExtensionApi | Module entry-point descriptor and lifecycle callbacks | \ref KUA_HostApi, \ref KUA_EditorContext |
| \ref KUA_EditorContext | Callback-scoped editor identity and borrowed root-window handle | \ref KUA_EditorKind, \ref kua::borrowed_wx_window |
| \ref KUA_UiActionDescriptor | Copied action metadata snapshot | \ref KUA_UiActionScope, \ref KUA_UiActionFlags |
| \ref KUA_UiCanvasInputEvent | Callback-scoped input/coordinate snapshot | \ref KUA_UiCanvasInputEventKind, \ref KUA_UiCanvasInputCallback |
| \ref KUA_AuiPaneOptions | Input options for adding a pane | \ref KUA_AuiPaneState, \ref KUA_AuiPaneDetails, \ref KUA_AuiDirection |
| \ref kua::borrowed_wx_window | Non-owning C++ wrapper around an editor-owned wxWindow handle | \ref KUA_WindowsApi, \ref KUA_EditorContext |

For actual C++ inheritance, Doxygen shows inheritance relationships. For the C ABI, capability tables are structs containing function pointers, not classes implementing virtual interfaces. Their real dependencies are shown as related types and collaboration diagrams; the reference does not invent interface implementations.

Use the generated **Classes**, **Files**, **Groups** and search indexes to browse the full surface. The root descriptor's collaboration graph shows its capability-table relationships. Each table's members remain in source declaration order, which is useful when reading the fixed ABI layout.

## C++ capability clients

The optional C++ convenience headers are header-only facades over the existing C capability tables. They do not add a runtime, change the ABI, own native resources, or bypass the host's stale-handle and GUI-thread checks.

| Header | Guide | Role |
| --- | --- | --- |
| typed_handles.hpp | [Typed handle wrappers](api/typed-handles.md) | Distinct non-owning token types for each resource domain. |
| window_client.hpp | [Window client](api/window-client.md) | Typed helpers for common native window operations. |
| menu_client.hpp | [Menu client](api/menu-client.md) | Typed helpers for popup menus and command subscriptions. |
| aui_client.hpp | [AUI client](api/aui-client.md) | Typed helpers for manager lookup, pane enumeration and layout. |
| properties_client.hpp | [Properties client](api/properties-client.md) | Typed PropertyGrid values and explicit event subscriptions. |
| canvas_client.hpp | Canvas candidate client | Typed wrapper for geometric canvas candidate queries. |
| graphics_client.hpp | Graphics client (see @ref kua_graphics_client) | GAL overlay primitives and value-only view transforms. |
| gui_callback_adapter.hpp | [GUI callback exception adapter](api/gui-callback-adapter.md) | Stable-address C callback trampoline that contains C++ exceptions. |

## Guides and examples

| Goal | Start here |
| --- | --- |
| Build a native C11 extension | [Native extension developer guide](api/README.md) |
| Understand operation semantics and ABI constraints | [Host API behavior reference](api/reference.md) |
| Deploy a companion Python IPC add-on | [Python plugin bootstrap](api/python-plugin-bootstrap.md) |
| Install, diagnose or roll back the KIFACE proxy | [Platform and loader mechanics](platform-loader.md) |
| Browse working examples | [C11 and C++/wxWidgets examples](../examples/README.md) |

The examples index links to each walkthrough and its source. Use the same KiCad build for compilation and testing, and follow the ownership and cleanup rules documented by each sample.

## Generated site

This site is built with Doxygen's native HTML generator and the pinned Doxygen Awesome theme. It provides responsive navigation, symbol search, class/struct member indexes, group pages, cross-references, relationship diagrams and automatic dark-mode styling.

Build from the repository root after installing Doxygen, Graphviz and Python:

```sh
python -m pip install pycparser
git clone --depth 1 --branch v2.5.0 https://github.com/jothepro/doxygen-awesome-css.git build/doxygen-awesome
doxygen docs/Doxyfile
```

Open build/docs/html/index.html. CI builds the same site, checks the generated type and API pages, and uploads the HTML as the kua-plugin-developer-docs artifact.

---

For implementation status, source audits and unfinished KiCad integration work, see the separate [maintainer documentation map](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/docs/README.md). Proposals in that map are not claims that a capability is implemented.

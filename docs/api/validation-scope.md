@page validation_scope Validation and compatibility scope

# Validation and compatibility scope

KUA is an experimental native integration. A successful test at one layer does not prove behavior at another layer. Use this page to understand what the project currently validates before deciding whether a KUA operation is suitable for a plugin.

## What the different checks prove

| Validation layer | What it exercises | What it does not prove |
| --- | --- | --- |
| Portable cross-platform CI | Public C ABI layout, KIFACE forwarding adapter, native module-loader helpers, contract tests and Python installer transactions on the configured Windows, macOS and Linux runners. | It does not compile and load the complete production proxy inside a real KiCad installation on every platform. |
| Exact-source Linux production checks | Compiles both complete KIFACE proxies against the pinned KiCad source/build and runs reversible Eeschema and PCB Editor smoke tests, native API calls, diagnostics and graceful shutdown. | It covers only the exercised APIs and pinned build; it does not establish a stable ABI across KiCad releases. |
| Live editor behavior checks | Confirm selected operations and lifecycle behavior in the matching KiCad runtime. | They do not automatically prove pixel-level GAL rendering, authoritative visible/topmost item picking, full native tool dispatch, or every editor context. |
| Windows/macOS production validation | Requires a full native proxy build, load in both real editors, runtime diagnostics and platform-specific toolchain/signing checks. | Portable adapter/ABI checks are not a substitute. Equivalent complete production-proxy validation remains outstanding. |

## Compatibility rules

- Build the proxy and extension against the exact KiCad source/build used by the target installation.
- KIFACE, KiCad C++ object layouts and wxWidgets internals are not stable ABIs.
- Use KUA's versioned C capability ABI for KiCad behavior. Direct KiCad dependencies are exceptional and require documented, exported, low-churn APIs and exact-build coupling.
- C++ extensions may use wxWidgets directly for plugin-owned UI, but must use the same wxWidgets binary runtime loaded by KiCad.
- KUA is an in-process extension boundary, not a cross-process IPC/RPC protocol. Do not pass native pointers or object layouts to a separate process.

## Known feature boundaries

A capability is not supported merely because a type or function is declared. Check the [operation reference](reference.md) for the currently exposed behavior and its limitations. The following boundaries are particularly important:

- Native action enumeration is read-only; it does not execute KiCad actions or mutate toolbars.
- Canvas candidate queries return geometric candidates, not an authoritative visible-pixel/topmost item.
- Current sheet-path operations enumerate or query the supported active document context; they do not supply a general path-only navigation service to arbitrary Eeschema sheets.
- Selection observation is a coalesced snapshot notification, not a TOOL_MANAGER event stream. Its frame-close behavior and shutdown contract are documented in the API guide.
- Cross-probe/highlight acknowledgement, native transaction/undo services, preview contexts and complete Windows/macOS production proxy validation remain separate integration gaps.

These limits are not reasons to emulate KiCad's native state machines inside a plugin. Use only the operations and semantics that the API reference documents.

## Test a deployment safely

The KIFACE installer replaces module files in a KiCad installation. Use a disposable installation or build tree while testing and preserve the original backups and rollback path. The deployment guide explains the transaction and platform caveats.

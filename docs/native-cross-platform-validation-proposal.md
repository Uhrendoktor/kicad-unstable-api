# Native Windows and macOS production-proxy validation

**Status:** source-backed validation proposal. This document does not claim that a full KUA production proxy has been built or loaded on Windows or macOS. Root issue [#3](https://github.com/Uhrendoktor/kicad-unstable-api/issues/3) remains open until the acceptance gates below pass.

**KiCad source inspected:** `984d9ebb915cfca766b15527c391174a8afaab23`, the source revision currently pinned by the active nightly-validation work. The upstream CMake and CI structure cited below is from that exact revision.

## 1. What current CI proves—and what it does not

The KUA workflow has two distinct levels of validation:

| Gate | Platforms | What it proves |
|---|---|---|
| `native-loader` matrix | Ubuntu, Windows, macOS | Production `KIFACE_PROXY` adapter forwarding against the narrow test projection in `tests/native/test_kiface_contract.hpp`; public C ABI layout; unit/CTest suite; Python install/restore transactions; formatter and Sway where applicable. |
| `real-kicad-linux` | Linux only | Full proxy compilation against real pinned KiCad headers/compile flags, real GAL library linking, KIFACE module installation/loading in Eeschema and PCB Editor, live API smoke, diagnostics, graceful shutdown and original-module restoration. |

The workflow itself comments that the adapter matrix uses a narrow KIFACE projection and that the full HostApi implementation is compiled only against pinned real KiCad headers in the exact-source job. Therefore a green Windows/macOS adapter row is **not** evidence that the full `kiface_proxy.cpp` production module compiles, exports the correct loader entry point, resolves its imports or loads in the native editor.

The current Linux build tool is deliberately ELF-specific:
- `tools/build_real_kicad_proxy.py` accepts GNU/Clang-style compiler names, adds `-fPIC`, links with `-shared`, links the Linux `libkigal.so`, and writes an ELF `.kiface` module.
- Its post-link checks invoke `nm` and `readelf`, inspect `DT_NEEDED` and ELF RUNPATH, and compare unresolved mangled GAL symbols against `libkigal.so`.
- `tools/smoke_real_kicad.py` rejects every non-Linux platform and requires an X11 `DISPLAY`. It installs/restores Linux `.kiface` files and runs the editor binaries under the Linux process harness.

These are explicit platform restrictions, not a missing C ABI feature. The loader adapter has platform branches—Windows uses `LoadLibraryExW`, while macOS/Linux use `dlopen`—but the production build and live-smoke harness do not yet exercise those branches with real editor modules.

The original `export_wx_build_config.py` remains the Unix/`wx-config` metadata path; it is not the native MSVC solution. The Windows mismatch identified above has a separate implementation now: merged [PR #161](https://github.com/Uhrendoktor/kicad-unstable-api/pull/161) adds `tools/export_wx_build_config_native_cmake.py` and a small CMake probe that uses KiCad's pinned `cmake/FindwxWidgets.cmake` with the original single-config generator, compiler/toolchain, cache and vcpkg selection. It exports the CMake-selected wx version, port, include directories, definitions and concrete library paths into the same metadata schema consumed by KUA; it also resolves imported-target configuration mappings where applicable and fails closed on unknown/ambiguous triplet or linkage evidence. The CMake probe compares exported include/definition metadata against the matching Eeschema compile-command entry.

This exporter has passed its portable fake-finder/unit tests and the three-platform adapter/ABI/installer plus Sway matrix in exact PR run [#51766682863](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51766682863), and is merged as [`8b31c45`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/8b31c452003921ee47de9e3d6009ce1ae8744ea1). That is **exporter implementation and synthetic validation**, not a real native Windows KiCad build: the probe has not yet been run inside the upstream LTSC2022/MSVC/vcpkg build environment, so actual compiler, wx, import-library, CRT and runtime parity remains unproven. Do not claim native Windows production-proxy support from the portable exporter tests.

## 2. Upstream KiCad provides native build targets for both platforms

The pinned KiCad source already has native CMake module targets for both editor faces:
- `eeschema_kiface` is an `add_library(... MODULE)` target linked to KiCad's common/editor objects and wxWidgets.
- `pcbnew_kiface` is also a `MODULE` target linked to its common/editor libraries.
- The shared GAL implementation is the CMake `gal` target, with output name `kigal`; it is not inherently an ELF-only dependency.
- The upstream top-level CMake configuration enables `CMAKE_EXPORT_COMPILE_COMMANDS`, providing compile-command provenance from native Ninja builds.
- KiCad's KIFACE output suffix is platform-specific: Windows uses `CMAKE_SHARED_MODULE_SUFFIX` (normally `.dll`); non-Windows platforms use `.kiface`. In particular, macOS KIFACE modules are `.kiface`, even though ordinary KUA extension modules use their own platform-specific shared-library suffix.

The upstream CI files also show that the full KiCad build is not currently a generic hosted-runner build:
- Windows uses KiCad's custom LTSC2022/MSVC build image and runner tag, the KiCad builder environment, vcpkg, and Ninja.
- macOS uses the dedicated `kicad-macos` runner and the `kicad-mac-builder` CMake toolchain file.

This is strong evidence that the source and build system support native Windows/macOS KIFACE targets. It is not evidence that the same build can be reproduced by the current KUA Linux shell script or by an arbitrary GitHub-hosted runner without the matching dependencies and toolchain.

## 3. Recommended execution architecture

Use one native build environment per platform and keep the KiCad source, editor executable, runtime libraries and KUA proxy in the same provenance chain.

### Preferred path: build and validate in the same native job

Run a Windows job with the pinned KiCad source under the same MSVC/vcpkg configuration used by upstream KiCad CI, and a macOS job with the pinned source under the matching AppleClang/toolchain configuration. Configure/build the editor modules and GAL in that environment, then build the KUA proxy using the exact same compiler, build configuration, generated headers and library outputs.

Prefer a CMake `MODULE` target for the KUA proxy over extending the current hand-written Linux linker command. The target should:
1. Consume the selected editor's exact compile definitions, include directories, compiler ABI options and wx configuration from the matching KiCad build.
2. Use the native module naming and linker semantics: `_eeschema.dll` / `_pcbnew.dll` on Windows; `_eeschema.kiface` / `_pcbnew.kiface` on macOS.
3. Link the proxy's direct GAL references to the matching build's `gal`/KIGAL output—using its Windows import library or macOS dynamic library as appropriate.
4. Set the loader search path/install-name behavior to match that build's runtime layout. Do not copy the Linux `$ORIGIN/../common/gal` RUNPATH logic to Windows or macOS.
5. Embed the exact KiCad source SHA and toolchain/build metadata in the output diagnostics.

This avoids building against one KiCad/wx installation and attempting to load into another. It also avoids inventing per-platform link flags from Linux ELF assumptions.

### Alternative: immutable native developer-kit artifacts

If the native KiCad build is too expensive to repeat in every KUA PR, publish a per-platform developer-kit artifact from a successful full KiCad source build. Key it by the full KiCad source SHA, package/build version, compiler/toolchain identity, architecture, build configuration and wx ABI. It must include the matching:
- KiCad source tree or exact source archive;
- generated headers and `CMakeCache.txt`;
- `compile_commands.json` or exported target metadata;
- editor binaries and original KIFACE modules;
- GAL library plus required import libraries/runtime dependencies;
- build and signing provenance.

The KUA job must reject an artifact with a mismatched source SHA, compiler, architecture, wx version/port, debug/release mode or runtime ABI. Do not treat a nightly package version string alone as proof that the C++ build inputs match.

## 4. Platform-specific build and load checks

| Platform | KIFACE form | Static/load preflight | Runtime and signing checks |
|---|---|---|---|
| Windows | `.dll` | Verify `KIFACE_1` is exported with `dumpbin /EXPORTS` or `llvm-readobj`; inspect `/DEPENDENTS` and `/IMPORTS`; verify the correct wxWidgets and MSVC runtime dependencies. | Load each proxy through the native KiCad process/loader path (`LoadLibraryExW` + `GetProcAddress` semantics); initialize both editors; verify forwarding, diagnostics, graceful close and module restoration. Run an additional build with `KICAD_WIN32_VERIFY_CODESIGN=ON` only if that configuration is part of the target distribution, and sign the proxy with a test/trusted certificate before loading. |
| macOS | `.kiface` | Verify architecture with `lipo -info`; inspect `KIFACE_1` and undefined symbols with `nm`; inspect dependent libraries and install names with `otool -L`; check bundle-relative rpaths. | Place the proxy only in a disposable KiCad.app build/bundle, sign the changed nested code and bundle in dependency order, verify with `codesign --verify --deep --strict`, launch the app and both editors, then verify diagnostics, graceful close and restoration. |
| Linux baseline | `.kiface` | Keep current `nm`/`readelf` checks, source fingerprint and GAL import audit. | Keep Xvfb editor smoke and graceful shutdown. This remains the known-good platform path, not a substitute for the two native gates above. |

### macOS signing

Replacing a KIFACE inside `KiCad.app/Contents/PlugIns` invalidates the bundle's existing signature. For a disposable CI bundle, ad-hoc signing can test local loadability, but it does not restore Developer ID trust or provide notarization. KiCad's pinned `SignMacOS.cmake` explicitly warns that `codesign --deep` is not a suitable signing shortcut and enumerates nested frameworks, dylibs, plug-ins, executables and app bundles in signing order. Follow that upstream pattern, then run strict signature verification. Do not enable hardened runtime with an ad-hoc identity; KiCad's signing function requires a real identity for hardened runtime.

A CI ad-hoc signature is only a build-tree load test. Gatekeeper/distribution acceptance is a separate release-security gate requiring an appropriate Developer ID identity and notarization credentials; do not put those credentials in ordinary PR logs or artifacts.

### Windows signing

The pinned KiCad CMake source defines `KICAD_WIN32_VERIFY_CODESIGN` as an optional build flag defaulting OFF. A default upstream build therefore does not prove that a vendor build with signature verification enabled will accept an unsigned KUA proxy. Keep the two cases distinct: test default loading first, then test code-sign verification only for a distribution configuration that enables it.


### Native MSVC wx metadata exporter — implemented, native-build validation pending

Merged [PR #161](https://github.com/Uhrendoktor/kicad-unstable-api/pull/161) implements the native CMake metadata exporter without changing the existing Linux `wx-config` exporter or the shared build workflow. It runs a CMake probe with the exact pinned KiCad `FindwxWidgets.cmake`, original single-config Ninja generator, compiler/toolchain/vcpkg/search variables and build cache. It exports the same versioned JSON schema consumed by `kua_apply_wx_build_config()`, resolves imported-target configuration mappings where applicable, and validates the selected library/linkage metadata. The Python wrapper compares the probed wx include directories and compile definitions to the matching Eeschema command in `compile_commands.json` and fails closed on a mismatch.

The pinned Windows finder commonly returns concrete `find_library()` paths rather than imported targets; the probe preserves those configured paths instead of synthesizing `-L`/`-l` flags or a fake `wx-config`. Portable fake-finder tests cover imported-target configuration mapping, selected Vcpkg overlay/base-triplet resolution and linkage checks. Shared/static mode comes from explicit `VCPKG_LIBRARY_LINKAGE`, not inferred from `BUILD_SHARED_LIBS` or a triplet name; missing/unknown triplets and contradictory DLL-vs-static evidence fail closed.

The implementation and portable tests passed [exact PR run #51766682863](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51766682863); the change merged as [`8b31c45`](https://github.com/Uhrendoktor/kicad-unstable-api/commit/8b31c452003921ee47de9e3d6009ce1ae8744ea1). **Still outstanding:** run the exporter inside the upstream native Windows LTSC2022/MSVC/vcpkg KiCad build environment and compare exact CMake-selected settings, library linkage, runtime/CRT mode and compile-command metadata before using the JSON for a production KUA module build.

## 5. Minimum live-editor acceptance

For each native platform, the full exact-head gate should fail closed unless all of the following pass:

1. **Provenance:** record the full KiCad source SHA, exact package/build version, compiler ID/version, target architecture, wx version/port, build configuration and C++ ABI settings.
2. **Build:** compile both complete KUA production KIFACE proxy modules and the native smoke extension against that same source/build environment. Adapter-projection tests do not satisfy this step.
3. **Binary audit:** prove the expected KIFACE entry point is exported; direct imports resolve; wx and GAL dependencies match the target runtime; no stale Linux ELF flags or wrong-platform libraries are present.
4. **Load:** launch Eeschema and PCB Editor from the matching native build/bundle with the KUA proxy temporarily installed. Require the extension initialization and `native-ui-ready` diagnostics in both editors.
5. **Behavior:** run the existing value-based window, document, selection, menu, AUI and PropertyGrid smoke cases that are supported by that build. Keep pixel-level GAL rendering, visible/topmost hit-testing and full input pass-through as separate acceptance gates.
6. **Lifecycle:** close both editors through KiCad's normal shutdown path; require `OnKifaceEnd`, stale-handle rejection, cleanup of extension-owned resources and byte/hash-verified restoration of both original KIFACE modules.
7. **Security:** apply the appropriate platform signature checks; report ad-hoc macOS loadability separately from Developer ID/Gatekeeper/notarization acceptance.
8. **Terminal state:** all required checks on the final PR head must be terminal and green. Skipped, cancelled, permission-blocked or adapter-only checks are not production-proxy passes.

A headless test runner may use platform-specific UI automation to trigger startup/shutdown; it must not claim GUI behavior it has not exercised. If a hosted runner cannot supply a compatible GUI/session, use a dedicated native runner or a validated build-tree app harness rather than substituting Linux smoke evidence.

## 6. Current blockers and ownership boundary

- The full native Windows/macOS production-proxy compile/load/runtime-smoke path is not implemented in the KUA build and smoke tools. Root issue #3 remains unchecked for this requirement.
- The native MSVC wx metadata exporter is implemented and merged in PR #161, with portable synthetic finder tests and an adapter/ABI matrix. It has **not** yet been run against the full native KiCad Windows build; treat actual compiler, wx, vcpkg, include, import-library and CRT parity as open until a native Windows job proves it against Eeschema's compile database.
- macOS ad-hoc bundle signing and Windows signature-verification-enabled loading are documented risks, not completed tests.
- The pinned Linux production path is now accepted: PR #149 merged the KiCad `984d9ebb...` / wxWidgets 3.4 repair and KIFACE virtual-forwarding change; exact paired Eeschema/PCB run [#51764848557](https://github.com/Uhrendoktor/kicad-unstable-api/actions/runs/51764848557) passed production proxy builds, live smoke, diagnostics and graceful shutdown. This Linux result does not substitute for the still-open native Windows/MSVC and macOS/AppleClang full production-proxy gates.

**Completion boundary:** this proposal records a falsifiable implementation and acceptance path. It does not mark Windows or macOS production support as implemented.

## 7. Latest upstream master re-verification — `c00f0ef`

**Current KiCad source-mirror master:** `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6` (2026-12-25). This audit does not change the accepted KUA production source pin `984d9ebb915cfca766b15527c391174a8afaab23`. Compared with the preceding source-audit revision `d51e9b12d9b4faa595033c7013ee7b1300b05f2f`, the upstream delta is **five commits / 14 changed paths**. These changes add PCB API collision-check messages/handlers and supporting geometry/tests. They do not change `.gitlab/Windows-CI.yml`, `.gitlab/macOS-CI.yml`, `cmake/FindwxWidgets.cmake`, `cmake/InstallSteps/SignMacOS.cmake`, `common/kiway.cpp`, `eeschema/CMakeLists.txt`, or `common/gal/CMakeLists.txt`.

One target-source change is relevant when using newer upstream source: `pcbnew/CMakeLists.txt` adds `pcbnew/api/api_handler_board_collisions.cpp` to `PCBNEW_CLASS_SRCS`. This expands the PCB editor's compiled source set; it does not change the KIFACE module form, output suffix, or native runner/toolchain contract. A build against current master must compile that source in the selected native environment. The audit is not a build result.

There is also a specific MSVC source-history caveat within the larger post-pin delta. KiCad commit [`d25fdca`](https://github.com/KiCad/kicad-source-mirror/commit/d25fdca5c4fb20501475e7c2564c1023f33c1771), titled *Attempt to fix MSVC build*, adds an explicit `#include <footprint.h>` to `pcbnew/api/footprint_context.cpp`. That commit is **after** the accepted KUA production pin `984d9ebb915cfca766b15527c391174a8afaab23`. Its narrow patch is evidence of an MSVC-specific include-visibility issue in the newer source history, not proof that every build at the older pin fails. A native Windows build at the accepted pin must compile this translation unit and establish the result. Do not silently apply the later source change while claiming that the built editor corresponds to `984d9e`; any source-pin update or compatibility backport must be reflected in the editor binary, KUA proxy build, compile database, and provenance record together.

**Platform conclusion:** the five commits since `d51e9b` do not alter the documented Windows/MSVC/vcpkg or macOS/AppleClang runner/toolchain/signing boundaries. The full native Windows/macOS production-proxy build, binary audit, editor load, live smoke and lifecycle checks remain outstanding. Neither this source comparison nor the post-pin MSVC include change is native platform acceptance evidence.

Reproducible references: [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/d51e9b12d9b4faa595033c7013ee7b1300b05f2f...c00f0efac3309830e4c27f9150dc68a0b7f4dbe6), [current PCB source list](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/CMakeLists.txt), [MSVC include change](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/pcbnew/api/footprint_context.cpp), [Windows CI](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/.gitlab/Windows-CI.yml), [macOS CI](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/.gitlab/macOS-CI.yml), [native wxWidgets finder](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/cmake/FindwxWidgets.cmake), and [macOS signing implementation](https://github.com/KiCad/kicad-source-mirror/blob/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6/cmake/InstallSteps/SignMacOS.cmake).



## 8. Latest upstream master delta since c00f0ef — b720909 (2026-12-26)

The previous platform/build-structure re-verification ended at KiCad source-mirror
master `c00f0efac3309830e4c27f9150dc68a0b7f4dbe6`. Current upstream master is
`b720909b6cf1e733af35e37b4d6fc0b513bb8731`; the accepted KUA production
source/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](https://github.com/KiCad/kicad-source-mirror/compare/c00f0efac3309830e4c27f9150dc68a0b7f4dbe6...b720909b6cf1e733af35e37b4d6fc0b513bb8731)
contains **five commits / eight changed paths**:

- `6215791` skips 3D viewer plugs where no machining exists.
- `e50cb19` adjusts lighting in the Windows 3D model shell-preview handler.
- `2fd7535` changes the PCB Calculator through-hole sizing panel's minimum height
  and generated layout proportions.
- `21e3c0d` removes Barcode from the default PCB editor right toolbar.
- `b720909` preserves every associated item UUID when restoring a DRC exclusion.

The eight changed paths are exactly `3d-viewer/3d_rendering/opengl/create_scene.cpp`,
`pcb_calculator/calculator_panels/panel_pth_size.cpp`,
`pcb_calculator/calculator_panels/panel_pth_size.fbp`,
`pcb_calculator/calculator_panels/panel_pth_size_base.cpp`,
`pcbnew/pcb_marker.cpp`, `pcbnew/toolbars_pcb_editor.cpp`,
`qa/tests/pcbnew/drc/test_drc_unconnected_items_exclusion_loss.cpp`, and
`utils/preview_handlers/kicad_3d_model_preview_handler/kicad_3d_preview_handler.cpp`.
The last file is the Windows 3D model shell-preview handler; its change adds
OpenCascade directional/ambient lighting and does not alter KIFACE loading.

**None of the eight changed paths touches the native Windows/macOS production
proxy build or validation boundary**, including `.gitlab/Windows-CI.yml`,
`.gitlab/macOS-CI.yml`, `eeschema/CMakeLists.txt`, `pcbnew/CMakeLists.txt`,
`common/gal/CMakeLists.txt`, `cmake/FindwxWidgets.cmake`,
`cmake/InstallSteps/SignMacOS.cmake`, `common/kiway.cpp`,
`include/kiway.h`, `include/kiface_base.h`, or KUA's production proxy
builder / native smoke runner. There is no new KIFACE target, module suffix,
Windows runner/toolchain/vcpkg setting, macOS toolchain/signing setting,
wxWidgets exporter contract, compiler/CRT setting, or native editor load path.

The accepted production pin remains `984d9e`; this comparison is not a request
to silently move that pin to `b720909`. The separate post-pin **MSVC include caveat** for `pcbnew/api/footprint_context.cpp`
recorded in section 7 is also outside this eight-path delta. It remains a
separate translation-unit compile check at the accepted pin; this latest
comparison does not supersede that check.

**Disposition:** the five-commit delta does not change the proposed Windows or
macOS production-proxy implementation/acceptance architecture. Full native
Windows/MSVC/vcpkg and macOS/AppleClang proxy compilation, binary audit, editor
load, live smoke and lifecycle acceptance remain outstanding. This is
source-only re-verification; it does not mark either platform as supported and
does not change root issue #3's acceptance state.

## 9. Source evidence

The primary references are pinned so the claims above can be reproduced:

- [KiCad Windows CI](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/.gitlab/Windows-CI.yml) and [KiCad macOS CI](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/.gitlab/macOS-CI.yml): native runners, MSVC/vcpkg, Ninja and macOS toolchain configuration.
- [KiCad top-level CMake](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/CMakeLists.txt): compile database export and platform-specific KIFACE suffix.
- [Eeschema KIFACE target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/eeschema/CMakeLists.txt), [PCB KIFACE target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/pcbnew/CMakeLists.txt), and [shared GAL target](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/gal/CMakeLists.txt).
- [KiCad macOS signing implementation](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/cmake/InstallSteps/SignMacOS.cmake) and [KIFACE code-sign verification gate](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/common/kiway.cpp).
- [KiCad native Windows wxWidgets finder](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/cmake/FindwxWidgets.cmake): the MSVC/vcpkg path uses CMake path/library discovery; the Unix branch queries `wx-config`.
- [KiCad Windows custom vcpkg triplet](https://github.com/KiCad/kicad-source-mirror/blob/984d9ebb915cfca766b15527c391174a8afaab23/tools/custom_vcpkg_triplets/x64-windows.cmake): the pinned overlay triplet includes the upstream standard `x64-windows` triplet. The experimental exporter resolves the selected overlay triplet and any included base triplet, then requires an explicit `VCPKG_LIBRARY_LINKAGE` value of `dynamic` or `static`; unresolved/custom triplets fail closed.
- KUA [native MSVC wx metadata probe](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tools/wx_build_config_probe/CMakeLists.txt), [native MSVC exporter](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tools/export_wx_build_config_native_cmake.py), and [portable probe tests](https://github.com/Uhrendoktor/kicad-unstable-api/blob/main/tests/test_wx_build_config_native_cmake.py), merged in PR #161; portable tests passed, while a real native MSVC/vcpkg editor build remains outstanding.
- KUA [cross-platform workflow](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/.github/workflows/native-loader.yml), [Linux-only proxy builder](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/build_real_kicad_proxy.py), [Linux-only smoke runner](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/smoke_real_kicad.py), [wx metadata exporter](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/tools/export_wx_build_config.py), and [wx CMake consumer](https://github.com/Uhrendoktor/kicad-unstable-api/blob/4f5983b20bd277bf019fb4ca97851f851df68b11/cmake/KuaExtension.cmake).

## Current upstream-master re-verification — `1ed62b5` (2026-12-26)
The previous platform/build-boundary re-audit ended at KiCad source mirror master `b720909b6cf1e733af35e37b4d6fc0b513bb8731`. Current master is `1ed62b5336bb1915348f6e3bf1c2b564a0921b46`; the accepted KUA production/runtime pin remains `984d9ebb915cfca766b15527c391174a8afaab23`.

The exact [upstream comparison](`https://github.com/KiCad/kicad-source-mirror/compare/b720909b6cf1e733af35e37b4d6fc0b513bb8731...1ed62b5336bb1915348f6e3bf1c2b564a0921b46`) contains **18 commits / 37 changed paths**. It changes schematic group editing/move behavior, local history, PADS import, board connectivity and related QA data. It does not change the platform build, toolchain, package, wxWidgets discovery or module-signing files relevant to the Windows/macOS proxy boundary.

None of the changed paths includes `.gitlab/Windows-CI.yml`, `.gitlab/macOS-CI.yml`, the KiCad top-level `CMakeLists.txt`, `cmake/FindwxWidgets.cmake`, `eeschema/CMakeLists.txt`, `pcbnew/CMakeLists.txt`, `common/gal/CMakeLists.txt`, `cmake/InstallSteps/SignMacOS.cmake`, or `common/kiway.cpp`. The new `resources/msw/qa_kiplatform.rc` is a QA resource, not a production KIFACE target or a proxy module-loader/signing change.

The negative source-boundary finding therefore remains unchanged: this upstream interval creates no newly available native Windows/macOS production build route and does not supply production-header compilation, module-load, signing or paired live-editor evidence for KUA. The hosted cross-platform adapter/ABI checks still do not substitute for full native proxy validation on those platforms.

This is source-only re-verification at `1ed62b5). It does not mark Windows or macOS supported, change the accepted production pin, or close root #3's production-validation gate.

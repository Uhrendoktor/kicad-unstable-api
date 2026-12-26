/**
 * @page kua_examples Native extension examples
 *
 * # Native extension examples
 *
 * These projects are buildable examples for the fixed-layout KUA ABI v1. They are intentionally small integration samples, not a complete KiCad plugin framework. Each example owns its plugin behavior and reads or invokes only the KUA capabilities documented for it.
 *
 * ## Example index
 *
 * ### C11 examples
 *
 * | Example | What it demonstrates | Important boundary |
 * |---|---|---|
 * | Minimal capability client | Extension initialization, ABI/capability checks, editor lifecycle callback and native window-class query. | Logs a copied class name; it does not retain KiCad or wxWidgets pointers. |
 * | @ref example_c_action_inventory "Action inventory" | Read-only enumeration of copied native action descriptors in Eeschema and PCB Editor. | Does not execute actions, mutate toolbars or expose `TOOL_ACTION*`. |
 * | @ref example_c_canvas_candidate_inspector "Canvas candidate inspector" | Native canvas pointer-move subscription and unique geometric-candidate query. | A geometric candidate is not guaranteed to be the pixel-visible/topmost item or an authoritative hover identity. |
 * | @ref example_c_graphics_overlay_view "GAL overlay and view" | Draws transient GAL geometry and exercises viewport, camera and coordinate-transform operations in Eeschema and PCB Editor. | Layer visibility changes are opt-in; the sample restores the original camera after its fit/scale demonstration. |
 * | @ref example_c_selection_framing "Selection framing" | A native menu command that frames the union of selected-item bounds using `ui_document_focus_items`. | Changes the editor view only; it does not change selection, document state, sheet or undo history. |
 * | @ref example_c_menu_popup_replace "Menu replacement and popup" | C11 ownership round-trip for `ui_menu_bar_replace` and a detached native popup through `ui_menu_popup`. | Replaces only an extension-created menu, and the popup is a detached KUA-owned root menu. |
 * | @ref example_c_selection_identity_inspector "Selection identity inspector" | Coalesced selection-change observation, copied item/document/sheet identity, document-scoped item-class lookup and bounds. | Snapshot notifications can coalesce changes; identity lookups use copied UUID/path values and expose no native item pointers. |
 * | @ref example_c_schematic_sheet_paths "Schematic sheet paths" | Enumerating native Eeschema sheet-instance paths, including repeated instances sharing a screen. | Returns a current indexed snapshot; indexes are not durable and the example does not switch sheets. |
 * | @ref example_c_window_hierarchy_inspector "Native window hierarchy inspector" | Read-only enumeration of editor top-level windows and their direct children, with copied class names and geometry. | Uses bounded output arrays and does not modify, own or retain native windows. |
 * | @ref example_c_gui_dispatch "GUI-thread dispatch" | Deferred C11 callback delivery through `KUA_DispatchApi.post_to_gui`, with queued-versus-completed diagnostics. | Queue acceptance is not completion; the host does not own `user_data` and may suppress delivery during shutdown. |
 * | @ref example_c_window_controls "Native window controls" | Creates an editor-parented C11 panel, places text/checkbox/choice controls and reads copied values back. | Uses opaque KUA handles and copied UTF-8 data; owns only its child panel and destroys it during cleanup. |
 * | @ref example_c_notebook_pages "Notebook pages" | Creates a native notebook, inserts/appends pages, reads and updates labels/selection, detaches and deletes pages. | Page windows must be direct notebook children; removal preserves the page, while deletion destroys it and invalidates its handle. |
 * | @ref example_c_sizer_layout "Native sizer layout" | Builds a native flex-grid sizer, adds extension-owned controls and attaches/layouts it in an editor-parented panel. | Uses opaque KUA handles and native wxSizer ownership; destroying the panel cleans up the attached sizer tree. |
 * | @ref example_c_property_grid_profile "PropertyGrid profile" | Builds a typed profile with PropertyGrid categories, values, attributes, row insertion/deletion and vetoable changes. | Uses opaque KUA handles and copied UTF-8 data; owns only its rows and event tokens in the native Properties panel. |
 * | @ref example_c_aui_pane_profile "AUI pane profile" | Creates two native dockable panes and demonstrates pane state, docking positions, sizes, flags, serialization, presets, icons and cleanup. | Uses the frame's existing AUI manager; persists no pane state and detaches extension-owned windows before destruction. |
 *
 * The minimal client source is `c/capability_extension.c`; the 14 focused examples are CMake subprojects under `c/`.
 *
 * ### C++ and wxWidgets example
 *
 * Two C++ projects are built with the exact wxWidgets metadata exported from the target KiCad build:
 *
 * - The wxWidgets panel extension demonstrates the borrowed editor parent helper and wxWidgets-owned child dialog/control lifecycle.
 * - @ref example_cpp_selection_window_api "The selection mutators and borrowed-window handle example" demonstrates document-scoped selection mutators and the C++ wxWindow-pointer-to-KUA-handle round-trip.
 *
 * The wxWidgets panel extension resolves a borrowed editor `wxWindow*` from a KUA handle and parents an extension-owned dialog to it. The selection/window API example demonstrates the reverse conversion for an extension-owned child window, together with the document-scoped selection mutators.
 *
 * Both examples leave the editor root borrowed and never destroy it. They do not include KiCad C++ implementation headers or link KiCad implementation libraries. Use the wxWidgets runtime already loaded by KiCad; do not bundle a second copy.
 *
 * ## Build the C11 examples
 *
 * From the repository root:
 *
 * ```sh
 * cmake -S examples/c -B build/examples-c -DCMAKE_BUILD_TYPE=Release
 * cmake --build build/examples-c --config Release --parallel
 * ```
 *
 * This configures the minimal capability client and all 14 C11 example subprojects. Each standalone subproject can also be configured separately; use the build commands in that example's README.
 *
 * CMake copies each source `kua-plugin.toml` into the target's build directory and places the native module under its build-tree `native/extensions/` directory. The manifest uses an extensionless module path; the Python manifest reader adds the current platform suffix. The C projects use `kua_add_extension` and generate their plugin identity header from the copied manifest.
 *
 * ## C++ examples
 *
 * - wxWidgets panel extension — a borrowed-parent lifecycle sample using the C++ wrapper.
 * - @ref example_cpp_selection_window_api "Selection mutators and borrowed-window handle bridge" — demonstrates selection state operations and conversion from an extension-owned wxWindow pointer to a KUA handle.
 *
 * ## Build the C++/wxWidgets example
 *
 * Do not pass hand-picked `wxWidgets_ROOT_DIR`, include or library paths. The CMake project uses `KUA_WX_BUILD_CONFIG`, a machine-local metadata file exported from the exact KiCad build. It records the actual wxWidgets configuration and C++ compiler inputs and rejects mismatches before compiling the extension.
 *
 * First export the metadata:
 *
 * ```sh
 * mkdir -p build
 * python tools/export_wx_build_config.py \
 *   --wx-config "$(command -v wx-config)" \
 *   --cmake-cache /path/to/kicad-build/CMakeCache.txt \
 *   --compile-commands /path/to/kicad-build/compile_commands.json \
 *   --output "$PWD/build/kua-wx-build-config.json"
 * ```
 *
 * The `wx-config` executable, CMake cache and compile database must all describe the same KiCad build and wxWidgets installation. Then configure and build the example:
 *
 * ```sh
 * cmake -S examples/cpp -B build/examples-cpp \
 *   -DKUA_WX_BUILD_CONFIG="$PWD/build/kua-wx-build-config.json"
 * cmake --build build/examples-cpp --target kua_cpp_wxwidgets_example kua_cpp_selection_window_api \
 *   --config Release --parallel
 * ```
 *
 * See the native extension developer guide for the exported metadata contract and the cross-platform production validation status for platform-specific production-build gaps. If a target toolchain does not provide a matching `wx-config` and compiler/build metadata, do not replace the missing evidence with arbitrary include/library paths.
 *
 * ## Install and exercise
 *
 * The build produces a native module and manifest beneath its build directory. Install the pair through the normal KUA plugin deployment flow beside the matching proxy. Start the same KiCad build used to compile the module and inspect the KiCad log for the example's output.
 *
 * Use a disposable KiCad installation while testing. Do not copy an example over KiCad's original KIFACE modules or bundle another wxWidgets runtime. Examples that call Eeschema-only capabilities report their unavailability in PCB Editor rather than guessing another editor's state.
 *
 * ## Validation scope
 *
 * The standard CI compiles the C11 examples and checks the C++/wxWidgets example against the selected build configuration before live-editor smoke. A successful example compile proves the source/build contract, not every behavior described by the sample. Consult the linked capability documentation and exact-source validation history for runtime acceptance; do not infer native action dispatch, exact topmost hit-testing, sheet switching, undoable move handoff or other explicitly unimplemented operations from these examples.
 *
 *
 * ## Walkthrough pages
 *
 * Each linked page describes the behavior demonstrated by the sample and its important limits. These pages are included in the generated site navigation.
 *
 * ### C11 walkthroughs
 *
 * - @ref example_c_action_inventory "Action inventory"
 * - @ref example_c_canvas_candidate_inspector "Canvas candidate inspector"
 * - @ref example_c_graphics_overlay_view "Graphics overlay and view"
 * - @ref example_c_selection_framing "Selection framing"
 * - @ref example_c_menu_popup_replace "Menu replacement and popup"
 * - @ref example_c_selection_identity_inspector "Selection identity inspector"
 * - @ref example_c_schematic_sheet_paths "Schematic sheet paths"
 * - @ref example_c_window_hierarchy_inspector "Window hierarchy inspector"
 * - @ref example_c_gui_dispatch "GUI-thread dispatch"
 * - @ref example_c_window_controls "Window controls"
 * - @ref example_c_notebook_pages "Notebook pages"
 * - @ref example_c_sizer_layout "Sizer layout"
 * - @ref example_c_property_grid_profile "PropertyGrid profile"
 * - @ref example_c_aui_pane_profile "AUI pane profile"
 *
 * ### C++ and wxWidgets
 *
 * - @ref example_cpp_selection_window_api "Selection and borrowed-window API"
 *
 * @example examples/c/capability_extension.c
 */

/**
 * @file capability_extension.c
 * @brief Minimal C11 client using the fixed-layout KUA capability ABI v1.
 *
 * Build this example with examples/c/CMakeLists.txt.
 */

#include <kicad_unstable_api/plugin_metadata.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

static const KUA_HostApi* g_host;

/**
 * @brief Validate and retain the host capabilities required by this example.
 *
 * @param host Process-lifetime host descriptor supplied by KUA. The pointer
 * remains valid until process teardown.
 *
 * @return Nonzero to accept the extension; zero to reject it.
 *
 * @example examples/c/capability_extension.c
 */
static int32_t initialize(const KUA_HostApi* host)
{
    if (host == NULL || host->abi_version != KUA_EXTENSION_ABI_V1 || host->core == NULL || host->core->log == NULL ||
        host->windows == NULL || host->windows->ui_window_get_class_name == NULL || host->editor == NULL ||
        host->editor->ui_board_get_item_counts == NULL)
        return 0;

    g_host = host;
    return 1;
}

/**
 * @brief Log copied editor-window and PCB board information reported by KUA.
 *
 * @param context Callback-scoped editor identity and borrowed KUA root-window
 * handle. No KiCad native object pointers are exposed in this structure.
 *
 * @return No value. The callback runs synchronously on the GUI thread.
 *
 * @example examples/c/capability_extension.c
 */
static void on_editor_window_created(const KUA_EditorContext* context)
{
    char class_name[128];

    if (g_host == NULL || context == NULL || context->editor_window == 0)
        return;

    const int32_t class_result =
        g_host->windows->ui_window_get_class_name(context->editor_window, class_name, (uint32_t)sizeof(class_name));

    if (class_result > 0)
        g_host->core->log(1, class_name);

    if (context->editor_kind == KUA_EDITOR_PCB) {
        uint64_t footprint_count = 0;
        uint64_t track_item_count = 0;
        uint64_t drawing_count = 0;
        uint64_t zone_count = 0;
        char message[192];

        const int32_t count_result = g_host->editor->ui_board_get_item_counts(
            context->editor_window, &footprint_count, &track_item_count, &drawing_count, &zone_count);

        if (count_result != 1) {
            g_host->core->log(2, "capability example: could not read PCB board item counts");
            return;
        }

        (void)snprintf(message, sizeof(message),
                       "PCB board items: footprints=%llu track_items=%llu drawings=%llu zones=%llu",
                       (unsigned long long)footprint_count, (unsigned long long)track_item_count,
                       (unsigned long long)drawing_count, (unsigned long long)zone_count);
        g_host->core->log(1, message);
    }
}

KUA_DEFINE_PLUGIN_WITH_INIT(initialize, on_editor_window_created, 0, 0);

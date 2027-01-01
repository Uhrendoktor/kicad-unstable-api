#pragma once
/**
 * @file schematic_tools.h
 * @brief Optional Eeschema tools negotiated separately from the fixed ABI v1 host descriptor.
 *
 * Export KUA_BindSchematicToolsV1 with C linkage and KUA_EXTENSION_EXPORT
 * to accept these operations after successful initialization, before the
 * first editor callback. An older host, PCB Editor or a stock KIFACE never
 * calls the export. Keep the table with the supplied host, on the GUI thread
 * only, until shutdown. All handles are borrowed, all strings are UTF-8.
 * @example tests/native/test_kua_editor_client.cpp
 */
#include <kicad_unstable_api/extension_api.h>

/** @brief A query never changes the active library symbol. */
#define KUA_SYMBOL_QUERY 0
/** @brief Save all buffered edits in the specified library, after user consent. */
#define KUA_SYMBOL_SAVE_LIBRARY 1
/** @brief Revert the exact active symbol using KiCad's confirmation dialog. */
#define KUA_SYMBOL_REVERT 2

/** @brief Optional, immutable operations provided by the matching KUA Eeschema proxy. */
typedef struct KUA_SchematicToolsV1
{
    /**
     * @brief Hand one file-backed symbol to KiCad's interactive placement tool.
     * @param frame Primary Eeschema token.
     * @param document Expected root UUID.
     * @param sheet Expected full active sheet instance path.
     * @param library Configured project library nickname.
     * @param symbol Exact symbol name.
     * @param file Absolute expected library path.
     * @return 1 if handed to the native tool, 0 if rejected. This is not a commit.
     * KiCad owns cursor tracking, snap, annotation, cancellation and undo.
     */
    int32_t (*place_symbol)(uint64_t frame, const char* document, const char* sheet, const char* library,
                            const char* symbol, const char* file);

    /**
     * @brief Select a symbol with KiCad's point selection, filtering and ambiguity menu.
     * @param frame Primary Eeschema token.
     * @param document Expected root UUID.
     * @param sheet Expected full active sheet instance path.
     * @param x World X coordinate in internal units.
     * @param y World Y coordinate in internal units.
     * @return 1 for a single selected symbol, 0 for no hit, -1 if unavailable, busy, cancelled or ambiguous.
     * Only use selection data after success. This operation may replace the current selection.
     */
    int32_t (*select_symbol_at)(uint64_t frame, const char* document, const char* sheet, double x, double y);

    /**
     * @brief Query, save or revert the exact active file-backed library symbol.
     * @param player Symbol Editor token returned when opening the item.
     * @param library Expected nickname.
     * @param symbol Expected active library symbol.
     * @param file Absolute expected catalog path.
     * @param operation KUA_SYMBOL_QUERY, KUA_SYMBOL_SAVE_LIBRARY or KUA_SYMBOL_REVERT.
     * @return 1 for a clean symbol, 2 for unsaved changes, 0 for an error or mismatched target.
     * Saving includes other edits in this library. Refresh the disk baseline before publishing.
     */
    int32_t (*symbol_editor)(uint64_t player, const char* library, const char* symbol, const char* file,
                             int32_t operation);
} KUA_SchematicToolsV1;

/** @brief Optional extension export, invoked only for a host with native schematic tools. */
typedef void (*KUA_BindSchematicToolsFnV1)(const KUA_HostApi* host, const KUA_SchematicToolsV1* tools);

/** @brief Optional GUI-thread-only integration points in the matched Eeschema build.
 * @details Export KUA_BindSchematicUiV1 to receive the immutable table with
 * its host. All returned window tokens are borrowed and expire on destruction
 * or editor reset. Do not retain native pointers across callbacks.
 */
typedef struct KUA_SchematicUiV1
{
    /** @brief Get the real Symbol Properties notebook and its precise symbol UUID.
     * @param frame Primary Eeschema frame token.
     * @param uuid Output for the canonical UUID, including a terminating NUL.
     * @param capacity Available bytes, at least 37.
     * @return Borrowed notebook token or zero. Identity comes from the dialog
     * constructor, including when E edits a hovered but unselected symbol.
     */
    uint64_t (*symbol_properties)(uint64_t frame, char* uuid, uint32_t capacity);

    /** @brief Find the Preferences menu containing KiCad's library table actions.
     * @param frame Primary Eeschema frame token.
     * @param manager Zero for Eeschema, one for its project manager.
     * @param anchor Output native menu item ID for the design-block library table.
     * @return Borrowed menu bar window token or zero when absent.
     * Re-resolve after menu rebuilds. Remove only items owned by the extension.
     */
    uint64_t (*library_preferences)(uint64_t frame, int32_t manager, int32_t* anchor);
} KUA_SchematicUiV1;

/** @brief Optional extension export called after native initialization. */
typedef void (*KUA_BindSchematicUiFnV1)(const KUA_HostApi* host, const KUA_SchematicUiV1* ui);

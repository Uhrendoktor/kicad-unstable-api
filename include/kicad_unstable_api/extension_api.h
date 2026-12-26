/**
 * @mainpage KUA native extension API
 *
 * @brief An in-process, versioned C capability ABI for KiCad native extensions.
 *
 * KUA loads native extension modules into the KiCad process through its
 * experimental KIFACE proxy. Extensions use the C ABI for KiCad functionality
 * and may use the wxWidgets runtime already loaded by KiCad for extension-owned
 * UI. KUA does not expose KiCad C++ implementation classes as a stable ABI and
 * is not an out-of-process IPC/RPC server or client.
 *
 * @section kua_main_start Start here
 *
 * 1. Read the @ref KUA_HostApi descriptor and its linked capability tables.
 * 2. Implement the @ref KUA_ExtensionApi entry point using
 *    @ref KUA_DEFINE_PLUGIN or @ref KUA_DEFINE_PLUGIN_WITH_INIT.
 * 3. Use @ref kua::borrowed_wx_window when a C++ extension needs a borrowed
 *    editor parent window for plugin-owned wxWidgets UI.
 * 4. Study the buildable examples under the Examples navigation.
 *
 * @section kua_main_api API map
 *
 * The @ref KUA_HostApi descriptor points to eight immutable capability tables:
 * @ref KUA_CoreApi, @ref KUA_DispatchApi, @ref KUA_EditorApi,
 * @ref KUA_WindowsApi, @ref KUA_MenusApi, @ref KUA_DockingApi,
 * @ref KUA_PropertiesApi and @ref KUA_GraphicsApi. Each table documents its
 * purpose, members and exact operation contracts. The @ref kua_public_api
 * group provides the top-level overview; the @ref kua_capabilities group
 * links the capability families together.
 *
 * @section kua_main_contract Contract and lifetime
 *
 * All public structures have a fixed ABI v1 layout. The host owns the
 * capability tables and keeps their pointers valid for the loaded process
 * lifetime. Opaque handles are owner-scoped and must not be interpreted as
 * native pointers. Each callback, operation and member describes its exact
 * thread, ownership, return-value and lifetime requirements. Do not treat
 * every nonzero integer as generic success: counts, indexes, Boolean results,
 * status values and required UTF-8 byte lengths are operation-specific.
 *
 * @section kua_main_build Build compatibility
 *
 * KIFACE, KiCad C++ object layouts and wxWidgets internals are not stable ABIs.
 * Build the proxy and extension against the exact KiCad source/build and
 * wxWidgets binary configuration used by the target installation. Validate
 * changes in a disposable KiCad installation or build tree. The experimental
 * proxy replaces installed KIFACE modules and must be treated as reversible.
 *
 * @section kua_main_navigation Browse
 *
 * Doxygen generates the type index, per-type member summaries, all-member
 * index, capability groups, header references, collaboration diagrams and
 * symbol search from the comments beside declarations. There is no separate
 * hand-maintained API signature or member reference.
 */

/**
 * @page kua_behavior_contract Operation, ownership and threading contract
 *
 * @brief Normative rules shared by the KUA v1 capability tables.
 *
 * @section kua_threading GUI-thread rules
 *
 * Except for core logging and GUI work submission, native UI/editor operations
 * are GUI-thread-only. Call them from an editor lifecycle callback or from work
 * queued with KUA_DispatchApi::post_to_gui. A queued callback is not invoked
 * inline. A successful queue result means accepted for delivery, not completed.
 * The host may suppress a queued callback after GUI dispatch is disabled during
 * shutdown; the host does not copy or own the extension's user_data.
 *
 * @section kua_handles Opaque handles and ownership
 *
 * Handles are opaque uint64_t tokens, not pointers. Zero is generally invalid,
 * but the precise result is operation-specific. Handles are scoped to their
 * owning editor/window. Native destruction invalidates affected handles and
 * subscriptions. Do not retain or use a handle after its owner is destroyed or
 * from another editor context. Borrowed native objects are never owned by the
 * extension and must not be deleted.
 *
 * @section kua_strings UTF-8 and callback data
 *
 * Input C strings are UTF-8 and are read only for the duration of the call.
 * Callback-provided string pointers are callback-scoped; copy them before
 * returning. Output functions document whether they return the required UTF-8
 * byte length excluding NUL or a status such as 1/-1, whether NULL with zero
 * capacity is a valid length query, and whether a supplied buffer is truncated.
 *
 * @section kua_results Operation-specific results
 *
 * ABI v1 does not define one universal int32_t success convention. Do not cast
 * every integer result to Boolean and do not assume every nonzero value means
 * success. Common patterns are:
 *
 * - Status operations commonly return 1 for an applied native operation, 0
 *   when a valid request is not applied (for example an absent item or native
 *   veto), and -1 for invalid arguments, stale/wrong-type handles or wrong
 *   thread. The member contract defines exceptions.
 * - Boolean queries commonly return 1 for true, 0 for false, and -1 for an
 *   invalid handle or unsupported type.
 * - Count/index queries return a count or zero-based index; negative results
 *   represent an invalid query or missing selection where documented.
 * - Handle-producing functions return a nonzero opaque handle on success and
 *   0 on failure.
 * - String/output functions return either required byte length or a
 *   documented status. Each member describes its exact buffer contract.
 * - Void notifications return no value.
 *
 * @section kua_exceptions Exception containment
 *
 * Exceptions thrown by KUA_GetExtension or an extension lifecycle callback are
 * caught by the host and logged. An entry-point exception rejects the module;
 * void notifications are contained; value-returning callbacks receive a
 * value-initialized fallback (zero for integer values, NULL for pointers).
 * A throwing initializer rejects the extension, and a throwing PropertyGrid
 * pre-change callback vetoes the edit.
 *
 * @section kua_compatibility Experimental compatibility boundary
 *
 * KUA is a research prototype, not a stable KiCad C++ ABI, a public KiCad SDK,
 * or an external IPC/RPC interface. KIFACE, KiCad C++ object layouts and
 * wxWidgets internals can change between builds. Build against the exact
 * KiCad source/build and wxWidgets binary configuration used by the target
 * installation. Portable adapter/ABI CI does not prove a complete production
 * proxy build and load inside every platform's KiCad installation.
 *
 * @see KUA_HostApi
 * @see KUA_ExtensionApi
 */

/**
 * @file extension_api.h
 * @brief Fixed-layout C ABI v1 for KUA native extensions.
 *
 * @details The documented field order and operation contracts are the ABI
 * source of truth for native extension modules. All editor-facing operations
 * are represented through opaque handles and owner-scoped capability tables.
 */

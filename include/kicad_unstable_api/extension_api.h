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
 * @file extension_api.h
 * @brief Fixed-layout C ABI v1 for KUA native extensions.


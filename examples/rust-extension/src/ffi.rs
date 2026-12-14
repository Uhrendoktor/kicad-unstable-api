use core::ffi::c_char;
use core::mem::size_of;
use core::ptr;
use std::panic::{AssertUnwindSafe, catch_unwind};

use crate::extension;

const KUA_EXTENSION_ABI_V1: u32 = 1;

// These marker structs make the callback signatures type-safe inside Rust.
// The host-owned objects are intentionally opaque and are never dereferenced
// or copied by this proof of concept.
#[repr(C)]
pub struct KuaHostApi {
    pub abi_version: u32,
    pub struct_size: u32,
}

#[allow(dead_code)]
#[repr(C)]
pub struct KuaEditorContext {
    _opaque: u8,
}

#[repr(C)]
pub struct KuaExtensionApi {
    pub abi_version: u32,
    pub struct_size: u32,
    pub extension_id: *const c_char,
    pub initialize: extern "C" fn(*const KuaHostApi) -> i32,
    pub on_editor_window_created: Option<extern "C" fn(*const KuaEditorContext)>,
    pub on_editor_reset: Option<extern "C" fn(u32)>,
    pub shutdown: Option<extern "C" fn()>,
}

// SAFETY: the descriptor is immutable, its string points to a static C string,
// and every function pointer refers to immutable code in this loaded module.
unsafe impl Sync for KuaExtensionApi {}

static EXTENSION_API: KuaExtensionApi = KuaExtensionApi {
    abi_version: KUA_EXTENSION_ABI_V1,
    struct_size: size_of::<KuaExtensionApi>() as u32,
    extension_id: c"org.example.kua-rust-extension-poc".as_ptr(),
    initialize,
    on_editor_window_created: Some(on_editor_window_created),
    on_editor_reset: Some(on_editor_reset),
    shutdown: Some(shutdown),
};

extern "C" fn initialize(host: *const KuaHostApi) -> i32 {
    if host.is_null() {
        return 0;
    }

    // SAFETY: KUA calls this entrypoint with a live host table. The first two
    // fixed-width fields are the stable version/size prefix of KUA_HostApi.
    let host = unsafe { &*host };
    if host.abi_version != KUA_EXTENSION_ABI_V1 || host.struct_size < size_of::<KuaHostApi>() as u32
    {
        return 0;
    }

    catch_unwind(AssertUnwindSafe(extension::initialize)).unwrap_or(0)
}

extern "C" fn on_editor_window_created(context: *const KuaEditorContext) {
    let _ = catch_unwind(AssertUnwindSafe(|| {
        extension::on_editor_window_created(context)
    }));
}

extern "C" fn on_editor_reset(editor_kind: u32) {
    let _ = catch_unwind(AssertUnwindSafe(|| extension::on_editor_reset(editor_kind)));
}

extern "C" fn shutdown() {
    let _ = catch_unwind(AssertUnwindSafe(extension::shutdown));
}

#[unsafe(no_mangle)]
pub extern "C" fn KUA_GetExtension(requested_abi: u32) -> *const KuaExtensionApi {
    if requested_abi == KUA_EXTENSION_ABI_V1 {
        &EXTENSION_API
    } else {
        ptr::null()
    }
}

// These diagnostic exports are specific to this integration fixture. They are
// not part of KUA_HostApi or the public extension ABI.
#[unsafe(no_mangle)]
pub extern "C" fn kua_rust_poc_editor_window_created_count() -> u32 {
    extension::editor_window_created_count()
}

#[unsafe(no_mangle)]
pub extern "C" fn kua_rust_poc_editor_reset_count() -> u32 {
    extension::editor_reset_count()
}

#[unsafe(no_mangle)]
pub extern "C" fn kua_rust_poc_panic_was_contained() -> u32 {
    extension::panic_was_contained()
}

#[unsafe(no_mangle)]
pub extern "C" fn kua_rust_poc_shutdown_count() -> u32 {
    extension::shutdown_count()
}

//! Rust-authored definitions for the KUA C-compatible dynamic-module ABI.
//!
//! Only stable C-layout types cross the module boundary. Rust-owned strings,
//! vectors, references, trait objects and Rust-ABI function pointers stay out.

#![no_std]
#![allow(non_camel_case_types)]

use core::ffi::{c_char, c_void};

/// Current extension descriptor ABI version.
pub const KUA_EXTENSION_ABI_V1: u32 = 1;

/// Opaque host function table. Its concrete layout is private to the host.
#[repr(C)]
pub struct KUA_HostApi {
    _opaque: [u8; 0],
}

/// Opaque editor context snapshot passed to lifecycle callbacks.
#[repr(C)]
pub struct KUA_EditorContext {
    _opaque: [u8; 0],
}

/// Extension lifecycle descriptor. Pointers refer to static extension storage.
#[repr(C)]
pub struct KUA_ExtensionApi {
    pub abi_version: u32,
    pub struct_size: u32,
    pub extension_id: *const c_char,
    pub initialize: Option<unsafe extern "C" fn(host: *const KUA_HostApi) -> i32>,
    pub on_editor_window_created: Option<unsafe extern "C" fn(context: *const KUA_EditorContext)>,
    pub on_editor_reset: Option<unsafe extern "C" fn(editor_kind: u32)>,
    pub shutdown: Option<unsafe extern "C" fn()>,
}

// The descriptor is immutable static metadata pointing only to static strings/code.
unsafe impl Sync for KUA_ExtensionApi {}
unsafe impl Send for KUA_ExtensionApi {}

/// Function-pointer type of the required KUA_GetExtension symbol.
pub type KUA_GetExtensionApi =
    unsafe extern "C" fn(requested_abi: u32) -> *const KUA_ExtensionApi;

/// Private view of the host table prefix consumed by the safe SDK.
#[repr(C)]
pub struct KUA_HostApiV1Prefix {
    pub abi_version: u32,
    pub struct_size: u32,
    pub host_build_tag: *const c_char,
    pub editor_kind: u32,
    pub user_data: *mut c_void,
    pub log: Option<unsafe extern "C" fn(level: i32, message: *const c_char)>,
}

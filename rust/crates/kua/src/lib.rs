//! Safe Rust SDK for KUA extensions.
//!
//! Extension authors implement Extension and invoke export_extension!.
//! Their crate can use #![deny(unsafe_code)].

#![deny(unsafe_code)]

use core::marker::PhantomData;
use std::ffi::CString;
use std::rc::Rc;

#[doc(hidden)]
pub use kua_abi as __abi;
pub use kua_abi::KUA_EXTENSION_ABI_V1;

/// Error returned by a safe KUA host operation.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Error {
    CapabilityUnavailable,
    InteriorNul,
    HostRejected,
}

/// Severity for messages written to the host log.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum LogLevel {
    Debug = 0,
    Info = 1,
    Warning = 2,
    Error = 3,
}

/// Borrowed access to the host API for the duration of a callback.
/// This type is !Send and !Sync because host operations are GUI-thread-bound.
pub struct Host<'callback> {
    raw: core::ptr::NonNull<kua_abi::KUA_HostApi>,
    _callback: PhantomData<&'callback kua_abi::KUA_HostApi>,
    _thread_bound: PhantomData<Rc<()>>,
}

#[allow(unsafe_code)]
impl Host<'_> {
    /// Write a UTF-8 diagnostic message to the host log.
    pub fn log(&self, level: LogLevel, message: &str) -> Result<(), Error> {
        let message = CString::new(message).map_err(|_| Error::InteriorNul)?;
        // SAFETY: Host is only constructed by the ABI trampoline after checking
        // the host table prefix size. The host owns the table for this callback.
        // The temporary C string remains alive until the call returns.
        unsafe {
            let prefix = self.raw.as_ptr().cast::<kua_abi::KUA_HostApiV1Prefix>();
            let log = (*prefix).log.ok_or(Error::CapabilityUnavailable)?;
            log(level as i32, message.as_ptr());
        }
        Ok(())
    }
}

/// Implement this trait to create a KUA extension.
pub trait Extension: Default + 'static {
    /// Stable extension identifier used in host diagnostics.
    const ID: &'static str;

    /// Called once after the host validates the extension descriptor.
    fn initialize(&self, host: &Host<'_>) -> Result<(), Error>;

    /// Called during host shutdown after normal callbacks are disabled.
    fn shutdown(&self) {}
}

/// Export the KUA C ABI entry point for an Extension implementation.
/// The macro creates a static descriptor and panic-contained C ABI trampolines.
#[macro_export]
macro_rules! export_extension {
    ($extension:ty) => {
        #[allow(unsafe_code)]
        mod __kua_generated_extension_entry {
            use super::*;
            use std::cell::RefCell;
            use std::ffi::CString;
            use std::panic::{AssertUnwindSafe, catch_unwind};
            use std::sync::OnceLock;

            thread_local! {
                static INSTANCE: RefCell<Option<$extension>> = const { RefCell::new(None) };
            }
            static EXTENSION_ID: OnceLock<CString> = OnceLock::new();
            static API: OnceLock<$crate::__abi::KUA_ExtensionApi> = OnceLock::new();

            unsafe extern "C" fn initialize(host: *const $crate::__abi::KUA_HostApi) -> i32 {
                catch_unwind(AssertUnwindSafe(|| {
                    let host = unsafe {
                        if host.is_null() {
                            Err(())
                        } else {
                            $crate::__private::host_from_raw(&*host)
                        }
                    };
                    let Ok(host) = host else {
                        return 0;
                    };
                    INSTANCE.with(|slot| {
                        let Ok(mut slot) = slot.try_borrow_mut() else {
                            return 0;
                        };
                        if slot.is_none() {
                            *slot = Some(<$extension>::default());
                        }
                        match slot
                            .as_ref()
                            .expect("extension instance was initialized")
                            .initialize(&host)
                        {
                            Ok(()) => 1,
                            Err(_) => {
                                *slot = None;
                                0
                            }
                        }
                    })
                }))
                .unwrap_or(0)
            }

            unsafe extern "C" fn shutdown() {
                let _ = catch_unwind(AssertUnwindSafe(|| {
                    INSTANCE.with(|slot| {
                        if let Ok(mut slot) = slot.try_borrow_mut() {
                            if let Some(extension) = slot.as_ref() {
                                extension.shutdown();
                            }
                            *slot = None;
                        }
                    });
                }));
            }

            #[unsafe(no_mangle)]
            pub extern "C" fn KUA_GetExtension(
                requested_abi: u32,
            ) -> *const $crate::__abi::KUA_ExtensionApi {
                if requested_abi != $crate::__abi::KUA_EXTENSION_ABI_V1 {
                    return core::ptr::null();
                }
                catch_unwind(AssertUnwindSafe(|| {
                    let id = EXTENSION_ID.get_or_init(|| {
                        CString::new(<$extension as $crate::Extension>::ID)
                            .expect("extension ID must not contain NUL")
                    });
                    let api = API.get_or_init(|| $crate::__abi::KUA_ExtensionApi {
                        abi_version: $crate::__abi::KUA_EXTENSION_ABI_V1,
                        struct_size: core::mem::size_of::<$crate::__abi::KUA_ExtensionApi>() as u32,
                        extension_id: id.as_ptr(),
                        initialize: Some(initialize),
                        on_editor_window_created: None,
                        on_editor_reset: None,
                        shutdown: Some(shutdown),
                    });
                    api as *const $crate::__abi::KUA_ExtensionApi
                }))
                .unwrap_or(core::ptr::null())
            }
        }
    };
}

#[doc(hidden)]
pub mod __private {
    use super::{Host, PhantomData, Rc};
    use core::ptr::NonNull;

    /// Construct Host only from the host-owned initialize callback argument.
    ///
    /// # Safety
    /// raw must point to a readable host API prefix for the callback duration.
    #[allow(unsafe_code)]
    pub unsafe fn host_from_raw<'callback>(
        raw: &'callback kua_abi::KUA_HostApi,
    ) -> Result<Host<'callback>, ()> {
        // SAFETY: The caller guarantees that the host prefix is readable.
        let prefix = unsafe {
            &*(raw as *const kua_abi::KUA_HostApi).cast::<kua_abi::KUA_HostApiV1Prefix>()
        };
        if prefix.abi_version != kua_abi::KUA_EXTENSION_ABI_V1
            || (prefix.struct_size as usize) < core::mem::size_of::<kua_abi::KUA_HostApiV1Prefix>()
        {
            return Err(());
        }
        let raw = NonNull::from(raw);
        Ok(Host {
            raw,
            _callback: PhantomData,
            _thread_bound: PhantomData::<Rc<()>>,
        })
    }
}

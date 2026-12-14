use std::panic::{catch_unwind, AssertUnwindSafe};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};

use crate::ffi::{KuaEditorContext, KuaHostApi};

static INITIALIZED: AtomicBool = AtomicBool::new(false);
static EDITOR_WINDOW_CREATED_COUNT: AtomicU32 = AtomicU32::new(0);
static EDITOR_RESET_COUNT: AtomicU32 = AtomicU32::new(0);
static PANIC_CONTAINED: AtomicBool = AtomicBool::new(false);
static SHUTDOWN_COUNT: AtomicU32 = AtomicU32::new(0);

pub(crate) fn initialize(host: *const KuaHostApi) -> i32 {
    if host.is_null() {
        return 0;
    }

    INITIALIZED.store(true, Ordering::Release);
    1
}

pub(crate) fn on_editor_window_created(context: *const KuaEditorContext) {
    if !INITIALIZED.load(Ordering::Acquire) || context.is_null() {
        return;
    }

    EDITOR_WINDOW_CREATED_COUNT.fetch_add(1, Ordering::Relaxed);
}

pub(crate) fn on_editor_reset(editor_kind: u32) {
    if !INITIALIZED.load(Ordering::Acquire) {
        return;
    }

    // The sentinel editor kind deliberately panics so the integration test can
    // prove that no Rust unwind escapes the extern "C" callback boundary.
    let outcome = catch_unwind(AssertUnwindSafe(|| {
        EDITOR_RESET_COUNT.fetch_add(1, Ordering::Relaxed);
        if editor_kind == u32::MAX {
            panic!("intentional panic from the Rust extension proof of concept");
        }
    }));

    if outcome.is_err() {
        PANIC_CONTAINED.store(true, Ordering::Release);
    }
}

pub(crate) fn shutdown() {
    if INITIALIZED.swap(false, Ordering::AcqRel) {
        SHUTDOWN_COUNT.fetch_add(1, Ordering::Relaxed);
    }
}

pub(crate) fn editor_window_created_count() -> u32 {
    EDITOR_WINDOW_CREATED_COUNT.load(Ordering::Acquire)
}

pub(crate) fn editor_reset_count() -> u32 {
    EDITOR_RESET_COUNT.load(Ordering::Acquire)
}

pub(crate) fn panic_was_contained() -> u32 {
    u32::from(PANIC_CONTAINED.load(Ordering::Acquire))
}

pub(crate) fn shutdown_count() -> u32 {
    SHUTDOWN_COUNT.load(Ordering::Acquire)
}

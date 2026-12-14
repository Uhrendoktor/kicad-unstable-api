#![deny(unsafe_code)]

// Extension behavior stays in this safe module. The small private FFI module
// is the only place allowed to define exported ABI symbols and raw C layouts.
mod extension;

#[allow(unsafe_code)]
mod ffi;

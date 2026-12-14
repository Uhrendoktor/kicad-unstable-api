# Rust extension ABI prototype

This workspace is the first vertical slice of the Rust-only extension direction.

- crates/kua-abi is the canonical Rust source for the extension descriptor ABI.
- crates/kua is the safe extension-author SDK. Raw FFI is private to its implementation and generated entrypoint macro.
- examples/rust-smoke-extension builds a native cdylib that exports KUA_GetExtension.
- crates/kua-abi/cbindgen.toml generates the C-compatible header intended for the C++ host. The current runtime still includes the legacy header until the complete host table is migrated.

Build the Rust module:

    cargo build --manifest-path rust/Cargo.toml --release -p kua-rust-smoke-extension

Generate the C header (requires cbindgen 0.29.2):

    cargo install cbindgen --version 0.29.2 --locked
    cbindgen --config rust/crates/kua-abi/cbindgen.toml --crate kua-abi --output target/kua_rust_abi.h rust/crates/kua-abi

The generated header is a build artifact. Do not edit or commit a second hand-maintained ABI declaration.

## Safety boundary

Extension authors implement kua::Extension and call kua::export_extension!. Their crate can use #![deny(unsafe_code)]. The SDK owns unsafe host-table access, C string conversion, the exported symbol and panic containment.

The current host runtime still consumes the legacy full KUA_HostApi declaration. This prototype makes the extension lifecycle descriptor Rust-authored first; the complete host function table must be migrated into kua-abi before the generated header replaces include/kicad_unstable_api/extension_api.h. The KIFACE proxy remains C++ because KiCad exposes it as a C++ virtual interface.

This is an incremental migration boundary, not yet a replacement for the existing C ABI header or current C++ smoke extension.

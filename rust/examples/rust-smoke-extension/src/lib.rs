#![deny(unsafe_code)]

use kua::{Error, Extension, Host, LogLevel};

#[derive(Default)]
struct SmokeExtension;

impl Extension for SmokeExtension {
    const ID: &'static str = "org.kicad.kua.rust-smoke";

    fn initialize(&self, host: &Host<'_>) -> Result<(), Error> {
        host.log(LogLevel::Info, "Rust cdylib extension initialized")
    }

    fn shutdown(&self) {}
}

kua::export_extension!(SmokeExtension);

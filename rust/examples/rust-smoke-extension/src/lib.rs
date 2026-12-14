#![deny(unsafe_code)]

use kua::{Error, Extension, Host, LogLevel};
use std::cell::Cell;
use std::rc::Rc;

#[derive(Default)]
struct SmokeExtension {
    initialized: Rc<Cell<bool>>,
}

impl Extension for SmokeExtension {
    const ID: &'static str = "org.kicad.kua.rust-smoke";

    fn initialize(&self, host: &Host<'_>) -> Result<(), Error> {
        self.initialized.set(true);
        host.log(LogLevel::Info, "Rust cdylib extension initialized")
    }

    fn shutdown(&self) {}
}

kua::export_extension!(SmokeExtension);

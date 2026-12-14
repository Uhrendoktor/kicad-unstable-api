from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from kicad_unstable_api._plugin_types import PluginInstallError
from kicad_unstable_api._plugin_worker import _read_request


class DeferredRequestEnvelopeTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.request_path = Path(self.temp.name) / "request.json"

    def tearDown(self) -> None:
        self.temp.cleanup()

    def test_rejects_boolean_schema_version(self) -> None:
        self.request_path.write_text('{"schema": true}', encoding="utf-8")

        with self.assertRaises(PluginInstallError):
            _read_request(self.request_path)

    def test_invalid_utf8_is_reported_as_an_install_error(self) -> None:
        self.request_path.write_bytes(bytes((0xFF,)))

        with self.assertRaises(PluginInstallError):
            _read_request(self.request_path)


if __name__ == "__main__":
    unittest.main()

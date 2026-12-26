"""Build-level check for the C++ selection/window API example."""

from __future__ import annotations

import shutil
import subprocess
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


class CppSelectionWindowApiBuildTests(unittest.TestCase):
    def test_example_builds_against_exact_source_wx_configuration_when_available(self) -> None:
        build_dir = ROOT / "build" / "smoke-extension"
        build_cache = build_dir / "CMakeCache.txt"
        wx_config = ROOT / ".cache" / "kicad-build" / "kua-wx-build-config.json"

        if not build_cache.is_file():
            self.skipTest("Exact-source CMake build tree is not available in this CI job.")

        self.assertTrue(
            wx_config.is_file(),
            "Exact-source CMake configuration exists but its exported wxWidgets metadata is missing.",
        )
        cache = build_cache.read_text(encoding="utf-8")
        self.assertIn("KUA_SMOKE_WITH_WX:BOOL=ON", cache)

        cmake = shutil.which("cmake")
        self.assertIsNotNone(cmake, "CMake must be available in the exact-source validation job.")
        subprocess.run(
            [
                cmake,
                "--build",
                str(build_dir),
                "--target",
                "kua_cpp_selection_window_api",
                "--config",
                "Release",
                "--parallel",
            ],
            cwd=ROOT,
            check=True,
            timeout=240,
        )


if __name__ == "__main__":
    unittest.main()

"""Exercise maintenance's failure reporting without touching GitHub."""

from __future__ import annotations

import contextlib
import io
import json
import runpy
import tempfile
import unittest
import urllib.error
from pathlib import Path
from unittest.mock import patch


SCRIPT = Path(__file__).resolve().parents[1] / ".github/scripts/repository_maintenance.py"


class RepositoryMaintenanceTests(unittest.TestCase):
    def test_metadata_rate_limit_fails_closed_and_writes_report(self):
        for dry_run in (False, True):
            with self.subTest(dry_run=dry_run), tempfile.TemporaryDirectory() as temp:
                summary = Path(temp) / "summary.md"
                error = urllib.error.HTTPError(
                    "https://api.github.com/repos/example/project",
                    403,
                    "Forbidden",
                    {"X-RateLimit-Remaining": "0", "X-RateLimit-Reset": "1893456000"},
                    io.BytesIO(b'{"message":"API rate limit exceeded for installation."}'),
                )
                args = [str(SCRIPT)] + (["--dry-run"] if dry_run else [])
                output = io.StringIO()
                with (
                    patch.dict("os.environ", {
                        "GITHUB_REPOSITORY": "example/project",
                        "GH_TOKEN": "test-token",
                        "GITHUB_STEP_SUMMARY": str(summary),
                    }),
                    patch("sys.argv", args),
                    patch("urllib.request.urlopen", side_effect=error) as request,
                    contextlib.redirect_stdout(output),
                    self.assertRaises(SystemExit) as result,
                ):
                    runpy.run_path(str(SCRIPT), run_name="__main__")

                self.assertEqual(result.exception.code, 1)
                request.assert_called_once()
                self.assertEqual(request.call_args.args[0].get_method(), "GET")
                report = json.loads(output.getvalue())
                self.assertEqual(report["repository"], "example/project")
                self.assertEqual(report["dry_run"], dry_run)
                self.assertEqual(len(report["errors"]), 1)
                self.assertIn("HTTP 403", report["errors"][0])
                self.assertIn("API rate limit resets at 2030-01-01T00:00:00Z", report["errors"][0])
                self.assertNotIn("deleted_runs", report)
                self.assertNotIn("deleted_branches", report)
                self.assertIn(output.getvalue().strip(), summary.read_text(encoding="utf-8"))

    def test_retry_after_and_invalid_reset_are_reported_safely(self):
        with patch.dict("os.environ", {"GH_TOKEN": "test-token"}):
            module = runpy.run_path(str(SCRIPT))
            error = urllib.error.HTTPError(
                "https://api.github.com/repos/example/project",
                429,
                "Too Many Requests",
                {"Retry-After": "60", "X-RateLimit-Remaining": "0", "X-RateLimit-Reset": "invalid"},
                io.BytesIO(b"Rate limited"),
            )
            with patch("urllib.request.urlopen", side_effect=error) as request:
                with self.assertRaisesRegex(module["CleanupError"], r"HTTP 429.*Retry-After: 60"):
                    module["api"]("GET", "repos/example/project")
                request.assert_called_once()


if __name__ == "__main__":
    unittest.main()

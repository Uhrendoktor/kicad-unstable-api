from __future__ import annotations

import io
import unittest
from unittest import mock
from urllib.error import HTTPError, URLError

from tools import verify_kiface_abi


class KifaceAbiSourceFetchTests(unittest.TestCase):
    @staticmethod
    def _http_error(status: int) -> HTTPError:
        return HTTPError(
            verify_kiface_abi.KICAD_HEADER_URL,
            status,
            "synthetic response",
            hdrs=None,
            fp=None,
        )

    @mock.patch.object(verify_kiface_abi.time, "sleep")
    @mock.patch.object(verify_kiface_abi, "urlopen")
    def test_retries_transient_503_then_returns_pinned_header(
        self, urlopen_mock: mock.Mock, sleep_mock: mock.Mock
    ) -> None:
        urlopen_mock.side_effect = [self._http_error(503), io.BytesIO(b"struct KIFACE {};")]

        result = verify_kiface_abi.fetch_kicad_header()

        self.assertEqual(result, "struct KIFACE {};")
        self.assertEqual(urlopen_mock.call_count, 2)
        urlopen_mock.assert_called_with(verify_kiface_abi.KICAD_HEADER_URL, timeout=30)
        sleep_mock.assert_called_once_with(0.5)

    @mock.patch.object(verify_kiface_abi.time, "sleep")
    @mock.patch.object(verify_kiface_abi, "urlopen")
    def test_retries_transient_url_error(
        self, urlopen_mock: mock.Mock, sleep_mock: mock.Mock
    ) -> None:
        urlopen_mock.side_effect = [URLError("temporary DNS failure"), io.BytesIO(b"header")]

        self.assertEqual(verify_kiface_abi.fetch_kicad_header(), "header")
        self.assertEqual(urlopen_mock.call_count, 2)
        sleep_mock.assert_called_once_with(0.5)

    @mock.patch.object(verify_kiface_abi.time, "sleep")
    @mock.patch.object(verify_kiface_abi, "urlopen")
    def test_does_not_retry_non_retryable_http_error(
        self, urlopen_mock: mock.Mock, sleep_mock: mock.Mock
    ) -> None:
        urlopen_mock.side_effect = self._http_error(404)

        with self.assertRaises(HTTPError) as error:
            verify_kiface_abi.fetch_kicad_header()

        self.assertEqual(error.exception.code, 404)
        urlopen_mock.assert_called_once()
        sleep_mock.assert_not_called()

    @mock.patch.object(verify_kiface_abi.time, "sleep")
    @mock.patch.object(verify_kiface_abi, "urlopen")
    def test_stops_after_bounded_transient_failures(
        self, urlopen_mock: mock.Mock, sleep_mock: mock.Mock
    ) -> None:
        urlopen_mock.side_effect = [self._http_error(503)] * verify_kiface_abi.MAX_FETCH_ATTEMPTS

        with self.assertRaises(HTTPError) as error:
            verify_kiface_abi.fetch_kicad_header()

        self.assertEqual(error.exception.code, 503)
        self.assertEqual(urlopen_mock.call_count, verify_kiface_abi.MAX_FETCH_ATTEMPTS)
        self.assertEqual(sleep_mock.call_count, verify_kiface_abi.MAX_FETCH_ATTEMPTS - 1)
        self.assertEqual(
            [call.args[0] for call in sleep_mock.call_args_list],
            [0.5, 1.0, 2.0],
        )


if __name__ == "__main__":
    unittest.main()

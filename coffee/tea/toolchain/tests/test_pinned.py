"""An explicit digest can replace API discovery for an exact release."""
import hashlib
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from urllib.error import HTTPError

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import tea_sdk as sdk


@patch.dict(os.environ, {"TEA_TOOLCHAIN_OFFLINE": "0"})
class TestPinned(unittest.TestCase):
    def test_exact(self):
        payload = b"test sdk"
        sha = hashlib.sha256(payload).hexdigest()
        name = sdk.asset("0.13.0", sdk.host())
        sidecar = f"{sha}  {name}\n".encode()
        with tempfile.TemporaryDirectory() as temp, patch.object(sdk, "fetch") as fetch:
            fetch.side_effect = [io.BytesIO(sidecar), io.BytesIO(sidecar), io.BytesIO(payload)]
            with self.assertRaisesRegex(sdk.Error, "differs"):
                sdk.acquire("0.13.0", sdk.host(), Path(temp), expected="0"*64)
            _, path, actual = sdk.acquire("v0.13.0", sdk.host(), Path(temp), expected=sha)
            self.assertEqual((path.read_bytes(), actual), (payload, sha))
            url = f"https://github.com/{sdk.REPO}/releases/download/v0.13.0/{name}"
            self.assertEqual([call.args[0] for call in fetch.call_args_list],
                             [url + ".sha256", url + ".sha256", url])

    def test_quota(self):
        with patch.object(sdk, "fetch", side_effect=HTTPError("", 403, "", {}, None)) as fetch:
            with self.assertRaisesRegex(sdk.Error, "trusted --sha256"):
                sdk.acquire("0.13.0", sdk.host(), Path("."))
            self.assertEqual(fetch.call_count, 1)

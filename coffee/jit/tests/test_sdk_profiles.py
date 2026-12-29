"""Run python3 -B coffee/jit/tests/test_sdk_profiles.py on any host."""
from pathlib import Path
import runpy
import unittest
from unittest.mock import Mock, patch


probe = runpy.run_path(str(Path(__file__).resolve().parents[1] / "tools/check_cfjit.py"))["probe"]


def inspect(mask, *names):
    lib = Mock(spec=["cfjit_caps", *("cfjit_" + name for name in names)])
    lib.cfjit_caps.return_value = mask
    with patch("ctypes.CDLL", return_value=lib):
        return probe(Path(__file__))["profiles"]


class Profiles(unittest.TestCase):
    def test_owner_does_not_imply_prepared(self):
        result = inspect(127, "owner_new", "close", "prepare", "load_prepared")
        self.assertFalse(result["prepared"]["ok"])
        self.assertEqual(result["prepared"]["missing_symbols"], ["cfjit_prepared_release"])

    def test_source_needs_both_capability_and_entry(self):
        names = ("new", "free", "call_i64v")
        self.assertFalse(inspect(132, *names)["source"]["ok"])
        self.assertFalse(inspect(4, *names, "load_source")["source"]["ok"])
        result = inspect(132, *names, "load_source")
        self.assertTrue(result["source"]["ok"])
        self.assertFalse(result["executor"]["ok"])

    def test_worker_does_not_imply_sandbox(self):
        result = inspect(8, "run")
        self.assertTrue(result["worker"]["ok"])
        self.assertFalse(result["sandbox"]["ok"])
        self.assertEqual(result["sandbox"]["missing_caps"], "0x10")

    def test_negative_caps_cannot_enable_everything(self):
        with self.assertRaises(ValueError):
            inspect(-1, "run")


if __name__ == "__main__":
    unittest.main()

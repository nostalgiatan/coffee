"""Native archive validation must also work on a host without the SDK."""
from pathlib import Path
import tempfile
import unittest
import zipfile

from audit_native import audit, calls, collect, compare, order, STABLE


def batches():
    return [dict(pair=i, side=s, path="bound", calls=4096, sample=j,
                 sha256="a"*64, wall_ns=20480)
            for i, s in order(1) for j in range(100)]


class ArchiveTest(unittest.TestCase):
    def test_mean_and_order(self):
        rows = batches()
        result = compare("runtime-1", "bound", calls(rows, 1))
        self.assertEqual(result["candidate_n"], 600)
        self.assertEqual(result["previous_p99"], 5)
        self.assertEqual(result["change_p95_pct"], 0)
        with self.assertRaises(ValueError):
            calls(rows, 2)

    def test_corrupt_or_missing_samples(self):
        for key, value in (("sample", 0), ("sha256", "b"*64), ("calls", 1)):
            rows = batches()
            rows[-1][key] = value
            with self.assertRaises(ValueError):
                calls(rows, 1)
        with self.assertRaises(ValueError):
            calls(batches()[:-1], 1)
        with self.assertRaises(ValueError):
            compare("run", "bound", {(0, "previous"): [float("nan")]})

    def test_partial_still_rejects_wrong_revision(self):
        with tempfile.TemporaryDirectory() as root:
            root = Path(root)
            path = root / "runtime-1.zip"
            with zipfile.ZipFile(path, "w") as z:
                z.writestr("previous.rev", STABLE)
                z.writestr("candidate.rev", "a"*40)
            with self.assertRaisesRegex(ValueError, "missing"):
                collect(root, root / "out", STABLE, "b"*40)
            with self.assertRaisesRegex(ValueError, "wrong candidate"):
                collect(root, root / "out", STABLE, "b"*40, partial=True)
            self.assertFalse((root / "out").exists())

    def test_order_is_not_inferred_from_filename(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "runtime-2.zip"
            with zipfile.ZipFile(path, "w") as z:
                z.writestr("previous.rev", STABLE)
                z.writestr("candidate.rev", "a"*40)
                z.writestr("environment.txt", "Linux host x86_64")
                z.writestr("demand-order.txt", "previous\ncandidate")
            with self.assertRaisesRegex(ValueError, "order"):
                audit(path, STABLE, "a"*40)


if __name__ == "__main__":
    unittest.main()

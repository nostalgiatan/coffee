"""Check time accounting without depending on a particular scheduler."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from source_owners import summarize, trace_requests
from report import source_matrix


def matrix():
    return [dict(width=w, owners=n, samples_by_lane=[
        [[i * 100 + lane, i * 100 + lane + 10, i * 100 + lane + 17]
         for i in range(128 // n)] for lane in range(n)])
        for w in (1, 32, 512) for n in (1, 4)]


class Accounting(unittest.TestCase):
    def test_source_replay(self):
        cases = matrix()
        rows = []
        for case in cases:
            key = f"source.{case['width']}.owners{case['owners']}"
            for suffix, value in (("", 17), ("/load", 10), ("/first", 7)):
                rows.append(dict(path=key + suffix, count=128, inclusive_ns=128 * value,
                                 self_ns=128 * value if suffix else 0,
                                 p50_ns=value, p95_ns=value, p99_ns=value))
        report = dict(roots=768, rows=rows)
        with TemporaryDirectory() as directory, patch("phase_report.report", return_value=report):
            path = Path(directory) / "source-owners.json"
            trace_requests(path, cases, None)
            lines = path.with_suffix(".cftrace").read_text().splitlines()
            self.assertEqual(len(lines), 768 * 3)
            self.assertEqual(lines[:3], ["CFTRACE\t1\t1\t10\tload", "CFTRACE\t1\t1\t7\tfirst",
                                         "CFTRACE\t1\t0\t17\tsource.1.owners1"])
            for obj, field, message in ((report, "roots", "requests"), (rows[0], "self_ns", "accounting"),
                                        (rows[-1], "p99_ns", "percentile")):
                with patch.dict(obj, {field: obj[field] + 1}), self.assertRaisesRegex(ValueError, message):
                    trace_requests(path, cases, None)
            rows.pop()
            with self.assertRaisesRegex(ValueError, "missing source phases"):
                trace_requests(path, cases, None)

    def test_concurrent_requests(self):
        rows = summarize(matrix())
        self.assertEqual(len(rows), 24)
        for row in rows:
            batch = row["phase"] == "batch_per_owner"
            concurrent = row["owners"] == 4
            self.assertEqual(row["n"], 32 if batch and concurrent else 128)
            value = dict(load=10, first=7, request=17,
                         batch_per_owner=5 if concurrent else 17)[row["phase"]]
            for field in ("p50", "p95", "p99"):
                self.assertEqual(row[field], value)

    def test_invalid_samples(self):
        for change in (lambda m: m.pop(), lambda m: m.append(m[0]),
                       lambda m: m[1]["samples_by_lane"][1].pop(),
                       lambda m: m[1]["samples_by_lane"][1][1].__setitem__(0, 19)):
            data = matrix()
            change(data)
            with self.assertRaises(ValueError):
                summarize(data)

    def test_native_matrix(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            raw = json.dumps(matrix())
            for prefix in ("runtime", "windows-runtime", "runtime-macos-26",
                           "runtime-macos-15-intel", "runtime-arm64"):
                for number in (1, 2):
                    folder = root / f"{prefix}-{number}"
                    folder.mkdir()
                    (folder / "previous.rev").write_text("before")
                    (folder / "candidate.rev").write_text("after")
                    order = "previous\ncandidate" if number == 1 else "candidate\nprevious"
                    (folder / "demand-order.txt").write_text(order)
                    (folder / "source-owners.json").write_text(raw)
            self.assertEqual(len(source_matrix(root, "before", "after")), 240)
            with self.assertRaisesRegex(ValueError, "revision mismatch"):
                source_matrix(root, "before", "other")
            (folder / "demand-order.txt").write_text("previous\ncandidate")
            with self.assertRaisesRegex(ValueError, "order"):
                source_matrix(root, "before", "after")
            (folder / "candidate.rev").unlink()
            with self.assertRaises(FileNotFoundError):
                source_matrix(root, "before", "after")


if __name__ == "__main__":
    unittest.main()

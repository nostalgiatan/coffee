"""Exercise the close trace analyzer without a JIT library or compiler."""
from io import StringIO
import unittest

from close_contention import analyze


def trace(wait=1, detach=2, stop=3, images=4, drop=5, unlock=6, cancel=7):
    values = (wait, detach, stop, images, drop, unlock, cancel)
    names = ("wait", "detach", "stop", "images", "drop", "unlock", "cancel")
    children = "".join(f"CFTRACE\t1\t1\t{v}\tjit.close.{name}\n"
                       for v, name in zip(values, names))
    return children + f"CFTRACE\t1\t0\t{sum(values)}\tjit.close\n"


class CloseContentionTest(unittest.TestCase):
    def test_tail_uses_matching_calls(self):
        # The longest wait is outside the slowest close. Summing independent
        # phase tails would overestimate the time spent in that close.
        report = analyze(StringIO(trace() * 98 + trace(wait=80) + trace(wait=0, drop=100)), 100)
        self.assertEqual(report["tail_samples"], 1)
        groups = report["groups"]
        self.assertEqual(groups["total"]["p99_ns"], 107)
        self.assertEqual(groups["total"]["tail_mean_ns"], 122)
        self.assertEqual(groups["wait"]["tail_mean_ns"], 0)
        self.assertLess(groups["wait"]["excess_ns"], 0)
        self.assertEqual(groups["held"]["tail_mean_ns"], 109)
        self.assertEqual(report["held_phases"]["drop"]["tail_mean_ns"], 100)
        for metric in ("mean_ns", "tail_mean_ns", "excess_ns"):
            self.assertAlmostEqual(sum(v[metric] for k, v in groups.items() if k != "total"),
                                   groups["total"][metric])

    def test_rounding_and_ties(self):
        text = trace(wait=4) + trace(drop=8) * 100
        report = analyze(StringIO(text.replace("\n", "\r\n")))
        self.assertEqual(report["tail_samples"], 2)
        self.assertEqual(report["groups"]["wait"]["tail_mean_ns"], 2.5)

    def test_bad_records(self):
        text = trace()
        for bad in ("", text.rstrip(), text + text.splitlines(True)[0],
                    text.replace("CFTRACE\t1", "CFTRACE\t2"),
                    text.replace("jit.close.wait", "jit.close.detach"),
                    text.replace("jit.close.unlock", "jit.close.modules"),
                    text.replace("\t0\t28", "\t1\t28"),
                    text.replace("\t28\t", "\t29\t") + text.replace("\t28\t", "\t27\t"),
                    trace(wait=-1), trace(wait=2**63), trace(wait=2**62) * 2):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                analyze(StringIO(bad))
        with self.assertRaises(ValueError):
            analyze(StringIO(text), 2)


if __name__ == "__main__":
    unittest.main()

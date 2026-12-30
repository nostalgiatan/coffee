"""Attribute the slowest 1% of indexed closes to intervals in those same calls.

The wait interval starts at call entry. It includes lock acquisition overhead
and scheduling, even in a single-coordinator trace with no competing host.
"""
import argparse
import json
from pathlib import Path


HELD = ("detach", "stop", "images", "drop")
PHASES = ("wait", *HELD, "unlock", "cancel")
ROOT = "jit.close"
MAX_NS = (1 << 63) - 1


def samples(lines):
    """Validate each postorder occurrence before folding its held intervals."""
    row = {}
    total = 0
    for number, line in enumerate(lines, 1):
        child = len(row) < len(PHASES)
        name = PHASES[len(row)] if child else "total"
        path = ROOT + "." + name if child else ROOT
        fields = line.removesuffix("\n").removesuffix("\r").split("\t")
        if (not line.endswith("\n") or len(fields) != 5 or
                fields[:3] != ["CFTRACE", "1", "1" if child else "0"] or
                fields[4] != path or not fields[3].isascii() or not fields[3].isdigit()):
            raise ValueError(f"line {number}: expected CFTRACE v1 record for {path}")
        duration = int(fields[3])
        if duration > MAX_NS:
            raise ValueError(f"line {number}: duration overflow")
        if child:
            row[name] = duration
            continue
        if duration != sum(row.values()):
            raise ValueError(f"line {number}: close duration differs from its children")
        total += duration
        if total > MAX_NS:
            raise ValueError(f"line {number}: cumulative close duration overflow")
        yield dict(row, held=sum(row[key] for key in HELD), total=duration)
        row = {}
    if row:
        raise ValueError("incomplete close sample")


def analyze(lines, count=None):
    rows = list(samples(lines))
    n = len(rows)
    if not n or (count is not None and count != n):
        raise ValueError(f"expected {count if count is not None else 'at least one'} closes, got {n}")
    # Select whole calls once. Stable sorting breaks ties by completion order.
    tail = sorted(rows, key=lambda row: row["total"], reverse=True)[:(n + 99) // 100]

    def stats(key):
        values = sorted(row[key] for row in rows)
        total = sum(values)
        slow = sum(row[key] for row in tail)
        m = len(tail)
        # Use cfprof's nearest rank. Only means, not quantiles, are additive.
        result = {f"p{p}_ns": values[(n * p - 1) // 100] for p in (50, 95, 99)}
        result.update(mean_ns=total / n, tail_mean_ns=slow / m,
                      excess_ns=(slow * n - total * m) / (m * n))
        return result

    return dict(schema=1, samples=n, tail_samples=len(tail),
                groups={k: stats(k) for k in ("wait", "held", "unlock", "cancel", "total")},
                held_phases={k: stats(k) for k in HELD})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="indexed-load-close.cftrace")
    parser.add_argument("--count", type=int, help="require exactly this many complete samples")
    args = parser.parse_args()
    try:
        with args.trace.open(encoding="ascii", newline="\n") as source:
            print(json.dumps(analyze(source, args.count), indent=2))
    except (OSError, ValueError) as error:
        parser.error(str(error))

"""Linux CLI smoke test. The child can finish before the first sample."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


def check(profiler):
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        out = root / "profile 雪.json"
        folded = root / "profile.folded"

        def run(options, command, expected):
            result = subprocess.run(
                [profiler, *options, "--", *command],
                cwd=root, timeout=30, capture_output=True, text=True,
            )
            assert result.returncode == expected, result
            return result

        result = run(["--json", out, "--folded", folded, "--hz", "100"],
                     ["/bin/sh", "-c", "echo child; exit 19"], 19)
        assert "child\n" in result.stdout and "cfprof: " in result.stdout, result
        original = out.read_bytes()
        report = json.loads(original)
        assert out.stat().st_mode & 0o077 == 0
        assert report["requested_hz"] == 100 and report["status"] == 19
        assert report["jit_map_loaded"] is None
        assert report["samples"] == len(folded.read_bytes().splitlines())
        assert report["elapsed_ms"] >= 0
        for key in ("by_self", "by_inclusive", "callers", "lines"):
            assert isinstance(report[key], list)
        failure = run(["--json", out], ["/bin/true"], 2)
        assert "cannot write fresh JSON report" in failure.stderr
        assert out.read_bytes() == original
        missing = root / "missing.json"
        jit = root / "empty.map"
        warning = run(["--json", missing, "--jit-map", jit], ["/bin/true"], 0)
        assert "no complete JIT map" in warning.stderr
        assert json.loads(missing.read_bytes())["jit_map_loaded"] is False
        assert not jit.exists()
        print("PASS cfprof JSON output, child status, fresh reports and missing map")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(strict=True))

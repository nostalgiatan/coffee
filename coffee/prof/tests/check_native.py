"""Profile a real Coffee stack under the native Linux kernel."""
import json
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile

from check_json import check


def sample(profiler, compiler):
    with tempfile.TemporaryDirectory(prefix="Coffee sampling ") as temp:
        root = Path(temp)
        (root / "spin.cf").write_text(
            "c def profile_spin() -> int:\n"
            "    let count = 0\n"
            "    while True:\n"
            "        count += 1\n"
            "    return count\n"
            "def main() -> int:\n"
            "    return profile_spin() + 1\n"
        )
        subprocess.run([compiler, "spin.cf", "--static", "--verify", "-O0", "-g", "-j", "1",
                        "-o", "spin"], check=True, cwd=root, timeout=60)
        # The program has no exit path. Limit its lifetime even if the
        # profiler under test crashes or cannot enforce its own timeout.
        with subprocess.Popen([profiler, "--hz", "200", "--seconds", "1", "--json", "out.json",
                               "--folded", "out.folded", "--", "spin"],
                              cwd=root, env=dict(os.environ, PATH=temp),
                              start_new_session=True) as proc:
            try:
                status = proc.wait(timeout=15)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                raise
            try:
                os.killpg(proc.pid, 0)
            except ProcessLookupError:
                pass
            else:
                os.killpg(proc.pid, signal.SIGKILL)
                raise RuntimeError("Profiler left a child after exit")
        if status != 124:
            raise RuntimeError(f"Expected timeout status 124, got {status}")
        report = json.loads((root / "out.json").read_bytes())
        stacks = (root / "out.folded").read_text().splitlines()
        if report["status"] != 124 or not stacks or len(stacks) != report["samples"]:
            raise RuntimeError(report)
        if not any(row["function"] == "profile_spin" and row["self"] > 0
                   for row in report["by_self"]):
            raise RuntimeError(f"Failed to sample PC: {report}")
        if not any("main;profile_spin" in stack for stack in stacks):
            raise RuntimeError(f"Missing caller chain: {stacks[:5]}")
        print("PASS native cfprof sampling, parent frame, timeout and JSON", os.uname().machine)


if __name__ == "__main__":
    prof, cc = (Path(path).resolve(strict=True) for path in sys.argv[1:])
    check(prof)
    sample(prof, cc)

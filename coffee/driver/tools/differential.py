"""Compare native Coffee programs at default optimization and -O0 with Python."""

import argparse
import operator
import os
from pathlib import Path
import random
import resource
import shlex
import shutil
import signal
import subprocess
import sys
import tempfile


SCRIPT = Path(__file__).resolve()
WORK = SCRIPT.parents[3] / "target" / "diff"
OPS = {"+": operator.add, "-": operator.sub, "*": operator.mul}
MODES = (("default", []), ("O0", ["-O0"]))
INVALID = {
    "E200": "def main() -> int:\n    return missing_value\n",
    "E300": """def main() -> int:
    let x = 7
    let y = take x
    return x + y
""",
    "E400": """def escape(x: int) -> mut int:
    return mut x

def main() -> int:
    let p = escape(3)
    return *p
""",
    "E401": """def pair(mut x: int, mut y: int) -> void:
    x += y

def main() -> int:
    let x = 5
    let r = mut x
    let s = r
    pair(r, s)
    return x
""",
}


def expression(rng):
    terms = ["x", "i", "start", rng.randint(2, 15)]
    rng.shuffle(terms)
    while len(terms) > 1:
        at = rng.randrange(len(terms) - 1)
        terms[at:at + 2] = [(rng.choice(tuple(OPS)), terms[at], terms[at + 1])]
    return terms[0]


def render(tree):
    if not isinstance(tree, tuple):
        return str(tree)
    op, left, right = tree
    return f"({render(left)} {op} {render(right)})"


def evaluate(tree, env):
    if not isinstance(tree, tuple):
        return env[tree] if isinstance(tree, str) else tree
    op, left, right = tree
    return OPS[op](evaluate(left, env), evaluate(right, env))


def generate(seed, index):
    rng = random.Random(f"{seed}:{index}")
    period = rng.randint(2, 6)
    shift = rng.randrange(period)
    cut = rng.randint(1, period - 1)
    left, right = expression(rng), expression(rng)
    inputs = [(rng.randint(-30, 30), n) for n in (0, 1, period, rng.randint(7, 12))]

    def reference(start, count):
        x = total = start
        for i in range(count):
            arm = left if (i + shift) % period < cut else right
            value = evaluate(arm, {"x": x, "i": i, "start": start})
            x = (abs(value) % 1009) * (-1 if value < 0 else 1)
            total += x * (i + 1)
        return total

    loop, step = "for i in 0..count:", ""
    if index % 2:
        loop, step = "let i = 0\n    while i < count:", "        i = i + 1\n"
    helper, update = "", "total = total + x * (i + 1)"
    calls = " ".join(f"{{compute({start}, {n})}}" for start, n in inputs)
    formatted = f'f"{calls}\\n"'
    result, output = "total", f"let output = {formatted}"
    if index % 4 >= 2:
        helper = """def accumulate(mut total: int, value: int, index: int) -> void:
    total += value * (index + 1)

"""
        update = "accumulate(mut total, x, i)"
        result = "take total"
        output = f"let result = {formatted}\n    let output = take result"
    source = f"""use write in libc of c

{helper}def compute(start: int, count: int) -> int:
    let x = start
    let total = start
    {loop}
        if (i + {shift}) % {period} < {cut}:
            x = {render(left)} % 1009
        else:
            x = {render(right)} % 1009
        {update}
{step}    return {result}

def main() -> int:
    {output}
    write(1, output as object, len(output))
    return 0
"""
    expected = " ".join(str(reference(*args)) for args in inputs) + "\n"
    return source, expected.encode("ascii")


def child_limits():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    limit = 16 * 1024 * 1024
    resource.setrlimit(resource.RLIMIT_FSIZE, (limit, limit))


def invoke(directory, stage, command, timeout):
    with (directory / f"{stage}.out").open("w+b") as out, (directory / f"{stage}.err").open("w+b") as err:
        with subprocess.Popen(command, cwd=directory, env=dict(os.environ, TMPDIR=str(directory)),
                              stdin=subprocess.DEVNULL, stdout=out, stderr=err,
                              start_new_session=True, preexec_fn=child_limits) as proc:
            try:
                status = proc.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid, signal.SIGKILL)
                raise RuntimeError(f"{stage} timed out after {timeout}s") from None
        out.seek(0)
        err.seek(0)
        return status, out.read(1024), err.read(1024)


def check(args, label, source, expected, replay, diagnostic=None):
    directory = Path(tempfile.mkdtemp(prefix=f"{label}-", dir=WORK))
    stage = "setup"
    try:
        (directory / "case.cf").write_text(source, encoding="ascii")
        if expected is not None:
            (directory / "expected.out").write_bytes(expected)
        for name, flags in MODES:
            stage = f"{name}-compile"
            command = [args.compiler, "case.cf", *flags, "-o", name]
            status, out, err = invoke(directory, stage, command, args.timeout)
            if diagnostic is not None:
                if status != 1 or diagnostic.encode("ascii") not in (out + err).split() or (directory / name).exists():
                    raise RuntimeError(f"expected rejection {diagnostic}, got exit {status}, {out!r} {err!r}")
                continue
            if status != 0:
                raise RuntimeError(f"exit {status}, stdout={out!r}, stderr={err!r}")
            stage = f"{name}-run"
            status, out, err = invoke(directory, stage, [f"./{name}"], args.timeout)
            if status != 0 or out != expected or err:
                raise RuntimeError(f"expected {expected!r}, got exit {status}, stdout={out!r}, stderr={err!r}")
    except (OSError, RuntimeError, subprocess.SubprocessError) as error:
        command = [sys.executable, str(SCRIPT), args.compiler, "--seed", str(args.seed),
                   "--timeout", str(args.timeout), *replay]
        print(f"FAIL seed={args.seed} {label} {stage}: {error}\n"
              f"artifacts: {directory}\nreplay: {shlex.join(command)}", file=sys.stderr)
        return False
    shutil.rmtree(directory)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", help="path to coffee2 or its name on PATH")
    parser.add_argument("--seed", type=int, default=1)
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument("--cases", type=int, default=32, help="number of programs (default 32)")
    selection.add_argument("--case", type=int, help="replay one zero-based program index")
    parser.add_argument("--timeout", type=float, default=10, help="seconds per compile or run (default 10)")
    parser.add_argument("--diagnostics", action="store_true", help="also check name and ownership diagnostics")
    args = parser.parse_args()
    if not 1 <= args.cases <= 10000:
        parser.error("--cases must be in 1..10000")
    if args.case is not None and not 0 <= args.case < 10000:
        parser.error("--case must be in 0..9999")
    if not 0 < args.timeout <= 120:
        parser.error("--timeout must be in (0, 120]")
    compiler = shutil.which(args.compiler)
    if not compiler:
        parser.error(f"compiler not executable: {args.compiler}")
    args.compiler = str(Path(compiler).absolute())
    WORK.mkdir(parents=True, exist_ok=True)
    indices = [args.case] if args.case is not None else range(args.cases)
    for index in indices:
        if not check(args, f"case-{index}", *generate(args.seed, index), ["--case", str(index)]):
            return 1
    diagnostics = 0
    if args.diagnostics:
        for code, source in INVALID.items():
            if not check(args, code, source, None, ["--case", "0", "--diagnostics"], diagnostic=code):
                return 1
            diagnostics += len(MODES)
    print(f"PASS seed={args.seed} cases={len(indices)} native_runs={len(MODES) * len(indices)} "
          f"modes=default,-O0 diagnostics={diagnostics}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

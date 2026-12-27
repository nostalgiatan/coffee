"""Build a Coffee AOT object and its matching typed JIT import declarations."""
import argparse
import json
import re
import subprocess
import tempfile
from pathlib import Path


ABI = {"int": "i64", "float": "f64", "void": "void"}
C_TYPE = {"int": "int64_t", "float": "double", "void": "void"}
NAME = r"[A-Za-z][A-Za-z_0-9]*"
HEADER = re.compile(rf"c\s+def\s+({NAME})\s*\(([^()]*)\)\s*->\s*(int|float|void)\s*:")


def declarations(text):
    """Recognize a narrow public surface. The compiler checks the actual ABI."""
    seen = set()
    for number, line in enumerate(text.splitlines(), 1):
        if not re.match(r"\s*c\s+def\b", line):
            continue
        match = HEADER.match(line)
        if not match:
            raise ValueError(f"line {number}: expected a top-level scalar c def on one line")
        name, params, result = match.groups()
        if name in seen or name == "main" or name.startswith(("cfjit_", "hybrid_")):
            raise ValueError(f"line {number}: duplicate or reserved export {name}")
        seen.add(name)
        args = []
        for param in params.split(",") if params.strip() else []:
            item = re.fullmatch(rf"\s*{NAME}\s*:\s*(int|float)\s*", param)
            if not item:
                raise ValueError(f"{name}: only scalar int or float parameters by value")
            args.append(item[1])
        expected, limit = ("float", 4) if result == "float" else ("int", 8)
        if len(args) > limit or any(arg != expected for arg in args):
            raise ValueError(f"{name}: expected up to {limit} {expected} arguments")
        yield name, args, result
    if not seen:
        raise ValueError("no top-level scalar c def exports")


def compile_cf(compiler, source, dest, target=None, includes=(), runtime=False):
    cmd = [compiler, source, "-j", "1", "--verify", "-O2"]
    if target:
        cmd.append(f"--target={target}")
        if not runtime and target.endswith("-linux"):
            cmd.append("--pic")
    for folder in includes:
        cmd.extend(["-I", folder])
    cmd.extend(["--emit-lib=runtime" if runtime else "--emit-obj", "-o", dest])
    subprocess.run(cmd, cwd=dest.parent, check=True, timeout=120)


def build(compiler, provider, dest, target=None):
    """Compile the same self-contained source snapshot for ABI probing and AOT."""
    text = provider.read_text(encoding="utf-8-sig")
    entries = list(declarations(text))
    imports, wrappers, prototypes, registrations, manifest = [], [], [], [], []
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        work = Path(tmp)
        output = work / "bundle"
        output.mkdir()
        source, probe = work / "provider.cf", work / "probe.cflib"
        source.write_text(text, encoding="utf-8")
        compile_cf(compiler, source, probe, target, runtime=True)
        for name, args, result in entries:
            signature = "(" + ",".join(ABI[a] for a in args) + ")->" + ABI[result]
            cmd = [compiler, "--check-lib", probe, f"--entry={name}", f"--signature={signature}"]
            if target:
                cmd.append(f"--target={target}")
            report = subprocess.check_output(cmd, cwd=work, timeout=120, text=True)
            matched = re.search(r"target=([a-z0-9_-]+): decode OK", report)
            if not matched or f"entry={name} signature={signature}\n" not in report:
                raise ValueError(f"{name}: missing verified entry in compiler output")
            if target and matched[1] != target:
                raise ValueError(f"{name}: target mismatch")
            target = matched[1]
            # Include the complete supported ABI in the symbol spelling.
            # An older caller cannot silently bind a changed signature.
            symbol = f"hybrid_{ABI[result]}_{len(args)}_{name}"
            params = ", ".join(f"a{i}: {a}" for i, a in enumerate(args))
            values = ", ".join(f"a{i}" for i in range(len(args)))
            imports.append(f"c def {symbol}({params}) -> {result}:")
            prefix = "" if result == "void" else "return "
            wrappers.append(f"from hybrid_imports import {symbol} of c\n"
                            f"def {name}({params}) -> {result}:\n    {prefix}{symbol}({values})\n")
            cargs = ", ".join(C_TYPE[a] for a in args) or "void"
            prototypes.append(f"extern {C_TYPE[result]} {name}({cargs});")
            registrations.append(f'    rc = cfjit_register(ctx, "{symbol}", (void *){name});\n'
                                 '    if (rc != 0) return rc;')
            manifest.append({"name": name, "import": symbol, "signature": signature})
        compile_cf(compiler, source, output / "hybrid_provider.o", target)
        header = ['#ifndef COFFEE_HYBRID_IMPORTS_H', '#define COFFEE_HYBRID_IMPORTS_H',
                  '#include "cfjit.h"', *prototypes,
                  'static inline int64_t hybrid_register(cfjit_ctx ctx) {',
                  '    int64_t rc;', *registrations, '    return 0;', '}', '#endif']
        data = {"target": target, "imports": manifest}
        for file, lines in [("hybrid_imports.h", header), ("hybrid_imports.cfc", imports),
                            ("hybrid_api.cf", wrappers), ("hybrid_imports.json", [json.dumps(data, indent=2)])]:
            (output / file).write_text("\n".join(lines) + "\n", encoding="ascii")
        if dest.exists():
            raise FileExistsError(dest)
        output.rename(dest)
    return data


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("compiler", type=Path)
    parser.add_argument("provider", type=Path)
    parser.add_argument("output", type=Path, help="new directory under an existing parent")
    parser.add_argument("--target")
    args = parser.parse_args()
    try:
        result = build(args.compiler.resolve(), args.provider.resolve(), args.output.resolve(), args.target)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        parser.error(str(exc))
    print(json.dumps(result, indent=2))

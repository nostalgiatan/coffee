"""Run the bilingual README's Python example against a native JIT build."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[3]


def example(language, index=0):
    blocks = []
    for name in ("README.md", "README.zh-CN.md"):
        text = (ROOT / name).read_text(encoding="utf-8")
        matches = re.findall(r"^```" + language + r"\n(.+?)^```$", text, re.M | re.S)
        if len(matches) <= index:
            raise ValueError(f"{name} has no {language} example")
        blocks.append(matches[index])
    if blocks[0] != blocks[1]:
        raise ValueError(f"README {language} examples disagree")
    return blocks[0]


def main():
    build = Path(sys.argv[1]).resolve(strict=True)
    plugin = ROOT / "coffee/jit/tests/win64/plugin.cf"
    if example("cf") != plugin.read_text(encoding="utf-8"):
        raise ValueError(f"README plugin differs from {plugin}")
    env = dict(os.environ, CFJIT_LIB_DIR=str(build),
               PYTHONPATH=str(ROOT / "coffee/jit/bindings/python"))
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        (work / "price.cflib").write_bytes((build / "price.cflib").read_bytes())
        native = {"win32": "price.dll", "darwin": "libprice.dylib"}.get(sys.platform, "libprice.so")
        (work / native).write_bytes((build / native).read_bytes())
        for index, name in enumerate(("native.py", "host.py")):
            (work / name).write_text(example("python", index), encoding="utf-8")
            result = subprocess.check_output([sys.executable, "-B", name], cwd=work,
                                             env=env, text=True, timeout=30)
            if result != "750\n600\n":
                raise ValueError(f"Unexpected order totals from {name}: {result!r}")
        (work / "source.py").write_text(example("python", 2), encoding="utf-8")
        subprocess.run([sys.executable, "-B", "source.py"], cwd=work, env=env, check=True, timeout=30)
        print("README order totals and embedded source verified")


if __name__ == "__main__":
    main()

"""Offline JS/TS and broker client check for an extracted embedding SDK."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

fixture = Path(__file__).resolve().parent
source = fixture.parents[2] / "jit/bindings/js"


def check_files(js):
    names = {"cfjit.mjs", "cfjit.d.ts", "cfjit.d.mts", "cfjit_client.mjs",
             "cfjit_client.d.mts", "README.md"}
    actual = {p.name for p in js.iterdir()}
    if actual != names:
        raise ValueError(f"unexpected or missing SDK JS files: {sorted(actual ^ names)}")
    for name in names:
        src = source / ("cfjit.d.ts" if name == "cfjit.d.mts" else name)
        if (js / name).is_symlink() or (js / name).read_bytes() != src.read_bytes():
            raise ValueError(f"wrong SDK JS file: {name}")
    client = js.parent / "python/cfjit_client.py"
    original = source.parent / "python/cfjit_client.py"
    if not client.is_file() or client.is_symlink() or client.read_bytes() != original.read_bytes():
        raise ValueError(f"wrong SDK Python client: {client}")
    print("PASS JS modules, TypeScript declarations, README and Python client")


def build_host(sdk, work, env):
    # Cargo's build.target can add a target triple below --target-dir.
    build = subprocess.run(
        ["cargo", "build", "--offline", "--locked", "--message-format=json",
         "--manifest-path", sdk / "bindings/rust/Cargo.toml", "--bin", "cfjit-host",
         "--target-dir", work / "target"],
        cwd=work, env=env, stdout=subprocess.PIPE, timeout=120)
    hosts = []
    for line in build.stdout.splitlines():
        msg = json.loads(line)
        if msg["reason"] == "compiler-message":
            sys.stderr.write(msg["message"].get("rendered") or msg["message"]["message"] + "\n")
        elif (msg["reason"] == "compiler-artifact" and msg["target"]["name"] == "cfjit-host"
              and "bin" in msg["target"]["kind"] and msg.get("executable")):
            hosts.append(Path(msg["executable"]))
    build.check_returncode()
    if len(hosts) != 1 or not hosts[0].is_file():
        raise RuntimeError(f"expected one cfjit-host executable from Cargo, got {hosts}")
    return hosts[0]


def check_host(sdk, work):
    node = shutil.which("node")
    if not node:
        print("SKIP JS runtime tests (no Node.js)")
        return
    windows = os.name == "nt"
    ext = ".exe" if windows else ""
    lib = sdk if windows else sdk / "lib"
    compiler = (sdk if windows else sdk / "bin") / ("coffee2" + ext)
    js = sdk / "bindings/js"
    env = dict(os.environ, CFJIT_LIB_DIR=str(lib), PATH=str(lib) + os.pathsep + os.environ["PATH"])
    for key in list(env):
        if key.startswith("CFJIT_LIB_DIR_") or key in ("CFJIT_STATIC", "NODE_OPTIONS", "NODE_PATH",
                                                      "CARGO_BUILD_TARGET"):
            del env[key]
    if windows:
        env["RUSTFLAGS"] = "-C link-arg=/STACK:33554432"
    elif sys.platform == "darwin":
        env["RUSTFLAGS"] = "-C link-arg=-Wl,-stack_size,0x2000000"

    def run(*args):
        subprocess.run(args, cwd=work, env=env, check=True, timeout=120)

    run(node, source / "test_optional.mjs", js / "cfjit.mjs")
    (work / "price.cf").write_text("c def price(q: int, cents: int) -> int:\n    return q * cents\n")
    run(compiler, "price.cf", "--emit-lib=runtime", "--verify", "-j", "1", "-o", "price.cflib")
    host = build_host(sdk, work, env)
    run(node, fixture / "host.mjs", js / "cfjit_client.mjs", host, sys.executable, sdk / "bindings/python")
    print("PASS JS capability selection and shared JS/Python broker calls")


if __name__ == "__main__":
    sdk = Path(sys.argv[1]).resolve(strict=True)
    check_files(sdk / "bindings/js")
    if "--files-only" not in sys.argv[2:]:
        with tempfile.TemporaryDirectory(prefix="Coffee JS ") as tmp:
            check_host(sdk, Path(tmp))

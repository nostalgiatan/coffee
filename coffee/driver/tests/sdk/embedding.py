"""Verify the threaded SDK's public ABI after extraction on a native host."""
import ctypes as ct
import os
from pathlib import Path
import re
import subprocess
import sys

JIT = Path(__file__).resolve().parents[3] / "jit"


def exports(header):
    # The shared interface has one ordinal list. Inline helpers and optional
    # profile-specific symbols do not belong in the cross-platform link test.
    definition = (JIT / "windows/cfjit.def").read_text(encoding="utf-8")
    entries = re.findall(r"^\s*(cfjit_\w+)\s+@(\d+)\s*$", definition, re.M)
    names = dict(entries)
    if not names or len(entries) != len(names) or len(set(names.values())) != len(names):
        raise ValueError("missing or duplicate public JIT exports")
    source = re.sub(r"/\*.*?\*/", "", header.read_text(encoding="utf-8"), flags=re.S)
    declared = set(re.findall(r"^(?:int64_t|cfjit_ctx|void)\s+\*?(cfjit_\w+)\s*\(", source, re.M))
    if declared != names.keys():
        raise ValueError(f"header and public export list disagree: {sorted(declared ^ names.keys())}")
    return names


def check(sdk, probe):
    win = os.name == "nt"
    mac = sys.platform == "darwin"
    names = exports((sdk if win else sdk / "include") / "cfjit.h")
    path = sdk / ("cfjit.dll" if win else "lib/libcfjit.dylib" if mac else "lib/libcfjit.so")
    dll = ct.CDLL(str(path.resolve(strict=True)))
    for private in ("cfjit_scope_apply_checked", "cfjit_scope_wide_rows",
                    "cfjit_scope_slot", *(f"cfjit_scope_f64_rows{i}" for i in range(5))):
        if hasattr(dll, private):
            raise ValueError(f"internal JIT entry exported by {path}: {private}")
    if mac:
        for extension in ("cfjit_worker_setup", "cfjit_portable_run"):
            getattr(dll, extension)
    if win:
        address = ct.WinDLL("kernel32").GetProcAddress
        address.argtypes = [ct.c_void_p, ct.c_void_p]
        address.restype = ct.c_void_p
    for name, ordinal in names.items():
        fn = getattr(dll, name)
        if win and address(dll._handle, int(ordinal)) != ct.cast(fn, ct.c_void_p).value:
            raise ValueError(f"{name} has the wrong ordinal, expected {ordinal}")
    dll.cfjit_caps.restype = ct.c_int64
    caps = dll.cfjit_caps()
    if caps != (135 if mac else 255):
        raise ValueError(f"unexpected threaded capabilities {caps}")
    subprocess.run([sys.executable, "-I", "-B", JIT / "tests/check_source.py", path],
                   check=True, timeout=90)
    # Make the linker resolve every declaration in both archive and shared
    # builds, without invoking any function through a mismatched prototype.
    probe.write_text('#include "cfjit.h"\nvoid (*volatile sdk_api[])(void) = {\n'
                     + "".join(f"    (void (*)(void)){name},\n" for name in names)
                     + "};\n", encoding="ascii")
    print(f"PASS {len(names)} public JIT exports, capabilities {caps}")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(strict=True), Path(sys.argv[2]))

"""Check extracted SDK tool images against an independently selected target."""
from pathlib import Path
import sys


def check_image(path, target):
    cpu, system, *_ = target.split("-")
    with path.open("rb") as f:
        header = f.read(64)
        valid = len(header) == 64
        if system == "windows":
            # e_lfanew points past a variable-size DOS stub.
            f.seek(int.from_bytes(header[60:64], "little"))
            pe = f.read(26)
            machine = {"x86_64": 0x8664, "aarch64": 0xaa64}[cpu]
            valid = (valid and header[:2] == b"MZ" and pe[:4] == b"PE\0\0"
                     and int.from_bytes(pe[4:6], "little") == machine
                     and pe[24:26] == b"\x0b\x02" and not pe[23] & 0x20)
        elif system == "macos":
            machine = {"x86_64": 0x1000007, "aarch64": 0x100000c}[cpu]
            valid = (valid and header[:4] == b"\xcf\xfa\xed\xfe"
                     and int.from_bytes(header[4:8], "little") == machine
                     and int.from_bytes(header[12:16], "little") == 2)
        elif system == "linux":
            machine = {"x86_64": 62, "aarch64": 183, "riscv64": 243}[cpu]
            valid = (valid and header[:6] == b"\x7fELF\x02\x01"
                     and int.from_bytes(header[16:18], "little") in (2, 3)
                     and int.from_bytes(header[18:20], "little") == machine)
        else:
            raise ValueError(f"unknown SDK target {target}")
    if not valid:
        raise ValueError(f"expected a native {target} executable at {path}")


def check_sdk(sdk, target, version):
    for name, expected in (("TARGET", target), ("VERSION", version)):
        if (sdk / name).read_text(encoding="ascii").splitlines() != [expected]:
            raise ValueError(f"{sdk / name} does not match {expected!r}")
    windows = target.endswith("-windows")
    for tool in ("coffee2", "tea", "tea-toolchain", "cflsp", "cfld", "cfjit", "cfprof"):
        check_image(sdk / (tool + ".exe" if windows else "bin/" + tool), target)
    print(f"PASS seven native SDK tool headers for {target} {version}")


if __name__ == "__main__":
    check_sdk(Path(sys.argv[1]), sys.argv[2], sys.argv[3])

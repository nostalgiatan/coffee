"""Create a deterministic Python zip application for the Tea SDK."""
from pathlib import Path
import sys
import zipfile
import zipimport


def build(path):
    if isinstance(__loader__, zipimport.zipimporter):
        path.write_bytes(Path(__loader__.archive).read_bytes())
        return
    with zipfile.ZipFile(path, "w") as archive:
        for name in ("toolchain.py", "tea_sdk.py", "bundle.py", "proxy.cf"):
            entry = "__main__.py" if name == "toolchain.py" else name
            archive.writestr(zipfile.ZipInfo(entry), Path(__file__).with_name(name).read_bytes())


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: python3 bundle.py OUTPUT_PATH")
    build(Path(sys.argv[1]))

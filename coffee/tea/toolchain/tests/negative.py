"""Negative tests exercised through the installed native Tea command."""
import hashlib
import io
import stat
import tarfile
import zipfile


def fixture(path, names, link=False):
    if path.suffix == ".zip":
        with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as z:
            for name in names:
                item = zipfile.ZipInfo(name)
                item.create_system = 3
                item.external_attr = ((stat.S_IFLNK if link else stat.S_IFREG) | 0o644) << 16
                z.writestr(item, b"../outside")
    else:
        with tarfile.open(path, "w:gz", format=tarfile.USTAR_FORMAT) as tar:
            for name in names:
                item = tarfile.TarInfo(name)
                if link:
                    item.type = tarfile.SYMTYPE
                    item.linkname = "../outside"
                    tar.addfile(item)
                else:
                    item.size = 2
                    tar.addfile(item, io.BytesIO(b"ok"))


def check_invalid_inputs(run, cmd, root, archive, current, pin, moved):
    run(*cmd, "update", status=1, error="offline mode")  # no network in CI
    run(*cmd, "relocate", moved / "nested", status=1)
    run(*cmd, "relocate", root, status=1)
    for bad in ("../1.0.0", "1.0.0-", "1.2", "v1.2.3/x"):
        run(*cmd, "default", bad, status=1)
    for bad in ('channel = "1.0.0"', '[toolchain]\nchannel="../1.0.0"',
                f'[toolchain]\nchannel="{current}"\noffline=false'):
        pin.write_text(bad, encoding="utf-8")
        run(*cmd, "show", status=1)
    pin.unlink()

    # Use an absent version with valid digests so bad packages reach the
    # extractor instead of failing because the version is already installed.
    version = "999.2.3"
    test = root / archive.name.replace("coffee-v" + current + "-", "coffee-v" + version + "-")
    prefix = test.name.removesuffix(".tar.gz").removesuffix(".zip")
    folder = moved / prefix.removeprefix("coffee-v")
    for members, detail in ((["../outside"], "unsafe archive path"),
                            (["NUL.txt"], "reserved archive path"),
                            (["bin/App", "Bin/tool"], "ambiguous archive path"),
                            ([".tea-toolchain.json"], "reserved SDK metadata path"),
                            (["bin", "bin/tool"], "archive path conflict"),
                            (["TARGET"], "wrong SDK TARGET"),
                            (["VERSION"], "wrong SDK VERSION"),
                            (["link"], "unsupported")):
        fixture(test, [prefix + "/" + m for m in members], link=members == ["link"])
        sha = hashlib.sha256(test.read_bytes()).hexdigest()
        run(*cmd, "install", version, "--archive", test, "--sha256", sha, status=1, error=detail)
        if folder.exists() or (root / "outside").exists() or any(moved.glob(".tea-stage-*")):
            raise AssertionError(f"unexpected files from invalid SDK {members}")
    test.write_bytes(test.read_bytes()[:-5])
    sha = hashlib.sha256(test.read_bytes()).hexdigest()
    run(*cmd, "install", version, "--archive", test, "--sha256", sha, status=1)
    checksum = test.with_name(test.name + ".sha256")
    checksum.write_text(f"{sha}  wrong-file\n", encoding="ascii")
    run(*cmd, "install", version, "--archive", test, status=1, error="expected a single checksum")
    run(*cmd, "list", expected=current)

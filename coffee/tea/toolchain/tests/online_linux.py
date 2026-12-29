"""Test the embedded Linux transport. Only --online contacts GitHub."""
import argparse
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile


# Digests of the published archives. Keep these independent of the release API.
STABLE = {
    "x86_64": "65356afb84d43ef923c9bc69277818508fdae7b93675638bfd0f4bfe35d9376e",
    "aarch64": "4098bf03a560073828977ab071821e44453aab098879a64204ddacdfc34be8c8",
}


def check(manager, online):
    image = manager.read_bytes()
    assert image.endswith(b"TEAHTTPS")
    size = int(image[-16:-8])
    assert 64 <= size < len(image) - 16
    payload = image[-16-size:-16]
    assert payload.startswith(b"\x7fELF") and payload[18:20] == image[18:20]
    assert b"/usr/bin/curl" not in image and b"/bin/curl" not in image
    with tempfile.TemporaryDirectory(prefix="Tea HTTPS 雪 ") as tmp:
        root = Path(tmp)
        home = root / "home"
        env = dict(os.environ, PATH="", TEA_TOOLCHAIN_HOME=str(home), TEA_TOOLCHAIN_OFFLINE="0")
        env.pop("TEA_TOOLCHAIN", None)

        def run(*args, error=None):
            p = subprocess.run(args, cwd=root, env=env, capture_output=True, timeout=160)
            if error is None:
                assert p.returncode == 0, p.stderr
            else:
                assert p.returncode == 1 and error in p.stderr, (p.returncode, p.stderr)
            return p.stdout

        broken = root / "tea-toolchain"
        broken.write_bytes(image[:-16] + b"99999999TEAHTTPS")
        broken.chmod(0o700)
        run(broken, "setup", "stable", error=b"invalid HTTPS transport bounds")
        assert not list(home.rglob(".tea-stage-*"))
        helper = root / "transport"
        helper.write_bytes(payload)
        helper.chmod(0o700)
        dest = root / "output"
        run(helper, "http://example.test/", "512", dest, error=b"expected an HTTPS URL")
        assert not dest.exists()
        if online:
            arch = platform.machine()
            digest = STABLE[arch]
            url = ("https://github.com/nostalgiatan/coffee/releases/download/"
                   f"v0.13.0/coffee-v0.13.0-linux-{arch}.tar.gz.sha256")
            run(helper, url, "1", dest, error=b"HTTPS transfer failed")
            assert not dest.exists()
            run(manager, "setup", "0.13.0", "--sha256", digest)
            tea = home / "bin" / "tea"
            assert tea.read_bytes() == image
            report = json.loads(run(tea, "toolchain", "doctor", "--json"))
            assert report["sha256"] == digest and report["version"] == "0.13.0"
            assert not list(home.rglob(".tea-stage-*"))
            print("Verified pinned SDK installation with empty PATH on", arch)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manager", type=Path)
    parser.add_argument("--online", action="store_true")
    args = parser.parse_args()
    check(args.manager.resolve(), args.online)

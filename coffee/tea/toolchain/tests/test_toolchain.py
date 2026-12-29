"""Offline tests. No global installation, compiler or network required."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import stat
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import bundle
import tea_sdk as sdk
import toolchain as tc


class TestToolchain(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="toolchain ")
        self.addCleanup(tmp.cleanup)
        self.temp = Path(tmp.name).resolve()
        self.home = self.temp / "home"
        self.home.mkdir()
        self.enterContext(patch.dict(os.environ, {"TEA_TOOLCHAIN_HOME": str(self.home)}))
        os.environ.pop("TEA_TOOLCHAIN", None)
        os.environ.pop("TEA_TOOLCHAIN_OFFLINE", None)

    def test_bundle_is_reproducible(self):
        a, b = self.temp / "a.pyz", self.temp / "b.pyz"
        bundle.build(a)
        bundle.build(b)
        self.assertEqual(a.read_bytes(), b.read_bytes())
        with zipfile.ZipFile(a) as z:
            self.assertEqual(set(z.namelist()), {"__main__.py", "tea_sdk.py", "bundle.py", "proxy.cf"})

    def test_release_names(self):
        self.assertEqual(sdk.version("v0.13.0-dev2"), "0.13.0-dev2")
        for v in ("v../../bin", "stable", "1", "1.0.0/", "1.0.0-x.", "1.0.0-x..y", 12, None):
            with self.subTest(v=v), self.assertRaises(sdk.Error):
                sdk.version(v)
        for system, machine, target in (("Windows", "AMD64", "windows-x86_64"),
                                        ("Darwin", "arm64", "macos-aarch64"),
                                        ("Linux", "riscv64", "linux-riscv64")):
            with patch("platform.system", return_value=system), patch("platform.machine", return_value=machine):
                self.assertEqual(sdk.host(), target)
        with patch("platform.system", return_value="Windows"), patch("platform.machine", return_value="ARM64"):
            with self.assertRaises(sdk.Error):
                sdk.host()

    def test_project_selection_never_downloads(self):
        tc.save_defaults(self.home, "1.0.0")
        work = self.temp / "root" / "src"
        work.mkdir(parents=True)
        with patch.object(Path, "cwd", return_value=work), patch.object(sdk, "fetch") as fetch:
            self.assertEqual(tc.select(self.home)[0], "1.0.0")
            (self.temp / tc.PIN).write_text('[toolchain]\nchannel="2.0.0"')
            self.assertEqual(tc.select(self.home)[0], "2.0.0")
            (work.parent / tc.PIN).write_text('[toolchain]\nchannel="3.0.0"')
            self.assertEqual(tc.select(self.home)[0], "3.0.0")
            with self.assertRaisesRegex(sdk.Error, "not installed"):
                tc.run(self.home, "tea", [])
            (work / tc.PIN).write_text('[toolchain]\nchannel="../coffee2"')
            with self.assertRaises(sdk.Error):
                tc.select(self.home)
            os.environ["TEA_TOOLCHAIN"] = "4.0.0"
            self.assertEqual(tc.select(self.home)[0], "4.0.0")
            self.assertEqual(tc.select(self.home, "5.0.0")[0], "5.0.0")
            fetch.assert_not_called()

    def test_download_and_release_digests(self):
        name = sdk.asset("0.13.0", sdk.host())
        data = b"test bytes"
        sha = hashlib.sha256(data).hexdigest()
        check = f"{sha}  {name}\n".encode()
        info = dict(tag_name="v0.13.0", draft=False, prerelease=False,
                    assets=[dict(name=name, digest="sha256:" + sha),
                            dict(name=name + ".sha256", digest="sha256:" + hashlib.sha256(check).hexdigest())])

        def mock(payload):
            return patch.object(sdk, "fetch", side_effect=[io.BytesIO(json.dumps(info).encode()),
                                                         io.BytesIO(check), io.BytesIO(payload)])
        with mock(data) as fetch:
            v, p, result = sdk.acquire("stable", sdk.host(), self.temp)
            self.assertEqual((v, p.read_bytes(), result), ("0.13.0", data, sha))
            self.assertTrue(fetch.call_args_list[0].args[0].endswith("/releases/latest"))
            self.assertTrue(fetch.call_args_list[-1].args[0].endswith("/v0.13.0/" + name))
        with mock(b"altered"), self.assertRaisesRegex(sdk.Error, "SHA-256 mismatch"):
            sdk.acquire("0.13.0", sdk.host(), self.home)
        with mock(data), self.assertRaisesRegex(sdk.Error, "tag mismatch"):
            sdk.acquire("0.12.2", sdk.host(), self.home)
        info["prerelease"] = True
        with mock(data), self.assertRaisesRegex(sdk.Error, "not stable"):
            sdk.acquire("stable", sdk.host(), self.home)
        info["prerelease"] = False
        info["assets"][1]["digest"] = "sha256:" + "0" * 64
        with mock(data), self.assertRaisesRegex(sdk.Error, "disagree"):
            sdk.acquire("stable", sdk.host(), self.home)

    def test_offline_and_bad_headers(self):
        os.environ["TEA_TOOLCHAIN_OFFLINE"] = "1"
        with patch.object(sdk, "fetch") as fetch, self.assertRaisesRegex(sdk.Error, "offline"):
            sdk.acquire("stable", sdk.host(), self.temp)
        fetch.assert_not_called()
        with self.assertRaisesRegex(sdk.Error, "HTTPS"):
            sdk.HTTPSOnly().redirect_request(None, None, 301, "", {}, "http://invalid.test/archive")
        with self.assertRaises(sdk.Error):
            sdk.checksum(b"0" * 64 + b"  other.zip", "sdk.zip")
        with self.assertRaisesRegex(sdk.Error, "size limit"):
            sdk.copy_limited(io.BytesIO(b"abcd"), self.temp / "file", 3)

    def test_reject_ambiguous_paths_and_links(self):
        bad = ["../escape", "kit/../escape", "/kit/name", "kit/C:/path", "kit/.tea-toolchain.json",
               "kit//name", "kit/./name", "kit/s\\file", "kit/file:stream", "kit/con.txt",
               "kit/trailing.", "kit/aux", "kit/file ", "kit/Bin/Tea", "kit/bin/TEA"]
        for i, member in enumerate(bad):
            p = self.temp / f"{i}.zip"
            with zipfile.ZipFile(p, "w") as z:
                z.writestr("kit/bin/tea", b"ok")
                z.writestr(member, b"bad")
            # Windows zipfile normalizes separators while writing. Restore
            # the original bytes in both the local and central directory.
            if "\\" in member:
                p.write_bytes(p.read_bytes().replace(b"kit/s/file", member.encode()))
            with self.subTest(name=member), self.assertRaises(sdk.Error):
                sdk.unpack(p, self.temp / str(i), "kit")
        with zipfile.ZipFile(self.temp / "link.zip", "w") as z:
            item = zipfile.ZipInfo("kit/link")
            item.external_attr = stat.S_IFLNK << 16
            z.writestr(item, "../escape")
        with self.assertRaises(sdk.Error):
            sdk.unpack(self.temp / "link.zip", self.temp / "zlink", "kit")
        for i, kind in enumerate((tarfile.SYMTYPE, tarfile.LNKTYPE, tarfile.FIFOTYPE)):
            folder = self.temp / f"tar{i}"
            folder.mkdir()
            path = folder / "file.tar.gz"
            with tarfile.open(path, "w:gz") as t:
                item = tarfile.TarInfo("kit/link")
                item.type = kind
                item.linkname = "../escape"
                t.addfile(item)
            with self.assertRaises(sdk.Error):
                sdk.unpack(path, folder / "sdk", "kit")
        self.assertFalse((self.temp / "escape").exists())

    def fake(self, v):
        p = self.temp / sdk.asset(v, sdk.host())
        prefix = f"coffee-v{v}-{sdk.host()}"
        name = prefix + "/test"
        if p.suffix == ".zip":
            with zipfile.ZipFile(p, "w") as z:
                z.writestr(name, b"ok")
        else:
            with tarfile.open(p, "w:gz") as t:
                item = tarfile.TarInfo(name)
                item.size = 2
                item.mode = 0o4777
                t.addfile(item, io.BytesIO(b"ok"))
        sha = hashlib.sha256(p.read_bytes()).hexdigest()
        return argparse.Namespace(channel=v, archive=p, sha256=sha, action="install")

    def test_config_offline_and_override(self):
        tc.cli(self.home, ["config", "--offline", "on"])
        self.assertTrue(tc.config(self.home)["offline"])
        with patch.object(tc, "acquire") as acquire:
            with self.assertRaisesRegex(sdk.Error, "offline"):
                tc.cli(self.home, ["update"])
            acquire.assert_not_called()
        with patch.dict(os.environ, {"TEA_TOOLCHAIN_OFFLINE": "0"}):
            self.assertFalse(tc.offline(tc.config(self.home)))
        tc.cli(self.home, ["config", "--offline", "off"])
        with patch.dict(os.environ, {"TEA_TOOLCHAIN_OFFLINE": "1"}):
            self.assertTrue(tc.offline(tc.config(self.home)))
        self.assertFalse(tc.offline(tc.config(self.home)))
        for bad in ('directory = "relative"', 'offline = "false"', 'other = true'):
            (self.home / "config.toml").write_text(bad)
            with self.subTest(bad=bad), self.assertRaises(sdk.Error):
                tc.storage(self.home)

    def test_relocate_and_restore(self):
        new = self.temp / "other & kit"
        old = tc.storage(self.home)
        tc.cli(self.home, ["config", "--offline", "on"])
        with patch.object(tc, "smoke"):
            for v in ("1.0.0", "2.0.0"):
                tc.install(self.home, self.fake(v))
            tc.cli(self.home, ["relocate", str(new)])
            self.assertEqual(tc.storage(self.home), new)
            self.assertTrue(tc.config(self.home)["offline"])
            for v in ("1.0.0", "2.0.0"):
                name = tc.installed(self.home, v).name
                for directory in (old, new):
                    self.assertEqual((directory / name / "test").read_bytes(), b"ok")
            tc.install(self.home, self.fake("3.0.0"))
            tc.activate(self.home, "3.0.0")
            with self.assertRaisesRegex(sdk.Error, "shared default"):
                tc.cli(self.home, ["relocate", "--rollback"])
            self.assertEqual(tc.storage(self.home), new)
            tc.activate(self.home, "1.0.0")
            tc.cli(self.home, ["relocate", "--rollback"])
            self.assertEqual(tc.storage(self.home), old)
            self.assertFalse(tc.installed(self.home, "3.0.0").exists())
            tc.cli(self.home, ["relocate", "--rollback"])
            self.assertTrue(tc.installed(self.home, "3.0.0").exists())

    def test_relocate_fails_without_switching(self):
        old = tc.storage(self.home)
        new = self.temp / "new"
        with patch.object(tc, "smoke"):
            tc.install(self.home, self.fake("1.0.0"))
        for bad in ("relative", self.home, self.home / "bin" / "child", old / "nested", self.temp):
            with self.subTest(bad=bad), self.assertRaises(sdk.Error):
                tc.cli(self.home, ["relocate", str(bad)])
        with patch.object(tc.shutil, "copytree", side_effect=OSError("full disk")):
            with self.assertRaisesRegex(OSError, "full disk"):
                tc.cli(self.home, ["relocate", str(new)])
        with patch.object(tc, "smoke", side_effect=sdk.Error("bad copy")):
            with self.assertRaisesRegex(sdk.Error, "bad copy"):
                tc.cli(self.home, ["relocate", str(new)])
        self.assertFalse(new.exists())
        self.assertEqual(tc.storage(self.home), old)
        original = tc.installed(self.home, "1.0.0") / "test"
        self.assertEqual(original.read_bytes(), b"ok")
        original.write_bytes(b"altered")
        with self.assertRaisesRegex(sdk.Error, "modified"):
            tc.cli(self.home, ["relocate", str(new)])
        self.assertFalse(new.exists())
        self.assertEqual(tc.storage(self.home), old)

    def test_failed_install_and_rollback(self):
        a, b = self.fake("1.0.0"), self.fake("2.0.0")
        with patch.object(tc, "smoke"):
            tc.install(self.home, a)
            tc.install(self.home, a)
            with patch.object(tc, "smoke", side_effect=sdk.Error("cannot start")):
                with self.assertRaises(sdk.Error):
                    tc.install(self.home, b)
            self.assertFalse(tc.installed(self.home, b.channel).exists())
            self.assertEqual(tc.state(self.home)["default"], a.channel)
            with self.assertRaisesRegex(sdk.Error, "another"):
                with tc.modifying(self.home), tc.modifying(self.home):
                    pass
            tc.install(self.home, b)
            tc.cli(self.home, ["default", b.channel])
            tc.cli(self.home, ["rollback"])
            self.assertEqual(tc.state(self.home)["default"], a.channel)
            self.assertRaises(sdk.Error, tc.uninstall, self.home, a.channel)
            root = tc.installed(self.home, b.channel)
            if os.name != "nt":
                self.assertEqual((root / "test").stat().st_mode & 0o7777, 0o755)
            (root / "mine").write_text("unrelated file")
            self.assertRaises(sdk.Error, tc.uninstall, self.home, b.channel)
            (root / "mine").unlink()
            (root / "test").write_text("changed")
            self.assertRaises(sdk.Error, tc.activate, self.home, b.channel)
            self.assertEqual(tc.state(self.home)["default"], a.channel)
            (root / "test").write_bytes(b"ok")
            tc.uninstall(self.home, b.channel)
            self.assertFalse(root.exists())
            self.assertIsNone(tc.state(self.home).get("previous"))


if __name__ == "__main__":
    unittest.main()

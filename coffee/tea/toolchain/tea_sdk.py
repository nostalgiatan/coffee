"""Acquire and unpack a Coffee release into a private staging directory."""
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import stat
import tarfile
import unicodedata
import urllib.error
import urllib.request
import zipfile


class Error(Exception):
    """An actionable user or package error."""


REPO = "nostalgiatan/coffee"
ARCHIVE_LIMIT = 128 << 20
UNPACK_LIMIT = 512 << 20
ENTRY_LIMIT = 10000
RELEASE = re.compile(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[A-Za-z0-9]+(?:[._-][A-Za-z0-9]+)*)?")


def version(text):
    if isinstance(text, str):
        number = text.removeprefix("v")
        if len(number) <= 64 and RELEASE.fullmatch(number):
            return number
    raise Error("expected a release version such as 0.13.0 or 0.13.0-dev2")


def host():
    system = platform.system()
    machine = platform.machine().lower()
    cpu = {"amd64": "x86_64", "arm64": "aarch64"}.get(machine, machine)
    supported = {"Linux": ("x86_64", "aarch64", "riscv64"),
                 "Darwin": ("x86_64", "aarch64"), "Windows": ("x86_64",)}
    if cpu not in supported.get(system, ()):
        raise Error(f"no native Coffee release package for {system} {machine}")
    return ("macos" if system == "Darwin" else system.lower()) + "-" + cpu


def asset(number, target):
    suffix = ".zip" if target.startswith("windows-") else ".tar.gz"
    return f"coffee-v{number}-{target}{suffix}"


def digest(value):
    if not isinstance(value, str) or not re.fullmatch("[a-fA-F0-9]{64}", value):
        raise Error("expected a SHA-256 digest of 64 hex digits")
    return value.lower()


def checksum(data, name):
    fields = data.decode("ascii").strip().split()
    if len(fields) != 2 or fields[1].removeprefix("*") != name:
        raise Error(f"expected a single checksum for {name}")
    return digest(fields[0])


class HTTPSOnly(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if not newurl.startswith("https://"):
            raise Error("refusing a download redirect outside HTTPS")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "tea-toolchain"})
    return urllib.request.build_opener(HTTPSOnly()).open(request, timeout=45)


def small_file(handle, limit=4096):
    data = handle.read(limit + 1)
    if len(data) > limit:
        raise Error("metadata exceeds size limit")
    return data


def official(channel, target):
    """Use public GitHub metadata for the published digest, independent of redirects."""
    release = "latest" if channel == "stable" else "tags/v" + version(channel)
    try:
        with fetch(f"https://api.github.com/repos/{REPO}/releases/{release}") as response:
            info = json.loads(small_file(response, 2 << 20))
    except urllib.error.HTTPError as exc:
        if exc.code in (403, 429):
            raise Error(f"GitHub API denied access ({exc.code}). Retry with an exact "
                        "version and a trusted --sha256, or use --archive.") from exc
        raise
    if not isinstance(info, dict) or info.get("draft") is not False:
        raise Error("invalid or unpublished release")
    number = version(info.get("tag_name"))
    if channel == "stable":
        if info.get("prerelease") is not False or "-" in number:
            raise Error("the latest release is not stable")
    elif number != version(channel):
        raise Error("release tag mismatch")
    name = asset(number, target)
    files = info.get("assets")
    if not isinstance(files, list):
        raise Error("release has no assets")
    sums = {}
    for entry in files:
        if not isinstance(entry, dict) or entry.get("name") not in (name, name + ".sha256"):
            continue
        value = entry.get("digest")
        if not isinstance(value, str) or not value.startswith("sha256:") or entry["name"] in sums:
            raise Error(f"ambiguous or missing GitHub digest for {entry['name']}")
        sums[entry["name"]] = digest(value[7:])
    if len(sums) != 2:
        raise Error(f"release v{number} lacks {name} or its checksum")
    url = f"https://github.com/{REPO}/releases/download/v{number}/{name}"
    with fetch(url + ".sha256") as response:
        data = small_file(response)
    if (hashlib.sha256(data).hexdigest() != sums[name + ".sha256"]
            or checksum(data, name) != sums[name]):
        raise Error("release metadata and checksum disagree")
    return number, url, sums[name]


def copy_limited(src, dst, limit):
    checksum = hashlib.sha256()
    size = 0
    with dst.open("xb") as output:
        while chunk := src.read(128 << 10):
            size += len(chunk)
            if size > limit:
                raise Error(f"size limit exceeded while reading {dst.name}")
            checksum.update(chunk)
            output.write(chunk)
    return checksum.hexdigest(), size


def acquire(channel, target, stage, archive=None, expected=None):
    """Hash one private copy, then extract exactly those bytes."""
    if expected is not None:
        expected = digest(expected)
    if archive is not None:
        number = version(channel)
        name = asset(number, target)
        if archive.name != name:
            raise Error(f"expected the native archive {name}")
        if expected is None:
            with archive.with_name(name + ".sha256").open("rb") as handle:
                expected = checksum(small_file(handle), name)
        source = archive.open("rb")
    else:
        if os.environ.get("TEA_TOOLCHAIN_OFFLINE") == "1":
            raise Error("offline mode requires --archive PATH")
        if expected is not None and channel != "stable":
            # An independent pin lets exact installs work without API quota.
            number = version(channel)
            name = asset(number, target)
            url = f"https://github.com/{REPO}/releases/download/v{number}/{name}"
            with fetch(url + ".sha256") as response:
                published = checksum(small_file(response), name)
        else:
            number, url, published = official(channel, target)
        if expected is not None and expected != published:
            raise Error("release digest differs from --sha256")
        expected = published
        source = fetch(url)
    path = stage / asset(number, target)
    with source:
        actual, _ = copy_limited(source, path, ARCHIVE_LIMIT)
    if actual != expected:
        raise Error(f"SHA-256 mismatch for {path.name}")
    return number, path, actual


def safe_name(value):
    """Reject paths that alias another member on a supported host."""
    if (not value or value in (".", "..") or value.endswith((" ", "."))
            or re.search(r'[\x00-\x1f<>:"\\|?*]', value)
            or re.fullmatch(r"CON|PRN|AUX|NUL|(?:COM|LPT)[0-9¹²³]",
                            value.split(".")[0].rstrip(), re.I)):
        raise Error(f"unsafe archive path component {value!r}")
    return unicodedata.normalize("NFC", value).casefold()


def entries(package, zip_format):
    if zip_format:
        for info in package.infolist():
            kind = stat.S_IFMT(info.external_attr >> 16)
            if kind not in (0, stat.S_IFREG, stat.S_IFDIR) or info.flag_bits & 1:
                raise Error("links, special files and encrypted entries are not supported")
            if info.orig_filename != info.filename:
                raise Error("invalid ZIP filename")
            yield info.filename, info.is_dir(), info.file_size, 0, info
    else:
        for info in package:
            if not (info.isfile() or info.isdir()) or info.issparse():
                raise Error("links, special files and sparse entries are not supported")
            yield info.name, info.isdir(), info.size, info.mode, info


def unpack(path, destination, prefix):
    """No archive member controls links, owners, privileged bits or absolute paths."""
    destination.mkdir(mode=0o700)
    zip_format = path.suffix == ".zip"
    if zip_format:
        package = zipfile.ZipFile(path)
    else:
        # Bound the full tar stream, including headers, before parsing member metadata.
        import gzip
        raw = destination.parent / "archive.tar"
        with gzip.open(path, "rb") as stream:
            copy_limited(stream, raw, UNPACK_LIMIT)
        package = tarfile.open(raw, "r:")
    seen, spellings, files = set(), {}, {}
    total = 0
    with package:
        for i, (name, directory, size, mode, entry) in enumerate(entries(package, zip_format)):
            parts = name.removesuffix("/").split("/")
            if i >= ENTRY_LIMIT or len(parts) > 48 or len(name) > 1024:
                raise Error("too many or too deeply nested archive entries")
            if parts[0] != prefix or (len(parts) == 1 and not directory):
                raise Error(f"expected all entries under {prefix}/")
            key = ()
            for part in parts[1:]:
                key += (safe_name(part),)
                if spellings.setdefault(key, part) != part:
                    raise Error(f"ambiguous archive path {name!r}")
            if key in seen or key[:1] == (".tea-toolchain.json",):
                raise Error(f"duplicate or reserved archive path {name!r}")
            seen.add(key)
            dest = destination.joinpath(*parts[1:])
            if directory:
                if size:
                    raise Error("unexpected directory contents")
                dest.mkdir(parents=True, exist_ok=True)
                continue
            total += size
            if size < 0 or total > UNPACK_LIMIT:
                raise Error("unpacked archive exceeds size limit")
            dest.parent.mkdir(parents=True, exist_ok=True)
            with (package.open(entry) if zip_format else package.extractfile(entry)) as source:
                sha, actual = copy_limited(source, dest, size)
            if actual != size:
                raise Error(f"truncated archive member {name!r}")
            if os.name != "nt":
                dest.chmod(0o755 if mode & 0o111 else 0o644)
            files["/".join(parts[1:])] = sha
    return files

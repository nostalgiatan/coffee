"""Exercise the installed Tea project and cflsp from a separate directory."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def frame(method, params=None, request=None):
    message = {"jsonrpc": "2.0", "method": method}
    if params is not None:
        message["params"] = params
    if request is not None:
        message["id"] = request
    data = json.dumps(message, ensure_ascii=False).encode()
    return f"Content-Length: {len(data)}\r\n\r\n".encode() + data


def responses(raw):
    while raw:
        headers, sep, raw = raw.partition(b"\r\n\r\n")
        lengths = [h.split(b":", 1)[1].strip() for h in headers.splitlines()
                   if h.lower().startswith(b"content-length:")]
        require(sep and len(lengths) == 1 and lengths[0].isdigit(), headers)
        size = int(lengths[0])
        require(0 < size <= len(raw), f"Invalid LSP frame length {size}")
        msg = json.loads(raw[:size])
        require(msg.get("jsonrpc") == "2.0" and "error" not in msg, msg)
        yield msg
        raw = raw[size:]


def editor(work, run):
    # As in lsp/tests/test_session.cf, change an open dependency without
    # saving it and close the overlay to recover the original disk symbols.
    main = work / "src/main.cf"
    dep = work / "local/src/tools.cf"
    disk = dep.read_bytes()
    uri, leaf = main.as_uri(), dep.as_uri()
    opened = disk.decode() + "def another() -> int: return 7\n"
    query = {"textDocument": {"uri": uri}, "position": {"line": 2, "character": 13}}

    def start(name, text):
        return frame("textDocument/didOpen", {"textDocument": {
            "uri": name, "languageId": "coffee", "version": 1, "text": text}})

    commands = [
        frame("initialize", {"rootUri": work.as_uri(), "capabilities": {}}, 1),
        frame("initialized", {}),
        start(uri, main.read_text(encoding="utf-8")),
        frame("textDocument/completion", query, 2),
        start(leaf, opened),
        frame("textDocument/completion", query, 3),
        frame("textDocument/didChange", {
            "textDocument": {"uri": leaf, "version": 2},
            "contentChanges": [{"range": {"start": {"line": 0, "character": 4},
                                           "end": {"line": 0, "character": 10}},
                                "text": "revised"}]}),
        frame("textDocument/completion", query, 4),
        frame("textDocument/didClose", {"textDocument": {"uri": leaf}}),
        frame("textDocument/completion", query, 5),
        frame("shutdown", {}, 6),
        frame("exit"),
    ]
    replies = list(responses(run("cflsp", "-I", "local/src", data=b"".join(commands))))

    def result(number):
        require(replies, f"Missing response to {number}")
        msg = replies.pop(0)
        require(msg.get("id") == number and "result" in msg, msg)
        return msg["result"]

    def diagnostics(name, version, failed=False):
        require(replies, f"Missing diagnostics for {name}")
        msg = replies.pop(0)
        require(msg.get("method") == "textDocument/publishDiagnostics", msg)
        payload = msg["params"]
        require(payload["uri"] == name and payload["version"] == version, msg)
        errors = payload["diagnostics"]
        if failed:
            require(any("answer" in error["message"] for error in errors), msg)
        else:
            require(errors == [], msg)

    def complete(number, *labels):
        items = result(number)
        require(sorted(x["label"] for x in items) == sorted(labels), items)
        for item in items:
            require(item["textEdit"]["newText"] == item["label"], item)

    welcome = result(1)
    require(welcome["serverInfo"]["name"] == "cflsp", welcome)
    caps = welcome["capabilities"]
    require(caps["positionEncoding"] == "utf-16" and caps["textDocumentSync"]["change"] == 2
            and "." in caps["completionProvider"]["triggerCharacters"], caps)
    diagnostics(uri, 1)
    complete(2, "answer")
    diagnostics(leaf, 1)
    diagnostics(uri, 1)
    complete(3, "answer", "another")
    diagnostics(leaf, 2)
    diagnostics(uri, 1, failed=True)
    complete(4, "revised", "another")
    diagnostics(leaf, 2)
    diagnostics(uri, 1)
    complete(5, "answer")
    require(result(6) is None and not replies, replies)
    require(dep.read_bytes() == disk, "Editor changed the file on disk")
    print("PASS cflsp initialization, diagnostics, completions, overlay and close")


def check(sdk, work):
    windows = os.name == "nt"
    suffix = ".exe" if windows else ""
    tools = sdk if windows else sdk / "bin"
    env = dict(os.environ, PATH=str(tools), TMPDIR=str(work), TEMP=str(work), TMP=str(work))
    for key in ("CC", "COFFEE_HOME", "COFFEE2", "LD_LIBRARY_PATH", "DYLD_LIBRARY_PATH"):
        env.pop(key, None)

    def run(name, *args, code=0, data=b""):
        cmd = [tools / (name + suffix), *args]
        p = subprocess.run(cmd, cwd=work, input=data, capture_output=True, env=env, timeout=90)
        require(p.returncode == code, f"{cmd} returned {p.returncode}, expected {code}\n"
                + (p.stdout + p.stderr).decode(errors="replace"))
        return p.stdout

    run("tea", "init", "demo")
    dep = work / "local/src/tools.cf"
    dep.parent.mkdir(parents=True)
    dep.write_bytes(b"def answer() -> int: return 42\n")
    (work / "local/coffee.toml").write_bytes(b'[package]\nname = "tools"\n')
    with (work / "coffee.toml").open("ab") as manifest:
        manifest.write(b'\n[dependencies]\ntools = "local"\n')
    (work / "src/main.cf").write_bytes(
        b"import tools as t\ndef main() -> int:\n    return t.answer()\n")
    (work / "tests/test_main.cf").write_bytes(
        b"from tools import answer\ndef main() -> int:\n    return answer() - 42\n")
    run("tea", "lock")
    lock = (work / "coffee.lock").read_bytes()
    run("tea", "lock", "--check")
    for action in ("check", "build"):
        run("tea", action, "--locked", "-j", "1")
    require((work / ("target/build/demo" + suffix)).is_file(), "Missing build artifact")
    run("tea", "run", "--locked", "-j", "1", code=42)
    report = json.loads(run("tea", "test", "--locked", "--json", "-j", "1", "tests/test_main.cf"))
    require(report["file"] == "tests/test_main.cf" and report["status"] == "success"
            and report["exit_code"] == 0, report)
    editor(work, run)
    dep.write_bytes(b"def answer() -> int: return 43\n")
    run("tea", "lock", "--check", code=1)
    run("tea", "run", "--locked", "-j", "1", code=1)
    require((work / "coffee.lock").read_bytes() == lock, "Locked run rewrote dependency lock")
    run("tea", "lock")
    run("tea", "run", "--locked", "-j", "1", code=43)
    print("PASS Tea offline dependency, build, run, test, stale lock and relock")


if __name__ == "__main__":
    sdk = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="Coffee editor ") as temp:
        check(sdk, Path(temp).resolve())

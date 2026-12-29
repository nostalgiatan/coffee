"""End-to-end integration test for `cfjit-host` with Python (and optional JS) clients."""

import os
import shutil
import subprocess
import sys
import tempfile
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "python"))
from cfjit_client import CfjitClient, HostError


def test_tcp_shutdown(host_bin):
    """Wake an idle accept loop only after the final reply has been sent."""
    with subprocess.Popen(
        [host_bin, "--tcp", "127.0.0.1:0"], stdout=subprocess.PIPE, text=True
    ) as proc:
        try:
            ready = proc.stdout.readline().strip()
            assert ready.startswith("listening tcp:127.0.0.1:"), ready
            address = ("127.0.0.1", int(ready.rsplit(":", 1)[1]))
            with CfjitClient(tcp=address) as idle:
                assert idle.ping()
                for _ in range(8):
                    with CfjitClient(tcp=address) as peer:
                        assert peer.ping()
                assert idle.shutdown()
                # No new client is required to get the accept loop unstuck.
                assert proc.wait(timeout=5) == 0
        finally:
            if proc.poll() is None:
                proc.kill()


def main():
    host_bin = os.environ["CFJIT_HOST_BIN"]
    test_tcp_shutdown(host_bin)
    plugin_path = os.environ["CFJIT_WORKER_PLUGIN"]
    with open(plugin_path, "rb") as f:
        plugin = f.read()

    tmp = tempfile.mkdtemp(prefix="cfjit-host-it-")
    sock_path = os.path.join(tmp, "cfjit.sock")
    env = os.environ.copy()
    proc = subprocess.Popen(
        [host_bin, "--socket", sock_path],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        ready = proc.stdout.readline().strip()
        assert ready == f"listening unix:{sock_path}", f"unexpected ready line: {ready!r}"

        with CfjitClient(socket_path=sock_path) as c:
            assert c.ping() is True
            assert c.caps() & 127 == 127
            assert c.list_modules() == []

            assert c.register("host_scale", lambda x: 3 * x, arity=1) == 0
            mod = c.load(plugin)
            assert mod > 0
            assert c.list_modules() == [mod]
            assert c.call_i64("eight", 1, 2, 3, 4, 5, 6, 7, 8) == 204
            assert c.call_i64("compute", 7) == 22
            c.call_void("clear")

            # Hot replace via owner_replace
            mod2 = c.replace(mod, plugin)
            assert mod2 == mod
            assert c.drain() is True
            assert c.call_i64("eight", 1, 2, 3, 4, 5, 6, 7, 8) == 204

            # Error path
            try:
                c.call_i64("missing")
                raise AssertionError("expected HostError for missing entry")
            except HostError as e:
                assert e.code < 0

            # Multi-client concurrency
            errors = []

            def worker():
                try:
                    with CfjitClient(socket_path=sock_path) as wc:
                        for _ in range(5):
                            assert wc.call_i64("eight", 1, 2, 3, 4, 5, 6, 7, 8) == 204
                except Exception as exc:
                    errors.append(exc)

            threads = [threading.Thread(target=worker) for _ in range(2)]
            for t in threads:
                t.start()
            for t in threads:
                t.join(timeout=10)
                assert not t.is_alive(), "client thread did not finish"
            assert not errors, f"concurrent client errors: {errors}"

            # Optional JS client end-to-end check
            if shutil.which("node"):
                js_env = env.copy()
                js_env["CFJIT_HOST_SOCKET"] = sock_path
                js_env["CFJIT_WORKER_PLUGIN"] = plugin_path
                subprocess.run(
                    ["node", os.path.join(HERE, "js", "test_client.mjs")],
                    env=js_env,
                    check=True,
                )

            c.unload(mod)
            assert c.list_modules() == []
            assert c.shutdown() is True

        rc = proc.wait(timeout=5)
        assert rc == 0, f"expected clean exit 0, got {rc}"
        assert not os.path.exists(sock_path), "socket file should be removed on shutdown"
        print("cfjit-host end-to-end integration test PASSED")
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    main()

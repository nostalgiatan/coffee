"""Zero-dependency Python client for the cross-process `cfjit-host` daemon."""

import base64
import json
import socket
import struct
from typing import List


class HostError(RuntimeError):
    """Error reported by `cfjit-host`."""

    def __init__(self, code, message):
        self.code = code
        self.message = message
        super().__init__(f"cfjit-host ({code}): {message}")


class CfjitClient:
    """Connect to a running `cfjit-host` via Unix socket path or (host, port)."""

    def __init__(self, *, socket_path=None, tcp=None, timeout=10.0):
        if (socket_path is None) == (tcp is None):
            raise ValueError("pass exactly one of socket_path or tcp=(host, port)")
        if socket_path is not None:
            self._sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            self._sock.settimeout(timeout)
            self._sock.connect(socket_path)
        else:
            host, port = tcp
            self._sock = socket.create_connection((host, int(port)), timeout=timeout)
        self._callbacks = {}

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        try:
            self._sock.close()
        except OSError:
            pass

    def _recv_exact(self, n):
        chunks = []
        remaining = n
        while remaining > 0:
            part = self._sock.recv(remaining)
            if not part:
                raise ConnectionError("cfjit-host closed connection")
            chunks.append(part)
            remaining -= len(part)
        return b"".join(chunks)

    def _request(self, payload):
        raw = json.dumps(payload, separators=(",", ":")).encode("utf-8")
        self._sock.sendall(struct.pack("<I", len(raw)) + raw)
        while True:
            (resp_len,) = struct.unpack("<I", self._recv_exact(4))
            resp = json.loads(self._recv_exact(resp_len).decode("utf-8"))
            if resp.get("op") == "callback":
                fn = self._callbacks.get(resp["name"])
                val = int(fn(*resp.get("args", []))) if fn else 0
                cb_raw = json.dumps({"op": "callback_ret", "value": val}, separators=(",", ":")).encode("utf-8")
                self._sock.sendall(struct.pack("<I", len(cb_raw)) + cb_raw)
                continue
            if not resp.get("ok"):
                raise HostError(resp.get("code", -1), resp.get("error", "unknown error"))
            return resp

    def ping(self) -> bool:
        return bool(self._request({"op": "ping"}).get("pong"))

    def caps(self) -> int:
        return int(self._request({"op": "caps"})["caps"])

    def register(self, name: str, fn, arity: int = 1) -> int:
        if not callable(fn):
            raise TypeError("callback must be callable")
        self._callbacks[name] = fn
        return int(self._request({"op": "register_cb", "name": name, "arity": int(arity)})["slot"])

    def list_modules(self) -> List[int]:
        return [int(x) for x in self._request({"op": "list_modules"})["modules"]]

    def load(self, data: bytes) -> int:
        b64 = base64.b64encode(data).decode("ascii")
        return int(self._request({"op": "load", "data": b64})["module"])

    def replace(self, module: int, data: bytes) -> int:
        b64 = base64.b64encode(data).decode("ascii")
        return int(self._request({"op": "replace", "module": int(module), "data": b64})["module"])

    def drain(self) -> bool:
        return bool(self._request({"op": "drain"}).get("drained"))

    def unload(self, module: int):
        self._request({"op": "unload", "module": int(module)})

    def call_i64(self, name: str, *args: int) -> int:
        if len(args) > 8:
            raise ValueError("expected 0 to 8 i64 arguments")
        return int(self._request({"op": "call_i64", "name": name, "args": list(args)})["value"])

    def call_void(self, name: str, *args: int):
        if len(args) > 8:
            raise ValueError("expected 0 to 8 i64 arguments")
        self._request({"op": "call_void", "name": name, "args": list(args)})

    def map_i64(self, name: str, inputs, workers: int = 1) -> List[int]:
        vals = [int(x) for x in inputs]
        if not vals:
            raise ValueError("map inputs must be nonempty")
        resp = self._request({"op": "map_i64", "name": name, "inputs": vals, "workers": int(workers)})
        return [int(x) for x in resp["values"]]

    def run_i64(self, exe: str, data: bytes, name: str, *args: int, mode: str = "worker", timeout_ms: int = 0, heap_mb: int = 0) -> int:
        if len(args) > 8:
            raise ValueError("expected 0 to 8 i64 arguments")
        b64 = base64.b64encode(data).decode("ascii")
        resp = self._request({
            "op": "run_i64",
            "exe": exe,
            "data": b64,
            "name": name,
            "args": list(args),
            "mode": mode,
            "timeout_ms": int(timeout_ms),
            "heap_mb": int(heap_mb),
        })
        return int(resp["value"])

    def run_void(self, exe: str, data: bytes, name: str, *args: int, mode: str = "worker", timeout_ms: int = 0, heap_mb: int = 0):
        if len(args) > 8:
            raise ValueError("expected 0 to 8 i64 arguments")
        b64 = base64.b64encode(data).decode("ascii")
        self._request({
            "op": "run_void",
            "exe": exe,
            "data": b64,
            "name": name,
            "args": list(args),
            "mode": mode,
            "timeout_ms": int(timeout_ms),
            "heap_mb": int(heap_mb),
        })

    def shutdown(self) -> bool:
        return bool(self._request({"op": "shutdown"}).get("shutting_down"))

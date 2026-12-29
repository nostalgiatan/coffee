"""Verify connection identities and collect client wall times on IPv4 loopback."""
import argparse
import csv
import selectors
import socket
import subprocess
import tempfile
from pathlib import Path

OK = b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok"
# Each row specifies the listener and the accepted connection. Replays,
# unplanned reconnects or a request sent to the wrong origin fail the test.
CHECK = [
    (0, 1, "/one"), (1, 2, "/two"), (0, 1, "/echo"), (0, 1, "/close"),
    (0, 3, "/eof"), (0, 4, "/framed"), (0, 4, "/ambiguous"),
    (0, 5, "/recover"), (1, 2, "/again"), (0, 6, "/after-clear"),
    (0, 7, "/first"), (1, 8, "/evict"), (0, 9, "/last"), (0, 10, "/new"),
]


def exchange(peer, port, path, persistent):
    connection = "keep-alive" if persistent else "close"
    post = path in ("/echo", "/ambiguous")
    request = (f"{'POST' if post else 'GET'} {path} HTTP/1.1\r\n"
               f"Host: 127.0.0.1:{port}\r\nConnection: {connection}\r\n").encode()
    if path == "/echo":
        request += b"Content-Length: 3\r\nContent-Type: application/octet-stream\r\n\r\nx\0z"
    elif path == "/ambiguous":
        request += b"Content-Length: 4\r\nContent-Type: text/plain\r\n\r\nonce"
    else:
        request += b"\r\n"
    data = b""
    while len(data) < len(request):
        part = peer.recv(4096)
        if not part or not request.startswith(data + part):
            raise ValueError((path, data + part, request))
        data += part
    if path == "/echo":
        peer.sendall(b"HTTP/1.1 103 Early Hints\r\n\r\nHTTP/1.1 200 OK\r\n"
                     b"Transfer-Encoding: chunked\r\n\r\n3\r\nx\0z\r\n0\r\nX-End: yes\r\n\r\n")
    elif path == "/close":
        peer.sendall(b"HTTP/1.1 200 OK\r\nConnection: keep-alive\r\n"
                     b"Connection: foo, ClOsE\r\nContent-Length: 2\r\n\r\nok")
    elif path == "/eof":
        peer.sendall(b"HTTP/1.1 200 OK\r\n\r\nok")
        peer.shutdown(socket.SHUT_WR)
    elif path == "/ambiguous":
        peer.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\nTransfer-Encoding: chunked\r\n\r\n")
    else:
        peer.sendall(OK)


def serve(sel, proc, mode, ports):
    persistent = mode in ("check", "pool")
    expected = CHECK if mode == "check" else [
        (0, 1 if persistent else i + 1, "/bench") for i in range(104)
    ]
    accepted = done = 0
    while done < len(expected) or len(sel.get_map()) > 2:
        ready = sel.select(6)
        if not ready:
            raise TimeoutError((mode, done, proc.poll()))
        for key, _ in ready:
            sock = key.fileobj
            index, number = key.data
            if number == 0:
                peer, _ = sock.accept()
                peer.settimeout(5)
                peer.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                accepted += 1
                sel.register(peer, selectors.EVENT_READ, (index, accepted))
            elif not sock.recv(1, socket.MSG_PEEK):
                sel.unregister(sock)
                sock.close()
            else:
                if done == len(expected) or (index, number) != expected[done][:2]:
                    raise ValueError(("unexpected socket", mode, done, index, number))
                exchange(sock, ports[index], expected[done][2], persistent)
                done += 1
    if accepted != expected[-1][1]:
        raise ValueError(("connection count", accepted))
    return expected


def run(client, mode):
    with selectors.DefaultSelector() as sel, tempfile.TemporaryFile() as log:
        ports = []
        for i in range(2):
            server = socket.socket()
            server.bind(("127.0.0.1", 0))
            server.listen()
            sel.register(server, selectors.EVENT_READ, (i, 0))
            ports.append(server.getsockname()[1])
        # The v0.13.0 Darwin SDK has no argv adapter. Use the same input
        # transport on both sides, outside the timed request loop.
        params = str(ports[0])
        if mode != "baseline":
            params += f" {ports[1]} {mode}"
        with subprocess.Popen([str(client.resolve())], stdin=subprocess.PIPE, stdout=log) as proc:
            try:
                proc.stdin.write(params.encode("ascii"))
                proc.stdin.close()
                expected = serve(sel, proc, mode, ports)
                if proc.wait(5):
                    raise RuntimeError((mode, proc.returncode))
            finally:
                if proc.poll() is None:
                    proc.kill()
                for key in list(sel.get_map().values()):
                    key.fileobj.close()
        if mode == "check":
            return []
        log.seek(0)
        times = list(map(int, log.read().splitlines()))
        if len(times) != len(expected) or min(times) < 0:
            raise ValueError(("invalid samples", times))
        samples = sorted(times[4:])
        print(mode, "connections", expected[-1][1], "p50/p95/p99 ns",
              [(samples[49] + samples[50]) / 2, samples[94], samples[98]])
        return [(mode, i - 4, t, expected[i][1]) for i, t in enumerate(times)]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("client", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--round", type=int, choices=[1, 2], default=1)
    args = parser.parse_args()
    run(args.client, "check")
    modes = ["fresh", "pool"]
    if args.baseline:
        modes.insert(0, "baseline")
    if args.round == 2:
        modes.reverse()
    rows = []
    for mode in modes:
        rows.extend(run(args.baseline if mode == "baseline" else args.client, mode))
    if args.output:
        with args.output.open("w", newline="", encoding="utf8") as out:
            writer = csv.writer(out)
            writer.writerow(("round", "mode", "sample", "ns", "connection"))
            writer.writerows((args.round, *row) for row in rows)


if __name__ == "__main__":
    main()

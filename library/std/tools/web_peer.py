"""Loopback-only origin isolation and TLS transport checks for std.web."""
import argparse
from contextlib import contextmanager
import csv
import os
from pathlib import Path
import socket
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading


class DNS(socketserver.BaseRequestHandler):
    def handle(self):
        query, sock = self.request
        self.server.log.append(query[12:])
        # Echo the single question and answer with one A record, TTL 60.
        reply = query[:2] + bytes.fromhex("8180 0001 0001 0000 0000") + query[12:]
        reply += bytes.fromhex("c00c 0001 0001 0000003c 0004 7f000001")
        sock.sendto(reply, self.client_address)


class Origin(socketserver.StreamRequestHandler):
    timeout = 8

    def handle(self):
        while True:
            line = self.rfile.readline(4096)
            if not line:
                return
            host = None
            for _ in range(64):
                field = self.rfile.readline(4096)
                if field == b"\r\n":
                    break
                if field.lower().startswith(b"host:"):
                    host = field[5:].strip()
            else:
                raise ValueError("invalid HTTP header block")
            self.server.log.append((self.client_address, host, line))
            self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok")


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True

    def get_request(self):
        sock, address = super().get_request()
        sock.settimeout(8)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.connections += 1
        if self.context:
            try:
                sock = self.context.wrap_socket(sock, server_side=True)
            except ssl.SSLError:
                self.rejected += 1
                sock.close()
                raise
        return sock, address


@contextmanager
def running(handler, context=None):
    kind = socketserver.UDPServer if handler is DNS else Server
    with kind(("127.0.0.1", 0), handler) as server:
        server.log = []
        server.connections = server.rejected = 0
        server.context = context
        loop = threading.Thread(target=server.serve_forever, args=(.02,), daemon=True)
        loop.start()
        try:
            yield server
        finally:
            server.shutdown()
            loop.join()


def call(binary, folder, server, mode, dns=0):
    params = f"{server.server_address[1]}\n{dns}\n{mode}\n{folder / 'ca.pem'}"
    env = dict(os.environ, NO_PROXY="*", no_proxy="*")
    return subprocess.check_output([binary], cwd=folder, input=params.encode(),
                                   timeout=60, env=env).splitlines()


def check_names(binary, folder):
    with running(DNS) as dns, running(Origin) as origin:
        call(binary, folder, origin, "named", dns.server_address[1])
        a = b"\x05first\x04test\0\0\1\0\1"
        b = b"\x05other\x04test\0\0\1\0\1"
        if dns.log != [a, b, a]:
            raise ValueError(("unexpected DNS questions", dns.log))
        hosts = ["first.test", "first.test", "other.test", "127.0.0.1", "first.test"]
        expected = [(f"{host}:{origin.server_address[1]}".encode(),
                     b"GET /numeric HTTP/1.1\r\n" if i == 3 else b"GET /named HTTP/1.1\r\n")
                    for i, host in enumerate(hosts)]
        if [(h, line) for _, h, line in origin.log] != expected or origin.connections != 4:
            raise ValueError(origin.log)
        if origin.log[0][0] != origin.log[1][0] or len({x[0] for x in origin.log}) != 4:
            raise ValueError("origin isolation or connection reuse failed")


def certificate(folder):
    # A private, temporary CA, never installed in any system trust store.
    (folder / "test.cnf").write_text(
        "[req]\nprompt=no\ndistinguished_name=dn\n[dn]\nCN=Loopback test CA\n"
        "[ca]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\n"
        "[server]\nbasicConstraints=CA:FALSE\nsubjectAltName=IP:127.0.0.1\n"
        "extendedKeyUsage=serverAuth\nkeyUsage=digitalSignature,keyEncipherment\n",
        encoding="ascii")

    def openssl(*args):
        subprocess.run(["openssl", *args], cwd=folder, check=True, timeout=30,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    req = ("req", "-new", "-nodes", "-newkey", "rsa:2048", "-config", "test.cnf")
    openssl(*req, "-x509", "-days", "1", "-extensions", "ca", "-keyout", "ca.key", "-out", "ca.pem")
    openssl(*req, "-subj", "/CN=localhost", "-keyout", "server.key", "-out", "server.csr")
    openssl("x509", "-req", "-in", "server.csr", "-CA", "ca.pem", "-CAkey", "ca.key",
            "-set_serial", "2", "-days", "1", "-extfile", "test.cnf", "-extensions", "server",
            "-out", "server.pem")
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(folder / "server.pem", folder / "server.key")
    return ctx


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("round", type=int, choices=(1, 2))
    args = parser.parse_args()
    binary = args.binary.resolve(strict=True)
    with tempfile.TemporaryDirectory() as tmp, args.output.open("w", newline="") as f:
        folder = Path(tmp)
        check_names(binary, folder)
        writer = csv.writer(f)
        writer.writerow(["mode", "sample", "ns", "connections"])
        writer.writerow(["named", 0, "", 4])
        ctx = certificate(folder)
        with running(Origin, ctx) as peer:
            call(binary, folder, peer, "untrusted")
            if not peer.connections or peer.log:
                raise ValueError("expected a TLS attempt without a trusted response")
            writer.writerow(["untrusted", 0, "", peer.connections])
        if sys.platform == "win32":
            return  # WinHTTP uses the system trust store.
        for mode in ("fresh", "reuse")[::1 if args.round == 1 else -1]:
            with running(Origin, ctx) as peer:
                times = list(map(int, call(binary, folder, peer, mode)))
                if len(times) != 104 or min(times) <= 0 or len(peer.log) != 104:
                    raise ValueError((mode, len(times), len(peer.log)))
                if peer.connections != (104 if mode == "fresh" else 1):
                    raise ValueError((mode, peer.connections))
                writer.writerows((mode, i-4, ns, peer.connections) for i, ns in enumerate(times))


if __name__ == "__main__":
    main()

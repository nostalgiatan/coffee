c def WSAStartup(version: int(2)-, data: object) -> int(4)+:
c def WSACleanup() -> int(4)+:
c def WSAGetLastError() -> int(4)+:
c def WSAPoll(fds: object, count: int(4)-, timeout_ms: int(4)+) -> int(4)+:
c def socket(family: int(4)+, kind: int(4)+, protocol: int(4)+) -> int:
c def ioctlsocket(fd: int, command: int(4)+, arg: object) -> int(4)+:
c def bind(fd: int, address: object, size: int(4)+) -> int(4)+:
c def listen(fd: int, backlog: int(4)+) -> int(4)+:
c def accept(fd: int, address: object, size: object) -> int:
c def connect(fd: int, address: object, size: int(4)+) -> int(4)+:
c def getsockname(fd: int, address: object, size: object) -> int(4)+:
c def recv(fd: int, data: object, n: int(4)+, flags: int(4)+) -> int(4)+:
c def send(fd: int, data: object, n: int(4)+, flags: int(4)+) -> int(4)+:
c def getsockopt(fd: int, level: int(4)+, option: int(4)+, value: object, size: object) -> int(4)+:
c def setsockopt(fd: int, level: int(4)+, option: int(4)+, value: object, size: int(4)+) -> int(4)+:
c def closesocket(fd: int) -> int(4)+:
c def recvfrom(fd: int, data: object, n: int(4)+, flags: int(4)+, address: object, size: object) -> int(4)+:
c def sendto(fd: int, data: object, n: int(4)+, flags: int(4)+, address: object, size: int(4)+) -> int(4)+:

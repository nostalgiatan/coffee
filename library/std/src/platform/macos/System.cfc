c def _NSGetExecutablePath(path: object, size: object) -> int(4)+:
c def _NSGetArgc() -> object:
c def _NSGetArgv() -> object:
c def _NSGetEnviron() -> object:
c def posix_spawn(pid: object, path: str, actions: object, attrs: object, argv: object, envp: object) -> int(4)+:
c def getattrlist(path: str, attrs: object, result: object, size: int, options: int) -> int(4)+:
c def getattrlistbulk(fd: int(4)+, attrs: object, data: object, size: int, options: int) -> int(4)+:
c def poll(fds: object, count: int(4)-, timeout_ms: int(4)+) -> int(4)+:
c def socket(family: int(4)+, kind: int(4)+, protocol: int(4)+) -> int(4)+:
c def bind(fd: int(4)+, address: object, size: int(4)-) -> int(4)+:
c def listen(fd: int(4)+, backlog: int(4)+) -> int(4)+:
c def accept(fd: int(4)+, address: object, size: object) -> int(4)+:
c def connect(fd: int(4)+, address: object, size: int(4)-) -> int(4)+:
c def getsockname(fd: int(4)+, address: object, size: object) -> int(4)+:
c def getsockopt(fd: int(4)+, level: int(4)+, option: int(4)+, value: object, size: object) -> int(4)+:
c def setsockopt(fd: int(4)+, level: int(4)+, option: int(4)+, value: object, size: int(4)-) -> int(4)+:
c def recv(fd: int(4)+, data: object, n: int(8)-, flags: int(4)+) -> int:
c def send(fd: int(4)+, data: object, n: int(8)-, flags: int(4)+) -> int:
c def __error() -> object:
c def fcntl(fd: int(4)+, command: int(4)+, args: object) -> int(4)+:
c def recvfrom(fd: int(4)+, data: object, n: int(8)-, flags: int(4)+, address: object, size: object) -> int:
c def sendto(fd: int(4)+, data: object, n: int(8)-, flags: int(4)+, address: object, size: int(4)-) -> int:
c def if_nametoindex(name: str) -> int(4)-:
c def kill(pid: int(4)+, sig: int(4)+) -> int(4)+:
c def realpath(path: str, buffer: object) -> object:

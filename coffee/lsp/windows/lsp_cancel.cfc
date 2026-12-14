# Kernel32 readiness probes for binary stdio on Win64.
c def GetStdHandle(kind: int(4)+) -> int:
c def GetFileType(handle: int) -> int(4):
c def PeekNamedPipe(handle: int, data: int, size: int(4), copied: int, available: object, left: int) -> int(4)+:

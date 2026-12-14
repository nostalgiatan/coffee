# The Win64 search handle returned by FindFirstFileW needs FindClose.
c def FindFirstFileW(pattern: object, data: object) -> int:
c def FindNextFileW(search: int, data: object) -> int(4)+:
c def FindClose(search: int) -> int(4)+:
c def CreateFileW(path: object, access: int(4), share: int(4), security: int, creation: int(4), flags: int(4), template: int) -> int:
c def GetFileInformationByHandle(handle: int, data: object) -> int(4)+:
c def _open_osfhandle(handle: int, flags: int(4)) -> int(4)+:
c def WideCharToMultiByte(page: int(4), flags: int(4), wide: object, count: int(4)+, text: object, cap: int(4)+, fallback: object, used: object) -> int(4)+:
c def CloseHandle(handle: int) -> int(4)+:
c def GetLastError() -> int(4):

c def GetCommandLineW() -> object:
c def LocalFree(handle: object) -> object:
c def WideCharToMultiByte(page: int(4), flags: int(4), wide: object, count: int(4)+, text: object, cap: int(4)+, fallback: object, used: object) -> int(4)+:
c def MultiByteToWideChar(page: int(4), flags: int(4), text: object, count: int(4)+, wide: object, cap: int(4)+) -> int(4)+:
c def GetSystemTimeAsFileTime(t: object) -> void:
c def QueryPerformanceCounter(t: object) -> int(4)+:
c def QueryPerformanceFrequency(t: object) -> int(4)+:
c def CreateProcessW(program: object, line: object, pa: object, ta: object, inherit: int(4)+, flags: int(4), environment: object, cwd: object, startup: object, child: object) -> int(4)+:
c def CloseHandle(handle: int) -> int(4)+:
c def WaitForSingleObject(handle: int, ms: int(4)) -> int(4):
c def GetExitCodeProcess(handle: int, status: object) -> int(4)+:
c def GetProcessTimes(handle: int, created: object, exited: object, kernel: object, user: object) -> int(4)+:
c def K32GetProcessMemoryInfo(handle: int, counters: object, size: int(4)) -> int(4)+:
c def GetEnvironmentVariableW(name: object, data: object, cap: int(4)) -> int(4):
c def SetLastError(code: int(4)) -> void:
c def GetLastError() -> int(4):
c def GetFileAttributesW(path: object) -> int(4):
c def DeleteFileW(path: object) -> int(4)+
c def CreateDirectoryW(path: object, attributes: object) -> int(4)+
c def RemoveDirectoryW(path: object) -> int(4)+
c def MoveFileExW(source: object, destination: object, flags: int(4)) -> int(4)+
c def GetFileAttributesExW(path: object, level: int(4)+, data: object) -> int(4)+
c def LoadLibraryExA(name: str, file: int, flags: int(4)) -> int:
c def GetProcAddress(module: int, name: str) -> int:
c def FreeLibrary(module: int) -> int(4)+:
c def GetModuleFileNameW(module: object, path: object, size: int(4)) -> int(4):
c def GetCurrentDirectoryW(size: int(4), path: object) -> int(4):

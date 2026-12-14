# Win64 HANDLEs and pointers are full words. DWORD and BOOL stay 32-bit.
c def VirtualAlloc(want: int, size: int, action: int(4), protection: int(4)) -> int:
c def VirtualProtect(base: int, size: int, protection: int(4), before: object) -> int(4)+:
c def VirtualFree(base: int, size: int, action: int(4)) -> int(4)+:
c def FlushInstructionCache(process: int, start: int, size: int) -> int(4)+:
c def GetCurrentProcess() -> int:
c def LoadLibraryExA(name: str, file: int, flags: int(4)) -> int:
c def GetProcAddress(module: int, name: str) -> int:
c def FreeLibrary(module: int) -> int(4)+:

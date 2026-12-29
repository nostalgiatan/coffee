c def tea_manager_paths(interpreter: object, script: object, capacity: int) -> int:
c def tea_spawn(argv: object, sibling: int, cwd: str, log: str) -> int:
c def tea_dir(path: str, create: int) -> int:
c def tea_same_dir(left: str, right: str) -> int:
c def tea_replace(path: str, before: str, size: int, data: str, n: int) -> int:
c def tea_init(src: str, test: str, manifest: str) -> int:
c def tea_names(path: str, tests: int) -> object:
c def tea_lock_kind(path: str) -> int:
c def tea_lock_open(path: str) -> int:
c def tea_test_path(path: str) -> int:
c def tea_same_name(left: str, right: str) -> int:
c def tea_publish_build(source: str, path: str) -> int:
c def tea_clear_result(path: str) -> int:
c def tea_pack_member(path: str) -> int:
c def tea_pack_cwd() -> int:
c def tea_pack_dir(path: str) -> int:
c def tea_pack_path(dir: int) -> object:
c def tea_pack_close(dir: int) -> void:
c def tea_pack_outside(dir: int, src: int) -> int:
c def tea_pack_kind(path: str) -> int:
c def tea_pack_size(fd: int) -> int:
c def tea_pack_publish(parent: int, leaf: str, entries: object, count: int) -> int:
c def tea_update_pin(path: str, before: str, size: int, replace: int) -> int:
c def tea_update_stage(path: str, data: str, size: int, cwd: int) -> int:
c def tea_update_move(handle: int, dst: str) -> int:
c def tea_update_close(handle: int, discard: int) -> int:
c def tea_update_open(path: str, replace: int) -> int:
c def tea_update_id(handle: int) -> int:
c def tea_update_size(handle: int) -> int:
c def tea_update_read(handle: int, data: object, size: int, cwd: int) -> int:

# Direct kernel32 imports for Unicode discovery and directory pins.
c def FindFirstFileW(pattern: object, data: object) -> int:
c def FindNextFileW(search: int, data: object) -> int(4)+:
c def FindClose(search: int) -> int(4)+:
c def GetLastError() -> int(4):
c def GetFileAttributesW(path: object) -> int(4):
c def CreateFileW(path: object, access: int(4), share: int(4), security: int, creation: int(4), flags: int(4), template: int) -> int:
c def GetFileInformationByHandle(handle: int, data: object) -> int(4)+:
c def CloseHandle(handle: int) -> int(4)+:
c def WideCharToMultiByte(page: int(4), flags: int(4), wide: object, count: int(4)+, text: object, cap: int(4)+, fallback: object, used: object) -> int(4)+:

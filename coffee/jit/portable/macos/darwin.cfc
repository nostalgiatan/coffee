# Darwin uses 64-bit pointers, size_t and off_t, and 32-bit C ints.
c def mmap(addr: int, size: int, prot: int(4), flags: int(4), fd: int(4)+, offset: int) -> int:
c def mprotect(addr: int, size: int, prot: int(4)) -> int(4)+:
c def munmap(addr: int, size: int) -> int(4)+:
c def sys_icache_invalidate(addr: int, size: int) -> void:

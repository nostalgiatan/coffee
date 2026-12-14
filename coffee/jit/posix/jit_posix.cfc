c def cfjit_registry_lock() -> void:
c def cfjit_registry_unlock() -> void:
c def cfjit_codegen_lock() -> void:
c def cfjit_codegen_unlock() -> void:
c def cfjit_posix_start(path: object, name: object, header: object, bytes: int, data: object, n: int, pid_out: object) -> int:
c def cfjit_posix_finish(fd: int, at: int, reply: object) -> int:
c def cfjit_pthread_start(record: int, task: int) -> int:
c def cfjit_pthread_join(record: int) -> void:

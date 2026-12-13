c def cfjit_new() -> int:
c def cfjit_free(h: int) -> void:
c def cfjit_register(h: int, name: string, fn_addr: object) -> int:
c def cfjit_load(h: int, data: object, n: int, err: object, errn: int) -> int:
c def cfjit_sym(h: int, name: string) -> object:
c def cfjit_unload(h: int, n: int) -> int:
c def cfjit_replace(h: int, n: int, data: object, size: int, err: object, errn: int) -> int:
c def cfjit_call_i64_isolated(h: int, name: string, arg: int, out: object, err: object, errn: int) -> int:
c def cfjit_run_i64_isolated(h: int, data: object, n: int, name: string, arg: int, out: object, err: object, errn: int) -> int:

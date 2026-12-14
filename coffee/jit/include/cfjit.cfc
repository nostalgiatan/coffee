c def cfjit_new() -> int:
c def cfjit_close(h: int) -> int:
c def cfjit_free(h: int) -> void:
c def cfjit_register(h: int, name: str, fn_addr: object) -> int:
c def cfjit_load(h: int, data: object, n: int, err: object, errn: int) -> int:
c def cfjit_unsafe_sym(h: int, name: str) -> object:
c def cfjit_unload(h: int, n: int) -> int:
c def cfjit_replace(h: int, n: int, data: object, size: int, err: object, errn: int) -> int:
c def cfjit_call_i64v(h: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_void(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
c def cfjit_call_i64_isolated(h: int, name: str, arg: int, out: object, err: object, errn: int) -> int:
c def cfjit_run_i64_isolated(h: int, data: object, n: int, name: str, arg: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_i64v_isolated(h: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_run_i64v_isolated(h: int, data: object, n: int, name: str, args: object, argc: int, out: object, err: object, errn: int) -> int:
c def cfjit_call_void_isolated(h: int, name: str, args: object, argc: int, err: object, errn: int) -> int:
c def cfjit_run_void_isolated(h: int, data: object, n: int, name: str, args: object, argc: int, err: object, errn: int) -> int:

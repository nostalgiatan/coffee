c def pthread_create(thread: object, attr: object, start: def(object) -> object, arg: object) -> int(4)+:
c def pthread_join(thread: int, out: object) -> int(4)+:
c def pthread_barrier_init(p: object, attr: object, participants: int) -> int(4)+:
c def pthread_barrier_wait(p: object) -> int(4)+:
c def pthread_barrier_destroy(p: object) -> int(4)+:
c def cfjit_register_parallel(h: int, name: str, callback: def(int) -> int) -> int:

# Portable generic producer check

[The IR test](test_portable_generic.cf) checks both the producer and the reader
at `-O0` and `-O1`. Before lowering, the producer checks generic arguments.
It uses the ordinary instance queue to specialize private functions for `int`
and `bool`. The portable index stores their bodies under anonymous ordinals.
Only concrete `c def` entries appear in the generated descriptor.

For a Linux static link check, set `cc` to the compiler built from the
updated sources. Run the following in a fresh directory on disk. Keep the
producer outside the client's import path.

```bash
set -eu
mkdir producer consumer lib
cat > producer/choice.cf <<'CF'
def pick<T>(flag: bool, take a: T, take b: T) -> T:
    if flag:
        return a
    return b

c def answer(flag: bool, n: int) -> int:
    return pick(pick(flag, True, False), n, 0)
CF
cat > consumer/main.cf <<'CF'
from choice import answer of c

def main() -> int:
    if answer(False, 7) != 0:
        return 1
    return answer(True, 42)
CF
for opt in 0 1; do
    "$cc" producer/choice.cf -j 1 -O"$opt" --verify --emit-lib -o lib/choice.cflib
    "$cc" -j 1 -c lib/choice.cflib -o choice.cfc
    printf 'c def answer(p0: bool, p1: int) -> int:\n' | cmp - choice.cfc
    "$cc" consumer/main.cf -j 1 -O"$opt" --verify --static -I lib/choice.cflib -o client
    rc=0
    ./client || rc=$?
    test "$rc" -eq 42
done
```

Changing `def pick<T>` to `c def pick<T>` must fail emission even though
the producer calls both scalar instances. Generic arguments that are
borrows, narrow integers, unsigned integers or floats must also fail.

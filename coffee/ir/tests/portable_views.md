# Portable CFL2 view tests

Run [the Coffee regression](test_portable_views.cf) with the same includes as
the other IR tests. It checks indexed declarations, lazy loading, code
generation and re-encoded bodies with valid checksums.

A signature with either view uses 15 in the arity nibble. Immediately after
the export name length, an extra byte carries the actual arity (bits 0 through 3),
the `&str` mask flag (bit 4) and the `&[int]` mask flag (bit 5). At least one
flag must be present. Bits 6 and 7 are reserved and must be zero. Masks follow
in the order `bool`, `&int`, `&mut int`, `&str`, `&[int]`, omitting absent
masks. Older readers reject the escape. Other signatures keep their encoding.

Each view is one borrowed pointer under the Coffee ABI. For `&str` the
byte count is an i64 at offset −8 from the text. For `&[int]` the element
count is an i64 at offset +8 from the slice descriptor. A selected body can read only
the corresponding field. It cannot access elements or write through the
pointer. It also cannot save, return or pass the pointer to another function.
Only `int` and `bool` results are supported. Callers must supply live Coffee
values for the duration of the call.

## Linux static smoke test

Run from the repository root with Bash. Set `CF` to a compiler built with
this change and `TMPDIR` to a writable disk directory. The consumer has
only the binary library on its import path. The string has five UTF-8 bytes
and the slice has four elements.

```bash
set -eu
d=$(mktemp -d "$TMPDIR/views.XXXXXXXX")
mkdir "$d/producer" "$d/consumer" "$d/vendor"
cat > "$d/producer/input.cf" <<'CF'
c def score(text: &str, xs: &[int], base: int) -> int:
    return base + len(text) + len(xs)
CF
cat > "$d/consumer/client.cf" <<'CF'
from views import score of c

def visit(xs: [int]) -> int:
    let text = "café"
    return score(&text, &xs, 33)

def main() -> int:
    let a = [1, 2, 3, 4]
    return visit(a)
CF
cat > "$d/consumer/wrong.cf" <<'CF'
from views import score of c

def visit(xs: [int]) -> int:
    let n = 5
    return score(&n, &xs, 33)

def main() -> int:
    let a = [1, 2, 3, 4]
    return visit(a)
CF
lib="$d/vendor/views.cflib"
for opt in -O0 -O1; do
    cc=("$CF" "$opt" -j 1 --verify)
    "${cc[@]}" "$d/producer/input.cf" --emit-lib -o "$lib"
    "${cc[@]}" -c "$lib" -o "$d/api.cfc"
    printf 'c def score(p0: &str, p1: &[int], p2: int) -> int:\n' | cmp - "$d/api.cfc"
    "${cc[@]}" "$d/consumer/client.cf" --static -I "$lib" -o "$d/app"
    rc=0
    "$d/app" || rc=$?
    test "$rc" = 42
    rc=0
    "${cc[@]}" "$d/consumer/wrong.cf" --static -I "$lib" -o "$d/bad" >"$d/log" 2>&1 || rc=$?
    test "$rc" = 1
    test ! -e "$d/bad"
    grep -q E100 "$d/log"
    echo "$opt passed"
done
```

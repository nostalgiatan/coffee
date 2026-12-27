# Replay several changed modules

On Linux, run [test_unit_relink_many.cf](test_unit_relink_many.cf) from the
checkout root with the candidate driver at `work/coffee2`.

```bash
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work" PATH="$PWD/work:$PATH"
coffee2 coffee/driver/tests/test_unit_relink_many.cf -j 1 --verify --no-cc \
  -I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -o work/test_unit_relink_many
(cd work && ./test_unit_relink_many)
```

With `--link-modules DIR --incremental CACHE`, the driver checks each
layout row in order. For every changed object it must recover the previous
digest by swapping live code outside relocation fields and compatible live
string payloads. If any check fails, the driver discards the private image
and passes the intact current objects to the full linker. The receipt format
and single-object message stay the same.

The test checks two separated edits, then three edits with the output
missing. It compares the executable and backup with a fresh link, runs the
program and compares the sealed receipt with a forced full link. It also
covers a bad final object digest, trailing layout bytes, a changed discarded literal,
a damaged executable, a stale library and short writes during both replay
and fallback.

A multi-object attempt stages the entire executable beside its destination,
checks the bytes through EOF and publishes by rename. The directory must
be writable. Other hard links keep the old inode. Native slots can survive
a failed output write and are rechecked on retry. The cache still assumes
a single writer.

## Editing sources with `--modules`

Run [test_modules_relink_many.cf](test_modules_relink_many.cf) in the same
environment as above.

```bash
coffee2 coffee/driver/tests/test_modules_relink_many.cf -j 1 --verify --no-cc \
  -I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -o work/test_modules_relink_many
(cd work && ./test_modules_relink_many)
```

`--modules DIR --time` reports `replayed static link (N objects)` for
multiple changed native inputs. Recompiling a caller can produce identical
bytes, so the count can be smaller than the number of recompiled units.
The driver checks the ordered input paths and previous executable against
`build.relink`, reads changed objects one at a time and uses the same ELF
layout checks and batch publication as the source-free linker. A change
to discarded code (for example after inlining) can require a full link.
Plain `--incremental DIR` uses the same batch path. [The incremental link test](test_incremental_relink.cf) requires a two-object replay and checks the result.

The test executes each successful build and compares the entire program
with a fresh `--link-modules` result. It checks consecutive edits, aligned
shift instructions and their reversal, a growing object, reordered inputs,
damaged cache entries, shifted function offsets and a damaged output.
Blocking the staging path during replay and late fallback must preserve
the previous program, both manifests and the layout record.

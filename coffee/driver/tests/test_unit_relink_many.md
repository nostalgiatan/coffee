# Replay several changed modules

Run [test_unit_relink_many.cf](test_unit_relink_many.cf) on Linux with
the candidate driver in `work/coffee2`. Run from the checkout root.

```bash
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work" PATH="$PWD/work:$PATH"
coffee2 coffee/driver/tests/test_unit_relink_many.cf -j 1 --verify --no-cc \
  -I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -o work/test_unit_relink_many
(cd work && ./test_unit_relink_many)
```

For `--link-modules DIR --incremental CACHE`, an ordered scan checks every
layout row. Each changed object must reconstruct its previous digest after
swapping only live code outside relocation fields. Any failed check discards
the private image and sends the intact current objects to the full linker.
The receipt format and single-object message are unchanged.

The test checks two separated edits, then three edits with the output
missing. It compares the executable and backup with a fresh link, runs the
program and compares the sealed receipt with a forced full link. It also
covers a bad final object digest, trailing layout bytes, changed data,
a damaged executable, a stale library and short writes during both replay
and fallback.

A multi-object attempt stages the entire executable beside its destination,
checks the bytes through EOF and publishes by rename. The directory must
be writable. Other hard links keep the old inode. Native slots can survive
a failed output write and are rechecked on retry. The cache still assumes
a single writer. Ordinary source builds retain their existing replay policy.

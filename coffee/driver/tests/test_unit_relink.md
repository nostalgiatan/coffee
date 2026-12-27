# Source-free incremental link regression

On Linux, run [test_unit_relink.cf](test_unit_relink.cf) from the checkout
root with a scratch directory on disk. Put the candidate `coffee2` first on
PATH so the test finds the same driver when it invokes the compiler by name.

```bash
set -eu
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
coffee2 coffee/driver/tests/test_unit_relink.cf -j 1 --verify --no-cc \
  -I coffee/driver/src -I coffee/ir/src -I coffee/ld/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -o work/test_unit_relink
(cd work && ./test_unit_relink)
```

The test exports two source units and a runtime. Only the manifest and
libraries enter the distribution directory. Each successful incremental
link must report the expected path and generation counts, match a fresh
source-free link byte for byte and return the expected exit status.

- An intact executable gives an `image hit`. Removing it gives `image restored`
  from one replaceable `units.image`. Both paths recheck every library and
  native slot. Neither rewrites the cache.
- A single compatible code edit gives `replayed static link (one object)`.
  The test repeats the edit with the executable absent, then checks that
  deleting the new executable restores the latest result.
- A compatible two-library change gives `replayed static link (2 objects)`.
  [Batch tests](test_unit_relink_many.md) compare this with a fresh link.
- A live literal crossing 64 KiB can change together with code if it keeps its length.
- A modified image tail, incompatible data, a damaged
  slot, a torn receipt or an invalid resealed layout requires a full link.
  A library that disagrees with the manifest must fail without restoring
  an executable.

## Targeted Linux x86-64 measurement

A separate synthetic fixture used 20 imported units, each with a chain of
96 small functions and an exported wrapper, plus the entry and runtime.
The source build used `-O0 --modules build --verify -j 1`. The timed command
was `coffee2 --link-modules dist --incremental cache --verify --time -j 1 -o app`.
The following wall times include starting the compiler. Each median covers
five runs with the same candidate binary. Every output matched a fresh
link of that input. The measurements exclude fixture generation and checks.

| Operation in each round | Generated | Reused | Median ms |
|---|---:|---:|---:|
| Unchanged executable | 0 | 22 | 7.30 |
| Restore missing executable | 0 | 22 | 7.24 |
| Alternate the entry constant between 2 and 3 | 1 | 21 | 9.59 |
| Append a byte to the executable and relink | 0 | 22 | 25.39 |
| Move aside both executable and receipt, forcing a full link | 0 | 22 | 22.67 |

Cache file sizes, modification times and change times remained identical
across each hit and restore pair. The image occupied 44,729 bytes and
the sealed `units.link` including the layout occupied 10,452 bytes.
The receipt after each replay matched the forced full link. These numbers
describe only the synthetic fixture.

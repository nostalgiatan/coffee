# Checking a Coffee source corpus

[corpus.cf](corpus.cf) checks one or more entry files through the Coffee front end.
Each entry gets its own module graph and symbol tables, so multiple test programs can
define `main`. Checks stop before lowering, linking or running the input programs.

## Build and run

Run these commands from the repository root in Bash on Linux. The tool uses
`/proc/self/cmdline` for arguments. Set `COFFEE2` to a current compiler if needed.

```bash
out="$PWD/target/coffee-seed"
mkdir -p "$out"
export TMPDIR="$out" TMP="$out" TEMP="$out"
includes=()
for package in driver ir ld own types sema parser lexer; do
    includes+=(-I "coffee/$package/src")
done
"${COFFEE2:-target/coffee-seed/coffee2}" coffee/driver/tools/corpus.cf \
    "${includes[@]}" -j 1 --verify -o "$out/corpus"

"$out/corpus" --stage parser -I coffee/lexer/src -I coffee/parser/src \
    coffee/{lexer,parser}/src/*.cf coffee/{lexer,parser}/tests/test_*.cf
"$out/corpus" --stage sema "${includes[@]}" coffee/sema/tests/test_*.cf
"$out/corpus" --stage types "${includes[@]}" coffee/types/tests/test_*.cf
"$out/corpus" "${includes[@]}" coffee/driver/src/main.cf \
    coffee/{lexer,parser,sema,types,own,ir}/tests/test_*.cf
"$out/corpus" -I library/std/src library/std/tests/test_*.cf
```

## Choosing entries and stages

```text
corpus [--stage parser|sema|types|own] [-I dir]... entry.cf ...
```

Pass the same entry files and search directories you would give `coffee2`. For a
multi-file program, pass its root and let imports bring in the supporting modules.
A source fragment may depend on names supplied by that root. Shell globs select
the corpus explicitly. Shared dependencies are checked once per entry.

All stages use the driver's module resolution, flattening, nested class renaming
and JSON decoder expansion. Import errors can therefore fail even a parser run.

| Stage | Checks through |
| --- | --- |
| `parser` | Parsing the flattened source |
| `sema` | C declarations, name lookup and scope checks |
| `types` | Type checking, with per-entry typed and visited node counts |
| `own` (default) | The driver's full front end, including move and borrow checks |

Diagnostics use the driver's source map where available. Scope warnings do not
fail an entry. A failing entry does not prevent checks on later entries.
The summary counts entries and failed entries, including empty or unreadable files.

Exit status is `0` for a clean run, `1` for any failed entry and `2` for invalid
arguments or an empty entry list.

## Validation on 2026-12-13

The ownership pass accepted 92 compiler entries and 13 standard library tests.
The two test files edited afterwards also passed a focused recheck. Negative
fixtures covered each stage, import failures, missing files and an empty list.
The four former per-stage Python corpus generators have been removed.

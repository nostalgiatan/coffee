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
"$out/corpus" -I library -I library/std/src -I library/std/examples library/std/tests/test_*.cf
```

## Choosing entries and stages

```text
corpus [--stage parser|sema|types|own] [--probe] [-I dir]... entry.cf ...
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

## Probing findings

After building the tool above, pass one or more files in the desired order.

```bash
"$out/corpus" --probe --stage types -I library/std/src first.cf second.cf
"$out/corpus" --probe --stage own -I library/std/src first.cf second.cf
```

The first number is the zero-based entry index. For example, returning
`"wrong"` from an `int` function in the second file gives a row like
`1 code=100 line=2 name="wrong" want=int(8)+ found=str`. An ownership
finding looks like `0 code=301 line=4 name=s`. Lines are one-based.
Imported tokens get a `file=` field when mapped. Tokens come from the
flattened tree and may reflect renamed identifiers.

Both modes print all type findings. The ownership mode also prints all
ownership findings. Entry headers, summaries and exit codes still apply.
Use `-I library/std/src` for standard library imports. These modes replace
the former type and ownership Python probes. Their `--diff` numbers indexed
strings extracted from the archived Rust `tests/*.rs`. Those inputs are
absent here. Pass the selected programs as Coffee files instead.

## Tool tests

From the repository root, reuse the Bash `includes` array above.

```bash
target/coffee-seed/tea test --compiler "${COFFEE2:-$PWD/target/coffee-seed/coffee2}" \
    -j 1 "${includes[@]}" coffee/sema/tools/test_c_names.cf coffee/driver/tools/test_probe.cf
```

## Validation on 2026-12-13

The ownership pass accepted 108 entries with relative entry paths and absolute
include directories. They comprise the compiler entry, 94 tests from lexer
through IR and 13 standard library tests. Negative
fixtures covered each stage, import failures, missing files and an empty list.
The four former per-stage Python corpus generators have been removed.

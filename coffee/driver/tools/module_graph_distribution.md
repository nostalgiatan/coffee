# Checking a source-free module distribution

Use the [module graph tool](module_graph.md) on a closed static Linux
program accepted by `coffee2 --link-modules`. Match the compiler revision,
CPU, RISC-V profile and function alignment used to build the program.

```text
module-graph --link-modules DIR [--target=NAME] [--align]
             [--owner NAME=PATH]... [--changed LIBRARY | --changed-owner NAME]...
             [--owners] [--build-plan [--explain-cycles]]
```

The tool checks the sealed `modules.manifest`, its target header and each
unique single-component member name. It uses the driver's
[LinkUnit.native](../src/unit_library.cf) with no native slot to check each
digest and regenerate ELF objects in memory. It completes the static link
before printing any graph rows. It writes no objects, image or receipts and
never executes the program. Unlisted files are ignored. Use trusted inputs
from a quiescent directory. The seal detects accidental changes.

## Reading the result

* Unit IDs follow manifest order, including `minrt` and the optional formatting
  runtime. Synthetic linker inputs have no vertex. Each `unit` row gives the
  library path, owner, `-` for the object path and the generated object size.
* `object`, `live` and `code` use the same relocation, section collection and
  symbol rules as [the source report](module_graph.md#reading-the-graph).
  Use the source tree and a full build with `--modules` for import, reference,
  key and declaration-level storage evidence.
* Pass paths relative to the working directory or absolute paths for
  `--changed` and `--owner`. A flat distribution normally has one directory
  owner. Assign libraries to owners explicitly to check package cycles.
  The manifest does not record source package names.
* Use `--build-plan` for the [component schedule](module_graph.md#component-build-plan).
  The object graph includes every manifest member, including split functions
  and runtimes. Only emitted relocation edges constrain this schedule.
  For example, after copying the distribution below, run
  `work/module-graph --link-modules work/dist --build-plan --changed work/dist/minrt.cflib`.
  A changed library seeds its own component. Other libraries can be reused
  unless they depend on it directly or transitively. The graph tool still
  validates and links the complete input before printing any plan rows.
  Add [`--explain-cycles`](module_graph.md#replaying-cycles) to replay
  closed walks through the manifest members. Each edge has only object
  evidence, including the sampled site's GC state and linker symbol.
* A successful report exits 0 even when cycles exist. Input or link errors
  exit 1. Invalid combinations, including an entry file, source flags or a
  second build directory, exit 2. Consume stdout as TSV only on success.

## Comparing split builds

Follow the [function-unit example](module_graph.md#function-units) first.
Only the source command takes `--function-units`. The manifest already
orders the physical files, split functions, optional formatting runtime
and final `minrt`. Use the number of source `unit` rows as the cutoff for
**both** symbol endpoints. The import summary counts only physical files.

```bash
set -eu
mkdir work/dist
cp work/units/*.cflib work/units/modules.manifest work/dist/
work/module-graph --link-modules work/dist > work/distribution.tsv
n=$(awk -F '\t' '$1=="unit" {++n} END {print n+0}' work/compiler.tsv)
awk -F '\t' '$1=="symbol"' work/compiler.tsv > work/source.symbols
awk -F '\t' -v n="$n" '$1=="symbol" && $2<n && $3<n' work/distribution.tsv > work/dist.symbols
test -s work/source.symbols
cmp work/source.symbols work/dist.symbols
```

## Reproduce a compiler distribution

Run from the repository root in Bash with a matching Linux `coffee2` on
PATH and a fresh work directory. The second link runs the compiler built
by the first link. All images and reports stay outside the distribution.

```bash
set -eu
out="$PWD/work/graph-check"
mkdir -p "$out"
export TMPDIR="$out" TMP="$out" TEMP="$out"
inc=()
for stage in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$stage/src")
done
coffee2 coffee/driver/tools/module_graph.cf "${inc[@]}" -j 1 --static --verify -o "$out/module-graph"
coffee2 coffee/driver/src/main.cf "${inc[@]}" -j 1 --static --verify --modules "$out/units" -o "$out/direct"
mkdir "$out/dist"
cp "$out/units"/*.cflib "$out/units/modules.manifest" "$out/dist/"
(
    cd "$out/dist"
    coffee2 --link-modules . --verify -j 1 -o ../linked
    ../linked --link-modules . --verify -j 1 -o ../again
    cmp ../direct ../linked
    cmp ../linked ../again
    ../module-graph --link-modules . --changed lexer_*.cflib > ../graph.tsv
)
grep '^summary' "$out/graph.tsv"
```

The [native test](test_module_graph.cf) also checks a two-file cycle,
reverse impact, a discarded call, a data reference, an unlisted library,
missing and damaged members, malformed resealed rows and a resealed set
whose entry has been omitted. Run it with the
[tool build instructions](module_graph.md#reproduce-the-compiler-check).

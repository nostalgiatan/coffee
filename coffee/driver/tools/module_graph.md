# Module graph checks

[The tool](module_graph.cf) reports the resolved Coffee units of one entry
point and their dependencies as TSV. With a static incremental build it can
also explain edges that survive compilation and section garbage collection.
All analysis is read-only. The program never runs the inspected executable.

## Reproduce the compiler check

Run in Bash from the repository root on Linux with the matching `coffee2`
on PATH. The order of the include directories matters. The tool imports the
driver as a module, so keep its source directory first when building the tool.

```bash
set -eu
out="$PWD/work"
mkdir -p "$out"
export TMPDIR="$out" TMP="$out" TEMP="$out"
inc=()
for name in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$name/src")
done
coffee2 coffee/driver/tools/module_graph.cf "${inc[@]}" -j 1 --static --verify \
    -o "$out/module-graph"
coffee2 coffee/driver/tools/test_module_graph.cf "${inc[@]}" -j 1 --verify \
    -o "$out/test-module-graph"
(cd "$out" && ./test-module-graph)

entry=coffee/driver/src/main.cf
coffee2 "$entry" "${inc[@]}" -j 1 --static --incremental work/compiler-cache \
    --time -o work/driver
graph=("$out/module-graph" "$entry" "${inc[@]}")
change=(--changed coffee/lexer/src/lexer.cf)
"${graph[@]}" "${change[@]}" > "$out/source.tsv"
"${graph[@]}" "${change[@]}" --incremental work/compiler-cache > "$out/report.tsv"
"${graph[@]}" "${change[@]}" --incremental work/compiler-cache --owners \
    --owner ld=coffee/ir/src/stub.cf --owner driver=coffee/ir/src/files.cf \
    --owner driver=coffee/ir/src/cstr.cf > "$out/repartition.tsv"
```

[The native test](test_module_graph.cf) builds and runs a six-unit fixture
in a fresh subdirectory. It checks equal basenames, a block comment, aliases,
a C binding, ordered lookup, a conditional branch, repeated probes after the
last new source, a mutual import, an implicit print import and a self-loop.
It distinguishes small-body key dependencies, unused code and global storage.
An edit to a small function in the cycle reaches three units in the key
graph and recompiles three objects. A subsequent comment edit reuses all six.
It also checks multi-source impact, deterministic output, invalid options, missing
seeds, changed sources, corrupt artifacts and a truncated but resealed
ownership table. Failed reads must leave the damaged files untouched.
The split fixture uses `awk` and `cmp` to compare ordered IDs, member names,
object sizes and symbol rows with a distribution containing both runtimes.
It also checks a reference inside an interpolation, a damaged function
library, owner and file seeds, and a rebuild with no eligible functions.

## Choosing inputs

```text
module-graph ENTRY.cf [-I DIR]... [--target=NAME] [--features=a,b] [--test] [-g]
             [--incremental DIR | --modules DIR] [--function-units]
             [--owner NAME=PATH]...
             [--changed FILE | --changed-owner NAME]... [--owners]
```

* `--modules DIR` checks a full modular build directory, including the native
  receipts, ordered unit manifest and every library digest. A distribution
  stripped of its source cache is sufficient for linking but cannot supply
  the reference graph. Use [`--link-modules DIR`](module_graph_distribution.md)
  for its object, live and code edges without source or local receipts.
* Pass [`--function-units`](#function-units) with `--incremental DIR` or
  `--modules DIR` when the source build used it. As in the driver, combining
  it with `-g`, a source-only query or `--link-modules` exits 2.
* Source mode uses `Flat.flatten_with_scope`, the parser and driver
  specialization. It follows selected imports, including implicit ones,
  without type checking or compiling the program. Native bindings have no
  Coffee target. The input and output path vocabulary is printable ASCII.
* Cache mode requires the same working directory, path spellings, ordered
  include directories and branch selection as the build. It reads a trusted,
  quiescent Linux ELF cache from a self-contained static link. It checks the
  sealed manifest, source digests and missed probes, ordered object names,
  state, receipts, runtime flags and object bytes. It checks the sealed
  ownership reference rows against the fresh declaration order, graph shape
  and token digests. Extra objects left by earlier builds are ignored. The
  executable digest and command line are outside this check. Use the matching
  compiler revision. A cache containing only objects, an external link, or
  explicit `.cfc` or `.cflib` inputs is unsupported.
* Every discovered unit has one owner. The default for
  `$PWD/coffee/PACKAGE/src/...` is `PACKAGE`. Other files use their normalized
  parent directory. An explicit rule overrides the default. The longest
  matching file or directory prefix wins at path-component boundaries.
  Reusing a label merges those units in the report. Rules never affect lookup.
* Repeat `--changed` or `--changed-owner` to seed reverse reachability.
  File identity follows the driver, folding repeated slashes and `.` while
  preserving `..`. Query a consistent snapshot before editing or after
  rebuilding. Unknown seeds fail. With no seeds the impact count is zero.
  `--owners` suppresses unit detail and evidence while retaining both summaries.
* Exit 0 means a report was produced, including when cycles exist. Exit 1
  indicates an input or analysis error. Exit 2 indicates invalid arguments.
  Diagnostics also go to stdout. Consume TSV only on success.

## Function units

Using the paths and include array from the compiler check above, build and
inspect the same layout from the same working directory.

```bash
coffee2 "$entry" "${inc[@]}" --static --modules work/units --function-units \
    -j 1 --verify --time -o work/coffee2
"${graph[@]}" --modules work/units --function-units --changed "$entry" > work/compiler.tsv
```

The `import` layer keeps one vertex per physical file. All other layers use
the driver's ordered units. File IDs come first, followed by eligible entry
functions in [partition order](../src/incr.cf). For example,
`coffee/driver/src/main.cf#usage` labels the separate `usage` definition.
The object column carries its actual `fn_*.o` path. The corresponding
[`--link-modules` report](module_graph_distribution.md#comparing-split-builds)
uses the same ID and stem for its `.cflib` member. A build with no eligible
functions retains the file layout.

Each split unit inherits the entry file's owner and contributes its own
object size and unit count. Use physical paths for `--owner` and `--changed`.
Changing the entry seeds the file and all its split units at distance zero.
A function label is only a display name. Source probes and declaration
line numbers still refer to the original files.

## Reading the graph

Each edge goes from **consumer to provider**. The two levels are
compilation units (`unit`) and assigned packages (`owner`). At owner level
the weight counts distinct crossing unit pairs. Edges within one owner disappear.
This projection can create cycles even when no single file lies on a cycle
across owners. Compute impact at the level at which a change would ship.

| Layer | Unit edge weight |
| --- | --- |
| `import` | Resolved binding rows from `ModuleScope.uses`, one per selected name, wildcard or module alias |
| `reference` | Direct external items recorded in `ownership` and decoded with `reference_rows` |
| `key` | Distinct external item interfaces included by the `unit_keys` walk, including the globals initialized by main |
| `object` | Cross-unit ELF relocation sites resolved with `Linker.final_sym` before collection |
| `live` | Sites in sections retained by the linker's `gc` from `_start` |
| `code` | Live sites whose resolved definition is in an executable section, including address-taking |

Only `import` is available without a cache. Runtime and synthetic linker
inputs participate in resolution and collection but have no source vertices.
The reference collector intentionally includes homonyms and overloads.
For interface changes, distance one in `key` identifies units whose keys
include an item of the changed file. Longer paths show possible propagation.
The reachable set is conservative. Actual rebuilds depend on which interfaces,
bodies and build options change. The code layer does not model runtime call
frequency or indirect dispatch.

The first field identifies the record. Subsequent fields are tab-separated.
Unit IDs start at zero and are local to one build layout.

| Record | Remaining fields |
| --- | --- |
| `owner` | label, unit count, total object bytes |
| `unit` | ID, source path or function label, owner, object path, object bytes |
| `binding` | consumer ID, provider ID, import or implicit-use line, original name or `@module` or `*`, local name |
| `item` | consumer ID, provider ID, declaration line, bound item name |
| `symbol` | consumer ID, provider ID, emitted sites, retained sites, code/data, linker symbol |
| `storage` | global declaration unit ID, storage unit ID, declaration line, linker symbol |
| `edge` | level, layer, consumer label, provider label, weight |
| `group` | level, layer, component ID, component size, cyclic flag (0 or 1), member label |
| `impact` | level, layer, affected label, shortest distance, next provider towards a seed |
| `summary` | level, layer, vertices, distinct edges, components, cyclic components, affected vertices |

Source mode uses `-` and zero for unavailable object paths and sizes.
Tarjan component IDs start at one per level and layer, with dependencies
first. A singleton with a self-edge is cyclic. Following the next provider
in each impact row gives a shortest explanation ending at a seed of distance
zero. Each seed points to itself.

## Measured example

On the x86-64 Linux snapshot at `2c5113f`, the commands above resolved
143 source files in eight owners and 3,753,688 bytes of source objects.
The change seed was `coffee/lexer/src/lexer.cf`.

| Layer | File pairs | File groups | Cyclic groups | Affected files including seed |
| --- | ---: | ---: | ---: | ---: |
| import | 458 | 127 | 4 | 58 |
| reference | 951 | 23 | 1 | 121 |
| key | 1658 | 23 | 1 | 121 |
| object | 806 | 50 | 1 | 94 |
| live | 789 | 52 | 1 | 92 |
| code | 736 | 125 | 6 | 58 |

In that baseline, the import and code graphs each had one cyclic owner group
containing driver, ir and ld. The live graph placed all eight owners in one
group. For example, `lexer.cf` declares `lexed_len` at line 79, yet the main
object provided `coffee_g_lexed_len`. Nine retained relocation sites in
the lexer referred back to that storage.

The final command simulates the old source assignments on the current tree.
The shared syscall stub, file helpers and string conversion now live in
`ir/src`. Incremental builds allocate global storage in the unit containing
its declaration. The entry still performs initialization in source order.
The modular bootstrap checks that import, object, live and code graphs are
acyclic **between packages**. File-level cycles and conservative interface
and cache-key dependencies are reported separately.

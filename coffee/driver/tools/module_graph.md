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
             [--build-plan [--explain-cycles]
              [--contract-owner NAME | --contract-component ID]]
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
* `--build-plan` selects the [component schedule](#component-build-plan)
  in place of the diagnostic report. With this flag, `--owners` makes
  each package an indivisible input to scheduling. Add
  [`--explain-cycles`](#replaying-cycles) to trace the dependencies inside jobs.
  For cached owner plans, [select a contract](#external-contract-inputs)
  to list the dependencies crossing one job's boundary.
* Exit 0 means a report was produced, including when cycles exist. Exit 1
  indicates an input or analysis error. Exit 2 indicates invalid arguments.
  Diagnostics also go to stdout. Consume TSV only on success.

## Component build plan

Add `--declarations` to a source `--build-plan` to include one TSV row per
top-level declaration. It requires source paths and cannot be combined
with `--link-modules`.

```text
declaration  module-path  kind  source-name  unit  source-line  bound-name
```

Compare the first three fields after the tag for identity within a fixed
source path convention. Unit numbers, lines and rewritten names may
change across edits. The tool checks the original table against the
rewritten tokens and rejects ambiguous or inconsistent records.
The compiler's two source plans each reported 1,963 declarations.
See [the regression](test_module_graph_declarations.cf).

Use the entry and include array from the compiler check. The first two
commands only read sources. The third requires the matching build cache.

```bash
"${graph[@]}" --build-plan > work/full.plan
"${graph[@]}" --build-plan --owners --changed-owner lexer > work/packages.plan
"${graph[@]}" --build-plan --incremental work/compiler-cache "${change[@]}" > work/edit.plan
```

The [planner](module_graph_plan.cf) combines the available constraints
**before** collapsing strongly connected components. Source queries use
resolved imports. A full cache adds the key and emitted object edges.
Keys include direct item references. Objects include discarded sites as
well as live code and data. The [distribution plan](module_graph_distribution.md)
uses object edges alone. A cycle spanning several layers needs a single
job even if each layer on its own permits separate jobs.

By default each vertex is a unit. With `--owners`, project the combined
graph onto owners first. Internal owner edges disappear. Every unit still
has a member row so a dispatcher can recover the inputs of each job.
The TSV contains the following records in order, with prerequisites
listed alongside their consumer.

| Record | Remaining fields |
| --- | --- |
| `plan` | level, layers joined by `+`, units, components, cyclic components, distinct prerequisites, scheduled components, batches |
| `component` | component ID, vertex count at the chosen level, cyclic flag, action |
| `requires` | consumer component ID, provider component ID |
| `member` | component ID, unit ID, source or library label, owner, object path or `-` |
| `batch` | batch number, component ID, one row per scheduled job |

Without change seeds all components use `build`. With seeds the planner
schedules each changed component (`seed`) and every transitive consumer
(`affected`). The remaining components use `reuse` and have no batch.
Their prerequisites stay visible. Reuse assumes valid prior results for
the same graph. Replan after changes to resolution or membership.

Group consecutive `batch` rows by number, starting at one. Dispatch one
job per row with all its members together. Wait for each batch to succeed
before starting the next. The earliest batch is one plus the latest
scheduled prerequisite batch, counting reused providers as zero. This
also applies when a consumer is itself a seed. IDs start at one for
components and zero for units. Ties follow ascending Tarjan IDs for the
same input layout, regardless of change argument order. Keep manifest
order for linking.

This is a read-only schedule. The driver still checks the program jointly.
An import-only schedule cannot establish interface independence. A cached
schedule can overestimate coupling because name lookup includes homonyms.
The actions model possible rebuilds, without predicting receipt hits.

### External contract inputs

With `--owners --build-plan` and a matching `--incremental` or `--modules`
cache, add **one** of `--contract-owner NAME` and `--contract-component ID`.
Both select a single component of the combined `import+key+object` plan.
Use the exact label from an `owner` row. With absolute include paths
this can be a full directory path rather than the package name.
Selecting one owner includes all owners in its strongly connected component.
Internal dependencies stay inside that job. Use `--explain-cycles` to inspect
them. The selection is independent of change seeds and includes inputs even
when the selected job or its providers have action `reuse`.

```bash
plan=("${graph[@]}" --incremental work/compiler-cache --owners --build-plan)
"${plan[@]}" --contract-owner driver > work/driver.plan
# Select the same job by its ID in this exact plan.
id=$(grep $'^contract\t' work/driver.plan | cut -f3)
"${plan[@]}" --contract-component "$id" > work/by-id.plan
cmp work/driver.plan work/by-id.plan
```

Without a selector the output is unchanged. With one, the
[collector](module_graph_contract.cf) inserts an `external` row per
crossing witness, then one `fingerprint` and one `contract` after any cycle records
and before the first batch. All ordinary plan rows remain in place.

| Record | Remaining TSV fields, in order |
| --- | --- |
| `external` | consumer component, provider component, consumer owner, provider owner, consumer unit, provider unit, layer, name, layer-specific fields |
| `fingerprint` | version (`1`), selected component, [input digest](#component-input-fingerprint) |
| `contract` | version (`1`), selected component, import row count, key row count, object row count |

Join unit IDs to `member` for source labels and object paths. Each
component pair occurs in `requires`. The counts measure evidence rows.
A component with no prerequisites still emits the version and three zeros.
Rows are grouped by layer in the order below.

| Layer | Name (field 9) | Following fields |
| --- | --- | --- |
| `import` | original binding, `@module` or `*` | local spelling, import line |
| `key` | bound declaration name | kind (`fn`, `class`, `enum`, `let`, `alias`), item ID, declaration line, shared-node flag, interface digest, key evidence |
| `object` | linker symbol | `code` or `data`, emitted relocation count, retained relocation count |

* Bindings preserve aliases and repeated imports. A wildcard records
  resolution only. It never expands into every declaration in the file.
* For a declaration inventory, group key rows by item ID within this
  snapshot. Keep the consumer unit IDs for provenance. Each consumer has
  one row per reached item, including distinct overloads. The shared-node
  flag is 1 for nodes in the driver's external inline set (small functions
  and classes whose methods can be considered). The 32 hex digits encode
  the two interface hash lanes used by `unit_keys`. The remaining fields
  follow the [cycle key evidence](#replaying-cycles) format. Field 15 is
  `direct`, `global` or `interface`. The last case includes the root kind
  next. The root line and one root-to-item path follow. Spelling matches can
  include homonyms. The flag does not imply that inlining occurred.
* Object rows follow the referring symbol table and use the linker's
  resolved provider. Retain rows with zero live sites for separate builds.
  Native names can differ from source names, especially for global storage.
  Runtime and synthetic inputs have no source owner and remain outside
  this inventory.

Component, unit and item IDs are local to the current layout. Recompute
after graph changes. This inventory describes the checked cache and
identifies candidate declarations for a future compiler input. Independent
type checking still needs signatures, layouts and return origins. The
interface digest alone cannot establish ABI compatibility.

Unknown owners and out-of-plan IDs fail before any plan rows (exit 1).
Missing arguments, repeated or mixed selectors, nonpositive or malformed
IDs and unsupported modes fail with usage (exit 2). Run the
[focused regression](test_module_graph_contract.cf) beside the tool.

```bash
coffee2 coffee/driver/tools/test_module_graph_contract.cf "${inc[@]}" -j 1 -O0 \
    --verify -o work/test-contract
(cd work && ./test-contract)
coffee2 coffee/driver/tools/test_module_graph_fingerprint.cf "${inc[@]}" -j 1 -O0 \
    --verify -o work/test-fingerprint
(cd work && ./test-fingerprint)
```

### Component input fingerprint

After a successful query, require exactly one `fingerprint` row, version
`1`, the selected component ID from `contract` and 32 lowercase hex digits.
Compare the version and digest across builds. The ID only joins rows in
the same report. A component without external dependencies still hashes
its members. Plans without a selector omit the row.

To reproduce [version 1](module_graph_fingerprint.cf), build these records
from the TSV. Separate fields by a single TAB, preserving the printed bytes
without a trailing TAB or newline.

* For each selected `member`, use `member`, owner and unit label (fields
  1, 5 and 4). Use the full printed label, including any function suffix.
* For each `external`, start with layer, consumer owner, consumer unit
  label, provider owner and provider unit label. Join fields 6 and 7 to
  `member` by unit ID to get the labels. Append fields 9 and 10 (binding
  and alias, item and kind, or symbol and code/data). For `key` also
  append fields 13 and 14 (shared flag and interface digest).

Sort all records together in ascending byte order, retaining duplicates.
Start with [new_hash()](../src/cache_bytes.cf), call `add_txt` on
`coffee-component-inputs-v1`, then on each sorted record. Each call
includes one end marker (integer 256). Emit `hex()`. The
[Coffee regression](test_module_graph_fingerprint.cf) independently
replays a three-file example and a component with no prerequisites.

This measures the selected job's external **inputs**. Local bodies,
source lines, evidence paths, numeric IDs, cache paths, batch actions and
relocation counts are excluded. A local edit preserves the digest when
membership and these external requirements stay fixed. Changing a reached
shared body can change the interface digest. A new dependency, including
a conservative spelling match, can also change the result. Compare builds
with consistent path spellings, partitioning and compiler settings.
Generated names can embed discovery numbers and are hashed as printed.

The two cache hash lanes are non-cryptographic. Equality does not verify
exports to consumers, a complete ABI, target options, return origins or
artifact integrity. Keep the compiler's cache and type checks in place.

### Replaying cycles

`--explain-cycles` requires `--build-plan`. It inserts two kinds of TSV
records between the members and the batches, including for reused cycles.
An acyclic plan stays byte-identical. Scheduling and validation are unchanged.

| Record | Remaining fields |
| --- | --- |
| `cycle-edge` | component ID, edge ID, layer, consumer label, provider label, consumer unit ID, provider unit ID, evidence fields |
| `cycle` | component ID, kind, first edge ID, zero or more return edge IDs |

Each distinct directed pair inside a cyclic component has one positive ID
and one sample per contributing layer. IDs follow the plan's adjacency
order and can have gaps. Join unit IDs to `member` for file or library paths.
At owner level the samples for one pair may use different files. Follow
**owner labels** between steps in that case. Internal owner edges disappear.

* `import` gives the binding line, original spelling and local spelling.
* `object` gives the first relocation site's GC state (`live` or `discarded`)
  and resolved symbol name. Discarded sites still constrain separate builds.
* `key` gives an optional `interface` field for a transitive edge, then
  `direct` or `global`, the first matching consumer token line (zero when
  unavailable or implicit), and a sequence of `unit:declaration-line:name`
  fields. The sequence starts at an ownership reference or a global
  initialized by main. Each next item is named by the preceding interface.
  The last item belongs to the provider. A matching token can be a homonym.
  Direct samples take priority over globals and then transitive samples.
  Within each rank the first encounter in the driver walk wins.

Each pair starts one closed walk. Read edge IDs left to right, matching
each provider to the next consumer and ending at the first consumer.
A self-import needs only its own ID. The [explainer](module_graph_cycles.cf)
uses reverse BFS once per consumer on each graph. It prefers a shortest
return via imports and objects alone, then a shortest combined return.
Ties follow adjacency order for the same inputs, independent of change seeds.

* `structural` uses only imports or objects throughout.
* `reverse` starts with a key-only pair across different import+object
  components and returns using imports or objects alone.
* `internal` starts with a key-only pair inside one import+object component.
* `mixed` means every return path needs at least one key-only pair.

These walks explain the current graph. Parallel causes can survive removal
of one witness. The output does not claim a minimum set of changes.

### Why the eight compiler packages merge

After the [function-unit build](#function-units), reproduce the owner plan
and print only key samples closing a structural path.

```bash
"${graph[@]}" --modules work/units --function-units --owners \
    --build-plan --explain-cycles > work/owners.plan
awk -F '\t' '$1=="cycle-edge" && $4=="key" {key[$3]=$0}
            $1=="cycle" && $3=="reverse" {print key[$4]}' work/owners.plan
coffee2 coffee/driver/tools/test_module_graph_cycles.cf "${inc[@]}" -j 1 --verify \
    -o work/test-module-graph-cycles
(cd work && ./test-module-graph-cycles)
```

On Linux x86-64 at `a0160e8`, the 152 source and split units gave 33
intra-component owner pairs with 68 layer samples. Seven key-only pairs
closed structural paths. Three arose from direct spelling matches.

| Consumer token | Provider declaration | Owner pair |
| --- | --- | --- |
| local `ends` in `lexer.cf:638` | `sema.cf:193` | lexer → sema |
| `self.item_name` in `sema.cf:1001` | `incr.cf:415` | sema → driver |
| local `shift` in `typer.cf:617` | `modopt.cf:358` | types → ir |

Follow imports **driver → ld → ir → own → types → sema → parser → lexer**.
The first two matches close the walk via **lexer → sema → driver**.
The edge IDs in this snapshot were `2 30 10 25 17 23 24 14 21`. This
walk covers all eight owners. The four other reverse pairs came from
interface traversal. Lexer reached parser via `ends` and `Ast`. The ir,
types and own samples reached driver through `Checker` and `item_name`.
These are conservative cache-key dependencies. Neither imports nor ELF
relocations by themselves showed any owner cycle.

The integrated bootstrap now checks `--owners --build-plan --explain-cycles`
on every regular build. The three local spelling collisions above were
removed without pruning cache keys. The [current graph](../../../docs/architecture/modular-bootstrap.md#planning-an-independent-build)
has eight owner components in eight batches. Keep the older measurements
below as comparisons for the same tool.

### Compiler example

On Linux x86-64 at `a3a633c`, the compiler entry above yielded these plans.
The split rows use the [function-unit build](#function-units) and its
manifest with both runtimes.

| Inputs and level | Units | Components | Cyclic | Jobs | Batches | Widest batch |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Imports, unit | 147 | 131 | 4 | 131 | 24 | 26 |
| Imports, unit, changed `coffee/lexer/src/lexer.cf` | 147 | 131 | 4 | 43 | 19 | 6 |
| Imports, owner | 147 | 8 | 0 | 8 | 8 | 1 |
| Split cache, unit | 152 | 21 | 1 | 21 | 4 | 18 |
| Split cache, owner | 152 | 1 | 1 | 1 | 1 | 1 |
| Split distribution, unit | 154 | 132 | 7 | 132 | 17 | 21 |

The import order by owner was lexer, parser, sema, types, own, ir, ld,
driver. In the split cache, object edges alone still had eight acyclic
owners. The key graph already joined all eight. The combined unit plan
placed 132 units in one cycle. Inspect the ordinary `item` and `edge` rows
when investigating which interfaces keep these components together.

The [test](test_module_graph.cf) exercises a mutual import beside an
independent branch, two edges into the same cycle, a shortcut to a
transitive dependency, an implicit global initializer, an owner cycle,
seed permutations, split functions and manifest-only input.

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

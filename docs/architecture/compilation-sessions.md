# Warm builds, independent modules and IR scheduling

[简体中文](compilation-sessions.zh-CN.md) · [Roadmap](roadmap.md) · [Measurements](performance-paths.md#module-trees)

## What runs today

On Linux, [Tea](../../coffee/tea/README.md#linux-build-sessions) and
the [driver](../../coffee/driver/README.md#linux-build-sessions) can reuse
one worker across builds. The worker retains one configuration, a bound
import prefix and a bounded table of file digests. It runs without a file
watcher or an installed service.

```sh
printf BBQ | coffee2 --session main.cf --incremental target/obj --function-units -j 1 --verify -o app
```

For a valid input the worker writes `R00`, then exits. Use a pipe in
each direction for edits. Wait for readiness (`R`), send `B`, drain
stderr and read `0` or `1` from stdout. Edit only between replies and
the next request. Send `Q` or close stdin when finished. A failed build
drops the prefix and leaves the last published program in place. Restart
to change the configuration. Keep one writer per cache and output.

| Scope | What the implementation reuses |
| --- | --- |
| Process | The compiler identity and 576 digest slots with up to 36 MiB of cached byte payload. A hit requires fresh matching bytes, including the tail. |
| Imports | [Discovery](../../coffee/driver/src/module_frontier.cf) rechecks both selected paths and earlier misses. A validated [prefix](../../coffee/driver/src/session_front.cf) retains a bound scope and immutable [module trees](../../coffee/driver/src/module_trees.cf), including their tokens, byte spans, omitted suites and alias edits. |
| Edit | For a matching final entry segment the driver lexes and binds that segment locally. It relocates the retained nodes into a new program. Mutable tree, type and IR state stay private to the request. |
| Function | A [bounded worklist](optimizer.md#propagating-constants-to-earlier-users) propagates integer constants to users missed by the initial scan. |

### When an edit invalidates the cache

The compiler reads each source as one or more [fragments](../../coffee/driver/src/module_source.cf)
delimited by imports. A file can resume after a dependency. Each fragment
keeps its physical owner. Ordinary declarations parse locally, including
on a cold build, after an error and when a cache record is unusable.
The driver links the ASTs in source order and remaps node, token and byte
indices. The scope and type checkers use ordered source ranges. Certified
plain functions need only their current signature and return node. The
lowerer indexes a unit's definitions and merges selected inline functions
in declaration order. Only entry initialization walks the global let list.
Each code unit owns its generic instance queue and indexes declarations
and concrete arguments, including imported methods. A continuation such
as a call following a lambda, an async
factory or an import with frame metadata may need the program cursor.
These cases consume the same tokens, without restarting the parser.

### Source-local checks

The incremental driver calls [`declare_module_ranges`](../../coffee/sema/src/sema.cf).
Each range collects exports independently from the read-only AST, using
token references and local owner slots. Publication merges all rows in
source order, retains duplicates for diagnostics and binds parents once
all declarations are visible.

Scope checking visits ranges in source order. Global initializers run
through the type checker once. Each ordinary range
starts from the same declaration prefix in a private type table. The
checker logs updates to node, global and scope rows. Publishing a range
interns its suffix in operand order, remaps the logged rows and unwinds
the temporary hash chains while retaining capacity. Executable top-level
statements can extend lexical scope, so their changes are committed in
order before the next fork. The [isolation test](../../coffee/driver/tools/check-type-islands.sh)
changes two same-named classes in opposite orders, exercises nested
generics and checks a rejected caller and its repair.

On Linux, [incremental ownership checks](../../coffee/driver/src/module_loans.cf)
can process active ranges concurrently up to the `-j` limit. Sessions
remain serial. Each wave reads a fixed snapshot of return-origin masks.
Workers project reachable typed nodes into private trees with local symbols,
types and loan state. The driver registers reads, including reads of empty
masks, before publishing changes and rescheduling callers. Once the masks
stabilize, it checks initializers in order and merges function diagnostics
in source order. An incomplete worker result fails the build.

Ordinary top-level function signatures have per-unit contracts in the
sealed ownership record. When the ordered names, owners, fixed declarations
and reference lists still match, signature edits reopen the changed
owners and their consumers. Unsafe or missing evidence requires checking
the affected bodies.

<a id="type-records"></a>

### Local type records

The incremental driver stores a sealed `.cfti` file for each eligible
declaration range. [The encoder](../../coffee/driver/src/module_types.cf)
assigns local numbers in operand order. It retains numeric widths, array
extents, argument ownership, generic bounds and error effects. [Nominal keys](../../coffee/driver/src/module_type_names.cf)
use the defining path, declaration kind and original name. Builtins and
CFC classes have distinct namespaces. The reader resolves them against
this build before publishing any symbol updates.

[Signature readers](../../coffee/types/src/declare.cf) import just the
names and transitive alias types required by the current declarations.
Each reader owns its symbol rows and type pool. Alias dependencies are
part of the key, so selecting another same-named provider invalidates
the receipt even if the written signature stays the same.

A [`.cftb` record](../../coffee/driver/src/module_bodies.cf) stores the type
graph, node writes, implicit reference operations and member call modes.
On a miss the driver gives a complete range a [private AST](../../coffee/parser/src/ast_window.cf)
and a [private declaration environment](../../coffee/driver/src/module_environment.cf).
Scope checking selects names from the resolved token stream. Type checking
closes the selected graph over fields, inherited members, type arguments,
bounds and error effects. The checker uses local symbol and type numbers.
The output translates nominal IDs to stable keys for the record and to
consumer IDs for this build. Replay decodes into an empty type pool.
The workspace reuses one source snapshot per build
so diagnostics keep their token coordinates. On a hit, replay first
validates every edit and type ID. Generated wrapper children follow the
physical nodes in local creation order. The driver maps them into the current program
even if earlier ranges changed size. Methods and free functions share this path.
Global initializers still run in order. Neither record proves a loan.
Both are published only after successful checks.

For each selected code unit, [`import_unit`](../../coffee/ir/src/unit_input.cf)
copies the required symbols, checked types and node bindings into a private
`UnitInput`. [`lower_imported_unit`](../../coffee/ir/src/lower.cf) uses that
input and the shared read-only AST and address facts. It no longer needs
the producer's semantic tables. Unit selection, ordered statements,
incomplete bodies and final assembly still rely on program data.

These files belong to a trusted local cache. Use separate cache directories
for concurrent writers. `--link-modules` needs only the distribution
libraries and manifest.

The [record test](../../coffee/driver/tools/check-type-records.sh) removes
the objects, shifts symbol numbers in an earlier import and damages one
record at a time. The [semantic test](../../coffee/driver/tools/check-semantic-artifacts.sh)
compares program results and complete JSON diagnostics across edits.
The [local replay test](../../coffee/driver/tools/check-local-semantics.sh)
forces code generation with only the records, switches nominal types
and changes a generic destructor in a different file.

A changed entry or provider declaration or a possible implicit `print` call can
invalidate the old set of imports. Before applying an old projection,
the driver checks the live entry against its recorded fragment. It can
keep the verified lookup order and read the required bodies directly.
The check runs after the fast entry match. An ordinary name like `printer`
and a stable private-name prefix can reuse the trees. A stale suite receipt
only invalidates its own row when the declaration environment is still valid.

The [edit gate](../../coffee/driver/tools/check-module-edits.sh) compares
36 requests to clean builds. It checks the program, diagnostics, prior
output and publication record. Requests that reach the parser require
one `module AST` line and zero joined source bytes. A missing declaration
in a named import can stop at binding. No test permits a speculative retry.
[Object repair](../../coffee/driver/tools/check-module-repair.sh) distinguishes
a missing object from an invalid semantic proof. A bad record disables
omissions before parsing. On a valid record, the driver maps missing units
back to physical owners and requests one bounded second pass. A live
import view checks the plan digest, paths and source hashes before
exposing more bodies. If any proof changes during repair, the driver
revalidates the program. This also applies after late object verification.

A changed loan carrier can narrow a result inside a cycle even when
the old masks still form a fixed point. The driver reopens the reverse
import closure before solving. It then follows actual identifier uses,
including interpolations, methods and generics. [The cycle gate](../../coffee/driver/tools/check-loan-cycles.sh)
compares the ownership records and executable bytes with clean builds.
A frozen consumer can stay sealed only outside a cycle and only while
the loan contract holds. A missing proof in frozen mode rejects the edit.

### Development linking

```sh
coffee2 main.cf --incremental target/obj --function-units --static --dev-link --time -o app
```

This example targets Linux x86-64. A development layout uses a separate
command context. Omit `--dev-link` to restore compact output. Keep
`--function-units` or use a cached `--link-modules` invocation as described
in the [CLI reference](../reference/cli.md).

| Target | Reusable state | What still requires work |
| --- | --- | --- |
| Static x86-64 ELF | 128-byte slots, stable entrances, 64 KiB shared overflow area | The linker can rebind direct PC32 and PLT32 references to known live entries. Unverified targets, unsupported data edits or an exhausted pool require a fresh link. |
| Windows x64 and ARM64 | 64-byte text size classes, physical order and per-object bindings | A same-layout patch checks the old image and reconstructed COFF digests. After movement, reuse requires the same input, section addresses and resolved targets. The linker regenerates image metadata. |
| macOS x86-64 and ARM64 | Physical order and per-unit reservations with 128 extra bytes before alignment | The linker rebuilds fixups, UUID and page signatures even on a capacity hit. |

For [isolated ELF functions](../../coffee/ld/src/dev_edit.cf) the linker
can move the body and write a five-byte jump at the original address.
Shrinking can return the body to its entry and release the old blocks.
The [overflow test](../../coffee/driver/tools/check-elf-overflow.sh)
checks execution and the installed addresses. Compact links can still
replay one qualifying writable object within its eight-byte alignment.

PE and Mach-O share a [placement plan](../../coffee/ld/src/placement.cf)
in `units.layout`. The last slot can grow in place. Earlier overflows move
after the survivors. The [growth test](../../coffee/driver/tools/check-host-growth.sh)
checks the two unaffected offsets, source-free relinking and recovery from
a broken record. Physical offsets remain stable within the text area while
the object order, import prefix and padding budget permit it. A compact
build or a new layout can assign different addresses.

For Windows and macOS use `--modules DIR --function-units --no-cc` on
a closed application. The host linker validates layout records independently
of object reuse. JIT and AOT share a bounded target-offset check. The JIT
does not read disk layout records or use these development slots.

The [boundary gate](../../coffee/driver/tools/check-module-boundaries.sh)
keeps an unchanged provider projected for a body edit and checks a
subsequent change to another provider’s declarations. It also runs a
split signature, a pending decorator and two suites interrupted by an
empty import. [Lexer state](../../coffee/lexer/src/lexer.cf) carries open
delimiters, indentation, comments and continuations across such boundaries.
The driver avoids caching context-dependent token rows as local results.
Explicit
`--emit-flat` and text clients such as the graph tool retain their text path.

See [paired measurements](performance-paths.md#module-trees) and the
[1,000-edit check](validation.md). Independent semantic graphs, revisioned
messages, cancellation and concurrent writers remain design work.
The following notes include the original baseline from `4dbdf4e`.

## One edit to explain the design

Change the arithmetic in a private, non-inlined function. Keep its
declaration, callees, return origins and effects unchanged.

1. Take a consistent input snapshot and discover the changed module.
2. Parse the changed file in its own coordinate system. Match its declarations
   to the previous revision and compare the changed function's dependencies.
3. Check and lower the function. Retain callers whose consumed facts still
   match. Optimize this function and regenerate its containing code unit.
4. Reuse the link layout when valid. Check the output and publish the new
   revision. A second edit starts from the last successful revision.

Now change a borrowed return from parameter one to parameter two without
changing the type. Recompute the summary and its dependent callers, including
recursive groups. A caller returning a local must fail. When an affected
caller is pinned offline, reject the edit. This second case is as important
as the fast first case.

## What the existing timers establish

The [paired runs](performance-paths.md#component-edits) used the same
`4bec440` sources and a single pinned CPU. That compiler took
103.9 ms for a split entry edit and 25.2 ms for an unchanged invocation.
The corresponding full build took 1,733.5 ms, including 435 ms in optimization.

| Existing split edit timer | Median | What the interval includes |
| --- | ---: | --- |
| `flatten` | 33 ms | Early driver work, cache probes, import replay, source assembly and scope resolution |
| `rename` | 13 ms | Diagnostic setup, suite parsing and call specialization |
| `hashes` and `keys` | 3 and 7 ms | Body fingerprints and dependency keys |
| `front end` | 19 ms | Reuse decisions and remaining semantic, type and ownership work |
| `link` | 24 ms | Object checks, layout replay, output and applicable cache publication |

These historical medians cannot be added to predict a new design.
The [driver](../../coffee/driver/src/main.cf) now separates cache probes,
suite-cache loading, imports, diagnostic setup, parsing, renaming,
specialization and incremental setup. Attribute bytes read and reasons
for invalidation separately from wall time.

## A. Extending the worker to revisioned requests

Start with one parent-owned Coffee worker per active project configuration.
Tea or a benchmark harness starts it on demand, sends length-delimited
requests over standard streams and closes it at EOF. Separate protocol
output from diagnostics. Keep the ordinary one-shot driver. Both hosts use
the same compilation entry point. No background service installation,
network listener or file watcher is required.

| Owner | Retained data | Release or invalidation |
| --- | --- | --- |
| Session | Interned names, import graph, compact declaration tables, dependency edges and verified artifact identities | Close, incompatible configuration or bounded eviction |
| Committed revision | Immutable file snapshots, bindings, checked summaries, code unit keys and optional link layout | Retire after replacement and last reader |
| Request | Changed inputs, mutable syntax and type work, IR, diagnostics, staged output | Drop after commit, cancellation, failure or retry |

Use a single writer initially. A request carries a sequence number, base
revision, requested product and input policy. A stale base forces a new
snapshot. The response gives the revision, diagnostics, output status,
reuse counts and timings. A failed check can report diagnostics for the
proposed revision but cannot update the successful executable or summaries.
Stage changes privately, revalidate before commit and publish a manifest
last. On restart reject incomplete generations. Keep only bounded hot
data and measure retained memory after eviction and close.

**Isolate state first.** Extract the retry policy from
[`compile_request`](../../coffee/driver/src/main.cf). Type checking rewrites
syntax in place. Retry from immutable input with a fresh working tree.
Move [target selection](../../coffee/ir/src/target.cf), ABI, PIC and
[timing](../../coffee/driver/src/timing.cf) into request context or isolate
incompatible configurations in separate workers until that is possible.
Include compiler identity, host and target, features, ordered import
roots, working directory, flags and output mode in the compatibility key.

**Two explicit input contracts**

* A disk build validates live files, failed search candidates, binary
  dependencies and reused outputs. A watcher can suggest work. It cannot
  prove that no input changed. Preserve [pinned imports](modular-bootstrap.md#checked-imports)
  as an explicit separate policy.
* An editor request can supply a versioned overlay on that snapshot.
  Unsaved text belongs to that request or editor revision. It cannot
  publish into a disk build. Reuse the [LSP snapshot boundaries](../../coffee/lsp/src/frontend.cf).
  Report diagnostics latency separately from time to a runnable file.

Keep the last verified result when a worker dies. Restart from verified
disk artifacts. A request to replace code in a running application remains
a separate JIT operation.

## B. Give each source its own declarations and bindings

The syntax layer now implements local fragments. The next step is to keep
semantic identities across requests and compare the decisions with
[the existing resolver](../../coffee/driver/src/module_scope.cf).

| Data | Producer | Consumers |
| --- | --- | --- |
| File identity, text version, local spans and selected tokens | Import discovery and conditional selection | Parser, diagnostics, LSP |
| Module exports, ordered imports, aliases and lookup probes | Module declaration pass | Name resolution and dependency tracking |
| Resolved declaration per reference, with source spelling intact | Scope resolver | Type checker, ownership, lowering and editor queries |
| Typed layout, parameter modes, release bindings, return origins and effects | Semantic and ownership checks | Callers, code unit planner and CFL2 writer |
| Body dependencies, specialization inputs and generated symbols | Lowering and optimization | Inline callers, native cache and linker |

Identify a declaration by its module and stable local declaration key.
Derive that key from the enclosing declaration, namespace, kind and
declared name with any required disambiguator. Keep the content version
separate. Reordering files or inserting a line must not redirect a reference.
Ambiguous matches invalidate affected bindings. Never persist a token offset,
AST index, address or session-local integer as a public identity. Translate
internal IDs to the existing deterministic ABI symbols at emission.

Discover files with the current [probe rules](../../coffee/driver/src/module_frontier.cf).
Collect declarations before resolving bodies. Process strongly connected
components of the import graph together and allow independent components
to run in parallel. Within a cycle iterate inferred contracts to a fixed
point or issue the existing diagnostic. Track the actual dependencies
used by each consumer. The package [fingerprint](../../coffee/driver/tools/module_graph.md#component-input-fingerprint)
is useful for inspection. It cannot authorize code reuse by itself.

| Change | Work to revisit |
| --- | --- |
| Private body with unchanged published facts | Changed body, containing code unit, dependent inline or generic expansions and final image |
| Parameter mode, inferred return origin, layout, effect or release change | Consumers of each changed fact, transitively until summaries stabilize |
| Alias, shadowing file, wildcard import, missing candidate now present or selected `when` branch | Resolve affected lookup sets again, including formerly unsuccessful probes |
| Comments or shifted lines | Refresh source locations and position-dependent products. Recheck lexical context before retaining tokens |
| Unknown dependency, incompatible compiler or damaged record | Expand the live check conservatively. Reject if required inputs are pinned and unavailable |

Migration proceeds from comparing binding tables to consuming IDs in the
checker and lowerer. Keep the existing flattened route as a temporary
oracle. Count fallback reasons. Graduate only when a clean compiler build
and the offline lexer and parser edits use **zero global source concatenations
and zero textual name rewrites**. Test aliases, interpolation, implicit
prelude imports, C declarations, generics, cycles and diagnostics in original
file coordinates. Keep `--emit-flat` as an explicit debugging product
outside the ordinary build. No second library format is needed.

## C. Schedule IR work from changes

Keep the module dependency graph and the instruction worklist separate.
The first selects functions. The second lives for one mutable
[`Fun`](../../coffee/ir/src/fun.cf). Do not retain instruction IDs across
restores, inlining or unrelated builds.

The [current optimizer](../../coffee/ir/src/opt.cf) already shares dominator
information, skips inapplicable transforms and caps value rounds at three.
[Module transforms](../../coffee/ir/src/modopt.cf) can enter it again.
Count instruction visits, useful rewrites, reentries, dominator rebuilds
and the cost of building reverse uses before changing scheduling.

1. The first implementation handles integer folding and forwarding using the existing width and
   trap checks. Build reverse use lists only where profitable. A count of
   uses cannot locate the affected instructions. Include block arguments
   and pooled operands. Deduplicate queued users in deterministic order.
2. When a predicate folds, schedule branch cleanup. An edge redirect
   invalidates dominance, loops and affected ranges even if block and
   edge counts stay equal. Rebuild at the next consumer. A pure value
   substitution can preserve topology while invalidating dependent values.
3. Treat unknown calls, writes, escaping addresses, drops and exceptional
   exits conservatively. Preserve effects and cleanup order. Keep global
   loop transforms and final dead-code cleanup at explicit boundaries.
4. Bound revisits. On exhaustion, unsupported mutation or unknown effects,
   rebuild the required facts and finish with the verified ordinary passes.
   Verify use counts and IR. Keep the simpler scan on small functions if
   maintaining a queue costs more.

## Integration and acceptance

| Checkpoint | Demonstration | Decision |
| --- | --- | --- |
| 0. Measurement | Attribute the existing time intervals and reproduce the entry, helper and restore cases | Record the cold and warm costs before retaining state |
| 1. First warm build | Same worker handles build, edit, error, repair, cancellation and restart. Compare a two-module binding table in parallel | Require observable reuse, correct diagnostics, no stale output and bounded retention |
| 2. Module isolation | Both hosts use local module spans and bindings. Repeat with the real lexer and parser offline | Require correct invalidation and clean equivalence before removing the ordinary flatten path |
| 3. IR adoption | Apply the worklist independently, then combine it with both hosts | Require lower end-to-end cost on representative builds, valid IR and no change to observable behavior |

Checkpoints 1 and 2 share the input and declaration model. Start C at
checkpoint 0. Its adoption does not block B. Leave persistent link layout
redesign for a separate decision after measuring validation and output costs.

Run four configurations on the same input and options. Compare a fresh
process with a resident worker, each with the existing and module-local
front ends. Toggle C separately. Hold optimization level, cache contents,
target and verification policy fixed. Separate the first request, unchanged
build, body edit, API change, rejected edit, restoration and eviction.
Time from the client request to a usable output. Record the median, p95,
peak and retained memory, worker restarts and fallback counts. Use at least
30 timed edits per configuration for a first distribution and a longer
1,000-edit run for memory growth. Report variability.

The first target is to keep the existing split edit below 100 ms. On the
same machine, test whether a warm build can produce an executable in
50 ms. Whether a build can reach 10 to 30 ms remains open. Count only
runs that produce an executable. Evaluate C separately by measuring the
full compiler build, the generated program's speed and its code size.

Use the [paired harness](../../coffee/driver/tools/measure_modules.md),
[component edits](../../coffee/driver/tools/check-component-edits.md),
[loan changes](../../coffee/driver/tests/test_component_origins.cf) and
[cross-target optimizer checks](../../coffee/driver/tools/check-optimizer.sh).
Compare warm and clean bytes for each deterministic configuration.
Across optimizer variants compare execution, diagnostics, cleanup, ABI
and each compiler's own bootstrap fixed point. Record isolated and
integrated measurements separately in [validation](validation.md).

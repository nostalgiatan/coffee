# coffee/ir

The [portable library reader](src/portable_ir.cf) and
[runtime library reader](src/cflib.cf) share a function record format.
[The index](src/cflib_index.cf) lets callers inspect parameter types,
ownership modes and aligned class fields without decoding any functions.
[Specialized helpers](tests/portable-generic-helper.md) can
consume scalar values inside the library.

For [deferred JIT units](src/cflib_unit.cf), the reader resolves each
descriptor's name through the hash chain built from the snapshot bytes.
It compares competing spellings in place and rejects a shadowed ID for
deferred execution. The registry never borrows this scratch table.
The [unit reader tests](tests/test_cflib_unit.cf) cover duplicate names,
hash collisions, reserved names and validation of selected bodies.
For packed input the reader hashes each name as it widens the bytes into
the reserved arena. Chain order must match `Names.reg`, including empty
names, bucket collisions and duplicate spellings. The word reader still
uses the ordinary insertion path and serves as the regression oracle.
Packed records compare each spelling against its canonical ZigZag bytes.
The tests cover all 256 byte values, truncations, single-bit changes and
overlong encodings. The checksum and descriptor checks still run first.

For the passes needed after escape analysis, see [Optimizer re-entry](OPT_REENTRY.md).
For library constraints, see [format and limits](../../docs/architecture/cflib.md).

[Mach-O output](src/macho.cf) includes writable globals and function
addresses on both Mac architectures. [CFL2](src/cflib.cf) records the runtime
OS separately from the host CPU. Mac JIT images use 16 KiB boundaries.

Coffee lowers the typed syntax tree to SSA. Values and instructions live in
columns. Branches pass arguments to block parameters at control-flow joins.
See the [IR reference](../../docs/reference/ir.md) and [design notes](DESIGN.md).

The [optimizer study](../../docs/architecture/optimizer.md) covers shared scans, graph invalidation, ownership barriers and instruction selection.

## From typed tree to code

For a selected object, [`import_unit`](src/unit_input.cf) follows a
`UnitPlan` from local definitions and inline candidates to layouts,
generic bodies and cleanup methods. An entry point also needs the global
initializers. The resulting `UnitInput` owns its symbols, checked types
and node bindings. Its `rows` and `checked` maps lead back to the
producer's symbol and type IDs.

[`lower_imported_unit`](src/lower.cf) takes the [independent input](tests/test_unit_input.cf)
with the same read-only AST and address facts. The producer's semantic
tables can be released before lowering. [UnitTypes](src/unit_types.cf)
interns types in first-use order, so units can retain
[different IDs for the same field](tests/test_unit_types.cf). Types
created only for specialization have no checked origin.

Cleanup of a generic class can discover a specialized `__drop__`. That
method can request more methods or cleanup code. Lowering drains both
queues before optimization. [The scheduler test](../../library/std/tests/test_async_generic_owner.cf)
checks the hook order for two concrete receivers on completion and cancellation.

| Source under `src/` | Responsibility |
| --- | --- |
| `drive.cf` | Consume the unhoisted driver tree in `build_ast`, append generated items and pass the hoisted tree through `module_ast` and `prepare_ast` |
| `op.cf`, `rep.cf`, `fun.cf`, `ssa.cf` | Opcodes, scalar and aggregate representations, function columns, builders and block parameters |
| `print.cf`, `verify.cf` | Text form and checks for terminators, edge arguments, types and dominance |
| `lower.cf`, `names.cf` | Lower expressions and control flow, instantiate generics and intern callee names |
| `lib.cf`, `modopt.cf` | Store functions together, compute effects and parameter escape summaries, inline calls and remove unused calls when safe |
| `opt.cf`, `opt_*.cf` | Schedule function passes including control-flow simplification, ownership optimizations, range analysis and loop transforms |
| [`opt_jam.cf`](src/opt_jam.cf) | Unroll and fuse four independent integer dot products with a scalar tail and an overlap check. See [eligibility and measurements](OPT_JAM.md) |
| `cflib.cf`, `cflib_emit.cf` | Assemble the program and runtime into a module, write and read [`.cflib` objects](../../docs/reference/ir-object.md) |
| `image.cf`, `imgfile.cf` | Lay out a native image for the JIT and cache it on disk as `.cim` |
| `legalize.cf`, `gen.cf`, `regalloc.cf`, `gen_dbg.cf` | Shared rewrites before instruction selection, generator state, register allocation and debug information |

[Range analysis](src/opt_range.cf) resolves forwarded comparison operands once per invocation. After computing the branch facts, it stores these operand pairs in the space previously used for incoming-edge counters and edge indices. Forwarding links are read-only during the analysis. A later invocation resolves them again, as checked by [test_follow.cf](tests/test_follow.cf).

[Ownership checking](../own/src/own.cf) records direct address-taking sites
while it visits the typed tree. Lower reuses these positions for a matching
function and scans again when coverage is uncertain. During incremental
builds, each unit grows its own IR buffers. Optimization starts from local
definitions and follows calls, drops and clones into external inline
candidates. Unrelated candidates stay out of the optimization order.
See [address reuse](tests/test_addr_handoff.cf) and [selection](tests/test_selected.cf).

`append_items` starts a separate token stream after the existing tokens,
including the expressions inside f-strings. It attaches the generated items to
the original root. Native and CFL2 builds add the numeric formatter when an
f-string is present unless the program supplies a top-level `__cf_fmt_int`.
`build_text` compiles standalone runtime objects without injecting helpers.

Lowering uses the [type checker's](../types/README.md) layout information for
fields and aggregates. Moves clear ownership flags. Scope exits, early returns
and reassignment release live resources. Drop and clone functions handle nested
owners. Arrays and tuples release their owned elements individually. Drop code
loops over recursive enum tails and class chains linked through an optional
next node. See [aggregate tests](tests/test_own_agg.cf) and [deep drop tests](tests/test_deep.cf).

`stack_alloc` in [opt_own.cf](src/opt_own.cf) turns an allocation into a frame
slot when its uses and release stay in the same block and the pointer cannot
escape. `escape_alloc` in [modopt.cf](src/modopt.cf) can do this across blocks
using callee summaries. The module optimizer also expands small private
class copies and forwards loads past writes to disjoint byte ranges.
See [ownership optimizations](OPT_OWNERSHIP.md) and the
[private object tests](tests/test_private_objects.cf).

For errors, distinguish local `@catch(handler)` from a function declared with
`raises Error` or a specific error type. The latter can propagate failures with
`?` or handle them with `try` and `except`. See [propagation](tests/test_propagation.cf)
and [typed errors](tests/test_typed_errors.cf).

## Storage during compilation

Lower uses the [type checker's function index](../types/README.md#top-level-function-lookup)
and checks the declaration token before using a node. Each function has its
own table of SSA definitions. Both the variable and block numbers contribute
to the initial bucket. [Definition tests](tests/test_lower.cf) exercise joins,
growth, overwrites and high block numbers.

[SSA construction](src/ssa.cf) grows each incoming edge’s argument space
geometrically. Only `eargn` entries are live. The capacity is local to
lowering and expires before parameter simplification.

When optimization replaces a function, [Lib.save](src/lib.cf) can reuse
its instruction, block, edge and pool ranges independently. Each table
keeps up to 64 unused ranges and chooses the smallest one that fits.
The table counts are high-water marks. Read each function through its
own offsets and lengths, as the [CFL2 writer](src/cflib.cf) does.
[Storage tests](tests/test_table_memory.cf) check growth, reuse and eviction.

When [Lower](src/lower.cf) seals a block it filters dead incoming edges and
restores their creation order once. Parameter cleanup reuses the incoming
edge index. See [the join cases](tests/test_lower_predecessors.cf).

Within a [value optimization round](src/opt.cf), CSE, range checks, invariant
hoisting and strength reduction borrow one `DomInfo`. Redirecting edges or
inserting a preheader rebuilds it. The backends derive allocation order and
emission order together on the final graph. See [invalidation](tests/test_opt_dom.cf)
and [parallel edges](tests/test_opt_cse.cf).

The integer allocator [tests slots on demand](tests/test_lscan_int.cf) in
nondecreasing live-range order. The x86-64 backend can emit a conditional
move for [short i64 mask branches](tests/test_x86_mask_select.cf) with two
private arms containing only safe shifts or scaled additions. Sandbox
targets retain the branch form.

Five loop transforms share [natural loop discovery](src/opt_analysis.cf).
Only a real latch triggers clearing the membership buffer. The marks are
valid only on success and for the current graph. [Loop tests](tests/test_opt_loops.cf)
cover multiple latches, nested loops, two-entry cycles and self-edges.

The x86-64 allocator computes the pool mask once per function, then
applies clobber and argument constraints to each range. [Mask tests](tests/test_reg_masks.cf)
compare these sets with the rules for each register. The [ELF writer](src/elf.cf)
reserves space for sections and alignment and emits relocations and symbols
directly into the object buffer.

The [static runtime](../rt/README.md) returns large mappings to Linux
when their buffers are dropped.

## Backends

`--emit-lib=runtime` saves the module before legalization so multiple targets can use it.
[cfjit](../jit/README.md) can generate and run native code from that module.
For the backends below, `target.cf` selects the target and calling convention.

| Backend | Target description | Encoder | Code generation |
| --- | --- | --- | --- |
| [x86-64](../../docs/reference/x86-backend.md) | `target_x86.cf` | `asm.cf` | `gen_x86_*.cf` |
| [AArch64](../../docs/reference/aarch64-backend.md) | `target_a64.cf` | `asm_a64.cf` | `gen_a64_*.cf` |
| [RV64](../../docs/reference/riscv64-backend.md) | `target_rv.cf` | `asm_rv.cf` | `gen_rv_*.cf` |

`elf.cf` writes relocatable Linux ELF objects for these three backends. The [Windows target](../../docs/reference/windows-backend.md)
uses the Win64 calling convention and `coff.cf` for x86-64 COFF. See the [C host example](tools/winembed/README.md) for DLL and static archive builds.
The [driver](../driver/README.md) selects the linker.

### ELF executables and objects for experimental Linux targets

The [scalar driver](../driver/src/scalar.cf) shares `module_ast` and the SSA
verifier with the backends above. It bypasses their legalization and register
allocation passes. It walks reachable blocks in reverse postorder, reserves one
eight-byte slot per SSA row and stages all edge arguments before overwriting
block parameters. The row count plus the largest edge argument count must
fit in 256 slots. The [swap regression](../driver/tests/test_scalar_targets.cf)
exercises a loop back edge with crossing assignments.

[LoongArch64](src/emit_loongarch64.cf), [PPC64LE](src/emit_ppc64le.cf) and
[MIPS64EL](src/emit_mips64el.cf) encode scalar operations, direct calls and
returns. Frames are aligned to 16 bytes. Eight arguments fit in registers
and the rest use the stack. Both paths patch intra-function branches in place.

- For a direct executable (`ET_EXEC`), the driver resolves all calls within
  the module and writes a single RX segment. The entry stub calls a
  parameterless `main` returning `I64` and exits with its result. Helpers
  may also take or return `I8` and can return `void`.
- For `--emit-obj`, the [scalar ELF writer](../driver/src/scalar_object.cf)
  emits one `.text` section and no load segments in an `ET_REL` object.
  Each surviving direct call gets a zero-addend entry in `.rela.text`,
  including calls within the object and the call from `_start` to `main`.
  LoongArch64 uses `R_LARCH_B26`, PPC64LE uses `R_PPC64_REL24` and MIPS64EL
  uses `R_MIPS_26`. Library objects without `main` omit the entry stub.

In object mode all function parameters and results must be `I64`. Internal
byte operations remain available. The driver accepts external calls only
through fixed-arity declarations in user `.cfc` files with 64-bit integer
arguments and results. Definitions are strong global symbols. Repeated
references to an import share one undefined symbol under its original name.

The [cross-object tests](../driver/tests/test_scalar_objects.cf) use LLD
independently to link pairs of Coffee objects. The compiler generates both
ELF formats directly. The [scalar linker](../ld/src/scalar_link.cf)
can also link the objects directly. There is no bundled runtime or JIT for
these targets. See [portable targets](../../docs/reference/portable-targets.md)
for [Mach-O](src/macho.cf), [ARM64 COFF](src/coff.cf) and freestanding ELF.
See [object and ABI limits](../../docs/architecture/scalar-objects.md) and
[direct execution tests](../../docs/architecture/targets.md).

### ARM64 fixed C arguments on macOS and Windows

Public C entries, direct C calls and typed callbacks with 9 through 12 fixed arguments
accept 64-bit integers, pointers and doubles (Coffee `float`) in any order.
The result can be one of these types or void. Raw `call_addr` and sandboxed
C calls retain the eight-argument limit.
[Darwin variadic calls](tests/darwin_varargs.md) have separate rules.

For a wide `def(...)` callback, [lowering](src/lower.cf) records the
declared parameter count in `CallI.ty` only for calls without a hidden
error slot. The [target check](src/target.cf) requires a pointer target,
a matching count and supported representations for every argument.
The callee lives in `CallI.c`, outside the argument pool. The emitter
loads its address into x16 after placing arguments and uses `blr x16`.
The C host must supply a live function pointer with the declared signature.
Rebuild older libraries that contain wide callbacks without this metadata.

The [caller](src/gen_a64_call.cf) assigns integers and pointers to x0
through x7 and doubles independently to d0 through d7. An argument spills
only when its own bank is full. For example, eight integers followed by
a double still fit in registers. Overflow uses consecutive eight-byte
slots starting at the call-time sp. The caller rounds the outgoing
area up to 16 bytes and releases it after the call. The
[callee](src/gen_a64_fun.cf) reads the first stack argument at x29 plus
its frame size. Darwin can pack narrower fixed arguments more tightly
than Windows, so wide signatures exclude narrow integers and single
precision floats. The relevant
LLVM rules are `CC_AArch64_DarwinPCS` and `CC_AArch64_Win64PCS` in
`lib/Target/AArch64/AArch64CallingConvention.td`.

The [host regression](tests/test_arm64_wide_abi.cf) checks generated
instructions and rejection cases for both targets at O0 and O1. The
[native caller](../driver/tests/portable/wide_entry.c) also sends ten
doubles and two integers to Coffee and checks the values sent back to C
in a different order, including both spilled doubles and the return value.
It also passes the C function as a typed callback to `wide_callback`.

### Loads feeding indirect calls

On x86-64, the [call selector](src/gen_x86_call.cf) recognizes a run
of single-use 64-bit integer loads from one base in argument order.
The first load reads the base address directly. Later loads use constant
displacements. A store, a second use or a reordered argument prevents
selection. The allocator marks the first load only after reserving enough
outgoing space for the entire call, including Win64 shadow space. The
emitter uses the same mark even when the return value is discarded.
Win64 saves XMM6–15 outside that area. SysV still requires the vector
argument count in AL. See the [two-ABI tests](tests/test_x86_indirect_abi.cf).

On AArch64, [register allocation](src/gen_a64_regs.cf) can place a
suffix of single-use loads directly in the integer or floating-point
argument registers. It walks backwards within the block, checking each
link against forward evaluation order. A stale link cannot skip an
intervening call. The [instruction selector](src/gen_a64_isel.cf)
folds aligned offsets into adjacent scalar loads when the address has
one use. Both targets keep the ordinary lowering path for sandboxed code.

### Native double callbacks

Run `python3 -B coffee/ir/tests/check_f64_callbacks.py /path/to/coffee2`
on the target host. The [probe](tests/check_f64_callbacks.py) compiles a
[shared library](tests/portable/typed_f64.cf) at O0 and O1 and calls it
with live C function pointers supplied by Python's `ctypes`. It varies
the callee and argument order at arities zero through four. Each call
must preserve the argument and result bits, including negative zero, a
quiet NaN payload and the smallest binary64 subnormal.

For the four-argument relay, Win64 counts the callback pointer as the
first register position. The last double arrives on the stack and must
become the first floating-point argument to the callback. SysV x86-64,
AArch64 and hard-float RV64 assign floating-point registers independently.
The corresponding LLVM rules are in `X86CallingConv.td`,
`AArch64CallingConvention.td` and `RISCVCallingConv.cpp`.

## Tests and cross-target CI

After [bootstrapping](../driver/README.md#bootstrap-on-linux), run from the repository root.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/ir && tea test --compiler "$W/coffee2" -j 1)
```

`coffee.toml` supplies the include paths. `tea test` enables `--verify`.
[The lowering test harness](src/drive.cf) links generated objects with Clang and
AddressSanitizer. Sanitizer errors use exit status 99. Leak detection depends on
the test.

The [CI cross job](../../.github/workflows/ci.yml) invokes
[cross-gates.sh](../driver/tools/cross-gates.sh). It builds the Coffee runner
[tools/cross_cases.cf](tools/cross_cases.cf) in `$W/cross/` by default. The runner
extracts literal `exits(name, source, status)` cases from `coffee/compat/tests/`
and compares guest exit statuses under QEMU user mode. CI checks the expected
case count for every run, covering static AArch64 and RV64 (base, RVA22 and
RVA23) plus sandboxed `cfjit` on AArch64 and RV64. The script checks compiler
self-reproduction separately.

For a local run with `$W/cross_cases`, start in the repository root with the
environment above and `qemu-aarch64` installed.

```bash
(cd coffee && "$W/coffee2" ir/tools/cross_cases.cf -I driver/tools -I driver/src \
    -I ld/src -I ir/src -I lexer/src -j 1 --verify --no-cc -o "$W/cross_cases")
(cd coffee && "$W/cross_cases" "$W/coffee2" --target=aarch64-linux --expect=191 -j 1)
```

See [runner options and failure logs](tools/cross_cases.md) for filters and
sandbox runs. The Python [AArch64 simulator](tools/a64sim.py) and its companion
scripts are optional local diagnostics. The simulator decodes instructions
with `llvm-objdump`. The CI case runner uses QEMU directly.

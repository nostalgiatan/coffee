# coffee/ir

Coffee lowers the typed syntax tree to SSA. Values and instructions live in
columns. Branches pass arguments to block parameters at control-flow joins.
See the [IR reference](../../docs/reference/ir.md) and [design notes](DESIGN.md).

## From typed tree to code

| Source under `src/` | Responsibility |
| --- | --- |
| `op.cf`, `rep.cf`, `fun.cf`, `ssa.cf` | Opcodes, scalar and aggregate representations, function columns, builders and block parameters |
| `print.cf`, `verify.cf` | Text form and checks for terminators, edge arguments, types and dominance |
| `lower.cf`, `names.cf` | Lower expressions and control flow, instantiate generics and intern callee names |
| `lib.cf`, `modopt.cf` | Store functions together, compute effects and parameter escape summaries, inline calls and remove unused calls when safe |
| `opt.cf`, `opt_*.cf` | Schedule function passes including control-flow simplification, ownership optimizations, range analysis and loop transforms |
| `cir.cf`, `cirgen.cf` | Assemble the program and runtime into a module, write and read [`.cir` objects](../../docs/reference/ir-object.md) |
| `image.cf`, `imgfile.cf` | Lay out a native image for the JIT and cache it on disk as `.cim` |
| `legalize.cf`, `gen.cf`, `regalloc.cf`, `gen_dbg.cf` | Shared rewrites before instruction selection, generator state, register allocation and debug information |

Lowering uses the [type checker's](../types/README.md) layout information for
fields and aggregates. Moves clear ownership flags. Scope exits, early returns
and reassignment release live resources. Drop and clone functions handle nested
owners. Arrays and tuples release their owned elements individually. Drop code
loops over recursive enum tails and class chains linked through an optional
next node. See [aggregate tests](tests/test_own_agg.cf) and [deep drop tests](tests/test_deep.cf).

`stack_alloc` in [opt_own.cf](src/opt_own.cf) turns an allocation into a frame
slot when its uses and release stay in the same block and the pointer cannot
escape. `escape_alloc` in [modopt.cf](src/modopt.cf) can do this across blocks
using callee summaries. See [ownership optimizations](OPT_OWNERSHIP.md).

For errors, distinguish local `@catch(handler)` from a function declared with
`raises Error` or a specific error type. The latter can propagate failures with
`?` or handle them with `try` and `except`. See [propagation](tests/test_propagation.cf)
and [typed errors](tests/test_typed_errors.cf).

## Backends

`--emit-cir` saves the module before legalization so multiple targets can use it.
[cfjit](../jit/README.md) can generate and run native code from that module.
For native objects, `target.cf` selects the target and calling convention.

| Backend | Target description | Encoder | Code generation |
| --- | --- | --- | --- |
| [x86-64](../../docs/reference/x86-backend.md) | `target_x86.cf` | `asm.cf` | `gen_x86_*.cf` |
| [AArch64](../../docs/reference/aarch64-backend.md) | `target_a64.cf` | `asm_a64.cf` | `gen_a64_*.cf` |
| [RV64](../../docs/reference/riscv64-backend.md) | `target_rv.cf` | `asm_rv.cf` | `gen_rv_*.cf` |

`elf.cf` writes relocatable ELF objects for Linux. The [Windows target](../../docs/reference/windows-backend.md)
uses the Win64 calling convention and `coff.cf` for x86-64 COFF.
The [driver](../driver/README.md) selects the linker.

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

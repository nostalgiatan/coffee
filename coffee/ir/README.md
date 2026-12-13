# coffee/ir

The self-hosted intermediate representation: typed SSA with block parameters (no phi), stored
in columns. See `DESIGN.md` for the design and the order of work.

- `src/op.cf` — opcodes, predicates, the `OpTab` that drives printer, verifier and folder
- `src/rep.cf` — representations (scalars and interned aggregates)
- `src/fun.cf` — `Fun`: the columns and the builder; smart constructors fold, simplify and share
- `src/print.cf` — text form (what tests compare against)
- `src/verify.cf` — well-formedness: terminators, edge arity/types, op types, dominance
- `src/ssa.cf` — block parameters added after the edges exist; removing the trivial ones
- `src/opt.cf` schedules the single-function passes in `src/opt_*.cf`: constant branches become jumps, unreachable blocks go, a block
  with one predecessor joins it, unused instructions and block parameters (also those only
  passed back to themselves) go, an `alloc` that is only freed goes, `clone x` whose original is
  dropped at once is `x`; every pass keeps the use counts right, and the verifier runs after
- `src/lib.cf` — `Lib`: the functions of a module kept side by side as columns (`save` / `restore`), so
  one function can be read while another is optimized
- `src/modopt.cf` — whole-module passes, all on the IR columns (never on text), callees first:
  inlining (a small finished callee is copied into the caller, the block split at the call, each
  `ret` a jump with the result as a block parameter), the effect summary of each function
  (reads / writes / allocates / unknown / never returns / may not end), calls whose value nobody uses
  and that only read and end are dropped, and the summary itself, which the optimizer reads
- `src/lower.cf` — typed tree to IR, SSA built directly (Braun et al.): scalars, locals, `if`, `while`,
  `for` over a range, `break`/`continue`/`return`, calls of functions and C functions; locals
  whose address is taken live in a slot; classes (literal, fields, methods, parents), `buf<T>`,
  arrays and `len`, with bounds checks; ownership: a flag variable per owning variable, moves
  clear it, scope ends / `return` / `break` / `del` and reassignment drop through it, temporaries
  that were only borrowed are dropped at the end of the statement; `drop.N` / `clone.N` glue
  functions are generated per class type; enums (a bare tag, or a heap block with the tag and the
  payload of the live variant), `match` on enums and integers (arms tried in order, guards,
  payload names bound to copies), `for` over arrays, slices and `buf` of plain elements; `raise`
  (with `@catch(handler)`: an `Error` is built, the listener called and its result returned after the
  scope is released; without: message to stderr, then exit 1); generics by instantiation: a call
  of a generic function or a method of a generic class asks for `name__<args>`, lowered once per
  set of type arguments
- `src/drive.cf` — test support: source text through the front end, IR and clang, then run
- `src/asm.cf`, `src/elf.cf`, `src/gen.cf` and `src/gen_*.cf` — the x86-64 machine-code backend (`gen.cf` holds the state, `Gen`, and the parts every target shares; `gen_dbg.cf` the line tables; `target_x86.cf` the target description (register pool, caller-saved slots, call write masks, sandbox-reserved slots, xmm ranges); `gen_x86_regs.cf` registers, frame and edge moves; `gen_x86_call.cf` the calling convention; `gen_x86_isel.cf` the instructions of each operation; `gen_x86_vec.cf` the vector loop; `gen_x86_fun.cf` one function and the object; the `gen_x86_*` files are what another target replaces; `asm_a64.cf`, `target_a64.cf` and `gen_a64_*.cf` are the aarch64 counterpart, see docs/reference/aarch64-backend.md and the checking tools in `tools/` (`a64sim.py`, `a64diff.py`, `a64cases.py`) — the code generator is free functions `g_*(g: &Gen, ..)` so a file can hold any of them): `Asm` encodes instructions
  (rel32 labels, relocations), `Obj`/`write_elf` write a relocatable ELF `.o` (`.text`, `.rodata`,
  symbols), `Gen` turns each IR function into code. Scalars live in rbx/r12-r15 when a linear scan over
  their live ranges (block-level liveness, loop-depth weights) gives them one, else in a frame slot;
  operands go through rax/rcx/rdx/rsi/rdi/r8-r11; SysV calls (ints and pointers in registers, floats in
  xmm, aggregates by pointer, sret returns, `al` for variadics), switches as compare chains. One range per value, no splitting; callee-saved registers only, so calls need no saves. `Lower.backend = 1` selects it; `Lower.object()` returns the file. Linked with
  `clang x.o -lm`. `tests/test_mc.cf` checks encodings and runs programs under AddressSanitizer; the
  whole compiler also builds itself this way (see `coffee/driver`).
- `src/names.cf` — `Names`: the table of callee names shared by the lowering and the backend

Steps 1 to 7 are done, the optimizer with effect summaries, inlining and attributes (builder, printer, verifier; emitter; scalars,
control flow and calls; slots, classes, `buf<T>`, arrays; ownership; enums, `match`, `for`, `raise`, generics). Lowering reads the typed tree of `coffee/types`, so
the tests need its paths:

    coffee test --test-mode -I ../types/src -I ../sema/src -I ../parser/src -I ../lexer/src -I src

The lowering tests compile with AddressSanitizer: a leak or a double free fails them (exit 99).
Field offsets and sizes come from the storage table of `coffee/types`; `test_layout.cf` pins them.

Not lowered yet (a function that uses one is reported as `bad`, not emitted): nested patterns, generic
methods of their own and static functions of generic classes, `for` over owned elements, slices that own their elements.
Arrays and tuples of resources are dropped and cloned element by element; an array lent to a `[T]`
parameter is passed as `{ptr, len}` and stays with its owner (`tests/test_own_agg.cf`). `match` is a chain of tests, not a `switch`.
Temporaries inside `and`/`or` that were only borrowed are not released.

Dropping a long chain does not use a stack frame per node: the drop glue of an enum loops on its last field of the enum's own type, and the glue of a class loops through a `next: Option`-style enum that holds the class again (`tests/test_deep.cf`, a million nodes). Other shapes (a tree's left spine, longer cycles of types, `clone` of a long chain) still recurse.

`free` carries the size of the block (`Free.aux` is size + 1, 0 when unknown) so a backend with its own allocator needs no header; the x86 backend ignores it. A class whose fields own nothing is released by a bare `free`, with no drop call. `stack_alloc` (in `opt_own.cf`) turns an `alloc` into a `slot` when it is freed in its own block and only loaded, stored or addressed in between; a pointer that is passed, stored, returned or used in another block stays on the heap there. `escape_alloc` (in `modopt.cf`, run per function after inlining) is the whole-function version: an `alloc` whose pointer is only loaded, stored through, addressed, compared, or passed to a function that keeps nothing (`Lib.f_nc`, filled by `param_summary`) becomes a `slot` wherever it is freed; a `drop` by a glue that only releases the block is inlined first so its `free` goes too.

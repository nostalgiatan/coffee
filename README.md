# Coffee

Statically typed language with Python-like indentation, compiled to x86-64, aarch64 and riscv64 machine code by a compiler written in Coffee. Source files are `.cf`; projects use `coffee.toml`. Headline feature: **bidirectional C interop** through `.cfc` files (no original C headers required). Long-term goal: the smallest possible footprint, down to an embedded JIT.

- **Compiler:** self-hosted, in [coffee/](coffee/): lexer, parser, semantic analysis, types, ownership, SSA IR with an optimizer, x86-64, aarch64 and riscv64 code generators, ELF object writer, linker (`cfld`, static and, on x86-64, dynamic against glibc and shared libraries). It links with its own linker; `cc` is only a fallback. A JIT with a sandbox (`cfjit`) runs on all three. No LLVM, no Rust.
- **Docs:** [docs/](docs/README.md) (中文; tutorial, how-to, reference, explanation). Syntax: [SYNTAX.md](SYNTAX.md). Contributor map: [CLAUDE.md](CLAUDE.md).
- **First generation:** the Rust/LLVM compiler is archived. Its last version is the git tag `rust-stage0-final`; its docs are in [docs/legacy-rust](docs/legacy-rust/README.md). What it had and the self-hosted compiler does not: [docs/explanation/stage0.md](docs/explanation/stage0.md).

## Coffee source

```coffee
# Count values other than 0 and 2
def main() -> int:
    let count = 0
    for i in 0..4:
        if i != 0 and not i == 2:
            count += 1
    return count  # exits with status 2
```

Use `#` for line comments (including `#word`) and `/* ... */` for block comments. Functions, function types, anonymous functions and `c def` declarations use `->`, as do `match` arms. Boolean literals are `True` and `False`. The operators `not`, `and` and `or` take and return `bool`. Comparisons bind more tightly than `not`, followed by `and` and then `or`.

### Moving and borrowing

`take` and `mut` are reserved words. A resource such as a string moves implicitly in `let b = a` if this is the last use of `a` on every path. Use `let b = clone a` to keep the original or `let b = take a` to move it explicitly. Only a local or by-value parameter name can be taken in a by-value position. This invalidates even a scalar until reassignment (E300 on use). References, globals, fields, indexed elements and temporaries are excluded.

```coffee
def inc(mut x: int) -> void:
    x += 1

def main() -> int:
    let value = 41
    inc(mut value)
    return value
```

This returns 42. Prefix `mut` on a parameter name allows direct updates to integers, floats and booleans only. It cannot qualify `self` or a reference parameter. With an explicit reference `x: mut T`, use `*x` for a scalar, `x.field` for a class field or `x[i]` for a buffer element. Both forms require `mut value` or an existing mutable reference at the call site.

Shared borrowing uses `&value` and `&T`. Coffee calls can infer `&` for a local or by-value parameter matching a concrete `&T` exactly in its underlying type. Both `T` and the result must be strings, integers, floats or booleans, with `void` also allowed as a result. See the [ownership rules](coffee/own/RULES.md).

## Build

x86-64 or aarch64 Linux is all that is needed: no C compiler either. A committed seed per architecture (a static executable of the compiler) builds it:

```bash
coffee/driver/tools/build-from-seed.sh target/coffee-seed
export PATH="$PWD/target/coffee-seed:$PATH"
```

```bash
coffee2 input.cf -o prog                  # compile and link
coffee2 input.cf --emit-obj               # object file only
coffee2 prog.cf --incremental target/obj -j 8   # one .o per source file, unchanged ones reused
tea test                                  # tests/ of the current package, in parallel
tea build / tea run                       # coffee.toml [build] main
```

Run the whole suite with `coffee/compat` (1023 cases ported from the Rust tests) and each stage's own `tests/` through `tea test --compiler /tmp/coffee-seed/coffee2`. After a compiler change, `build-from-seed.sh <dir> --refresh` updates the seeds (on x86-64 both, the aarch64 one cross compiled). What is missing and what is limited: [docs/explanation/status.md](docs/explanation/status.md).

`int(N)+` / `float(N)` use **N bytes** (`int(4)+` ≈ C `int`). Resources drop at scope exit unless moved or dropped early with `del`. See [ownership and drop](docs/explanation/ownership-and-drop.md).

## Not done

- Windows has a compiler backend but no native runtime or JIT yet. macOS is not supported.
- No package manager, no `[dependencies.c_libraries]` graph (`coffee2 -c header.h` writes a `.cfc` and `--have-c` a `.h`) (see the stage0 note above).
- No vtable / dynamic dispatch; anonymous functions cannot capture locals. A standalone `@catch(handler)` immediately before a function handles only its own `raise` statements. There is no `try` block, `raises` clause or `?` propagation.

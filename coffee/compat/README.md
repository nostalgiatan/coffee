# compat

Integration tests of the Rust compiler (`tests/*_tests.rs`), ported to run against the
self-hosted compiler with `tea test`. A case is a program and one expectation:

- `compiles(name, src)`: the program compiles to an object (`assert_compiles`);
- `rejected(name, src, code)`: the front end reports an error, with that number when `code` > 0
  (`assert_compile_error`; messages are not compared, only `E100`-style numbers);
- `exits(name, src, n)`: the program runs and exits with `n` (`assert_exit_code`).

`tests/` holds 1023 cases; each file is named after the Rust file it came from, and `*_rest.cf` files hold
the cases a first pass left out. Every one passes. A fourth kind, `balanced(name, src)`, runs the program
and fails on a memory error or a leak (the Rust `assert_balanced`).

Some ports differ from the Rust test on purpose. Four `imports` cases only check that the Coffee import
syntax parses (`parses`): the Rust helper does not resolve modules, the self-hosted driver does. Two
Rust tests assert `is_err()` under a name that says so; they are `rejected` here. Tests that only
tried to compile a program and accepted either outcome were dropped.

Case IDs retain the original `::` separator and historical diagnostic names. Embedded programs
call static functions with `T.make()`. The old `copy a b` and `clean out` statements now fail
with the ordinary parse error E002 because both leading words are identifiers.

The fixtures use current Coffee syntax. Five aggregate tests now drop only the
owning container and run under the memory checker. Dropping a moved element
separately is E300, covered by the ownership tests.
Returning the address of a by-value parameter is now rejected with E400.
The caller may still pass a reference and receive that reference back.

## Where the two compilers differ

Found while porting; the cases for these are left out or written to the self-hosted behaviour.

- Arithmetic never traps: overflow wraps and division by zero is not checked, so the Rust tests of
  those traps are not here. An out-of-range index still traps.
- Shared references (`&T`) reject field writes and stores through `*r = v`.
  Use `mut x: T` for a mutable parameter or `&mut T` for an explicit mutable reference.
- `buf<T>` may hold `str` and classes (the compiler's own `buf<Txt>` does); the Rust compiler allowed only values.
- A class may not have a field and a method with the same name (the Rust compiler read the field).

## Not ported

About 120 of the 1063 Rust tests are not here. They test the Rust compiler itself. This list describes test coverage. The current [CLI](../../docs/reference/cli.md) includes `-c`, `--have-c` and `--static`.

- the command line: `--emit-ast`, `--jit`, `-c` (header to `.cfc`), `--have-c` (header from `c def`
  exports), `--static`, `--show-memory`, version and help text;
- project mode: `coffee.toml` `[dependencies]`, packages, `fetch`, `std install`, `init`, the process lock;
- the C dependency graph (`c_dep_graph`, `c_dep_graph_gen`, `c_diag`): the generator that maps headers to libraries;
- crash behaviour of the running program (runtime traps).

The cases were extracted by a script from the raw-string programs of the Rust tests; the script is not kept.
The Rust sources are in the git tag `rust-stage0-final`.

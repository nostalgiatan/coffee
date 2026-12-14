# coffee/compat

These integration tests port cases from [the last Rust compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38). The current tests are Coffee programs. They keep historical
case IDs (including `::`) so failures can be traced back to the originals.

## Running the suite

After [bootstrap](../driver/README.md#bootstrap-on-linux), start at the repository root.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/compat && tea test --compiler "$W/coffee2" -j 1)
```

[tea](../tea/README.md) compiles the test files. Each file calls
[the harness](src/harness.cf) on embedded programs. The harness uses
[IR test helpers](../ir/src/drive.cf) directly. Running the embedded programs
requires Clang with AddressSanitizer.

| Expectation | Check |
| --- | --- |
| `compiles(name, src)` | Code generation produces an object. |
| `rejected(name, src, code)` | The front end reports the expected first error number. Zero accepts any front-end error. |
| `exits(name, src, n)` | The executable returns status `n` with leak checking disabled. |
| `balanced(name, src)` | The program runs with leak checking enabled. A negative harness result or sanitizer status 99 fails the case. |
| `parses(name, src)` | The parser accepts the text. Module lookup is tested separately in the driver. |

The [CI cross-target runner](../ir/tools/cross_cases.md) extracts literal
`exits` cases for QEMU. Its count covers that subset only. A `tea test` summary
counts test files, each of which can contain many cases.

## Porting notes

- Follow [current syntax](../../SYNTAX.md) in positive fixtures. Use `T.make()`,
  `from module import name` and `from libc import write of c`. `copy` and `clean`
  are ordinary names. Negative fixtures may intentionally contain obsolete syntax.
- Shared references (`&T`) permit reads. Use `mut x: T` or `x: &mut T` for writes
  and `take x: T` to receive ownership. Dropping a moved element separately
  from its owning container is E300. Returning a reference to a by-value
  parameter is E400. A borrowed reference can be returned when its lifetime permits.
- `buf<T>` can own strings and classes. Class fields and methods must have distinct names.
- The original Rust CLI, project and C dependency graph tests were outside
  this port. See the [current CLI](../../docs/reference/cli.md) for `-c`,
  `--have-c` and `--static`. The port also omits tests that accepted either
  compilation outcome and some Rust runtime trap expectations.

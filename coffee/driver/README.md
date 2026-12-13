# coffee/driver: the self-hosted compiler as a program

`src/main.cf` is `coffee2`: the lexer, parser, sema, types, ownership check and IR of this directory
tree behind a command line.

    coffee2 input.cf [-o output] [-I dir] [-O0|-O1|-O2|-O3] [--emit-obj] [--emit-flat]

- Write `from module import f, g`, `from module import *` or `import module as x`.
  The driver expands each file once and resolves aliases before parsing.
  Only C imports such as `from libc import write of c` remain in the flattened text.
  See [module lookup and binding](MODULES.md) for dotted paths and standard library lookup.
- The result is lowered to x86-64 machine code (`-O0` leaves the IR optimizer off) and the system `cc` links the `.o`.
  `--emit-obj` stops at that `.o`, `--emit-flat` at the flattened source. CLI diagnostics
  use the original file and line when mapped, otherwise the flattened line if available.
- Arguments are read from `/proc/self/cmdline` (Linux and Android): Coffee's `main` has none.
- Strings from bytes: there is no way to make a `str` from a buffer, so `src/cstr.cf` joins
  one-character literals pairwise.

C libraries other than libc and libm: `from mylib import f of c` needs `mylib.cfc` next to the program, in
its `lib/`, or in an `-I` directory (or its `lib/`). The signatures of all
such files are declared together; a name the bundled libc/libm tables have keeps its bundled signature.
The link line gets `-L` and an rpath for the directory it was found in, and `-lmylib`.

Project mode (`coffee.toml`), packages, `fetch` and the like belong to a toolchain program that calls
this compiler (as cargo calls rustc), not to the compiler. Not here yet: `--target`, diagnostics with
file names, `.o` as the default product.

## Bootstrap

    tools/build-from-seed.sh <dir>            (add --refresh to update the seed)

The committed seed (`seed/coffee2-x86_64.gz`) is a static executable of the compiler. It compiles the
sources to `gen1`, `gen1` compiles them again to `gen2`, and the two are byte for byte the same, so the
compiler reproduces itself (about 10 s); when the seed is older than a change in the output, one more
round is run. No C compiler is involved. The first seed came from the Rust compiler (git tag
`rust-stage0-final`), which is no longer in the tree.

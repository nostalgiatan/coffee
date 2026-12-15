<a id="如何构建自举编译器-coffee2"></a>

# Build the self-hosted compiler `coffee2`

[简体中文](build-the-compiler.zh-CN.md)

The repository includes a statically linked Coffee compiler (the *seed*)
for x86-64 and AArch64 Linux. It builds the toolchain without a C compiler,
Rust or LLVM. You'll need Bash, gzip, GNU coreutils and `cmp`. The Linux
driver reads its arguments from `/proc/self/cmdline`.

<a id="从种子构建"></a>

## Build from the seed

Start at the repository root in Bash. The [build script](../../coffee/driver/tools/build-from-seed.sh)
passes each include directory as a separate argument. The bootstrap accepts
spaces and UTF-8 names in source and output paths.

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
```

The absolute path keeps the same tools and temporary directory on the
project disk when you change directories. In a new shell, repeat the first
three lines to reuse an existing build.

The script puts `coffee2`, `tea`, [`cflsp`](../../coffee/lsp/README.md),
`cfjit` and `cfprof` in `$W`. Try it out with
[your first Coffee program](../tutorials/first-program.md).

Build these additional tools separately as needed. Use `-o "$W/tool-name"`
to keep them alongside `coffee2`.

| Tool | Purpose and build instructions |
| --- | --- |
| `corpus` | [Check source files through a selected front-end stage](../../coffee/driver/tools/corpus.md) |
| `gen_c_names` | [Check the bundled libc and libm declarations](../../coffee/sema/README.md#checking-the-bundled-signatures) |
| `cross_cases` | [Compare exit codes across targets with QEMU](../../coffee/ir/tools/cross_cases.md) |

<a id="区分自举成功和种子同步"></a>

## Check the bootstrap and seed status

The script uses `uname -m` to select `coffee2-x86_64.gz` or
`coffee2-aarch64.gz` from [the seed directory](../../coffee/driver/seed/).
The compiler reads its own ELF header to choose a default target. Use
`--target=TARGET` to override it.

**Working on the compiler?** Repeat `coffee/driver/tools/build-from-seed.sh "$W" --modules-only`
to update `$W/coffee2-modular` from the local `compiler-units` cache. This
short path skips the fixed-point check, tool installation and seed refresh.

**Can the compiler reproduce itself?** The full build starts with the
[modular compiler](../architecture/modular-bootstrap.md), then builds
up to three whole-program generations from the same sources. Two consecutive generations must match
byte for byte.

1. `coffee2-modular` builds `gen1`, which builds `gen2`. If they match, the script
   copies `gen1` to `coffee2`.
2. If they differ, `gen2` builds `gen3`. If those match, the script copies
   `gen2` to `coffee2`. Otherwise it stops with
   `no fixed point: gen2 and gen3 differ`.

**Are the committed seeds current?** The script compares the resulting
compiler with the unpacked seed. On x86-64 it also cross-compiles with
`--target=aarch64-linux --static` and checks the AArch64 seed. On AArch64
it checks only the native seed.

- `seed is current` means all checked seeds match. CI requires this message.
- `the seed is older` means at least one seed differs. A successful local
  build is still usable.

For seed maintenance only, `coffee/driver/tools/build-from-seed.sh "$W" --refresh`
rewrites the compressed seeds that differ. This still starts with the
existing seed. When adding syntax, implement support using code the old seed
can compile. Refresh the seeds before using that syntax in the compiler
itself.

<a id="第一代rust"></a>

## First-generation compiler (Rust)

The first seeds came from [the last Rust compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38).
Its historical build command was `cargo build --release` with LLVM 21.1.
Current builds start from the committed seeds.

<a id="相关"></a>

## Related reading

- [Compiler command-line options](../reference/cli.md)
- [Why the bootstrap checks for a fixed point](../explanation/stage0.md)

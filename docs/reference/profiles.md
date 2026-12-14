# Choose a compiler profile

[简体中文](profiles.zh-CN.md) · [Conditional source](../../SYNTAX.md) · [Tea](tea.md)

Run the [builder](../../coffee/driver/tools/build-profile.sh) from a Linux
checkout on x86-64, AArch64 or RV64. Start with a current full compiler.
Use separate output directories so changing profiles keeps the original
compiler available.

```bash
build=coffee/driver/tools/build-profile.sh
cc=$(command -v coffee2)
"$build" "$cc" target/full full
"$build" "$cc" target/native native
"$build" "$cc" target/arm target aarch64-linux
"$build" "$cc" target/embed embedded
```

| Profile | Output | Use |
|---|---|---|
| `full` | `coffee2` | Bootstrap and cross compilation with all supported targets |
| `native` | `coffee2` | Build only for the Linux host CPU |
| `target CPU-linux` | `coffee2` | Run on the host, emit only for the selected Linux CPU |
| `embedded` | `cfjit.o` | Link a PIC object into a trusted single-threaded C host |

Select `x86_64-linux`, `aarch64-linux` or `riscv64-linux` for `target`.
For example, `target/arm/coffee2 app.cf --static -o app` emits an ARM64
executable even if the compiler itself runs on x86-64. The limited drivers
reject other targets. They leave out foreign linkers, the scalar and Wasm
paths and unneeded ARM or RV generators. Some x86 and assembler helpers
remain shared. Explicit CPU optimization defaults apply to these builds.

For `embedded` link the object with [io.c](../../coffee/jit/portable/io.c)
and implement the callbacks in [worker.h](../../coffee/jit/portable/worker.h).
See the [sample host](../../coffee/jit/portable/host.c). The object contains
relocations and symbols. Its file size is not the deployed application size.

These presets configure the tool being built. User program features are
selected independently on each invocation. The [CI checks](../../coffee/driver/tools/profile-checks.sh)
compare full and limited output, native self-compilation, unsupported target
errors and worker recovery. CI reports bytes and wall times per profile.

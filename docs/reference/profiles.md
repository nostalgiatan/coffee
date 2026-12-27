# Choose a compiler profile

[简体中文](profiles.zh-CN.md) · [Conditional source](../../SYNTAX.md) · [Tea](tea.md)

Run the [builder](../../coffee/driver/tools/build-profile.sh) from a Linux
checkout on x86-64, AArch64 or RV64. Use a current full compiler and give
each profile its own output directory so you keep the original compiler
when you switch profiles.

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
See the [sample host](../../coffee/jit/portable/host.c). PIC means *position-independent code*. The code can run at different
load addresses. The `.o` suffix describes a relocatable input. It still
has symbols and relocations for a linker to resolve. On ELF, Coffee's
`--pic` also hides internal definitions while keeping `c def` exports
visible. A compatible object can go into an executable, an indexed archive
or a shared library. It cannot be opened as a finished shared library.

The `embedded` object uses the single-coordinator gate. Its `cfjit_caps()`
currently reports 100, including snapshot and job flags. This build omits
the isolated and async job entry points. Use `cfjit_portable_run` for its
portable child interface. The `cfjit.o` built by [build-lib.sh](../../coffee/jit/tools/build-lib.sh)
has a different set of exports.

An earlier Linux x86-64 embedded object measured 2,388,424 bytes.
In an earlier measurement with a 2,021,856-byte object, the linked
[test host](../../coffee/jit/portable/host.c) was 336,752 bytes when
`--gc-sections` dropped unused sections. This includes the host and
excludes separate shared dependencies. See [the experiment](../architecture/validation.md#library-bindings)
and the [portable library format](../architecture/cflib.md).

These presets configure the tool being built. User program features are
selected independently on each invocation. The [CI checks](../../coffee/driver/tools/profile-checks.sh)
compare full and limited output, native self-compilation, unsupported target
errors and worker recovery. CI reports bytes and wall times per profile.

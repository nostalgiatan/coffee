# Embedding Coffee on more platforms

English | [简体中文](portable-targets.zh-CN.md)

Use a [prebuilt SDK](../releases/v0.13.1.md#downloads) or build the compiler
from source. Select the output format for the destination host. You can run
the resulting program without installing Coffee.

## Check an SDK before copying it to another host

SDKs built from this checkout include two single-line files at the archive
root. `VERSION` contains the compiler version without a leading `v`.
`TARGET` names the SDK host in compiler order, for example `x86_64-windows`,
`aarch64-macos` or `riscv64-linux-rva23`. Older archives can lack these files.

After verifying the archive checksum, unpack it and run the following from
the repository. Supply the expected host and version independently.

```sh
python3 -B coffee/driver/tests/sdk/images.py ./coffee-v0.13.1-windows-x86_64 x86_64-windows 0.13.1
```

This checks the labels and the executable headers of all seven tools without
running them. Native tests still cover system libraries, CPU extensions and
the host ABI. An SDK target does not describe the code you cross-compile with it.

## Call a function from JavaScript

Save this as `twice.cf`. No entry point or import object is required.

```coffee
def twice(v: int) -> int:
    return v + v
```

```bash
coffee2 twice.cf --target=wasm32-none -o twice.wasm
node -e 'const code = require("fs").readFileSync("twice.wasm")
const mod = new WebAssembly.Module(code)
console.log(new WebAssembly.Instance(mod).exports.twice(21n))'
```

The result is `42n`. JavaScript passes Coffee integers as BigInts. Coffee
emits the binary directly. Node is just one way to load it. This subset
supports integer functions, branches, loops, recursion and direct calls.
A pure integer module needs no memory. Local strings and typed buffers
add exported linear memory. Strings store a little-endian 64-bit byte
length, UTF-8 bytes and a trailing zero. Buffers can grow memory and
normal returns reclaim temporary storage. Recreate the instance after a trap
if a frame held allocations. There is no general heap or WASI adapter.

To call JavaScript, put `c def answer() -> int:` in `wasm_host.cfc` beside
your source. Import it with `from wasm_host import answer of c` and call
`answer()`. Pass `{wasm_host: {answer: () => 42n}}` as the second argument
to `new WebAssembly.Instance`. The boundary accepts fixed-arity integer
functions. String and buffer handles stay inside Coffee. Globals,
floating-point interfaces and indirect calls remain unsupported.
See the [executable examples](../../coffee/driver/tests/test_wasm.mjs).

## Call a function from a native host

| Target | Artifact | Who finishes the build |
|---|---|---|
| `x86_64-macos`, `aarch64-macos` | Mach-O object, executable or dynamic library, minimum macOS 11 | The direct linker supports writable globals and [53 libSystem functions](../../coffee/ld/tests/mach-imports.md). Use Apple's linker for other imports. |
| `aarch64-windows` | ARM64 COFF or PE32+ | Coffee links a whole program with selected imports or [separate Coffee objects](windows-backend.md#link-separate-coffee-objects) with the CRT and explicitly selected imports. Use `--shared` for [named DLL exports](../../coffee/ld/tests/pe-shared.md). |
| `x86_64-freebsd`, `aarch64-freebsd`, `riscv64-freebsd` | FreeBSD ELF64 object | Supply the host libraries and entry point. CI runs the x86-64 test in a FreeBSD guest. |
| `x86_64-none`, `aarch64-none`, `riscv64-none` | ELF64 object | Supply startup, layout and any referenced functions. No board support is implied. |

Compile the [example](../../coffee/driver/tests/portable/) from the repository root.
The caller imports a fixed-signature function from another object. A third
object checks the host's clocks and environment.

```bash
coffee2 coffee/driver/tests/portable/host.cf --target=aarch64-macos --emit-obj -o host.o
coffee2 coffee/driver/tests/portable/score.cf --target=aarch64-macos --emit-obj -o score.o
coffee2 library/std/tests/host/clock_env.cf -I library --target=aarch64-macos --emit-obj -o check.o
```

On an ARM64 Mac, put those files in the repository root and run the C host.
Use `x86_64-macos` throughout for Intel. A successful check exits with zero.

```bash
cc coffee/driver/tests/portable/check.c host.o score.o check.o -o check
./check
```

## Choose the linker

```bash
coffee2 --target=aarch64-macos --link-objects host.o score.o --emit-obj -o combined.o
coffee2 coffee/platform/windows/tests/hello.cf --target=aarch64-windows --no-cc -o hello.exe
```

Coffee can combine its own Mach-O text, direct calls, literals and
[writable globals](../../coffee/ld/tests/mach-data.md). Unresolved imports
stay available for the final SDK link. Substitute `combined.o` for
`host.o score.o` in the C command above. The native Mac driver tries the built-in linker for same-architecture
executables. An unsupported function import can fall back to the SDK.
Use `--no-cc` to reject it. The [dynamic library writer](../../coffee/ld/README.md#mach-o-links)
requires supported imports and has no SDK fallback.

For a direct link, supply a single `main` and resolve all calls within the
program or the supported libSystem subset. The loader binds each imported
function once before entering `main`. Coffee writes the executable and ad hoc signature.
The program still uses dyld and libSystem at startup. The following
example exits with 42 on ARM64 macOS.

```bash
coffee2 coffee/driver/tests/portable/entry.cf --target=aarch64-macos --emit-obj -o entry.o
coffee2 --target=aarch64-macos --link-objects entry.o host.o score.o --no-cc -o direct
codesign --verify --verbose ./direct
```

A single source can also use `coffee2 app.cf --target=x86_64-macos --no-cc -o app`.

To use a binary dependency on Windows or macOS, select a matching target.
Both x86-64 and ARM64 support this example. The client increments a global
and calls a library function. Its expected exit status is 42.

```bash
src=coffee/driver/tests/portable
coffee2 "$src/host.cf" --emit-lib -o host.cflib
coffee2 "$src/binary.cf" -I host.cflib --target=aarch64-macos --no-cc -o app
coffee2 "$src/binary.cf" -I host.cflib --target=x86_64-windows --no-cc -o app.exe
```

On Windows ARM64 the built-in linker emits a console executable. Use
`--emit-obj` for a COFF object instead.

On ARM64 macOS and Windows, public C entries, direct C calls and typed
function pointer calls can have
9–12 fixed arguments when each is a 64-bit integer, pointer or double
(Coffee `float`). The result may be one of these types or void. Integers
and pointers use x0–x7, while doubles independently use d0–d7. When either
bank fills, additional values of that class occupy consecutive eight-byte
slots on the stack, starting at the incoming stack pointer.
The caller keeps the stack 16-byte aligned. For a callback, declare a
matching `def(...)` signature without a hidden error parameter. Raw
`call_addr`, the sandbox, variadic calls and the JIT vector API retain
their existing limits.
The [native C caller](../../coffee/driver/tests/portable/wide_entry.c) exercises
integer and mixed calls in both directions with [Coffee entries](../../coffee/driver/tests/portable/wide_entry.cf).

On macOS the backend also supports
[scalar variadic arguments](../../coffee/ir/tests/darwin_varargs.md) on the stack. Windows ARM64 rejects frames of 4096 bytes
or more and supplies no SEH unwind records. The [target system](../../coffee/ir/src/target_system.cf)
selects `std.platform.*` imports. Missing adapters are errors. These ports
exclude Linux syscalls, ELF layout replay, debug images and sandbox builds.

Both CPU variants of Windows and macOS can [relink a closed application](../architecture/modular-bootstrap.md#windows-pe-and-macos-mach-o)
from runtime libraries and a manifest. The native cache validates the machine
objects and image before reuse. A changed library causes a fresh layout.

## Run the macOS SDK

Download the [Mac SDK](../../coffee/platform/macos/sdk/README.md) for Intel or
Apple silicon. Run `./smoke.sh` from the extracted directory. The binaries
carry ad hoc signatures and have no Apple notarization. To use the shipped
embedding example, run

```bash
./bin/coffee2 examples/plugin.cf --emit-lib=runtime -o price.cflib
./bin/coffee2 --check-lib price.cflib --entry=price --json
./examples/host price.cflib
```

The host prints `42`. Both packages include `include/cfjit.h`, `lib/libcfjit.a`,
`lib/libcfjit.dylib` and Python and Rust binding sources. Builds from this
checkout also include JS/TS sources in `bindings/js`. The SDK bindings run
trusted code in process. The host must allow executable JIT mappings.
The Linux worker, process-job and sandbox APIs are unavailable.

## Build the host previews

The following instructions build the compiler and test hosts from source.
For just the Windows ARM64 compiler, the [Coffee bootstrap](../../coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler)
uses PowerShell 7 and a working Coffee compiler without MSVC.

Start on Linux with the current `coffee2` on `PATH`. The
[CI build](../../coffee/driver/tools/portable-checks.sh) uses LLD as an
independent check. The individual build scripts only stage sources and
emit target objects. Copy the outputs to a matching host with this checkout.

```bash
coffee/platform/macos/build.sh objects/mac
coffee/platform/macos/tea/build.sh objects/tea
coffee/platform/windows/arm64/build.sh objects/windows
coffee/jit/portable/build.sh "$(command -v coffee2)" objects
```

On an Intel or Apple Silicon Mac with Command Line Tools, run the following.

```bash
sh objects/mac/link.sh
sh objects/mac/smoke.sh
sh objects/tea/link.sh
PATH="$PWD/objects/mac:$PATH" sh objects/tea/smoke.sh
```

Mac Tea supports init, dependency listing, lock, formatting, check, build,
run, serial tests and LSP launch. Use whole builds and `-j 1`. On Windows
ARM64 with MSVC and PowerShell 7, run
`./coffee/platform/windows/arm64/native.ps1 -Objects objects/windows -BuiltinPE`.
Both source builds include a compiler and stdio language server. The
[embedding probes](../../coffee/jit/portable/) link a trusted C host against
`cfjit.TARGET.o` with pthreads on macOS and SRW locks on Windows ARM64.
Pass the object and matching first and second CFL2 files to `test-macos.sh`
or `test-windows.cmd`. The probes run child calls before creating threads,
then exercise checked calls, busy close and deferred replacement with
[managed contexts](../../coffee/jit/include/cfjit.h). Hosts that included
portable/owner.h should use the public cfjit.h header instead. Run
`coffee/jit/portable/test-linux.sh "$(command -v coffee2)" objects` for the
Linux C probe and Darwin mapping doubles. Native execution still requires
each target host. The Mac probe uses ordinary executables without hardened runtime.
The separate [portable child call probes](../../coffee/jit/README.md#portable-child-calls)
test crashes and timeouts with a single-threaded host. They supervise
only the direct child and provide no sandbox. Windows ARM64 has no
prebuilt SDK.

The Windows ARM64 preview reuses the [Windows capability mask](../../coffee/jit/windows/embed_gate.cf).
Its `cfjit_caps()` result of 127 overstates what the [portable build](../../coffee/jit/portable/build.sh)
links. Use `cfjit_portable_run` for child calls. Do not infer support for the
full DLL's worker, sandbox, snapshot or asynchronous job APIs from this mask.

## Exercise the startup boundary

FreeBSD and freestanding targets require an external final link. CI links
the clock, environment and call test under FreeBSD x86-64. ARM64 and RV64
FreeBSD checks stop at objects and independent linking. Run
`coffee/driver/tools/bare-x86_64.sh "$(command -v coffee2)" target/bare`
on Linux with GNU binutils, QEMU system x86 and PC firmware. A Multiboot
stub enters long mode, calls Coffee and prints `CF42` on COM1. The harness
checks the entire transcript and exit status 85. Physical boards, ARM64
and RV64 startup are outside this test.

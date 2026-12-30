# Coffee JIT

Use the full runtime for [managed compilation](#managed-jit-startup)
and [scoped FFI calls](../../docs/reference/managed-runtime.md#calling-from-a-host).
The threaded Linux, macOS and Windows builds in this checkout can also
[load a trusted source unit](windows/source.md) with `cfjit_load_source`.
The [Win64 serial build](#building-and-checking-the-win64-jit-locally)
requires `--source` to enable this entry. The v0.13.1 release lacks it
in all three platforms' packaged libraries.

Use [check_cfjit.py](tools/check_cfjit.py) on a trusted library built for
the current host. Check the exact library your application loads. For example,

```sh
python3 -B coffee/jit/tools/check_cfjit.py ./lib/libcfjit.so --require executor --smoke-source
python -B coffee/jit/tools/check_cfjit.py ./cfjit-serial.dll --smoke-source
```

The executor profile requires managed owners, ordinary and constant-bound
module loading, checked integer calls and cleanup. The optional serial DLL
lacks managed owners. Keep supervised compilation if your application needs
isolation, timeouts or imports. A source smoke test checks compilation,
failed-load rollback and execution. Other checks only verify symbols and
capability bits. A worker still needs its matching executable. On macOS
v0.13.1 the header declares worker and job APIs that the dylib omits.
In this checkout portable threaded builds provide those symbols and
return -8 without modifying the result when the capability is absent.

Use `--require threaded --require source` for a concurrent host that loads
source. Add `--require isolated` only if the application needs the isolated
call family. A portable stub can resolve at link time and still lack that
capability. The [extracted SDK test](../driver/tests/sdk/installed.py)
checks public symbols against the header, links them through both library
forms and runs the source and rollback tests without a worker on PATH.

In threaded builds, Coffee installs the active scope in a native
thread-local slot. A nested callback saves the entire previous frame
on its stack and restores it on return, including revocation and busy
state. The native gate checks the token and signature before it borrows
the host buffers. Coffee runs the integer batch loop for three through
eight arguments and typed floating-point loops for zero through four.
Each loop reads the full row before writing the result. The generation
stays pinned through the callback. Scalar dispatch, selection of a C
function prototype and access to the TLS slot still use native adapters.

An owner with one module checks its generation directly. A second live
module creates the handle index, including the first module. Unloading
and reusing the single slot never reuses a generation handle. Linux
allocates its 16 job slots on the first explicit submission. Closing
still drops the context under the registry lock.

Ordinary loading, binding, lazy compilation and calls stay in the host
process. Compiler and batch workers are threads. The library only starts
a child on an explicit process request such as `cfjit_run`, an isolated
call, a submitted process job or `cfjit_portable_run`. Guest code and host
callbacks retain the host's permissions. No in-process sandbox is implied.
Resolve optional symbols dynamically before use.

Repeat `--require` to combine profiles. Exit status 0 means the requested
profiles are present, 1 indicates missing capabilities or exports, and 2
indicates a failed inspection or smoke test. Omitting all requirements
prints the inventory without requiring any profile.

To embed trusted modules on Intel or ARM64 Macs or Windows ARM64, follow
the [trusted C embedding preview](../../docs/reference/portable-targets.md#build-the-host-previews).
The [native probe](portable/host.c) tests concurrent checked calls, replacement,
unload and close. Build runtime modules for the host OS. Only single-threaded
hosts can make [child calls](#portable-child-calls).

On Linux, `cfjit prog.cflib` generates machine code in memory, loads the
image and calls `main`. In `coffee/`, save the source as `prog.cf` and run
these commands.

```bash
coffee2 -j 1 prog.cf --emit-lib=runtime -o prog.cflib
coffee2 -j 1 jit/src/main.cf -I jit/src -I ld/src -I driver/src -I ir/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src --static --no-cc -o cfjit
./cfjit --print-target
./cfjit prog.cflib
```

On Linux, the CLI, worker and embedding API detect the running executable's
architecture via `/proc/self/exe`. Under QEMU this selects the guest.
The build target supplies the fallback when process information is unavailable.
`cfjit --print-target` reports `x86_64-linux`, `aarch64-linux` or `riscv64-linux`.
An explicit `--target=TARGET` on a program run must agree. Use `cfjit --help`
to inspect the program and worker entry points. With a cross-built executable,
[Tea](../../docs/reference/tea.md#tea-jit) can infer the producer target from
`--jit PATH` when using `--runner`.

Runtime v2 libraries require a matching OS, CPU, ABI and ISA profile. For example, build an ARM64 module
with `coffee2 prog.cf --target=aarch64-linux --emit-lib=runtime -o prog.cflib` and run
`cfjit prog.cflib` on ARM64. Rebuild the runtime library if the loader
reports a target mismatch or an unsupported version.

Portable output defaults to `prog.cflib`. Runtime output defaults to
`prog.runtime.<cpu>-<os>.cflib`. Use `-o` to preserve existing paths. The JIT accepts only
[CFL2](../../docs/reference/ir-object.md). A positive function count in
the common header selects a portable library. Zero selects a runtime
module. Rebuild older libraries from source.

- `--emit-lib=runtime` builds a program or plugin for the target OS.
  It includes the runtime helpers the module needs. Only program execution
  requires `main`.
- `--emit-lib` builds a [portable library](../../docs/architecture/cflib.md)
  with scalar results and optional integer borrows. It needs at least
  one `c def` export. Use `--worker` for matching integer signatures.
  Borrowed arguments require a caller that can supply typed references.

Use the [native benchmark](tools/bench-native.md) to measure startup with an
empty image cache, cache hits, loop time and peak RSS. The [product roadmap](../../docs/architecture/jit-ecosystem.md)
tracks instance isolation and future work. Use the [C API](include/cfjit.h)
or the official [Rust](bindings/rust/README.md) and [Python](bindings/python/README.md)
bindings. See [build and test instructions](bindings/README.md) for Linux hosts.

## Managed JIT startup

In a threaded `cfjit_owner_new` context, a call to an indexed scalar module
can compile just the requested entry and its direct and transitive callees.
Unrelated entries stay cold unless the host grants a speculative budget with
`cfjit_owner_budget`. A separate trigger upgrades hot code. The
[managed runtime guide](../../docs/reference/managed-runtime.md) covers eager
compilation, background failures, checked bindings, upgrades and readiness.
The portable profile keeps its own ABI rules.

If multiple managed contexts load the same indexed module, the
[prepared input API](prepared.md) lets them reuse its validated directory.
Resolve the three optional exports before using this path with an older SDK.

## One Coffee owner per context

[`JitModule`](src/jit_module.cf) wraps the Linux static host for trusted
modules. Add `coffee/jit/src` to the include paths and supply `cfjit.cfc`
and `cfjit.o`. `JitModule.load(bytes)?` creates a context and loads a
portable or runtime `.cflib` from memory.
`call_i64`, `call_void` and `replace` require exclusive access. A failed
replacement leaves the old module callable. A successful call to `replace(data)?` uses
`cfjit_swap` and returns after reclaiming the old mapping. The unique
owner keeps the new handle.

[Two cooperative tasks](tests/isolated/task_module.cf) each own a context
across suspension. Cancellation releases one while the other can replace
its module on resumption. The [host tests](tests/test_jit_module.cf)
also reject copies, use after move and replacement during a borrow.
Treat the underscored fields as internal. This wrapper excludes raw
addresses, callbacks and parallel in-process calls. Linux pthread hosts
can use a [managed context](#managed-contexts-on-linux) to replace a
module while checked calls are running.

In a **single-threaded Linux parent**, a module can own up to 16
[process jobs](#process-jobs). Rebuild `cfjit.o` and `cfjit.cfc` together
for the new `cfjit_cancel_all` entry point. Each submission returns a key
for use with the same owner.

```coffee
let owner = JitModule.load(data)?
let key = owner.submit_i64("zero", new_buf(int, 0))?
let value = owner.wait_i64(key, 5000)?
owner.replace(next)?
```

Use `submit_void` and `wait_void` for a void entry. A wait blocks the
calling thread, including any cooperative scheduler on it. The timeout
starts at wait. An invalid timeout or wrong result kind leaves the job
pending. Use `cancel(key)?` or `cancel_all()?` to discard results.
Replacement still fails with -6 until every job has been reaped.

[Dropping a suspended task](tests/isolated/task_jobs.cf) drops its module.
If close reports busy, the destructor tries to cancel and reap the owner's
remaining jobs, then retries the normal checked close. Cleanup can block.
Call `cancel_all()?` explicitly to handle system errors before dropping
the owner. A destructor cannot report a failure, and an unreaped job
keeps the context mapped.

## Portable child calls

Link the [portable object](portable/build.sh) with [host I/O](portable/io.c)
and the platform gate shown in [test-macos.sh](portable/test-macos.sh),
[test-windows.cmd](portable/test-windows.cmd) or [test-linux.sh](portable/test-linux.sh).
The threaded object defines [all fourteen common process entries](portable/process_abi.cf).
They return `-8` without starting a child, running a guest or writing a result.
Rebuild the object with a compiler supporting up to twelve fixed 64-bit
integer or pointer arguments on ARM64 Windows and macOS. The [native host](portable/host.c)
and [ABI checks](tests/check_source.py) exercise diagnostic pointers and
lengths passed in registers and on the stack.

Implement `cfjit_worker_setup`. Run child calls in a single-threaded host,
before starting any threads. The [example](portable/host.c) calls
`cfjit_portable_run` with `.cflib` bytes, an entry name, integer arguments,
a result pointer (NULL for void) and a timeout in milliseconds (0 waits).
A failure leaves the result unchanged. See [status codes](portable/worker.h).

POSIX requires a waitable child and callbacks usable after fork. Windows
hosts dispatch `--worker-child` before normal startup and link the process
adapter shown in [the test](portable/test-windows.cmd). Each call supervises
only its direct child. A process boundary contains a crash but grants no
sandbox restrictions. For multithreaded Linux embedders use the POSIX API below.

## Windows x86-64 preview

The [Windows SDK](../platform/windows/README.md) includes `cfjit.exe` and
`cfjit.dll`. Build the [sample](tests/win64/plugin.cf) with
`coffee2.exe -j 1 plugin.cf --emit-lib=runtime` or cross-compile on Linux
with `--target=x86_64-windows --emit-lib=runtime`. Check the output before transfer with
`coffee2 --check-lib plugin.runtime.x86_64-windows.cflib --target=x86_64-windows`.
The loader still checks the target independently.
The [C host](tests/win64/host.c) loads the DLL dynamically. The
[Coffee host](tests/win64/coffee_host.cf) links the DLL with the built-in PE linker.
See the [DLL export list](windows/cfjit.def) for the current names and ordinals.
It shares instance management, signature checks, concurrent calls, batch
execution and module replacement with Linux. Host callbacks must be
registered explicitly. A fault can terminate the host.

To supervise a trusted export in a fresh process, run
`cfjit.exe --worker --timeout-ms=5000 plugin.runtime.x86_64-windows.cflib price i64 price.txt 3 250`.
The CLI creates a new file containing `i64 750` on success. An early exit,
fault or timeout returns 14, 15 or 124. This only supervises the direct
child and leaves its OS permissions unchanged. The Windows DLL also supports isolated calls. Its sandbox uses a Win32
Job Object and rejects imports. Only Linux verifies the generated machine code. For a precompiled library see the
[Win64 AOT example](../ir/tools/winembed/README.md).

## Calling an export from a multithreaded host

For trusted modules with persistent state or host callbacks, use the [threaded library](#instance-lifetime). Its checked entry points run on the calling thread. If a plugin must be able to exit or fault without ending the host, use a separate process.

### Choose an execution mode

Use `cfjit_run` with a matching Linux POSIX library and executable. Both modes start a fresh child and accept a named export with 0 to 8 signed i64 arguments. Pass a writable i64 result pointer or NULL to request a void return. This [sample](tests/isolated/sample.cf) returns 42.

```c
int64_t args[] = {40, 2}, out;
char err[256];
int64_t rc = cfjit_run("./cfjit", data, size, "two", args, 2, &out,
                       CFJIT_SANDBOX, 2000, 8, err, sizeof err);
```

| Mode | Execution | Heap argument |
|---|---|---|
| `CFJIT_WORKER` | Native code in a process with inherited permissions and descriptors | Must be zero |
| `CFJIT_SANDBOX` | Verify generated code, reject host imports, deny guest standard I/O | Zero selects the image limit. 1 to 4096 MiB can lower the allocator ceiling, capped at the image limit |

Only a successful call writes the returned integer. Negative values, including -1 and -2, are valid data. Failures include -4 for exiting without returning, -5 for a fatal signal or trap, -7 for a timeout and -8 for a sandbox policy rejection. See [the C test](tests/embed_modes.c). A sandbox refusal never retries as a native call.

[Named execution](src/named_call.cf) compiles the requested export and its dependencies, including when a separate `main` is present. `main` itself is reserved for program execution. The sandbox heap setting covers guest allocation only. Module decoding and compilation occur in the child before guest execution. Apply external OS resource and permission limits when handling hostile inputs.

### Isolate failures from the C API

Link the Linux POSIX library with `-pthread`. Pass a native `cfjit` executable from the same build and the `.cflib` bytes directly. For the [test module](tests/isolated/plugin.cf), this call writes 42 to `out` on success.

```c
int64_t x = 42, out;
char err[256];
int64_t rc = cfjit_run_i64v_worker("./cfjit", data, size, "bump",
                                  &x, 1, &out, 5000, err, sizeof err);
```

Use `cfjit_run_void_worker` without the result pointer for void entries. Calls can overlap. Each starts a fresh process with `posix_spawn`, verifies and loads a single module there, and waits for that exact child. No context, registrations or raw entry addresses cross this boundary. A private anonymous file carries the request and reply on descriptor 3 in the child. Leave it to the library. No result path is required. [The C test](tests/embed_worker.c) checks concurrent callers, cleanup and recovery after plugin failure.

Return codes match [isolated calls](#returning-plugin-failures-to-the-host). A timeout returns -7 and any failure leaves the result untouched. Supply an explicit executable path. Launch failures return -6. Keep `SIGCHLD` waitable and let this call reap the child.

The timer starts before the request copy. A blocking copy or spawn can delay the first deadline check. Use 0 for unlimited time or 1 to 2147483647 milliseconds for a deadline. On timeout, the library terminates and reaps only the direct child. The plugin inherits the worker's privileges and open descriptors. Process isolation alone does not restrict permissions.

### Run a worker without linking the library

Launch a fresh Linux executable for each request using the host's process API, for example `posix_spawn` with an argument vector. The host needs no JIT library, raw address or in-process call to `fork`. The new single-threaded `cfjit` process forks once and runs the same named entry logic as the C API in its child.

```text
cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cflib ENTRY i64|void RESULT [ARG ...]
```

Put `--worker` first. Supply the exact export name and return kind, then a new result path in a private directory and 0 to 8 signed decimal i64 arguments. An optional leading `+` or `-` is accepted.

The worker checks the [IR signature](#returning-plugin-failures-to-the-host) and enables verification. It runs one module in an empty context with no host registrations, other modules, persistent state or ordinary CLI flags. It never calls the module's `main`.

Specify each option at most once, before the module path. Only `--sandbox` enables restricted execution and accepts `--mem=N` (1 to 4096 MiB). To set a deadline, use `--timeout-ms=N` with decimal digits only, from 1 to 2147483647 milliseconds. Without a deadline, the worker blocks until the child exits. Prefix module names beginning with `--` with `./`.

The monotonic timer starts immediately before fork and covers child loading, verification, code generation, linking and execution. Input file reads and result publication are outside the timer. On Linux, the worker waits on a PID descriptor where supported. The fallback polls the child PID, sleeping up to 1 ms between checks plus scheduling delay. A completion already observed by `wait4` wins. On expiry the worker sends SIGKILL to that child, waits for it and discards the reply. Scheduling and reaping (especially uninterruptible I/O) can delay exit.

For example, with the [test plugin](tests/isolated/plugin.cf) built with `--emit-lib=runtime -o plugin.cflib`, these commands create separate results.

```text
cfjit --worker plugin.cflib noisy i64 first.result -9223372036854775808
cfjit --worker --sandbox --mem=8 --timeout-ms=5000 plugin.cflib clear void second.result
```

The first plugin prints `i64 999` to stdout. Its result file contains `i64 -9223372036854775808\n`. The second file contains `void\n`. The final byte in each file is LF. Only the native mode allows the plugin to use the inherited standard streams. Worker diagnostics go to stderr. Drain any redirected pipes while waiting.

**Wait for normal exit with status 0 before reading the exact one-line record.** Discard any file on launch failure, signal, timeout, nonzero status or malformed record. Use a unique path per attempt and remove it after use. The worker creates the file exclusively (mode 0600 subject to umask) only after the child returns successfully. An existing path is never overwritten. A late publication failure can occur after plugin side effects, so retrying may repeat them.

| Worker exit | Meaning |
|---|---|
| 0 | Result written and closed. The plugin's integer value is in the file. |
| 11, 12, 13 | Invalid API argument, missing entry or signature mismatch, module load failure, respectively |
| 14, 15, 16 | Plugin exited without returning (including panic and exit 0), plugin signal, isolation or context failure, respectively |
| 18 | Sandbox policy rejected an import or generated code |
| 64 | Invalid command, mode, limit, return kind, argument count or integer |
| 66 | Missing, empty or unreadable input |
| 73 | Result path exists or publication failed |
| 124 | Execution timed out. The direct child was reaped and the worker published no result. |

The [Linux fork requirements](#returning-plugin-failures-to-the-host) apply inside the worker. Ensure `/proc/self/cmdline` and `/proc/self/exe` are readable and `SIGCHLD` is waitable. **Use trusted plugins.** Fork isolates private memory and crashes. A native plugin inherits credentials, environment and open descriptors. It can issue syscalls, access files (including the result directory), use the network, signal the worker or create descendants. Neither verification nor the deadline restricts these powers. Close unnecessary descriptors and use external OS isolation and resource limits for untrusted code. Supervise the entire process tree for cancellation. Killing the worker alone can leave the plugin running, and the worker timeout targets only its direct child.

Run `tea test -j 1 tests/test_worker.cf` from `coffee/jit` with `coffee2` on PATH. The [test](tests/test_worker.cf) builds the CLI from source and also runs the cross builds when QEMU is available.

## Running programs

`tests/compare.sh <coffee2> <cfjit> <stage dir>` runs each test file of a stage natively and through `cfjit` and compares exit code and output. The original comparison matched on 90 files across `compat`, `lexer`, `parser`, `sema`, `types` and `own`.

With a JIT built for the guest architecture, run `qemu-riscv64 ./cfjit prog.cflib`
or `qemu-aarch64 ./cfjit prog.cflib`. Add `--sandbox` for the corresponding
sandbox. The CLI selects the register-based mode on both architectures.

On x86-64, `cfjit prog.cflib --sandbox` runs the code confined to a 4 GB linear memory (every access goes through `gs` in 32 bits; `--sandbox=base` does the same with the start of the memory in a register, the form other processors can have); a bad access, a division by zero or a stack overflow ends the run with a trap (exit 139 and the signal on stdout). `exit`, `mmap`, and `read`/`write` on the allowed standard streams (`--allow=stdin,stdout,stderr`, a subset; default all three) work as system calls; the rest fail with -ENOSYS. Quotas: `--mem=MB` limits the heap, `--cpu=MS` ends the run (trap, signal 14) after that much wall time, also when it waits in a read.

Before the sandbox code runs, `ir/src/sbxcheck.cf` checks its machine code (only what the generator emits, memory only through `gs` or the frame, direct jumps to instruction starts); a refusal exits with 2.

`SANDBOX=1 tests/compare.sh ...` compares exit codes and output.

`cfjit prog.cflib --cache` keeps the generated image next to the module. `tea jit` passes this flag. The native, sandbox and base-register variants use `prog.cflib.cim`, `prog.cflib.sbx.cim` and `prog.cflib.sbxb.cim`. AArch64 and RV64 add `.a64` or `.rv64` before `.cim`.

The [Linux CLI cache](src/cim_cache.cf) uses CIM4. It stores the executable
fingerprint, target CPU, OS, ABI, ISA extensions, sandbox mode, verifier
setting, page size and module length. Each entry also includes a complete
copy of the input `.cflib`. A hit requires byte-for-byte equality, the
module checksum and target checks, and a valid [image record](../ir/src/imgfile.cf)
with matching key, checksum, segment boundaries, entry and symbol offsets.
The extra disk space per entry is the module size plus 76 bytes compared
with CIM3. A timestamp change alone keeps the entry valid.

Keep both files in a trusted directory. These checks detect stale files
and accidental damage. An old or invalid entry triggers regeneration.
The CLI writes a private staging file beside the cache and atomically
replaces the entry only after a complete write and close. If publication
fails, the generated image can still run. Embedded API calls do not use
this persistent cache.

The [CLI](src/main.cf) streams `/proc/self/exe` once per cache lookup. If it cannot read the executable, it generates normally without reading or writing the cache. `--lines` and `--gdb` also bypass the cache because their output needs fresh line marks. Runtime arguments, imports, stream permissions and quotas are applied at run time. The sandbox checks machine code before every execution, including cache hits.

By default `cfjit` checks the IR of every function it generates and refuses a module that fails. `--no-verify` skips that check. Switching it on or off replaces the entry at the same path on successful generation. `--no-run` stops after the image is ready. With `--time`, a hit prints the final timing without the `read_cflib` or `generate` phases. `coffee2 -j 1 prog.cf -O0 --emit-lib=runtime -o prog.cflib` makes the unoptimized module.

Run `tea test -j 1 tests/test_cim.cf` from `coffee/jit` with `coffee2` on PATH. The [test](tests/test_cim.cf) builds the CLI locally. Set `CFJIT` to the absolute path of an existing build to test that binary instead. Only a private copy is modified.

## Linking in memory

The image is laid out in pages with their own rights: the code and the stubs of the external functions (read, execute), the rodata (read), the data and the slots the stubs jump through (read, write). Nothing is writable and executable at once. A call of a function the module does not define goes through a stub and a slot; the loader fills the slots with addresses from a table of names (`Exports` in `src/loader.cf`), which holds what the modules loaded before define.

On macOS the [image host](portable/macos/image_host.cf) protects the full
16 KiB-aligned executable region before publication. A fresh image needs
instruction-cache maintenance through the last copied instruction or import
stub. A full cached copy covers the entire executable region. When the
[lazy pool](src/lazy.cf) compacts a partial block, the untouched tail of the
new page stays outside the flush range. The old mappings remain live until
the new page is sealed and their entries have moved. A failed seal releases
the unpublished mapping. See the [Darwin mapping tests](portable/test_macos.cf).

The [export registry](src/export_names.cf) checks the full name after a hash
match. The first live definition wins. Dense tables use the row number as
the name ID. Removing a middle entry or rebinding out of order creates a
separate list of IDs. Compaction restores dense order and invalidates cached
IDs through the registry epoch. Unloading removes bindings by address or
owner, including deferred functions that have no machine code yet.

For a fresh indexed load, [export construction](src/lazy_index.cf) reads
each deferred name as a checked slice of the decoded name table. One loop
narrows its bytes into the registry and the module's NUL-terminated pool.
The two copies have independent lifetimes. The initial table has a
power-of-two bucket count, so masking the reader's nonnegative hash selects
the same bucket as lookup. The [source test](tests/check_source.py) calls
colliding names of different lengths before and after materialization.
Use the [managed load trace](windows/trace.md#managed-loads) to measure
`jit.load.exports` separately from directory validation.

An eager module without imports keeps its own NUL-terminated export names
at one byte per character. That copy survives registry rebuilds. Modules
with imports keep a separate prefix for rebinding until their last pin
drains. See [the churn test](tests/test_embed_churn.cf) for replacement
and retirement checks.

On a drop that removes at least one binding, the loader adds the live
counts just before this drop and the preceding effective drop, then allows
64 more names. Reaching that number of distinct names triggers a rebuild
from live bindings. This preserves IDs for two alternating sets while a
one-time peak stops affecting the limit after two smaller drops. Unmapping
an already unpublished image does not advance the count history. A rebuild
resets the history to the surviving count.

The separate capacity limit remains 512 KiB plus four times the estimated
live data. The loader also rebuilds when spelling capacity exceeds
64 KiB plus four times the surviving name bytes. Checks run on removal,
so a new image can temporarily exceed these limits.
Rebuilding can renumber private index entries. Module handles and resolved
addresses stay unchanged.

`cfjit main.cflib --with=lib.cflib --with=more.cflib` loads `lib`, then `more`,
then the program. Each module can call exports from earlier ones. The
`--with` modules need no `main`. A `c def` export keeps its exact name.
For example, declare `c def twice(x: int) -> int:` in `lib.cfc` and use
`from lib import twice of c` in the caller. An unresolved call stops the
load and identifies the missing name. Cached images keep their symbols
and imports, so they link against the modules supplied on this run.

A runtime module has its own allocator state. Keep pointers into module data within the lifetime of the owning mapping. The named sandbox refuses host imports. Program mode supports explicit host registrations.

## As a library, for other languages

On Linux, the [packaging script](tools/build-lib.sh) builds `libcfjit.a` and `libcfjit.so` for C hosts and puts `cfjit.o` beside `cfjit.cfc` for Coffee hosts. See [cfjit.h](include/cfjit.h) for the C ABI, status codes and lifetime rules. The ABI uses `int64_t` and pointers. Build C hosts with `-pthread`. The standalone `cfjit.o` uses one coordinating API thread. It supports both [native parallel batches](#native-parallel-batches) and [process jobs](#process-jobs) without linking pthreads. The two `*_worker` calls and `cfjit_run` require the POSIX library.

From the repository root, build the library and link the [Coffee test host](tests/isolated/format_host.cf). Running this host returns 73 on success.

```sh
coffee/jit/tools/build-lib.sh "$(command -v coffee2)" target/jit-lib
coffee2 -j 1 coffee/jit/tests/isolated/format_host.cf -I target/jit-lib --static --no-cc -o target/jit-host
```

To export application functions without packaging a JIT, use
[`coffee2 --shared`](../../docs/reference/cli.md). The built-in Linux linker
accepts one Coffee PIC object with a [limited set of runtime imports](../ld/src/shared_elf.cf).
The complete threaded JIT also needs the POSIX adapter, worker launcher
and shared-library finalizer. The two builds have different dependencies.

Only the archive and shared library include the [POSIX mutexes](posix/jit_posix.c). Packaging uses `ar`, `cc` and `objcopy` (set `OBJCOPY` to choose a compatible executable). The compiler includes the target's system call stub with `--pic`. Hidden symbols in a raw PIC object still have global binding and can clash with the host's own helpers, including the f-string formatter. The script runs `objcopy --localize-hidden` before linking or archiving, leaving only the public `cfjit_*` definitions global. Compiler bootstrap does not require this packaging step.

| call | meaning |
|---|---|
| `cfjit_new()` / `cfjit_close(ctx)` | Create a context (up to 16) or close it and unmap its modules. Close returns 0, -1 for stale handles or -6 when busy |
| `cfjit_free(ctx)` | Attempt to close, discarding the status |
| `cfjit_owner_new()` | Create a [managed context](#managed-contexts-on-linux) in the Linux pthread library. Raw lookup is disabled |
| `cfjit_owner_replace(ctx, n, bytes, len, err, errn)` | Publish a new handle and reclaim the old mapping after its last checked call |
| `cfjit_owner_drain(ctx)` | Poll for completion of deferred replacement and reclamation |
| `cfjit_call_i64v(ctx, name, args, argc, out, err, errn)` | Call a trusted module in process with 0 to 8 i64 arguments and an i64 result |
| `cfjit_call_void(ctx, name, args, argc, err, errn)` | Same checks with a void return |
| `cfjit_register(ctx, "name", fn)` | offers a C function of the host to modules loaded later |
| `cfjit_register_parallel(ctx, name, fn)` | register a thread-safe, reentrant host function for concurrent checked calls |
| `cfjit_map_i64(ctx, name, inputs, n, outputs, workers, err, errn)` | map a pure integer export over an array on up to 16 threads |
| `cfjit_submit_i64v` / `cfjit_submit_void` | fork a snapshot of a loaded entry and return a positive job handle |
| `cfjit_wait` / `cfjit_cancel` | collect a job or terminate and reap it |
| `cfjit_cancel_all(ctx)` | discard and reap every outstanding job in this context |
| `cfjit_run` | [choose a fresh native worker or sandbox](#choose-an-execution-mode) with an explicit mode and limits |
| `cfjit_run_i64v_worker` / `cfjit_run_void_worker` | [load and call in a separate process](#isolate-failures-from-the-c-api) from a multithreaded host |
| `cfjit_load(ctx, bytes, n, err, errn)` | loads either kind of `.cflib` from memory and returns a positive module handle or a negative code and the reason |
| `cfjit_call_i64v_isolated(ctx, name, args, argc, out, err, errn)` | calls a loaded entry with 0 to 8 i64 arguments and an i64 result in a fresh Linux child |
| `cfjit_run_i64v_isolated(ctx, bytes, n, name, args, argc, out, err, errn)` | loads and calls in the child, leaving the host context unchanged |
| `cfjit_call_void_isolated(ctx, name, args, argc, err, errn)` | calls a loaded entry with 0 to 8 i64 arguments and a void return |
| `cfjit_run_void_isolated(ctx, bytes, n, name, args, argc, err, errn)` | loads and calls a void entry in the child |
| `cfjit_call_i64_isolated(ctx, name, arg, out, err, errn)` | convenience form for one i64 argument and an i64 result |
| `cfjit_run_i64_isolated(ctx, bytes, n, name, arg, out, err, errn)` | same unary form with child-side loading |
| `cfjit_unsafe_sym(ctx, "name")` | unchecked address of module code, a datum (`coffee_g_<name>` for a module-level `let`) or a registered host function, or NULL if missing |
| `cfjit_replace(ctx, n, bytes, len, err, errn)` | Rebind imports and return a new handle. The old module stays mapped until unload or close |
| `cfjit_swap(ctx, n, bytes, len, err, errn)` | [Replace and unmap](#replacing-a-module) in one operation on Linux. Returns the new handle on success |
| `cfjit_unload(ctx, n)` | Unmap a module and drop its records. Returns -2 for a busy context or an import from a live or retired module |

Prefer the [Coffee host](tests/isolated/host.cf) for calls by name. The existing `tests/embed_test.c` and `tests/embed_test.py` examples exercise the unsafe direct ABI. A module declares host imports in a `.cfc` (`c def host_scale(x: int) -> int:`) and imports them with `from host import host_scale of c`.

### Instance lifetime

For repeated trusted calls, keep the library and context open and load each
module once. Checked calls borrow the entry name only for lookup. The caller
must keep the NUL-terminated bytes valid and unchanged for the call.
Finish callbacks, join calling threads, reap jobs and close all contexts
successfully before unloading the library. Never carry a handle or symbol
across an unload. Closing the last context preserves the handle sequence
and compiler state for the next context in the same library. The Linux
shared library reclaims its global buffers on unload. Static hosts have
no unload hook.

Both handles are opaque positive integers. Keep the exact values returned by the library. Each context has its own registrations, imports, exports and module table. Two contexts can offer different implementations of the same name. Passing a module handle to another context fails. Registration also rejects addresses inside another context's JIT mappings. Handles are never reused during the lifetime of this library in one process, even when a slot is reused. A stale free is harmless.

With `libcfjit.a` or `libcfjit.so`, different contexts can load and execute concurrently. Use a thread-safe host allocator. A registry mutex protects initialization, handle allocation, mapping changes and publication. Compilation and plugin execution happen outside it. The library configures native code generation once. x86-64 compilations have independent working state. Other targets serialize code generation. [Coffee source hosts](src/embed_config.cf) still save and restore their compiler options on each load.

Two checked calls can overlap in one context when [the loader](src/parallel.cf) can establish that neither touches module state. It checks reachable integer operations and direct calls through the local call graph. Register a callback with `cfjit_register_parallel` only if the host guarantees thread safety and reentrancy for its entire lifetime. The guarantee is transitive through local functions. Module addresses cannot serve as parallel callbacks. Ordinary callbacks, memory accesses, unresolved dependencies and recursive call chains keep exclusive access. Cross-module calls also require exclusive access unless a [managed context](#managed-contexts-on-linux) can verify the imported functions and their dependencies for concurrent calls.

Loading, `cfjit_replace`, `cfjit_swap` and exclusive execution require an idle context. While any call is active, a conflicting call, registration, load, either of these replacements or close returns -6. Unload returns -2 and free has no effect. Once the **last** caller returns, the host can retry. See the [shared-context test](tests/embed_shared.c) and [multiple-context test](tests/embed_threads.c).

Trusted calls check the same IR signatures as isolated calls. On failure, the integer output is untouched. On success, the output is written and the optional diagnostic is cleared. For example, a C host with a loaded module can use

```c
int64_t x = 41, out;
char err[256];
int64_t status = cfjit_call_i64v(ctx, "compute", &x, 1, &out, err, sizeof err);
```

Private writes persist. A trusted plugin can exit or crash the host. It and its callbacks must return normally. Do not cancel the executing thread, jump across the call or let a foreign exception escape. Keep arguments, output, diagnostics and registered callbacks valid for their use. Use separate writable buffers for overlapping calls. The `*_isolated` functions still require a single-threaded process.

Direct calls through `cfjit_unsafe_sym` run on the caller's thread and stack. The library cannot track them. A plugin that exits or faults there can terminate the host. Check the ABI and stop all direct use of affected addresses before swap, unload or context close.

[bench-embed.sh](tools/bench-embed.sh) runs a Linux C host through repeated unload, replacement, rollback and close. It also times
one million checked calls separately for a direct entry and a three-module
managed chain. For checked entries the export table records the generation
handle and export row alongside the address. Lookup verifies the live
generation, full name, address and signature under the registry lock.
Host registrations have no checked entry, even for an alias of module code.
See the [sampling protocol](ISOLATION.md) and [results](../../docs/architecture/validation.md).

Set `CFJIT_BENCH_WIDE=1` when running the script to repeat the chain with
253 shadowed providers. The `sparse` run loads them after the root. The
`late` run loads them just before the root, putting it in the last slot.
Both runs still pin the same three images.

The [Coffee lease benchmark](tools/bench_leases.cf) also moves both
providers to the end of the table. Run it on Linux from the repository
root with an existing output directory in `$TMPDIR`.

```sh
coffee2 -j 1 --verify coffee/jit/tools/bench_leases.cf -I coffee/jit/src \
  -I coffee/ld/src -I coffee/driver/src -I coffee/ir/src -I coffee/own/src \
  -I coffee/types/src -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  -I library/cfc -I library/std/src -o "$TMPDIR/bench_leases"
"$TMPDIR/bench_leases"
```

Each case checks the exact three generation handles before timing checked
calls through the standalone gate. The first batch warms up the chain.
Each subsequent line reports the module count, leaf slot, batch number
and mean nanoseconds per call over 30,000 calls. Compare the two 256-image
cases to isolate placement. A very early provider can cost less to find
by scanning than by hashing its name.

Run `tea test -j 1 tests/test_embed_handles.cf` from `coffee/jit` for
[handle collisions and slot reuse](tests/test_embed_handles.cf). The test
also forces module table compaction between the last two releases of an
old graph while a reader still holds its successor.

Run `tea test -j 1 tests/test_embed_churn.cf` from `coffee/jit` to measure
[per-module index buffers](tests/test_embed_churn.cf) separately from RSS.
The test retains 32 old generations, loads 32 more images whose names are
already taken, then unloads all 65 images. Only the current provider needs
export rows. The reported bytes cover the name arenas and the import and
export columns. They exclude module records, allocator overhead, the context
export table and executable mappings. Keeping old addresses callable still
costs one mapping and any imports per retained generation.

A separate measurement in the same test starts with a 257-export provider
and swaps it 320 times. Each replacement supplies `compute` and a fresh
`revision_N` alongside an unrelated live `anchor`. The test samples the
context export table after swaps 3 through 320, once both recent counts
reflect small providers. It reports peak interned names and allocated
buffer capacity, excluding the temporary rollback copy. A retained caller
is the only importer of `compute`. Its saved address must still work after
a rejected edit and follow each successful rebind. It blocks unloading
the provider until the caller itself is unloaded.

The same test interleaves two checked reservations on an old importer with
one on its successor in a single Coffee process. It checks rollback and
rebinding after the first return, then checks that the last old return
reclaims the importer while the successor is still busy. See the
[threaded owner test](tests/embed_owner.c) for actual concurrent execution.

The [churn test](tests/test_embed_churn.cf) also holds a three-image chain
across a provider edit. It checks that three rejected calls through a
stale middle slot leave the walk clear and that the new provider is
visible both before and after module table compaction. It also renumbers
symbols during a pending rebind, forces an exclusive snapshot to fail
after pinning the middle image and retries with a different export row.

### Replacing a module

Calls inside a module are direct. Calls between modules go through import slots. Keep the ABI of every imported name stable. All replacement operations link the candidate and validate imports from other modules, including retired ones. They rebind those imports at publication, except for slots held by an active [managed call](#managed-contexts-on-linux). If another module still needs an export missing from the candidate, replacement returns -5. On any failure the old module and its bindings remain unchanged. A stale or retired handle returns -1. Update the current handle only on success. Keep the old handle for a later unload only when using `cfjit_replace`.

- `cfjit_replace` keeps the old mapping and its imports alive. Previously obtained addresses can still call the old code. Use `cfjit_unload` on the old handle once those uses have stopped, or let context close reclaim it.
- `cfjit_swap` atomically rebinds imports and unmaps the old module before returning on Linux, macOS and Windows. Stop using raw addresses in all affected modules first. The old handle is then invalid and needs no unload. Swap returns -6 while any call, edit or **unreaped job** occupies the context. Reap even finished jobs with `cfjit_wait`, `cfjit_cancel` or `cfjit_cancel_all` before retrying.

In an ordinary context the host can look up data with `cfjit_unsafe_sym`. Modules share data through `c def` accessors. Unloading a module also unmaps its data. See the [host call design](../../docs/explanation/jit-design.md#沙箱里的宿主调用) for sandboxed programs.

### Managed contexts on Linux

Start with `cfjit_owner_new()` in `libcfjit.a` or `libcfjit.so`. Use the
usual registration, load, checked call, map and close functions. The owner
uses one of the same 16 context slots. An ordinary context cannot be
converted because it may have handed out addresses. In a managed context
`cfjit_unsafe_sym` always returns NULL and both registration functions
reject addresses inside JIT images. Trusted plugins and callbacks must
never let a module pointer outlive a call, including pointers passed as
integers. Keep host callbacks valid through context close.

One writer can replace a module by its current handle. The host must
synchronize access to its own copy of that handle. Readers need only the
context and export name.

```c
int64_t next = cfjit_owner_replace(ctx, current, bytes, size, err, sizeof err);
if (next > 0) {
    current = next;
    /* Earlier calls may still be executing their original code. */
}
```

- Compilation runs outside the registry lock. Shared calls may continue
  entering the old version until publication. Each checked call pins its
  selected generation under the same lock that publishes the new bindings.
  A batch retains one pin until all its workers have joined. The last
  return unmaps a draining generation even when newer calls are active.
  An unpinned version is reclaimed at publication.
- Checked calls can share a chain such as A → B → C → host. For each
  entry that calls another module, the owner checks every import of that
  image, including unused imports. Each must resolve to a parallel host
  callback or a stateless integer or void export. Pure exports and exports
  that only call parallel hosts end that path. An export that calls another
  module requires the same check on its own image. Multiple exports of the
  same provider are checked separately. A back edge to an image being
  checked, a stateful dependency or an ordinary callback keeps execution
  exclusive. Map workers still require a pure entry without imports on its
  call path.
- Under the registry lock each shared call checks the current bindings
  and pins each distinct generation once. It holds the module import slots
  of each linked image. If C changes, existing calls keep B's original
  slots. Calls through B return -6 until its last slot reader returns,
  even through a newly published A. A direct checked call to the new C
  can run immediately if it qualifies. Replacing both A and B also gives
  new readers independent slots. On return the owner refreshes all slots
  whose last reader has left before releasing any generation pins.
- A context reuses traversal buffers under the registry lock. The first
  linked call after growth sizes them to the module table. On success or
  failure the owner clears only the visited slots. Each successful call
  keeps its own generation handles across callbacks. Table compaction
  releases oversized traversal buffers and rebuilds the context's handle
  hash table. Retained and draining generations remain indexed until
  removal. A return resolves each handle again, since an earlier release
  can move the remaining records.
- Both walks resolve import names in the current export table and use
  generation handles to locate providers. They check the logical address
  against the binding and the mapped range. Each shared edge also checks
  the executable slot and the named export row, even for a provider it
  already visited. Symbol IDs and module slots can change on compaction.
  The importer keeps one name ordinal per import and the epoch of the
  export table at load. Only compaction renumbers names. It advances
  the epoch, forcing an exact spelling lookup on the next walk. A failed
  publication restores the table and its epoch together. A saturated
  counter disables ordinal reuse. Modules without imports allocate no
  import index. No hint can keep a retired provider alive.
- An exclusive checked call can use arbitrary import chains.
  On the first overlapping replacement the owner
  pins every module reachable through the entry image's imports, including
  transitive dependencies and cycles. This is a module-level snapshot.
  Consecutive imports into a pinned mapping can reuse its address range
  within this walk. If lookup fails, the owner drops the new pins and
  rejects the edit while preserving the original entry pin.
  Even an import first used after publication still calls its original
  provider. Unrelated images and unpinned intermediate versions can be
  reclaimed immediately.
- A writer may replace the entry, its providers or another live module
  repeatedly. Each replacement validates against the latest published
  bindings. The executing call keeps its original slots until it returns.
  Then the owner updates surviving callers to the latest bindings before
  unmapping retired images. For example, if A calls B and B calls C, the
  writer can replace C twice while A runs. A keeps using the original C
  through B. The next call through B uses the second replacement.
- Exclusive calls still block other calls until they return and cannot
  start during publication. A competing edit or unreaped job gives -6.
  A stale handle or an ordinary context gives -1. Compile, link and
  dependency errors leave the active version in place.
- `cfjit_owner_drain(ctx)` takes a snapshot and never waits for a call.
  It returns -6 during deferred publication or while any deferred version
  remains pinned, 0 once those versions are gone and -1 for an invalid
  or ordinary context. A callback can publish or poll and then return.
  Waiting in a loop inside that callback could prevent its own version
  from draining. A call that never returns keeps its version mapped.
- Drain excludes current calls and versions the host explicitly kept with
  `cfjit_replace`. The existing busy rules still apply to that API,
  `cfjit_swap`, unload and close. Stop admitting calls before final close.
  Retry a busy close after all calls have returned and jobs are reaped.

[Scoped calls](src/scope.cf) select an integer plan under the registry
lock. Coffee also checks batch sizes and buffer overlap. One row
may reuse its input. Multiple rows with arguments require disjoint input
and output spans, which may touch at their endpoints. The [native gate](native/scope_dispatch.h)
checks the thread-local token, busy state and signature before reporting
a bad span or touching either buffer. It restores the parent frame after
nested callbacks. Rebuild the gate and Coffee object together because the
private batch entry now requires checked spans. See the [scope tests](tests/embed_scope.c).

The compiler's [diagnostic sink](native/say.cf) manages its borrowed buffer,
byte count, truncation and cleanup in Coffee. The [host adapter](native/source_diag.h)
supplies three zero-initialized words per thread. Rebuild both together.
Diagnostics and the synchronous scope gate use fixed native TLS so neither
path needs a fallible key allocation during a callback. Hosts needing
dynamic keys can use [std.tls](../../library/std/tls.md).

The standalone Coffee object has one coordinator and returns 0 from
`cfjit_owner_new()`. Use `cfjit_caps()` to query platform capabilities at runtime.
The threaded [portable objects](portable/build.sh) share this owner protocol.
If you used portable/owner.h, switch to the [public C header](include/cfjit.h).
The C probe parks a callback across
publication, checks both shared and stateful calls and races a reader against
repeated replacements and close.

Run `tea test -j 1 tests/test_embed_swap.cf` from `coffee/jit` for the
[Linux pthread test](tests/embed_owner.c). It checks the archive and shared
library with parked calls, competing writers, rollback, callback reentry,
module table compaction and executable mapping sizes from `/proc/self/maps`.
Two readers pause inside a three-module chain at separate pthread barriers.
They traverse the same slots again after publication. The test checks a
stale middle image, independent old and new graphs, replacement from a
callback, ordinary callback exclusion and a cycle between two images.
While the old bridge is the only importer of `offset`, a replacement that
omits it fails with -5 both before and after a compatible update. A separate test retires an importer
with two shared calls in progress. Its provider must still export `compute`
after the first return and can be unloaded after the last return.
Four readers also race 32 replacements and check the new result after
each publication. The archive test delays batch worker creation across
replacement.

The same command runs a [Coffee pthread host](tests/leases/host.cf) against
both libraries. Two calls pause at separate barriers before using their
second provider. The test replaces providers repeatedly, retires the whole
group and checks that the last old return reclaims all three handles while
a newer call is still parked. It also checks the fallback to exclusive
execution after a stateful replacement.

### Native parallel batches

A Coffee host linked with the packaged `cfjit.o` can use this call on the loaded [test module](tests/isolated/plugin.cf).

```coffee
let inputs = [1, 2, 3, 4]
let outputs = new_buf(int, 4)
let rc = cfjit_map_i64(h, "transform", buf_ptr(inputs), 4, buf_ptr(outputs), 4, buf_ptr(err), len(err))
```

On success the result is `[36, 44, 52, 60]`. Use a positive length and request 1 to 16 threads, including the coordinator. The runtime caps the thread count at the number of items. Input and output may overlap. The call joins every thread it started before publishing results. If thread creation fails, it returns -6 and leaves the output untouched.

The runtime accepts only trusted, pure `int -> int` entries. It rejects host callbacks even if registered as reentrant. Unsupported entries return -2. A pure function can still trap or loop forever. Use a separate process if the host must survive a fault.

Only the coordinator uses the static Coffee allocator. The freestanding [Linux entry](native/thread.S) runs each additional range on a private guarded stack. POSIX libraries use pthreads. See the [Coffee host](tests/isolated/map.cf), [partial-start test](tests/embed_map.c) and [benchmark](tools/bench_map.cf).

### Process jobs

On Windows x64, [submission](windows/jobs_win.c) starts a thread. The thread
takes its snapshot during the isolated call, so submission does not freeze
the module state. A wait timeout signals the supervisor to terminate and
reap the worker tree. It joins the supervisor before returning -7, leaving
the result untouched. Cancellation also waits for cleanup. A callback
already executing in the host must return before cleanup can finish.
Use a fresh `cfjit_run` worker without callbacks for a deadline independent
of host code. See the [cancellation test](tests/win64/check_cancel.py).

The following fork and reaping rules apply to Linux.

Use a single-threaded Linux parent for `cfjit_submit_i64v` or `cfjit_submit_void`. Each successful submit returns a distinct handle to a forked snapshot. Up to 16 jobs per context can remain outstanding, including finished children awaiting collection. Outstanding jobs allow `cfjit_replace` and `cfjit_unload` but block `cfjit_swap` and `cfjit_close`. The child sees the bindings and private data from submission time. Keep child processes waitable.

Collect in any order using `cfjit_wait(ctx, job, out, timeout_ms, err, errn)`. Pass a writable integer pointer or NULL for void. The deadline starts at **wait**, with the same millisecond range as the worker. Timeout returns -7 after killing and reaping the child. Invalid arguments or failure to read the initial clock leave the job pending. Use `cfjit_cancel(ctx, job)` to terminate and reap a job without taking its result. A reaped or foreign handle returns -1. Close returns -6 while a job remains. See the [Coffee host](tests/isolated/jobs.cf).

`cfjit_cancel_all(ctx)` leaves the context open. It returns -1 for an
invalid context and -6 without touching jobs during an active call or
edit. Otherwise it attempts each occupied slot using the same process
ownership checks as `cfjit_cancel`. It returns 0 on success, including an
empty table, or -6 on any failure. Some results may already have been
discarded on failure. Retry cancellation before closing if needed. Only
direct children are supervised.

### Returning plugin failures to the host

Use the `cfjit_run_*_isolated` forms when decoding, generating code and linking should also happen in the child. The child inherits the current context for resolving imports. The requested entry must be a new export from the supplied bytes. An existing symbol with that name cannot substitute for it. Success leaves no new module in the parent.

Use the `cfjit_call_*_isolated` forms for a module already loaded in the parent. Loading and replacement through the original API still run in the host. Each isolated call sees the parent's current bindings, including replacements. There is no fallback to a direct call.

Pass a NUL-terminated module entry name. For the vector forms, pass `argc` consecutive aligned 64-bit integers in declaration order. `args` may be NULL for zero arguments. Coffee's `call_addr` forwards up to eight integers, so the API rejects larger counts before fork. The loader checks the IR parameter count, every parameter representation and the requested return representation. The check distinguishes i64 from pointers, floats and narrow integers. It cannot distinguish source types with identical IR representations. Data, host registrations and hidden error pointers are rejected. Translate checked errors inside the entry, as in [checked_entry](tests/isolated/plugin.cf).

For example, with the [test plugin](tests/isolated/plugin.cf) loaded in `h`, these two Coffee calls return status 0. The first writes 42 to `out[0]`.

```coffee
let args = new_buf(int, 2)
args[0] = 19
args[1] = 23
let out = new_buf(int, 1)
let err = new_buf(i8, 128)
let rc = cfjit_call_i64v_isolated(h, "two", buf_ptr(args), 2, buf_ptr(out), buf_ptr(err), len(err))
let cleared = cfjit_call_void_isolated(h, "clear", 0 as object, 0, buf_ptr(err), len(err))
```

With the current runtime, `panic(message)` writes to inherited stderr and exits with status 1. The API reports -4 and the exit status. A bounds trap and an explicit `exit(1)` produce the same status. The API does not capture stderr.

Integer forms require a writable, aligned 64-bit `out`. Void forms omit it and ignore the return register. All input buffers are borrowed until the call finishes. An optional separate writable `err` buffer of positive capacity `errn` receives a NUL-terminated diagnostic, possibly truncated. Child load diagnostics carry at most 4079 bytes. Only success writes `out` and clears the diagnostic.

| Status | Meaning |
|---|---|
| 0 | Normal return. Integer results in `out` may be negative or zero. |
| -1 | Invalid context, empty name, count outside 0 to 8, missing arguments, required result pointer or input bytes |
| -2 | No live module entry with the requested name and exact IR signature |
| -3 | Child load failed. The diagnostic gives the loader's reason. |
| -4 | Child exited without returning, including `exit(0)`. The diagnostic includes the exit status. |
| -5 | Child died from a signal. The diagnostic includes the signal number. |
| -6 | Unknown host architecture, mapping, fork, wait or reply failure |

**Process requirements and limits**

- This fork boundary provides no security sandbox.
- The synchronous `*_isolated` calls require a single-threaded Linux host with normal child reaping. Multithreaded hosts can [launch a worker](#calling-an-export-from-a-multithreaded-host). Keep `SIGCHLD` waitable and leave this child to the API. Child code can allocate and invoke registered functions, so those callbacks must work after fork. The API waits synchronously with no deadline.
- The loader selects x86-64, AArch64 or RV64 from `/proc/self/exe`. For a runtime `.cflib`, target Linux. The Linux loader assumes 4 KiB pages. See [validation and platform limits](ISOLATION.md).
- Each call forks a fresh snapshot. Updates to private module globals, heap data and host callback state disappear with the child. Only the reply uses a dedicated shared page. Inherited open files, sockets, shared mappings and external effects can persist. The child inherits host privileges and can issue system calls. Use separate security controls for hostile code.

[Coffee declarations](include/cfjit.cfc) and a [standalone Coffee host](tests/isolated/host.cf) show the calling convention. With `coffee2` on PATH, run `tea test -j 1 tests/test_isolated.cf` in this directory.

## Building and checking the Win64 JIT locally

For a trusted synchronous embedder on Windows x64, a compiler from this
checkout can build a smaller DLL using only Coffee and its PE linker.
The Python build driver clears PATH for compilation. This variant uses
Windows system DLLs. It requires no MSVC or MinGW installation.
The serial profile uses `--crt ucrt-heap` by default. It resolves all heap
operations through `ucrtbase.dll` and leaves the other supported C imports
in `msvcrt.dll`. For a host without UCRT use `--crt msvcrt`. To select
the Universal CRT for every C import use `--crt ucrtbase`. All profiles own
their allocations internally. Never free a DLL allocation in the host or
transfer ownership of host buffers to the DLL. Ordinary Coffee DLL builds
keep their existing runtime unless the project selects another one.

```powershell
python -B coffee/jit/tools/build-serial.py --compiler ./coffee2.exe --output out/serial --smoke
```

`cfjit-serial.dll` is a separate single-coordinator library. Serialize all
access, including callbacks and shutdown, across all contexts in this DLL.
Use `cfjit_new` to create contexts and `cfjit_close` before FreeLibrary.
It loads trusted runtime CFLIB eagerly. The thirteen entries in
[`serial.def`](windows/serial.def) use the corresponding declarations and
ordinals of the full library. These cover context lifetime, host registration,
loading, replacement, swap, unload, checked void and integer calls, and
integer bindings. The default build advertises only `CFJIT_CAP_SWAP`.
The serial DLL omits isolation, async jobs, managed owners, floating-point
calls, raw symbols and scopes. Check the full DLL's
[`cfjit_caps()`](include/cfjit.h) flags for platform-specific support.

Add [`--source`](windows/source.md) to compile a trusted, self-contained
Coffee unit in memory. This build adds `cfjit_load_source` and advertises
`CFJIT_CAP_SOURCE`.

For a diagnostic DLL, [enable phase timing](windows/trace.md). Record one
context at a time and read the trace after closing it.

The same driver accepts `--linker msvc` in an x64 MSVC developer shell or
`--linker mingw --cc PATH_TO_MINGW_GCC`. Give each build its own output
directory. These options compare final linking and runtime support with
the same Coffee source and compiler. They do not compare C code generators.
Omit `--smoke` when cross-building on Linux.

For the full DLL, use an x64 MSVC Developer PowerShell, a matching Windows Coffee SDK and
an unused output directory. The optional Host requires Rust 2024. Run from
the repository root. The build leaves the staged sources, objects and import
library in the output directory for inspection. Use the compiler built
from this checkout. The MSVC DLL build uses `--coff-order=source` to
preserve locality within the core object.

```powershell
$cc = (Resolve-Path "$env:COFFEE_SDK/coffee2.exe").Path
$out = Join-Path $env:TEMP ("coffee-win64-" + [guid]::NewGuid())
./coffee/jit/tools/build-win64.ps1 -Compiler $cc -Output $out -WithHost
$tests = (Resolve-Path coffee/jit/tests/win64).Path
$include = (Resolve-Path coffee/jit/include).Path
Push-Location $out
try {
    foreach ($module in 'first', 'second', 'worker_plugin') {
        & $cc "$tests/$module.cf" -j 1 --verify --emit-lib=runtime -o "$module.cflib"
        if ($LASTEXITCODE) { throw "Module build failed for $module" }
    }
    cl.exe /nologo /O2 /std:clatest /D__typeof__=typeof /D_CRT_SECURE_NO_WARNINGS "/I$include" "$tests/host.c" shell32.lib /Fe:suite.exe
    if ($LASTEXITCODE) { throw 'Host test build failed' }
    ./suite.exe "$out/cfjit.dll" first.cflib second.cflib "$out/cfjit.exe" worker_plugin.cflib
    if ($LASTEXITCODE) { throw 'Host test failed' }
    cl.exe /nologo /O2 /std:c11 "$tests/reclaim.c"
    if ($LASTEXITCODE) { throw 'Reclamation test build failed' }
    ./reclaim.exe cfjit.dll
    if ($LASTEXITCODE) { throw 'Reclamation test failed' }
} finally {
    Pop-Location
}
```

Finish calls, reap jobs and close contexts before unloading the DLL. A
successful close removes the context's callback records and snapshots before
unmapping any module. A busy close retains them. The private unload hook
reclaims compiler globals only at explicit DLL detach with an empty registry.
See the [Win64 performance baseline](tools/bench-win64.md) for measurements.

## Measuring startup and dispatch on Linux

Use [bench-lifecycle.c](tools/bench-lifecycle.c) with a trusted, repeatable
integer export that does not need host imports. Run from the repository
root after building the [shared library](#as-a-library-for-other-languages).

```sh
cc -std=c11 -O2 coffee/jit/tools/bench-lifecycle.c -ldl -pthread -o target/bench-lifecycle
coffee2 coffee/jit/tests/isolated/sample.cf -j 1 --emit-lib=runtime -o target/sample.cflib
target/bench-lifecycle -r 30 -n 10000 target/jit-lib/libcfjit.so target/sample.cflib two 42 20 22
```

The first number after the export is the expected return value. The next
zero to eight integers are its arguments. Add `-b path/to/other/libcfjit.so`
before the positional arguments to alternate the two libraries in each
round. A is the positional library and B is the comparison library. Each
call must return the expected value. Any error invalidates the run.

The tool reads the module once, warms up for two rounds and prints one CSV
row per library per measured round. Each row times a new library handle,
symbol lookup, context creation, load, first call, steady calls, close and
unload. The steady call column is a per-round average. To compare elapsed
time to first result, sum the first five duration columns in each row
before calculating percentiles. The filesystem cache can be warm. This
measurement excludes process startup, transport and application checks.

Timed Linux child calls use `pidfd_open` and `ppoll` where supported, with
`wait4` retaining responsibility for status and reaping. If a descriptor
or syscall is unavailable the caller checks the deadline in a sleep loop
with at most 1 ms per sleep. Calls without deadlines still block in
`wait4`. Benchmark isolated calls separately from in-process dispatch.

## Debugging aids

- `cfjit prog.cflib --lines` writes `prog.cflib.lines` (`F name`, `L offset line`; the line is a line of
  `coffee2 --emit-flat` output, the offset is from the start of the function).
- `cfjit prog.cflib --jit-map=FILE` writes addresses, sizes and function names for the current load. Use a private path reserved by [cfprof](../prof/README.md) or let `tea prof --jit` manage it. This option cannot be combined with sandbox execution or `--perf-map`.
- `cfjit prog.cflib --perf-map` writes `/tmp/perf-PID.map` once the image is loaded, so `perf` names JIT addresses.
- `coffee2 prog.cf --lines file -g` does the same for AOT code, with `file:line` instead of flat lines;
  `coffee/driver/tools/cfline.sh exe file addr` looks an address up.
- `coffee2 prog.cf -g` also makes DWARF (lines, call frame information, and with `--static`/`--dynamic` parameters, locals and types), see `docs/reference/cli.md`.
- JIT code under gdb: `coffee2 -j 1 prog.cf -g --emit-lib=runtime -o prog.cflib` writes `prog.cflib.map` (the line map, the variables and the types) beside the module. `cfjit prog.cflib --gdb` generates the code (not from the cache), maps it at the fixed address `0x40000000`, writes `prog.cflib.dbg` (an ELF file with the DWARF of the generated code) and `prog.cflib.gdb` (`add-symbol-file prog.cflib.dbg 1073741824`). Then:

      gdb -x prog.cflib.gdb -ex run --args cfjit prog.cflib --gdb
      (gdb) break sum
      (gdb) continue

  With a debugger attached `cfjit --gdb` raises SIGTRAP once the code is in memory, so `run` stops there and the breakpoints can be set before `continue`. Run it from the directory of the `.cflib` (the script names `prog.cflib.dbg` as given).
- Not yet: line marks in `--sandbox` code maps, variables in `--incremental` builds (lines work), a JIT that registers its code through the GDB JIT interface, variables in registers (`-g` keeps them in the frame).

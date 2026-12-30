# Coffee on macOS

Use the archive matching your Mac. Check its digest before extraction
with `shasum -a 256 -c ARCHIVE.tar.gz.sha256`. The executables have ad hoc
signatures. Apple has not notarized this SDK.

Run these commands inside the extracted directory.

```sh
./smoke.sh
export PATH="$PWD/bin:$PATH"
tea doctor
printf 'def main() -> int:\n    return 42\n' > answer.cf
coffee2 answer.cf --no-cc -o answer
./answer
echo "$?"
coffee2 answer.cf --emit-lib=runtime -o answer.cflib
cfjit answer.cflib
echo "$?"
```

Both programs return 42. Keep `bin`, `lib`, `library` and the other
directories together when moving this SDK. The smoke test puts only
the SDK's bin directory on PATH. Compiling the tools themselves or
linking an import outside Coffee's libSystem list requires Apple
Command Line Tools. Use `--no-cc` to reject unsupported imports.

* `cfld file.o -o app` links Coffee Mach-O objects directly. This standalone
  executable needs only libSystem. Use `cfld one.o two.o --emit-obj -o part.o`
  for a partial link. The default outputs are `a.out` and `a.o`, respectively.
  Inputs and existing outputs must be regular files. Symlinks to regular
  files are supported. The linker rejects named pipes without waiting for a peer.
  It checks device and file IDs on opened descriptors before reading or
  truncating, sets executable permissions on the same descriptor and verifies
  the output identity on readback. New files require exclusive creation,
  so a dangling output symlink fails. Use a trusted directory. Concurrent
  writes to the same file are not serialized.
  If an output names an input, even through a hard link or symlink, choose
  a different path with `-o`. For example, use `cfld a.o b.o --emit-obj -o part.o`.
  A name beginning with a dash is valid after `-o`. Use `--time` for
  milliseconds or `--time=trace` for CFTRACE records in nanoseconds.
  Select `--target=x86_64-macos` or `--target=aarch64-macos` to link for
  another Mac. Unsupported imports fail at the final link.
* `cfprof -- ./answer` reports elapsed time, user and system CPU time,
  peak resident memory in bytes and the child's exit status. It measures
  one process. Linux sampling options are unavailable.
* `cfjit` runs a trusted native runtime module with a zero-argument
  `main` returning int or void. Imports are limited to Coffee's supported
  libSystem functions. Run `cfjit --print-target` to check the architecture.
  There is no sandbox. Use only modules you trust.
* `cflsp -I "$PWD/cflsp-include" -I "$PWD/library"` starts the language
  server on standard input and output.

## Embedded JIT

```sh
coffee2 examples/plugin.cf --emit-lib=runtime -o price.cflib
./examples/host price.cflib
```

The host loads the module, binds `price`, calls it with 6 and 7, and
prints 42. To rebuild the host with Apple Command Line Tools, run

```sh
cc -I include examples/host.c -pthread lib/libcfjit.a -Wl,-stack_size,0x2000000 -o host
./host price.cflib
```

For dynamic linking use `-Llib -lcfjit -Wl,-rpath,@loader_path/lib`
in place of the archive for a host at the SDK root. The library's
install name is `@rpath/libcfjit.dylib`. The native host must permit
JIT memory mappings. This SDK tests ordinary local processes without
the hardened runtime.

Use `include/cfjit.h` for the shared API. Check `cfjit_caps()` before
choosing a mode. This build provides threaded checked calls, managed
owners and swaps. For trusted fault isolation from a single-threaded C parent, use
`cfjit_portable_run` from `include/cfjit_worker.h` with a waitable SIGCHLD.
It forks a private copy, reaps the direct child on timeout and leaves
the result untouched on error. It does not provide a sandbox. Linux
process jobs and the executable-based `cfjit_run` return -8. These symbols are present for portable linking. `include/cfjit.cfc` lists the available Coffee declarations.
Python, Rust and JS/TS bindings ship as source under `bindings`. See
`bindings/js/README.md` in the extracted SDK. Set `CFJIT_LIB_DIR` to the
absolute path of the SDK's `lib` directory.

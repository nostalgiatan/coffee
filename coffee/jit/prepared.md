# Reuse an indexed module in several contexts

A service that creates an owner per request can prepare a runtime CFLIB
once, then load that handle into each owner. If the service keeps one
owner for its lifetime, ordinary `cfjit_load` avoids the extra preparation
and storage.

The [C API](include/cfjit.h) requires a threaded library with
`CFJIT_CAP_OWNER`. When loading the library dynamically, check that
`cfjit_prepare`, `cfjit_load_prepared` and `cfjit_prepared_release` are
all present. The 0.13.1 SDK and Win64 serial DLL lack these exports.
The standalone Linux object returns `-8`.

This example takes two fresh managed contexts and a runtime module already
read into memory. It leaves cleanup of both contexts to the caller, even
when the second load fails.

```c
#include "cfjit.h"

int load_pair(cfjit_ctx a, cfjit_ctx b, const void *data, int64_t size,
              int64_t modules[2], char *error, int64_t capacity) {
    int64_t key = cfjit_prepare(data, size, error, capacity);
    if (key <= 0) return (int)key;
    modules[0] = cfjit_load_prepared(a, key, error, capacity);
    modules[1] = 0;
    if (modules[0] > 0)
        modules[1] = cfjit_load_prepared(b, key, error, capacity);
    int64_t status = cfjit_prepared_release(key);
    if (modules[0] < 0) return (int)modules[0];
    if (modules[1] < 0) return (int)modules[1];
    return (int)status;
}
```

## Validation and lifetime

- Keep the input readable and unchanged during preparation. The library
  copies the bytes before checking the checksum, runtime target, directory
  and record headers. You can free the host buffer when preparation returns.
  As with [indexed loading](../../docs/reference/managed-runtime.md#entry-driven-compilation),
  each selected function body still needs verification before execution.
- Use a runtime v2 module eligible for indexed loading, with at least ten
  functions. Preparation returns a positive handle, `-1` for invalid or
  incompatible input, `-8` for an unsupported runtime or a valid runtime
  module that needs eager loading, and `-6` if all 64 slots are occupied.
  Use ordinary loading for portable libraries or eager modules.
- The handle belongs to this loaded library in this process. Independent
  owners may load it concurrently. Each load rechecks the target and
  uses private copies of the snapshot and reader metadata. Each owner
  controls its own globals, symbol resolution, code mappings and scheduler.
  Include those copies when budgeting memory for concurrent requests.
- Release each handle exactly once before unloading the library. Release
  immediately rejects new acquisitions. A running load that already acquired
  the handle can finish, then the last reader frees the input. Loaded
  generations can still compile cold functions after release. An expired
  handle or an ordinary context passed to `cfjit_load_prepared` returns
  `-1`. The existing context-busy rules still apply.

## Regression test

Run from the repository root with a matching native library and compiler.
The test covers source overwrite, malformed inputs, concurrent loads and
release, failed replacement, stale handles, slot exhaustion and reuse.
It also parks a callback after it revokes its scope token. A live call
blocks close even when drain reports no retired generations. Once a
replacement is published, both drain and close return `-6` until the
callback returns. Other owners of the same prepared input can still close.

```sh
mkdir -p target/prepared
PYTHONPATH=coffee/jit/tools/perf python3 -B -c 'from pathlib import Path; from demand import compile_image; import sys; compile_image(Path(sys.argv[1]).resolve(), Path("target/prepared").resolve(), 512)' "$COFFEE2"
python3 -B coffee/jit/tests/check_prepared.py "$CFJIT_LIBRARY" target/prepared/demand-512.cflib
```

Measure preparation and release separately from each load. For a host that
creates N owners, compare preparation plus N prepared loads plus release
against N ordinary loads. Keep the first call and teardown in both samples.

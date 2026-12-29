# Diagnose Win64 serial JIT latency

Build a separate DLL for diagnostics with a compiler from this checkout.
Keep the normal DLL for performance
comparisons. Timing calls and three extra context fields affect the sample.

```powershell
python -B coffee/jit/tools/build-serial.py --compiler ./coffee2.exe --output out/trace --trace --smoke
```

Pass `--crt msvcrt` to compare the same self-linked code under the legacy
runtime. The default serial profile uses `ucrtbase.dll` for heap operations.

Add [`--source`](source.md) to include the in-memory compiler. Both variants
use the same tracing interface. Only `--trace` exports ordinal 55.

```c
int64_t cfjit_trace_read(char *out, int64_t capacity);
```

Use one context at a time. Create it, load a module, call an entry, close
the context and read the sample before creating another context. Serialize
all calls into this DLL. The sample belongs to the DLL and records the first
successful named or bound invocation. Starting a new load or creating a
context clears it. Swap and replacement have no separate timings.

Call `cfjit_trace_read(NULL, 0)` to get the byte count excluding the NUL.
Pass a buffer at least one byte larger to retrieve the NUL-terminated text.
Short buffers remain untouched. Reading again returns the same data.
An empty sample returns zero. Clock or timestamp errors return -1.

The reader converts raw performance-counter ticks to nanoseconds and
formats CFTRACE v1 lines after measurement. Each depth-0 total follows
its depth-1 children. Save the bytes without the NUL to a `.cftrace`
file for [`cfprof --trace`](../../../docs/reference/cfprof.md) from this
checkout. Zero durations are possible at timer resolution.

| Phase | What it covers |
| --- | --- |
| `jit.load.prepare` or `jit.load.source` | Setup before CFLIB decoding. Source loading includes the front end, lowering, in-memory encoding and byte conversion after reserving the context. |
| `jit.load.decode` | Runtime CFLIB decoding and format checks. |
| `jit.load.codegen` | Reachability, IR verification, native code generation and image construction. |
| `jit.load.publish` | Entry analysis, linking, publication and load cleanup. |
| `jit.call.resolve` | Name or binding validation and call reservation. |
| `jit.call.execute` | Dispatch, guest code and result storage. |
| `jit.call.release` | Releasing the reservation and any pinned dependencies. |
| `jit.close.prepare` | Lookup, busy checks and snapshot detachment. |
| `jit.close.release_images` | Scanning module slots and releasing native mappings. |
| `jit.close.exports` | Destruction of the context export registry. |
| `jit.close.modules` | Destruction of module records and their owned buffers. |
| `jit.close.remaining` | Cleanup before and after these two fields, including the context slot. |

The compiler destroys fields in declaration order. Three trace-only
markers around the export registry and module slots observe that order.
The measured intervals include marker overhead. The original fields still
own and release their resources, including on early returns.

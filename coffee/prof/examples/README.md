# Time a Coffee program by phase

The [example](phases.cf) processes ten price batches. Each batch records preparation and calculation separately. Build from the repository root with a compiler from this checkout.

```sh
coffee2 coffee/prof/examples/phases.cf -I coffee/prof/src -I coffee/ir/src -I library -j 1 --verify --no-cc -o prices
coffee2 coffee/prof/src/trace_main.cf -I coffee/prof/src -I coffee/ir/src -I library -j 1 --verify --no-cc --time=trace -o phases > build.cftrace
./prices > prices.cftrace
./phases --trace prices.cftrace --json
./phases --trace build.cftrace
```

On Windows use executable names ending in `.exe` and a shell that preserves UTF-8 or ASCII when redirecting native output. Linux users can also run `cfprof --trace prices.cftrace` with the full profiler.

[PhaseSession](../src/phase_session.cf) reserves three integer arrays up front. Size the session for the total number of phase occurrences before the next reset, including parents. The example needs 30 slots. A call to `begin` reserves the eventual output record. Both `begin` and `finish` take a numeric ID and a monotonic timestamp in nanoseconds. Neither formats strings nor grows the buffers.

Use a separate session per serial execution path. Finish inner phases before outer phases and check `complete()` before writing any output. If a timestamp decreases, a phase closes out of order or space runs out, the session rejects the entire sample until `reset()`. An unfinished parent also blocks output. A reset reuses the allocated storage. Labels are supplied after measurement and must be stable for each ID.

The report groups repeated paths. A parent's inclusive time covers all its children. Its self time excludes their intervals and includes unmarked work such as result checks. Parallel child intervals cannot be added this way. Keep separate workers in separate streams. To combine samples, concatenate complete root records with their children in postorder.

The compiler, the [serial JIT](../../jit/windows/) and this example share the [CFTRACE format](../../../docs/reference/cfprof.md). These events describe phases chosen by the producer. Use the Linux sampler for unmarked functions and source lines.

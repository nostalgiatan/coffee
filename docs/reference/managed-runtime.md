# Managed JIT and runtime v1 (0.13 development)

## Build and migration

For a plugin exporting `price(int, int) -> int`, rebuild runtime libraries from source with a matching compiler. The old
runtime header cannot distinguish all CPU-dependent conditional builds.
The portable profile still has its separate type and ownership rules.
The C calling convention and existing DLL ordinals remain unchanged.
Use the target-qualified default name and inspect the actual file before
distributing it. A decode check cannot resolve host imports or run code.

```sh
coffee2 plugin.cf -j 1 --verify -O1 --target=x86_64-windows --emit-lib=runtime
coffee2 --check-lib plugin.runtime.x86_64-windows.cflib --target=x86_64-windows \
  --entry=price --signature='(i64,i64)->i64'
```

See the [CLI](cli.md) for entry signature and feature checks. A runtime
image includes build features, debug/test flags, the optimization level
and a function directory. Every record, signature and offset is checked
against the decoded columns, even on a request for just one export.
Decoding and validation still scale with module size.

## Start and stop

Use `cfjit_owner_new` on a threaded host, then `cfjit_load`. No new lazy
flag is necessary. A managed context never gives out an executable address.
Ordinary contexts can hand out raw addresses and finish generation during
load. Single-coordinator objects do not create worker threads.

1. Resolve local direct-call components. Keep address-taken functions,
   recursion, state, host callbacks and unproved effects in the primary
   image. Connected functions stay together. Programs with a `main`,
   small libraries (under 128 functions) and modules without two eligible
   groups use ordinary generation. If all 16 scheduler slots are occupied,
   generate eagerly from the same verified input.
2. For eligible libraries, group up to 16 independent components per unit.
   A new generation starts dormant. The first named call, bind or required
   import compiles the requested group on the caller. Native generation
   and mapping errors can now surface at first use. Unresolved imports
   and invalid modules still fail load. Check every result.
3. A joinable worker handles remaining units. A new demand outranks
   optimization, which outranks speculative compilation. The Windows
   gate requests a short delay before starting a worker so immediate
   close can cancel it. Scheduling latency varies. A foreground request
   may materialize another group during that delay.
4. A pure group with remaining local calls at level 1 or 2 becomes a
   candidate for level 3 after 64 checked calls into the group. Level 0
   stays unoptimized. A failed upgrade leaves the first mapping callable.
   Publication checks the live generation, symbol rows and addresses.
   Import dependencies prevent switching a provider under existing
   import slots. A successful promotion retains the previous mapping
   until retirement for already pinned callers. The IR can remain live
   while a unit remains eligible for promotion.
5. `cfjit_owner_progress` returns total groups, ready groups, published
   upgrades and failures. Four zeros mean eager generation. This call
   is a snapshot. Use `cfjit_owner_drain` to check retired pins.
   Replacements are prepared eagerly to validate and rebind all imports
   before publication. Close and unload cancel work and wait for the
   scheduler outside the registry lock. A busy result still requires
   callers or outstanding process jobs to finish.

The implementation uses Coffee's own IR and backends. The design draws
on LLVM ORC's separation between lookup and materialization. It adds no
LLVM dependency. The static compiler and runtime producer share the
same optimizer. Higher levels give more code growth budget to loop
calls. Level 3 can also inline larger straight-line calls and try up to
eight vector loop transformations. Existing legality tests still apply.

## Calling from a host

* Bind integer entries once with `cfjit_bind_i64`. Store the opaque value
  with its owner. Rebind after a generation change. Same-generation hot
  upgrades preserve the row. A stale binding fails without writing the
  output. The binding holds no borrow or pin between calls.
* Prefer a column per call with `cfjit_map_bound_i64` or Rust's
  `map_into` family. Provide live buffers for the complete synchronous
  call. Parallel calls require proven pure entries. The native caller
  retains ownership and the runtime handles overlapping ranges.
* `cfjit_call_f64v` supports zero to four homogeneous double arguments
  returning a double on threaded builds. A mixed signature needs a typed
  adapter. The integer isolation protocol is unchanged.
* Never infer a transferable owner or a mutable borrow from an integer
  or pointer representation. Keep aggregates behind typed wrappers until
  a runtime contract specifies layout, lifetime and return convention.
* The Linux CLI's [CIM4 cache](../../coffee/jit/README.md) needs a trusted
  directory. An embedded owner has no implicit disk cache. Keep the owner
  alive if several calls will reuse the same module.

## Reproduction

Build the compiler and shared library for each revision separately. Use
the same Coffee source on both sides. Run the native tools under
[tools/perf](../../coffee/jit/tools/perf). `managed.py` checks publication,
cancellation, rollback, stale handles, hot upgrades and concurrent calls.
`demand.py` records 100 fresh owners per size. The second probe uses
separate owners to observe readiness and time calls after warmup.
A readiness poll can add up to one sleep plus OS scheduling latency.
The short hot loops include ctypes overhead. CPU counters cover the
entire process and can have coarse resolution on Windows. Linux's C
contention probe measures 100 rounds of 1,024 calls per reader, with
and without one concurrent replacement. The reported distribution is
across round averages. Paired native comparisons use ten alternating
pairs. Keep the independent runner results separate.

For a local report, unpack each of the eight runtime artifacts into a
directory named after the artifact. Pass their parent directory to
`python3 -B coffee/jit/tools/perf/report.py ROOT OUT BASE_SHA CANDIDATE_SHA`.
The tool rejects mismatched revisions and incomplete demand measurements.
The resource sampler records process-wide values at 64-cycle intervals
after 32 warmups. macOS reports peak RSS only. Linux heap counts include
allocator caches. A flat handle count does not establish leak freedom.

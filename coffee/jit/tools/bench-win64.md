# Win64 JIT performance baseline

The Windows x86-64 tests ran on build 26200 using a Ryzen 9 8945HX, logical CPU 4.
All builds used Coffee 0.12.2 with verification enabled, MSVC 14.51 /O2 /MD and Rust
1.100.1 in release mode. See the [native build and test steps](../README.md#building-and-checking-the-win64-jit-locally).

## Timing boundaries

The original code at `cff8eb5` and the previous work at `6c64d5f` were
compared separately over six interleaved pairs. The checked unary call
fell from 440.19 to 289.21 ns per call. A 64 KiB payload on a persistent
TCP connection fell from 72.118 ms to 184.3 µs. The Windows listener still
slept for 20 ms after an empty accept queue in both versions.

The following measurements compare `6c64d5f` with `bc08b37`. Each run
used twelve process pairs, alternating the starting side on every pair
and reversing the initial order for run 2. Times are in microseconds.
The table shows both medians and the second run's tails. The percentiles
pool samples within each side and run. P95 and P99 use nearest rank.

| Operation | Run 1 P50 | Run 2 P50 | Run 2 change | Run 2 P95 | Run 2 P99 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Load registered module | 384.55 → 290.10 | 383.50 → 291.05 | −24.1% | 449.9 → 360.8 | 515.3 → 413.9 |
| First checked callback | 1.50 → 1.30 | 1.50 → 1.30 | −13.3% | 2.10 → 1.60 | 3.30 → 3.00 |
| Checked unary call | 0.290 → 0.289 | 0.290 → 0.289 | −0.4% | 0.317 → 0.299 | 0.332 → 0.323 |
| Serial map | 448.15 → 296.90 | 435.55 → 296.70 | −31.9% | 511.8 → 307.3 | 556.4 → 326.1 |
| Close after map | 9.80 → 9.25 | 9.80 → 10.00 | +2.0% | 59.4 → 20.1 | 80.3 → 26.0 |
| DLL through unload | 979.80 → 956.65 | 984.60 → 946.30 | −3.9% | 1111.1 → 1051.6 | 1185.5 → 1123.1 |
| Fresh TCP connect and ping | 20483.6 → 849.1 | 20465.45 → 847.55 | −95.9% | 21061.5 → 941.2 | 23066.1 → 1067.5 |
| Persistent 64 KiB ping | 189.05 → 142.00 | 186.25 → 135.00 | −27.5% | 217.5 → 158.4 | 345.3 → 242.8 |

- The resident DLL test uses the Win64 `first.cf` fixture, a managed context,
  a registered `host_scale`, one `compute` call, 2,048 checked `transform`
  calls and a single-worker map over 65,536 consecutive signed integers.
  All results are checked. There are 1,536 samples per side. Hot call
  percentiles describe batch averages. The map uses dense values only.
- The DLL test uses 480 balanced LoadLibrary / FreeLibrary cycles per side
  with four symbol lookups and a fresh context calling `plugin.cf`'s
  `price`. Module bytes are in memory. Application verification, storage,
  temporary files and process creation are outside this timing.
- A separate instrumented build measured mean image construction at
  83.54 → 29.25 µs over 1,000 loads. The exact-size image starts zeroed.
  Advancing past padding avoids repeated per-byte writes. Relocations,
  validation, page protections and linking still run. Serial maps avoid
  512 KiB of scratch per 65,536 rows and preserve shifted overlap. Parallel
  maps retain staging until all workers have joined.
- Host timings use Python 3.11 loopback clients, 144 fresh connections
  and 1,440 persistent samples per payload per side. A separate 80-pair
  process launch test gave P50 15.64 → 15.72 ms, P95 18.60 → 19.99 ms
  and P99 21.03 → 31.36 ms. Startup tails need further study. The first
  12-pair run flagged startup at +11.5% median, the second gave −11.0%.
  Timed sandbox medians changed by −3.3% and +1.9%. Neither startup nor
  isolation shows a consistent improvement. Compiler binaries matched.

## Resource checks

After warmup, 50,000 register/close cycles grew the busy process heap by
2,152,096 → 2,096 bytes. The empty-context control also grew by 2,096
bytes. In 1,000 explicit DLL reloads heap growth was 19,929,000 → 2,096
bytes and working set growth was 20,656,128 → 118,784 bytes. Process handle
counts stayed flat. HeapWalk measures busy allocations on the default
process heap. Working sets also include cached pages. Repeat on the target
allocator and machine before setting performance budgets.

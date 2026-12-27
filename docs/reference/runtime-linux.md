# Linux runtime baseline

[CI run 51931777528](https://github.com/nostalgiatan/coffee/actions/runs/51931777528)
built the compiler, libraries and Rust host for each revision on Ubuntu
24.04 x86-64 with Rust 1.100.1 and Python 3.12.3. The [reproduction guide](../../coffee/jit/tools/perf/README.md)
explains when each timer starts and stops. The [full CSV](runtime-linux.csv)
reports all 24 metrics in nanoseconds for each comparison. Read columns
a50 to a99 for baseline percentiles and b50 to b99 for the candidate.

## What changed

The first runner also measured the original `cff8eb5` against `6c64d5f`.
The earlier changes reduced median load time from 563.28 to 510.79 µs,
the first checked call from 1.332 to 0.621 µs and the steady C call
from 144.9 to 99.9 ns. Waking the listener on readiness removed the
20 ms polling delay. Connecting to an existing TCP host and receiving a
ping took 20.095 ms before and 0.182 ms after.

### Previous revision to candidate

The following medians compare `6c64d5f` with `c26af0b`. Each runner
alternated the starting side of ten pairs. Runner 1 used an AMD EPYC
9V74 and runner 2 used an AMD EPYC 7763. Absolute timings stay separate.

| Operation | Runner 1 before → after | Change | Runner 2 before → after | Change |
| --- | ---: | ---: | ---: | ---: |
| Compile sample, ms | 8.462 → 8.474 | +0.15% | 10.079 → 10.156 | +0.76% |
| Open library through first call, µs | 579.70 → 546.38 | −5.75% | 730.36 → 690.59 | −5.44% |
| Load module, µs | 512.52 → 478.83 | −6.57% | 647.93 → 606.38 | −6.41% |
| Close and unload library, µs | 48.60 → 49.17 | +1.17% | 58.97 → 58.93 | −0.06% |
| Rust callback cycle, µs | 134.13 → 103.56 | −22.79% | 177.51 → 141.53 | −20.27% |
| Rust checked call, ns | 163.12 → 105.03 | −35.61% | 232.12 → 135.83 | −41.48% |
| Rust serial map of 65,536 rows, µs | 477.69 → 143.17 | −70.03% | 583.52 → 162.74 | −72.11% |
| Worker, µs | 700.27 → 671.12 | −4.16% | 847.37 → 812.06 | −4.17% |
| Sandbox, µs | 777.71 → 788.42 | +1.38% | 963.58 → 955.52 | −0.84% |
| New connection and ping, µs | 177.23 → 177.91 | +0.39% | 228.26 → 230.47 | +0.97% |

Module loading dominates startup in the dynamic test. The new image builder
uses already zeroed alignment gaps and import slots. The serial pure map
writes directly in overlap-safe order and Rust publishes the result length
only after success. Both the callback cycle and column map improved in all
20 process pairs. This measures a pure scalar transform over contiguous
integers. It cannot establish the speed of a different application's filter
or file staging work.

### Isolating the Rust binding

Comparing `d002131` to `c26af0b` holds the compiler, CLI, archive and
shared library hashes constant within each run. Short names use stack
storage and checked calls avoid clearing a 4 KiB diagnostic buffer.
The full buffer remains available on failure. The tests cover the short
name boundary, embedded NUL rejection, exact diagnostics and closed handles.

| Runner | Checked call P50, ns | P95, ns | P99, ns | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| 1 | 164.77 → 105.85 | 174.88 → 110.42 | 182.10 → 112.49 | 10/10 |
| 2 | 228.95 → 136.45 | 236.40 → 181.14 | 327.66 → 184.70 | 10/10 |

These are percentiles of 320 batch averages per side, with 4,096 calls per
batch. They include checked dispatch and result validation.

## Resources and remaining variation

For the previous and candidate libraries, the live glibc heap grew from
22,032 to 23,120 bytes across 512 reloads on each runner. The 1,088-byte
difference is within the 8,192-byte regression allowance. The Rust workloads
left the descriptor count unchanged and checked for unreaped children after
each worker and sandbox call. The separate resource test also exercised
timeouts and recovery. This finite test cannot rule out slow growth over days.

| Runner | Rust driver median user + system CPU, s | Median peak RSS, KiB | Dynamic probe median peak RSS, KiB |
| --- | ---: | ---: | ---: |
| 1 | 0.04 + 0.02 → 0.03 + 0.01 | 4,714 → 4,254 | 3,392 → 3,392 |
| 2 | 0.06 + 0.03 → 0.03 + 0.02 | 4,606 → 4,120 | 3,264 → 3,264 |

CPU numbers are coarse GNU time readings per process. On runner 1,
callback close P99 grew from 9.62 to 17.46 µs, while runner 2 fell
from 12.79 to 11.36 µs. The new TCP connection P99 rose from 293.96 to
418.42 µs on runner 2. Persistent ping throughput was about 36.8k → 35.5k
and 23.6k → 23.6k requests/s on runners 1 and 2. Starting the host through
its first ping was 6.06% and 3.47% slower in the two runs, with only ten
launches per side. Recheck cold launches and tails on a dedicated machine.
The candidate and previous compiler hashes match. There is no measured
compiler startup improvement in this comparison.

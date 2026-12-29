# coffee/prof

[cfprof](src/main.cf) starts and samples a single program on native
Linux x86-64, AArch64 and RV64. Use a profiler built for the same
architecture as the program.
Live sampling needs procfs and permission to trace the child with `ptrace`.
The [Windows](../platform/windows/builtin/cfprof.cf) and
[macOS](../platform/macos/sdk/cfprof.c) SDKs provide `cfprof -- program [args...]`
for elapsed time, CPU time and peak memory. For phase timings on those
systems, build the standalone reader below.
See the [command reference](../../docs/reference/cfprof.md)
for the options and the [profiling guide](../../docs/how-to/find-hot-spots.md)
for the Tea workflow.

## Measure application phases

The [Coffee example](examples/README.md) records nested work in a fixed
buffer and emits the same records as the compiler and serial JIT.

## Exclusive phase timings

With the reader built from this branch, use `--trace FILE --self-json` to
compute P50, P95 and P99 after subtracting each occurrence’s immediate
children. The output includes `"percentile_basis":"self_ns"`. Counts and
totals are unchanged. Plain `--json` continues to use inclusive durations.
For example, two parent events of 10 and 9 ns with children totaling 8
and 1 ns yield exclusive samples of 2 and 8 ns. Their nearest-rank P50 is
2 ns. Subtracting the medians would give the wrong result.

## Analyze compiler phases offline

The Linux `cfprof` executable accepts `--trace FILE [--json|--events|--folded]`. Build the
same reader separately on Linux, macOS or Windows to analyze logs without
the Linux sampler. Run from the repository root with tools from this checkout.

```sh
coffee2 coffee/prof/src/trace_main.cf -I coffee/prof/src -I coffee/ir/src -I library --verify -j 1 -o cfprof-trace
coffee2 coffee/prof/tests/test_trace.cf -I coffee/prof/src -I coffee/ir/src --verify -j 1 --time=trace -o test-trace > build.log
./test-trace
./cfprof-trace --trace build.log
python3 -B coffee/prof/tests/check_trace.py ./cfprof-trace build.log
```

On Windows, run these commands in PowerShell with `coffee2.exe` on PATH.
Redirect through `cmd.exe` to preserve the compiler's output bytes even
in Windows PowerShell 5.1.

```powershell
$w = 'target/prof-doc-check'
New-Item -ItemType Directory -Path $w -Force | Out-Null
coffee2 coffee/prof/src/trace_main.cf -I coffee/prof/src -I coffee/ir/src -I library --verify -j 1 -o "$w/cfprof-trace.exe"
if ($LASTEXITCODE) { throw 'Reader build failed' }
cmd.exe /d /c "coffee2 coffee/prof/tests/test_trace.cf -I coffee/prof/src -I coffee/ir/src --verify -j 1 --time=trace -o $w/test-trace.exe > $w/build.log"
if ($LASTEXITCODE) { throw 'Test build failed' }
& "$w/test-trace.exe"
if ($LASTEXITCODE) { throw 'Trace test failed' }
& "$w/cfprof-trace.exe" --trace "$w/build.log" --events
& "$w/cfprof-trace.exe" --trace "$w/build.log" --folded
python -B coffee/prof/tests/check_trace.py "$w/cfprof-trace.exe" "$w/build.log"
```

The Coffee test checks the writer and reader
together. The optional Python test checks CLI failures, text and JSON,
20,001 records, 1,024 distinct paths and any logs passed after the binary.
See [phase timing](../../docs/reference/cfprof.md#phase-timing) for the format.

## Build and test without tracing

Run these commands on Linux from the repository root. They use the existing `coffee2`
and `tea` in `target/coffee-seed` to build a separate binary on the project disk.

```bash
W="$PWD/target/prof-work"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$PWD/target/coffee-seed:$PATH"
coffee2 coffee/prof/src/main.cf -I coffee/prof/src -I coffee/driver/src \
  -I coffee/ir/src -I coffee/ld/src -I coffee/own/src -I coffee/types/src \
  -I coffee/sema/src -I coffee/parser/src -I coffee/lexer/src \
  --static --verify -j 1 -O1 -o "$W/cfprof"
(cd coffee/prof && tea test -j 1 tests/test_cli.cf tests/test_report.cf tests/test_jit_map.cf)
```

[CLI tests](tests/test_cli.cf) supply NUL-separated arguments to the parser.
[Report tests](tests/test_report.cf) supply synthetic stacks, symbols and
source lines. They check 2,048 distinct PCs across symbol boundaries and gaps,
collisions, overlapping ELF and JIT symbols and a change of load base between
reports. Neither test imports the entry point or runs a profile target.
Tea stores the compile and run logs under `coffee/prof/target/test/`.

## Profile a native program

The second command below runs and stops the program repeatedly. Use it only
where tracing is allowed. The example assumes a standalone `app.cf` and the
work directory above.

```bash
coffee2 app.cf -O1 -j 1 --static -g --lines "$W/app.lines" -o "$W/app"
"$W/cfprof" --hz 997 --top 10 --seconds 5 --lines "$W/app.lines" \
  --folded "$W/app.folded" -- "$W/app" arg
```

Use separate option and value words. Numbers take ASCII decimal digits only,
with leading zeros allowed. The last valid occurrence wins. Any invalid
occurrence ends parsing with a diagnostic and usage on stderr, status 2,
before program lookup or launch.

The [Linux tracing adapter](src/linux_trace.cf) reads x86-64 registers with
`PTRACE_GETREGS` and AArch64 or RV64 registers with `PTRACE_GETREGSET`
and `NT_PRSTATUS`. Coffee saves the parent frame pointer and return
address at offsets 0 and 8 from rbp, x29 or s0. Hand-written assembly,
foreign functions and code that omits frame pointers may end the walk.
The RV64 walk assumes Coffee's frame layout, which differs from the
conventional RISC-V ABI frame record below s0.

| Option | Accepted value | Default |
| --- | --- | --- |
| `--hz` | 1–1000000000 samples per second | 997 |
| `--top` | 1–10000 rows per function or line table | 25 |
| `--seconds` | 1–9223372036 seconds | No time limit |
| `--lines` | Source line table from the same build | No line table |
| `--folded` | Output file for folded stacks | No folded output |
| `--json` | New file for a machine-readable report | No JSON output |
| `--jit-map` | Fresh local file for the JIT symbol map | No JIT map |
| `--syms` | ELF containing matching function symbols | Program executable |

Use `./-name` for option paths beginning with a dash. Use `--` before a program
name beginning with a dash. The first program word ends option parsing, so
even `--hz` after that word is a program argument. On normal completion
cfprof returns the child's exit status. Expiry of `--seconds` kills the child,
prints the report and returns 124. The time check runs between samples.

## Save a JSON report

Choose a fresh output name for each run.

```bash
cfprof --json run.json --top 10 -- ./app arg
python3 -m json.tool run.json
```

The program and text report keep their usual output. After sampling,
cfprof creates the JSON file with owner-only permissions. It refuses to
overwrite an existing file. If writing fails it reports an error on stderr,
preserves a nonzero program or timeout status and otherwise returns 2.

The report includes `samples`, `requested_hz`, `elapsed_ms` and `status`.
`jit_map_loaded` is null when no map was requested, true when the
profiler loaded symbols from the map and false when the requested map
yielded no usable symbols. The `by_self` and `by_inclusive` arrays contain
function names and integer self and inclusive sample counts. `callers`
lists sampled edges and `lines` lists source locations with self counts.
Zero samples yield four empty arrays. The JSON and text reports share
the same counts and rankings. Invalid UTF-8 bytes in labels become U+FFFD.

Run `python3 -B coffee/prof/tests/check_json.py "$W/cfprof"` from the
repository root on Linux to exercise child status, file permissions,
missing maps and existing output files.

For a native SDK, run the full check below. It includes the JSON tests,
compiles a two-frame Coffee workload, samples it for one second and
checks the timeout status and the caller chain in the folded stacks.

```bash
python3 -B coffee/prof/tests/check_native.py "$SDK/bin/cfprof" "$SDK/bin/coffee2"
```

QEMU user mode cannot trace another guest process. It can check the
register layout using synthetic data. For example, on an x86-64 host
with the RV64 emulator installed, run

```bash
coffee2 coffee/prof/tests/test_registers.cf -I coffee/prof/src \
  --target=riscv64-linux --static --verify -j 1 -o "$W/prof-reg-rv"
qemu-riscv64 "$W/prof-reg-rv"
```

## JIT symbols

`tea prof --jit` passes the same fresh map path under `target/prof` to both tools.
To profile a runtime library directly, run these commands in a private project
directory with tracing enabled.

```bash
coffee2 app.cf -j 1 -g --emit-lib=runtime -o app.cflib
cfjit app.cflib --lines --no-run
cfprof --lines app.cflib.lines --jit-map run.map -- cfjit app.cflib --cache --jit-map=run.map
```

The profiler refuses an existing map path and reads
the map from the descriptor it reserved. It removes the path after sampling.
An interrupted run can leave a file behind. The [map tests](tests/test_jit_map.cf)
exercise replacement, incomplete writes and symbol lookup without tracing.

## Interpret the report

- Each stack contributes one self sample for its innermost function. Each
  distinct function on the stack gets one inclusive sample, even in recursion.
  Unresolved addresses share `[unknown]` and have no source line.
- Percentages use all samples as the denominator and truncate to one decimal
  place. The line table counts only resolved leaves. The caller table shows
  up to six displayed self leaders and three callers per leader. It counts
  the first different function outward, with the count and share in parentheses.
- Rows sort by descending count, then label bytes, with `[unknown]` last
  among ties. Identically named symbols retain symbol order. Zero samples
  produce a short diagnostic and empty folded output. Otherwise each sample
  writes one outermost-first stack and weight `1` in observation order.
  `--top` limits the text and JSON rankings. Folded output keeps every stack.

## Limits

The requested frequency sets the sleep interval. Scheduling and the cost of
each stop reduce the observed rate. Short runs may end before the first sample.
Keep frame pointers and use `-g` for function names. Missing frame pointers and
sampling near a return can truncate the stack. Samples stay in memory until
the program finishes. Each pass over the recorded stacks uses a 16 KiB cache
for 1,024 exact program addresses. Repeated return addresses can reuse a symbol
lookup. The cache compares the full address before reading the symbol ID.
A miss uses the same binary search as an uncached lookup. The profiler follows
the initial child only. Other threads and descendants are excluded. Only
the explicit Linux perf option `cfjit --perf-map` uses a fixed system path
outside `TMPDIR`.

## JIT compilation counters

Use `cfprof --trace work.cftrace --jit-json` to read snapshots from the
runtime performance suite. Each tab-separated line contains `CFJIT`,
version `1`, a phase name, the eight integers from `cfjit_owner_metrics`
and the four from `cfjit_owner_progress`, in API order. End every record
with LF or CRLF. An unavailable background CPU clock is recorded as -1.
Counters accumulate within a generation. Replacement starts a new one.
Treat these as observations of work, separate from elapsed CFTRACE times.

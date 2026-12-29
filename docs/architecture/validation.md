# Validation matrix and results

<a id="验收矩阵与结果记录"></a>

[Architecture](README.md) · [Baseline](baseline.md) · [Data flow](dataflow.md) · [Short AST experiment](short-ast.md)

Verify the outputs on identical inputs before comparing costs. Keep the
`dc27ead` baseline, isolated experiments and integrated [driver](../../coffee/driver/src/main.cf)
results separate. Each experiment applies only to its entry point and dependencies.

## 0.12.2 release · 2026-12-18

The release gave all platforms one JIT C API. The header `cfjit.h` had 0 `_WIN32` branches and declared 31 symbols. Hosts could query support with `cfjit_caps()` at runtime. Windows reported `caps == 127` and supported Job Object `CFJIT_SANDBOX`, 32x8 host callback RPC, process-isolated async jobs via `cfjit_call_*_isolated` and strict UTF-8 handling for paths and arguments.

The release also added tiered bidirectional bindings for Rust, Python and JS/TS. The JS/TS binding required no `node-gyp`. The new `cfjit-host` broker had no external dependencies and supported Unix sockets, TCP, Windows named pipes (`--pipe`) and reverse callbacks.

- On Linux x86-64, `build-lib.sh`, `embed_abi.c` (`-std=c11 -Wall -Wextra -Werror -O2`), Python `cfjit.caps() == 127`, Python `test_register.py` (`host_scale` callback `compute(7) == 22`), and `node --check` passed.
- On Wine (Win64), `host.exe` passed with exit code `0` (`ok`), covering `cfjit_caps() == 127`, `CFJIT_SANDBOX` rejection of `noisy` (`-8`) and execution of `eight` (`204`, `heap_mb = 64`), 32x8 callback RPC, process-isolated async jobs, unreaped-job guards on `close`/`free`, and UTF-8 plugin loading (`测试插件.cflib`).
- Portable cross-builds passed for `x86_64-macos`, `aarch64-macos`, and `aarch64-windows` (`CFJIT_PORTABLE` MSVC compatibility and `cfjit_worker_spawn_basic` 8-arg wrapper).
- GitHub Actions (`jit-unified.yml`) exercises native Linux (including `cargo test` and `cfjit-host` end-to-end integration tests with `first_linux.cflib`), native Windows, and native macOS (arm64 and x86_64). Compiler seed binaries (`coffee/driver/seed/coffee2-*.gz`) remain from 0.12.1 as the compiler driver was unchanged.

## 0.12.1 release candidate · 2026-12-15

The [previous Windows ARM64 run](https://github.com/nostalgiatan/coffee/actions/runs/49569352831/job/152630802629)
exited with code 16 in `test_http_dns`. The assertion expected HTTP 408.
The old log did not include the underlying error. A [nonblocking UDP
test](../../library/std/tests/test_dns_loopback.cf) reproduced one way
this could fail on Linux. An early receive returned error 11 after
43 microseconds on a 40 ms budget. [DNS](../../library/std/src/dns.cf)
now waits for readiness against one monotonic deadline. It retries only
a send or receive that would block. The HTTP test logs unexpected error
codes and elapsed time. Its original 40 ms lower bound is unchanged.

- On Linux x86-64, 20 consecutive DNS and HTTP timeout pairs, five
  HTTP-over-DNS scenarios and all 93 standard library test files passed.
  Four DNS tests ran under QEMU on both AArch64 and RV64 Linux and
  cross-linked for x86-64 and ARM64 on both Windows and macOS. A native
  Windows ARM64 run is needed to confirm the original failure is gone.
- The regenerated x86-64 seed and two generations matched SHA-256
  `d38f026c3b45922a7e89bc8f79a350613714a9f78bd32ad08b5eb034617ed835`.
  The AArch64 seed matched the cross-built compiler.
- The [five candidate archives](../releases/v0.12.1.md#choose-an-sdk)
  passed local checksum checks. Each extracted Linux SDK reported
  `0.12.1` for all six tools and compiled a program that returned 42.
  AArch64, RV64 and RVA23 used QEMU. The x86-64 SDK also passed
  [installation checks](../../coffee/driver/tools/check-installed.sh).
  The local Windows x64 check covered packaging and ZIP integrity.

## Parallel loan checks, suspended references and datagrams · 2026-12-15

The Linux x86-64 compiler is 2,278,896 bytes. Both generations and the
unpacked seed share SHA-256
`458e3a55e4e7a2bc1dce5e8d94859975dd396ca21700e4d17d09897c69e70bc6`.
The native profile reproduced itself at 1,931,176 bytes. The embedded
object is 2,388,424 bytes. Both committed seeds matched a fresh build.

- The [modular bootstrap](modular-bootstrap.md) reproduced its own bytes
  and rebuilt the full compiler. The source-free link used 175 libraries
  and a manifest. The graph contains 173 source units, 157 components and
  29 batches. Entry edits with 172 imports offline rebuilt one unit and
  reused 181. Lexer and parser edits and reversions matched clean builds.
- With `--modules -j 3` a cold compiler build checked 173 declaration
  ranges and 171 body ranges. Ownership checked 3,146 functions with
  three workers. Retaining just `.cfti` and `.cftb` at the same paths
  restored all those ranges, repeated ownership and produced identical
  bytes. The [loan regression](../../coffee/driver/tools/check-loan-workers.sh)
  compared whole builds, module builds and split incremental builds at
  `-j 1` and `-j 3` across a seven-module cycle, edits and reversions.
  It checked E300, E303, E400 and E401, including origin locations.
  The session test kept 29 of 30 edits local.
- [Unit input tests](../../coffee/ir/tests/test_unit_input.cf) released
  the producer's semantic tables before lowering. The AST and address
  facts remain live. [Indexed loans](../../library/std/tests/test_async_index.cf)
  and [call results](../../library/std/tests/test_async_projection.cf)
  survived repeated suspension and cancellation. The tests check side
  effects, final values and exactly one cleanup. Both programs also ran
  with split module inputs.
- 695 test files passed across 15 packages. The native differential
  check ran 32 programs twice and checked eight diagnostics. AArch64
  and RV64 self-compilation passed under QEMU, along with six groups of
  191 execution cases. The Linux SDK installation and the cross-built
  Windows x64 toolchain passed their local checks.
- Linux loopback covered eight HTTP scenarios and [five HTTP-over-DNS
  scenarios](../../library/std/tools/http_dns_loopback.cf). DNS tests
  covered default scope `%0`, IPv4-mapped peers, distinct nonzero scopes
  and timeouts. Ten new standard library programs ran on both AArch64
  and RV64 Linux under QEMU. They also linked for Intel and ARM64 macOS
  and x64 and ARM64 Windows. The latter checks are cross-links only.
  Positive DNS exchanges with a forked responder run on Linux.

## Local declarations, reborrowing and IPv6 · 2026-12-15

The full Linux x86-64 compiler is 2,243,280 bytes. Two generations and
the unpacked seed share SHA-256
`c3c0a4d5eaa45b3592b589857df8527e7818af5bdef6d46c08f6edc6a2549ff0`.
The native profile reproduced itself at 1,897,160 bytes. AArch64 and
RV64 compilers reproduced their own bytes under QEMU. The AArch64
build matched its seed. The [profile checks](../../coffee/driver/tools/profile-checks.sh)
also exercised the embedded C host.

- The [modular bootstrap](modular-bootstrap.md) linked 173 libraries and
  a manifest with the source absent. Both modular generations and the
  relinked image matched. They reproduced the full compiler. The import
  graph had 171 source units, 155 components and 28 batches.
- On a cold `--modules` build, 169 isolated body ranges imported a total
  of 60,658 rows from a 5,387-row producer. The count includes repeated
  imports across ranges. At the same paths, retaining only `.cfti` and
  `.cftb` restored 171 signatures and 169 body ranges with zero body
  imports. The compiler rechecked ownership for 3,093 functions, compiled
  172 units and produced an identical executable. Reusing records from
  the earlier compiler correctly forced fresh checks.
- [Local declarations](../../coffee/driver/tests/test_body_imports.cf),
  type records, recursive loan summaries, invalidation, repair, diagnostic
  JSON and 30 session edits passed. The session kept 29 edits local.
  Export discovery, the input tree for ownership and final publication
  still use program data. The per-unit loan queues run serially.
- The 14 tool packages and `library/std` passed 682 test files. After
  simplifying reference reconstruction, 52 affected files passed again,
  including IR execution with leak detection. Four scheduler tests
  passed at `-O0` and `-O2`. [The new cases](../../library/std/tests/test_async_places.cf)
  exercise completion and cancellation at each of two waits. The
  differential harness checked 32 cases in two modes and eight diagnostics.
  Six cross-target groups passed 191 cases each.
- Linux ran eight [HTTP scenarios](../../library/std/tools/http_client_loopback.cf)
  per address family. AArch64 and RV64 Linux under QEMU ran the IPv6
  parser, TCP loopback, HTTP client and resumed field borrows. Local
  cross builds produced macOS and Windows binaries. Native execution
  belongs to the corresponding CI runners.

## Module checks, generic cleanup and Darwin TCP · 2026-12-15

The full Linux x86-64 compiler occupies 2,230,080 bytes. Generations
one and two and the unpacked seed share SHA-256
`bed0146bcce80244a0bf0cfa2a802f06f864d85fc62e2eb41040f653d74a2105`.
The native profile reproduced itself at 1,884,968 bytes. The AArch64
seed matched the cross build. The [modular bootstrap](modular-bootstrap.md)
linked 172 libraries and a manifest without source. The import plan had
170 source units, 154 components and 27 batches.

- With the paths and command line fixed, a fresh `--modules` build
  checked 170 declaration ranges and 168 body ranges on private ASTs.
  Retaining only `.cfti` and `.cftb` restored all 170 and 168 respectively.
  Both runs checked ownership for 3,062 functions and regenerated 171
  units. The executables matched byte for byte. [Two concurrent type
  views](../../coffee/ir/tests/test_unit_types.cf) assigned different IDs
  to one field without changing the symbol row. Adding 128 unrelated
  types left the encoded IR and object identical at both tested levels.
- [The local replay gate](../../coffee/driver/tools/check-local-semantics.sh)
  exercised methods, implicit loans, switched imports and an edited
  generic destructor. The [component edit gate](../../coffee/driver/tools/check-component-edits.sh)
  rebuilt one unit and reused 178 after each lexer and parser edit.
  A session completed 30 edits, 29 local. An invalid frame binding now
  produces a single [JSON diagnostic](../../coffee/driver/tools/check-diagnostic-json.sh).
- The 14 tool packages and standard library passed 675 test files.
  Three applications passed six more. The differential harness ran 32
  cases in two modes and checked eight diagnostics. Six cross-target
  groups passed 191 cases each. The extracted Linux SDK passed its
  installed-tool checks.
- [Generic owners](../../library/std/tests/test_async_generic_owner.cf),
  [shared loans](../../library/std/tests/test_async_reborrow.cf) and
  [imported generic owners](../../library/std/tests/test_async_borrow_generic.cf)
  ran at `-O0` and `-O2` on x86-64 Linux and under AArch64 and RV64
  user-mode QEMU at the default level. Both cancellation and completion
  produced the hook order `312` for two concrete `Lease` types.
- The [duplex TCP check](../../library/std/tests/test_tcp_loopback.cf)
  ran on Linux. Direct links for both Mac targets passed and each
  Darwin socket probe bound all twelve added functions. The [workflow](../../.github/workflows/ci.yml)
  runs the signed binaries on Mac hosts. Cross-linking alone cannot
  verify native socket behavior. The first Intel Mac run timed out
  waiting for refusal on a bound, non-listening socket. On Darwin the
  [refusal test](../../library/std/tests/test_net_async.cf) releases
  the ephemeral port before connecting because
  [XNU drops SYNs in this state](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/netinet/tcp_input.c#L3015-L3030).
  A timeout still fails the test.

## Nested matches, suspended owners and local type records · 2026-12-15

The Linux x86-64 bootstrap after adding the Darwin reactor produced a
2,192,608-byte compiler. Both generations and the unpacked seed have SHA-256
`33be5a079dae1417831e89b3d129866da42a69c5dec205116cc5fc7c5c062ef7`.
The native profile reproduced itself at 1,846,568 bytes. The plan contains
168 sources, 152 import components and 27 batches. A manifest and 170
libraries sufficed for the [source-free link](modular-bootstrap.md).

- The 14 tool packages and the standard library covered 665 test files in
  total, including targeted reruns. The original predecessor test borrowed
  an opcode buffer while computing an index that could grow the buffer.
  It passed after the index was evaluated first. The paired negative
  case now checks E303. Six application tests also passed.
- Five focused lifetime programs ran at `-O0` and `-O2` on Linux x86-64
  and under QEMU on AArch64 and RV64 at the default optimization level.
  The cross gates passed six groups of 191 cases. The differential harness
  ran 32 cases twice and checked eight diagnostics.
- [Seven record comparisons](../../coffee/driver/tools/check-type-records.sh)
  exercised cold builds, object loss, renumbering, diagnostics and repair.
  After a declaration shift, four of five signature ranges and four of
  five typed body ranges replayed. [Eighteen semantic edits](../../coffee/driver/tools/check-semantic-artifacts.sh)
  compared outputs and full JSON diagnostics. With frozen imports, editing
  the compiler entry restored 175 of 178 declaration ranges, restored one
  typed body range, compiled one unit and reused 176. These counts refer
  to different stages and cannot be added together.
- The final Darwin change added `poll` to the Mach-O import list. Its
  follow-up checks covered the Mach-O linker, both bootstraps, portable
  artifacts and timer execution on Linux x86-64, AArch64 and RV64.
  Windows x64 and ARM64 and both macOS architectures have CI execution
  checks for the timer and four coroutine programs. Local cross builds
  alone do not establish native runtime results.

The [first CI run](https://github.com/nostalgiatan/coffee/actions/runs/49546400805)
passed the native macOS, Windows, Linux ARM64 and FreeBSD jobs. Its cross
job still expected removal of an optional release hook to reject the
client. The [revised gate](../../coffee/driver/tools/check-optimizer.sh)
passed locally at `-O0` and `-O1` on x86-64, AArch64 and RV64. Warm and
fresh images matched through provider edits, hook removal and restoration.
A C declaration without the checked library still produced three E17 errors
and left the previous image intact.

<a id="sdk-0120"></a>

## Coffee 0.12.0 SDK · 2026-12-15

The full Linux x86-64 compiler is 2,161,680 bytes. Both whole-program
generations and the unpacked x86-64 seed match SHA-256
`7ee48815e1c1eb0377e43b304d1d8bf6cf3f2e9bc1953c692b53b449ac432633`.
The native profile reproduced itself at 1,816,376 bytes. From 165 source
units and two runtime units, the [modular bootstrap](modular-bootstrap.md)
relinked a compiler with only 167 libraries and a manifest. The modular
generations matched each other and reproduced the whole-program binary.

* The local Linux run passed 652 test files across the 14 compiler and
  tool packages and the standard library. Six more files passed across
  cfquery, cfrules and cfserver. The [differential suite](../../coffee/driver/tools/differential.cf)
  ran 32 cases in two modes and checked eight diagnostics. Lexer fuzzing
  found zero differences in 10,000 cases. Both used seed 20261212.
* Twelve native fixtures ran at `-O0` through `-O3` with IR verification.
  They included [match cleanup](../../coffee/ir/tests/test_match_rhs_lifetime_run.cf),
  [sparse buffers](../../coffee/ir/tests/test_clone_buf_slots.cf),
  [loop temporaries](../../coffee/ir/tests/test_for_temps.cf) and
  [conditional owner replacement](../../library/std/tests/test_async_owner_branches.cf).
  Eight objects linked against the Clang address and leak sanitizer runtime
  completed without reports. This checks allocator use and leaks. Coffee
  loads and stores were not instrumented by Clang.
* A 30-edit session reported 29 local edits. Clean comparisons, dependency
  invalidation, repair after errors, import diagnostics and EOF coordinates
  passed. After updating the [edit fixture](../../coffee/driver/tools/edit-usage.awk)
  for `usage(status)`, the offline driver edit compiled one unit and reused 173
  with function splitting. Restoration and a clean edit both matched byte for
  byte. The [paired runner](../../coffee/driver/tools/measure_modules.md) passed
  a one-pair smoke test with the same compiler on both sides. The combined AST and final type table are still build-local.
* The six Linux executables total 4,130,952 bytes. The [installation check](../../coffee/driver/tools/check-installed.sh)
  verified their versions and the extracted SDK outside the checkout.
  The [sensor example](../../library/std/examples/sensor_preview.cf) ran
  from the packaged sources. The VS Code command and syntax suites passed.
* QEMU ran four static and two sandbox configurations of 191 cases each.
  AArch64 and RV64 also passed self-compilation, session, cache and automatic
  JIT target checks. Linux produced the Win64 kit and ARM64 Windows and both
  macOS architectures' objects. Native runs are separate CI checks. The
  [formatter fixture](../../coffee/tea/tests/check-host-fmt.sh) is shared
  across Linux, Windows x64 and both Mac runners.

An assignment can use a complete synchronous `match` as its right side.
Nested expression positions and borrowed results remain unsupported.
Owner replacement accepts non-suspending branches between direct waits.
An untyped buffer or an owned destructor still prevents deep cloning.

## Installed SDK and editor diagnostics · 2026-12-15

The `0.11.0-dev` Linux x86-64 compiler is 2,143,024 bytes. Its first and
second whole-program generations match SHA-256
`1ede97bd6e4459d62d75b543e63bf362da4d8b4863c98edd14654714c23d7fc7`.
The native-only profile reproduced itself at 1,797,464 bytes. The
[modular gate](../../coffee/driver/tools/modular-bootstrap.sh) reproduced
its own output with only the manifest and 166 libraries, then rebuilt the
whole-program compiler. Both compressed seeds match the generated files.
The six installed Linux executables total 4,093,432 bytes before compression.

* [Unpacked SDK](../../coffee/driver/tools/check-installed.sh) passed with
  spaces in both installation and project paths. It covered help and
  versions, `tea doctor`, init, UTF-8 formatting, check, lock, test, run,
  standalone imports, implicit print, the config example and LSP diagnostics.
  Two byte-identical compilers selected different libraries with the same
  build arguments. Explicit and local overrides won. A same-length SDK
  edit invalidated the Tea test result and runtime library.
* The [host library checks](../../coffee/tea/tests/check-host-cflib.sh)
  passed for static and shared Linux clients. A compiler returning success
  without an output failed publication and preserved the previous library.
  The [invalid-index case](../../coffee/tea/tests/test_cflib.cf) passed too.
* Tea passed 35 test files, LSP 19 and the driver 11 selected diagnostic,
  import and incremental tests. The JSON gate, README example and session
  checks with `SESSION_EDITS=5` passed. Seven [editor tests](../../editors/vscode/extension.test.js)
  used a VS Code API stub. No interactive editor run was performed.
* QEMU ran the Linux AArch64 and RV64 compilers and their programs using
  the installed `std` path. Linux produced the Windows x86-64 kit plus
  compiler, Tea and LSP objects for Windows ARM64 and both Mac architectures.
  Native Windows and Mac execution remains unverified for this revision.

## Local type tables, loan queues and movable code · 2026-12-15

The Linux x86-64 full and native profiles reproduced themselves byte for
byte. Full generations one and two have SHA-256
`eb5b3d815f871856beba3559598eac73964e05e62eb6be0001a7984227da0c6c`.
The refreshed AArch64 seed starts with `679a2a1c869d`. The modular build
linked 164 libraries without sources, reproduced itself and rebuilt the
whole compiler. Five graph tests passed. Frozen lexer and parser edits
each rebuilt one unit and reused 169. [Measurements](performance-paths.md#local-work)
include regressions, cumulative allocation requests and peak RSS.

| Check | Evidence |
| --- | --- |
| [Type isolation](../../coffee/driver/tools/check-type-islands.sh) | Two generic importers, same-name classes, nested argument edits, stale caller rejection and recovery against clean controls. |
| [Origin propagation](../../coffee/driver/tools/check-loan-callgraph.sh) | Cross-module call graph and recursive narrowing gates passed. A [33-range fixture](../../coffee/own/tests/test_result_queue.cf) checks 81 summaries in 113 evaluations, matching the single-range results. |
| Sessions | 1,000 consecutive edits with 999 local. Module repair, boundaries, diagnostics and the 36-step edit sequence passed. |
| [IR verification](../../coffee/ir/tests/test_opt_header_edges.cf) | Two sibling loads failed verification after preheader creation in the prior optimizer. Both walks now verify. The original isolated placement module also compiled with verification enabled. |
| [ELF](../../coffee/driver/tools/check-elf-overflow.sh) | Growth, shrink, repeated spill and stable neighbouring functions. [Rebinding](../../coffee/driver/tests/test_dev_relink.cf) checks moved calls, target changes and two-object replay. |
| [PE and Mach-O](../../coffee/driver/tools/check-host-growth.sh) | x86-64 and ARM64 cross links retained two offsets when the middle unit moved. Source and cached library builds agreed. A damaged record recovered to the clean layout. |
| [Tea JSON](../../coffee/tea/tests/check-json.sh) | Linux and Windows x64 under Wine exercised passing, nonzero exit and compile failure records. Windows ARM64 and macOS tools cross-built. No native Windows or macOS run locally. |
| Tests | Across the integration and targeted reruns, 435 files passed in driver (114), IR (183), ld (41), own (20), types (15), sema (9), Tea (34) and JIT (19). Two IR leak checks required ptrace outside the sandbox. Differential seed `20261212` ran 32 programs, 64 executions and eight diagnostics. |
| Cross execution | Six sets of 191 Linux cases passed under QEMU during integration. After the queue changes the final AArch64 and RV64 compilers each reproduced their own executable under QEMU. |

## Module repair, diagnostics and development linking · 2026-12-15

The Linux x86-64 compiler produced identical first and second generations
(`b4fd13a55d881940f168f9f04127824d8c0c0f714777bd1424973c7a86a49f0f`).
The refreshed Linux AArch64 seed starts with `5a484e038f4f`.
The modular compiler linked without source and reproduced the whole
compiler. Both module layouts passed the eight-package graph check.
See [timing and memory](performance-paths.md#module-repair).

| Local check | Result |
| --- | --- |
| [Module recovery](../../coffee/driver/tools/check-module-repair.sh) | Twelve cold/live pairs. Five full-parse retries on `552613f`, zero on the new compiler. A missing object and an origin edit each reopened one source. A torn proof disabled omission. |
| [Borrow narrowing](../../coffee/driver/tools/check-loan-cycles.sh) | Eighteen builds and executions. The old compiler falsely rejected four edits with E303. Hot and clean outputs and ownership records agree for recursive and generic forwarding. |
| [Diagnostics](../../coffee/driver/tools/check-diagnostic-json.sh) | Parsed NDJSON for syntax, name resolution, E100, E300, path escaping, same-name imported classes and aliases. Confirmed text notes and the first move location. |
| [Linux sessions](../../coffee/driver/tools/check-session.sh) | 1,000 consecutive edits, 999 local. The live and frozen compiler component checks retained 167 units on provider edits. |
| [ELF slots](../../coffee/driver/tools/check-dev-link.sh) | Growth, shrink, overflow and mode switches. The linker tests also exercised 112 compatible data changes and 12 rejections. |
| [Host layouts](../../coffee/driver/tools/host-module-checks.sh) | All four Windows and macOS cross targets produced identical edited and clean fixture images. PE replay and Mach-O capacity hits were required on both source and library paths. |
| Package checks | 419 distinct files across driver (109), IR (178), ld (41), own (18), types (13), sema (8), Tea (33) and JIT (19). Counts combine initial passes with targeted reruns after fixes. |
| Other hosts | Win64 SDK linked. ARM64 Windows compiler, Tea and LSP and both macOS compiler and LSP targets cross-compiled. Six sets of 191 Linux cases passed under QEMU along with AArch64 and RV64 compiler sessions. |

The IR tests first exposed a driver-only string conversion, the linker test
assumed a private working directory and a frozen-origin test exposed an
overly strict rejection. All affected cases passed after correction.
The first manual ARM64 Windows compile omitted its host I/O overlay.
The repository's [staging script](../../coffee/platform/windows/arm64/build.sh)
produced all three objects. Native Windows and macOS execution and
signature checks require their runners. No remote CI result is claimed.

## Local module trees and IR worklists · 2026-12-15

* [Continuous edits](../../coffee/driver/tools/check-module-edits.sh)
  compared **36** session replies with fresh builds. The 32 accepted
  programs matched in bytes, output and status. Four intentional source
  errors produced matching diagnostics and preserved the last executable
  and manifest. The missing named import stopped at binding. Every parsed
  request reported zero joined source bytes, once. The alias diagnostic
  identified `missing` at physical column 26. The [stress run](../../coffee/driver/tools/check-session.sh)
  passed 1,000 edits with 999 local hits.
* The final Linux suites passed 12 lexer files, 24 parser files and 107
  driver files. The IR suite passed 174 files during integration.
  [Fragment layout](../../coffee/lexer/tests/test_fragment_layout.cf)
  matched 73 whole-stream scans. The lexer reference ran 10,000 cases
  with seed 20261212 and zero mismatches. The native differential test
  checked 32 cases, 64 executions and eight diagnostic expectations.
  [Boundary tests](../../coffee/driver/tools/check-module-boundaries.sh)
  passed a split signature, decorator, sync and async continuations,
  and a three-module declaration change. [Suite tests](../../coffee/driver/tests/test_module_trees.cf)
  and the [stale-row test](../../coffee/driver/tests/test_suite_receipts.cf)
  distinguish invalid declarations from a single damaged row.
  A separate 252-input integer test agreed at both optimization levels
  from source and CFL2. See [IR scheduling](optimizer.md#stop-when-the-inputs-are-stable).
* The final Linux x86-64 compiler reproduced twice at SHA-256
  `a163f133aae7dcaf52f367b3e0cbad8c7b8f45b238beb374992bd25d2c7b7262`.
  The modular build reproduced its own image, then the same whole-program
  image. The [entry-only test](../../coffee/driver/tools/check-import-view.sh)
  projected 1,812 bodies from 155 imports. It compiled one unit and reused
  163. Live and offline provider edits reproduced clean results during
  integration. [Full and incremental timings](performance-paths.md#module-trees)
  show both wins and regressions.
* Integration checks ran 191 cases in each of four static and two sandbox
  configurations under QEMU, plus RV64 and AArch64 compiler sessions,
  source-free links and scalar target checks. Cross-built PE and Mach-O
  images passed host-side link checks. Guest source-free links
  preceded the final lexer changes. The final QEMU
  checks cover compiler sessions and all six 191-case configurations.
  Native Windows and macOS were outside this local run.

## Warm compilation and IR scheduling · 2026-12-15

* Linux x86-64 passed **433 tests** across lexer (11), parser (23),
  sema (7), types (11), own (17), IR (171), linker (37), driver (105),
  Tea (32) and LSP (19). The optimizer program passed at two levels on
  x86-64, AArch64 and RV64. [Timings](performance-paths.md#warm-sessions)
  include a separate fixed-source comparison.
* [Session tests](../../coffee/driver/tools/check-session.sh) exercised
  same-length edits, damaged cache records, failed builds, repair,
  restart, projected imports, declaration changes and diagnostics.
  A separate 25-request run produced 19 expected successes and six
  expected failures with the previous executable preserved. Tea
  completed success, failure and repair in one worker.
* With `SESSION_EDITS=1000` on a two-file fixture, every edited
  executable returned its expected value. 999 builds reused the bound
  prefix. Sampled file descriptor count stayed at four. RSS was 5,528 KiB
  at edit one and 5,988 KiB at every hundred from 200 through 1,000.
  Peak RSS was 6,260 KiB.
* Default and split [module builds](modular-bootstrap.md) reproduced
  their respective binaries from 155 and 162 libraries. With 152
  imports unavailable, the private view projected 1,671 bodies. Lexer
  and parser edits separately compiled one unit and reused 160. Clean
  comparisons and restorations passed with both live and offline sources.
* Six QEMU configurations passed 191 cases each. A guest session
  exposed an unavailable RV64 `renameat` call. After switching to
  `renameat2` with zero flags, both guests reproduced the compiler,
  built and executed a program in a session and hit its cache.
  Linux cross-builds covered PE and Mach-O. This local run used no
  native Windows, macOS or ARM hardware.

| Linux self-build | SHA-256 |
| --- | --- |
| x86-64 | `2a79f5a84375bd522148f87e44f283fd6fd012cd3ad856801846287b3e764919` |
| AArch64 under QEMU | `76d2cebce3e62d45a763f910ed27d6b505fc39c3c8c223bd5ef9d130ef9fbfaf` |
| RV64 under QEMU | `5a5e443021f71e1281255e8661dcc09354cc1742da5f83331dcf1bf427a23337` |

## Component edits and native DLLs · 2026-12-15

Starting from `4bec440`, 20 isolated studies and six additional agents
returned evidence. Two groups found the same CSE opportunity. We merged
one constant-limit check. The [measurements](performance-paths.md#component-edits)
distinguish a fixed input from the larger compiler in the offline exercise.

| Final artifact | SHA-256 |
| --- | --- |
| Full compiler, both generations | `eada5edc13ff9c9cdbc9e9b517e13ce1b6a9b3eaa35ceb1672733f9a1e778212` |
| Modular compiler and relink, 152 libraries | `b073b725ebe209795222dd954112e4424710c84d36a81ae6c43ff92fa62402bf` |
| Split compiler and relink, 157 libraries | `77aeb649b5e1846851be3846f707a44d93ba41b35d591d996e41ae399a20bbb5` |
| AArch64 seed and QEMU rebuild | `3c366eb5099eabeba567c7eeb3b6d00a8e65e2e3e33765c2b844c8cb163a40fc` |
| RV64 cross build and QEMU rebuild | `11ad35ad83f341d2a4b539b45f479a51f675475ee87a1c65ac56c6387d7dcc5f` |

* Both [modular builds](modular-bootstrap.md) relinked with an empty
  executable search path. The ordinary and split graphs matched 2,769
  and 2,801 symbol rows respectively. The owner plan had eight components
  and no cycles. [Fingerprint tests](../../coffee/driver/tools/test_module_graph_fingerprint.cf)
  cover ordering, aliases, repeated imports, sites, signatures and stale keys.
* Removing all 149 imported files left the entry editable. The driver
  projected 1,636 bodies. In separate runs, keeping only the lexer or
  parser package gave the same compiler and changed library as a fresh
  build. [Chained edits](../../coffee/driver/tests/test_component_origins.cf)
  and 22 additional checks cover same-origin edits, rejecting changed
  return origins, diagnostics, conditional selection and repair.
* Across the integration stages 504 distinct Tea test files passed in
  12 packages. The first driver run missed the skipped `main` optimization
  when no projected body remained. The fix restored reuse and the complete
  driver run passed 98 files. After the final two-slot change, 15 relevant
  driver files and all 19 LSP files passed again. Python ran 15 tests and
  Rust ran 13. Lexer fuzzing checked 10,000 inputs. Differential compilation
  used 64 cases, 128 native executions and eight diagnostics.
* The [optimizer checks](../../coffee/driver/tools/check-optimizer.sh)
  ran at `-O0` and `-O1` on x86-64, AArch64 and RV64. The backend gate ran
  six sets of 191 cases, four static and two sandboxed, before the final
  declaration cache split. Strength settings 5 and 7 reached fixed points.
  The final QEMU runs also relinked AArch64 and RV64 distributions with
  no sources and checked guest edits and restoration.
* [Windows DLLs](../../coffee/ld/tests/pe-shared.md) were built from
  source and CFL2 on x64 and ARM64. Wine loaded the x64 pair, called
  exports, checked visibility and reloaded state. The final compiler
  reproduced both DLLs and the test client byte for byte. Wine also ran
  the recursive directory test. Windows ARM64 and macOS tools were
  cross-built. Native Windows, macOS and FreeBSD execution still requires
  host runners. This checkout did not trigger a remote workflow.

## Checked entry builds and module ownership · 2026-12-15

Twenty desktop sessions and six subagents used independent copies of
`ed1addd`. Integration and the [paired measurements](performance-paths.md#interface-edits)
ran in the main checkout on Linux x86-64.

| Final artifact | SHA-256 |
| --- | --- |
| Full compiler, two matching generations | `da61ea555b34e316cf8f0ed0bdd00e6b5b6c44765755cc8ad4367c4ccd41e05c` |
| Modular compiler and source-free relink, 151 libraries | `c70df7ca31beefc975ad3328bd5d82bdd984a0362f5cf064464c87be258bd61a` |
| Split compiler and source-free relink, 156 libraries | `6757bd3715475890f17005db6114d355a2bcf276b9f7bc91b188bfbf8517a112` |
| AArch64 seed | `ce5903790c69caa83952871c5f9df21a437ab6724cefcfa34773dca3add10466` |

* [Bootstrap](../../coffee/driver/tools/modular-bootstrap.sh) compared
  2,733 ordinary symbol edges. The split comparison matched 2,762.
  Both owner plans had eight components, no cycles and 26 edges. The
  [contract tests](../../coffee/driver/tools/test_module_graph_contract.cf)
  cover selection by owner or component and invalid and stale inputs.
* [Offline entry edits](../../coffee/driver/tools/check-import-view.sh)
  removed 148 dependency files from the input tree. With an empty tool
  search path, the edited build projected 1,619 bodies, compiled one unit
  and reused 154. Both the change and restoration matched clean executables.
  [Negative tests](../../coffee/driver/tests/test_import_view.cf) reject
  torn records, damaged libraries, incompatible flags and new imports.
  Two additional harnesses checked 35 artifact and input cases and 15
  warm/clean contract pairs. A joint producer build is still required.
* The union of affected package runs covered 481 test files across 12
  packages. Reused unchanged parser, lexer, type, ownership, IR, standard
  library, Tea and linker results after the final cache and JIT changes.
  Retested the driver and LSP. The JIT churn test detected one retained
  index word per import-free image. After removing that allocation, all
  five embedding tests passed, alongside the other 13 JIT results.
  The host bindings passed 15 Python and 13 Rust tests.
* The [optimizer gate](../../coffee/driver/tools/check-optimizer.sh)
  exercised x86-64, AArch64 and RV64 at levels 0 and 1. Strengths 5 and 7
  reproduced their compiler bytes and ran seven programs per target.
  Differential testing covered 64 cases, 128 executions and eight diagnostics.
  The lexer ran 10,000 generated inputs with seed 20261226.
* QEMU covered six groups of 191 cases, scalar targets, guest self-builds
  and source-free compiler relinks for AArch64 and RV64. Linux-hosted PE
  and Mach-O round trips covered both x86-64 and ARM64. The
  [combined metadata query](../../library/std/file-metadata.md) ran on
  Linux and Win64 under Wine. Cross-built FreeBSD objects, Mach-O programs
  and Windows ARM64 programs still require native execution. The workflow
  includes those checks. No native runner result is claimed here.

## Import plans, package graphs and optimizer handoffs · 2026-12-15

Twenty desktop sessions and six subagents worked from `a0160e8`.
The following results use the integrated sources. The [performance
comparison](performance-paths.md#frontier-edits) holds the compiler input
fixed at the previous revision.

| Artifact | SHA-256 |
| --- | --- |
| Full Linux x86-64 compiler, including rebuild by modular compiler | `f677b96143cf4b221f91d4e91a8819e6cc629c7fd29af4c42423c9febc803283` |
| Modular generations and source-free relink, 150 libraries | `7c3b7b0f87c8d4e1b6f1ad2e870b98cc660f340c583d117ea7bace4ed02afb4a` |
| Function units and source-free relink, 155 libraries | `8cf50ccb9c5a156557502b3ff5ecc9b45d26f92fff48c50beedfe050d2b7cee0` |
| AArch64 seed | `62627a9396fd6089491699cf7534d3ac0a942ac390cac054b1403e1e9fa42ff5` |

* [Bootstrap](../../coffee/driver/tools/modular-bootstrap.sh) verified
  source-free links and 2,702 ordinary symbol edges. The split build
  matched 2,731. Both package plans reported eight components, zero cycles
  and eight batches. Unit cycles and the joint front end remain.
* 451 test files passed across parser, sema, types, own, IR, driver,
  linker, JIT, Tea, LSP and the standard library. Two driver fixtures
  initially expected per-file lookup despite a valid import plan. Both
  passed after adding independent corruption of each layer. The extended
  [plan test](../../coffee/driver/tests/test_import_plan.cf) passed separately.
* Pre-integration driver probes compared 37 warm and clean cases in each
  cache mode and 33 three-way source cases. The harness removed the new
  import timing line when comparing diagnostics. The integrated driver
  passed 64 differential cases in two modes, eight diagnostics and 10,000
  lexer fuzz inputs. Timing parser and cycle witness fixtures also passed.
* [Optimizer checks](../../coffee/driver/tools/check-optimizer.sh) ran
  at O0 and O1. Interaction tests also passed at strengths 5 and 7 on
  x86-64 and under AArch64 and RV64 QEMU. The cross gates ran six
  191-case lanes, plus guest compiler and source-free link checks.
* The C host completed 32 million checked calls across two JIT builds.
  The Python and Rust binding suites passed. [CFL2](cflib.md) coverage
  includes owner selectors, class and factory aliases across suspension,
  a conflicting Tea module name and LSP hover over binary signatures.
* The [timestamp query](../../library/std/file-modified.md) ran on Linux
  x86-64 and under Wine on x86-64. Cross checks built PE and Mach-O
  programs and a FreeBSD object. Native macOS, Windows, FreeBSD and ARM64
  runners were not used locally. Their CI jobs include the new fixture.

The ELF fast path requires a large single literal with proven framing.
PE writes live pools from their source units. The Mach-O importer gained
four libSystem functions. These changes leave general cross-platform
incremental layout replay open.

## Cross-library task frames and optimizer passes · 2026-12-15

Twenty desktop sessions and six agents worked from isolated copies of
`a3a633c`. See the [fixed-input measurements](performance-paths.md#frame-edits)
for the combined compiler and the separate code size experiment.

| Local comparison | SHA-256 |
| --- | --- |
| Two x86-64 generations, seed and whole rebuild by the split compiler | `4cd8968748a8c418c37ce00f22910e9d1a50a57b2d86e104d2b74295c0bb05db` |
| Modular generations and source-free relink, 149 libraries | `849b027b0bf18b53e6bd19ff810da2675cbd813adf515b32e4d6fb3ad9bc6d3c` |
| Split compiler and source-free relink, 154 libraries | `c8976b9b71672c41258a723d2accd10bce5fd514fe7ec73664fe2af238907a10` |
| AArch64 seed | `40e0bde3c6692e42f2015e0b840e1035d3e4be5c9377cf5753002fd214e06674` |

* Both builds restored identical binaries from relocated distributions
  with an empty tool search path. Source and binary graphs agreed on
  2,664 and 2,693 symbol rows respectively. Including cache keys in the
  [schedule](modular-bootstrap.md#planning-an-independent-build) still
  puts all eight packages in one component.
* Across 11 Coffee packages 431 distinct test files passed including
  targeted reruns. An old driver assertion counted duplicate drop sites.
  The [revised test](../../coffee/driver/tests/test_portable_owner_paths.cf)
  checks a single exit, nine and four static free sites, both branches,
  rejection after transfer and layout mismatches. The 17 LSP cases passed
  again after completion started using frame metadata. The bindings
  passed 15 Python and 13 Rust tests.
* [Frame tests](../../coffee/ir/tests/portable/client/frame_client.cf)
  covered two tasks, direct and nested owners, repeated cancellation,
  transfer back to the provider, invalid waits and destruction while
  paused. Warm and fresh images matched after changing and restoring
  the provider. Removing its hook produced parse error 17 at all three
  affected sites. Valgrind reported zero errors at both optimization
  levels on x86-64. It cannot account for Coffee's private allocator.
* [Joint tests](../../coffee/driver/tools/check-optimizer.sh) ran at
  `-O0` and `-O1` on Linux x86-64 and on AArch64 and RV64 under QEMU.
  Strengths 5 and 7 each reached a compiler fixed point and ran four
  joint fixtures on all three architectures. Differential seed
  `20261224` passed 64 cases, 128 executions and eight diagnostics.
  Six target and sandbox configurations each passed 191 cases. Both
  guests selected their JIT target, linked a source-free distribution
  and replayed a same-length string edit and its reversal.
* Win64 [Tea](../../coffee/tea/README.md#update-a-portable-library-offline)
  under Wine preserved the manifest and lock on a pin mismatch and
  accepted the correct digest. [File copying](../../library/std/tests/test_copy_file.cf)
  passed under Wine and on Linux. Cross-builds covered compiler and LSP
  objects for both Mac CPUs and Windows ARM64, Tea on Windows ARM64,
  and file-copy artifacts for both
  Mac CPUs, FreeBSD x86-64 and Windows ARM64. No native Mac, Windows or
  FreeBSD runner was used in this round. Dynamic providers with live
  portable owners are still unsupported.

## Portable release bindings and optimizer integration · 2026-12-15

Twenty isolated desktop work sessions and six agents used `1e07f45`.
Integration checked the combined tree separately. The [edit measurements](performance-paths.md#release-edits)
compare compilers on a fixed input. The table identifies the integrated builds.

| Comparison | SHA-256 |
| --- | --- |
| Two whole generations, x86-64 seed and whole compiler from the split development build | `46065fcc4250202f7cf0e693a8dfec732f3952257b6f3580ee7938325759f73e` |
| Two modular generations and source-free link, 149 libraries | `68f9dc1e328dfb7b26e664a80bb55e35277200394c790758f7b8d3190ea48e73` |
| Five split entry functions and relocated link, 154 libraries | `194d7f917a98db554d05ea7d371a83d82280c97af3c81f4518499bc1efb48367` |
| AArch64 seed | `d6f511d71ab42bd833a131c5f7ad6bf52da31411740d6626581ce19ea29fd923` |

* The [graph check](../../coffee/driver/tools/module_graph_distribution.md#comparing-split-builds)
  compared 2,657 regular and 2,686 split symbol rows with the source-free
  distributions. Both development caches hit on the second run. Clean
  rebuilds of the compiler at strengths 5 and 7 reproduced themselves.
* Across 11 packages, 412 distinct test files passed. IR 127, driver 84,
  standard library 60, linker 30, Tea 28, parser 19, JIT 17, LSP 16,
  ownership 13, types 11 and sema 7. The driver initially passed 83.
  Its old alias test required a discarded token stream. The revised check
  compares all five token columns to a fresh scan and passed separately.
  After JIT name lookup changed, six embedding tests passed again. The
  new prefix test initially expected a callback mode for an arithmetic
  leaf. It passed separately with the correct pure mode. Binding checks
  ran 15 Python and 13 Rust tests. Empty test targets are excluded.
* Differential seed `20261223` covered 64 cases, 128 executions and eight
  diagnostics. Six target/mode combinations passed 191 cases each.
  QEMU ran source-free links, revisions, restores and automatic JIT target
  selection on AArch64 and RV64. It also ran the new async handler and
  file size tests. [Joint gates](../../coffee/driver/tools/check-optimizer.sh)
  passed on both guests and x86-64 at `-O0` and `-O1`. Valgrind reported
  zero errors on both release clients and the handler case. Its heap counts
  do not track Coffee's private allocator.
* [Static release tests](../../coffee/ir/tests/portable-drop-plan.md)
  check parent-before-child order, take, forward, caught errors, signature
  mismatches, invalid wire data and a changed selector with a warm cache.
  A PE link initially failed on the host symbol. Marking validated client
  hooks before export selection fixed it. Wine x86-64 returned 42 for
  nested cleanup, 8 for a callee-only binding and 0 for file size. Final
  PE outputs matched those three images byte for byte. Both Mac targets,
  Windows ARM64 and FreeBSD were cross-built. Their native CI jobs have
  not run for these changes.

### Scoped measurements

* The [embedded benchmark](../../coffee/jit/tools/bench-embed.sh) compared
  two versions of the same new managed graph traversal on Linux x86-64.
  Pin one client to CPU 7 and alternate old, new, new, old. Each process
  checks one million results. Over 20 batches of 100,000 calls per version,
  comparing names in place reduced the median batch average from 0.994
  to 0.465 µs per three-module call and from 0.312 to 0.221 µs for a
  direct entry. These single-thread measurements exclude load and startup.
  [Owner tests](../../coffee/jit/tests/embed_owner.c) separately checked
  concurrent readers, transitive replacement and deferred reclamation.
* In a separate LSP comparison on 117 unopened files, all 99 paired
  responses matched byte for byte. Median workspace-symbol latency was
  30.69 → 11.26 ms after changing filters and 30.45 → 11.01 ms after
  one same-size edit. First queries rose from 31.07 to 33.12 ms across
  three pairs. File discovery and content validation still run.
* An isolated Tea test padded a two-provider deployment's client ELF to
  4 MiB. Across five ordered pairs, offline verification took 176.22 →
  116.85 ms and median peak RSS fell from 38,528 to 6,016 KiB. The verifier
  now reads the original bytes. The 32 MiB total and digest checks remain.

## Entry functions, mixed fields and lifetimes · 2026-12-15

Linux x86-64 fixed points and source-free comparisons passed. The
[toolchain measurements](performance-paths.md#entry-functions) use a
frozen input. The following digests identify builds of the new sources.

| Check | SHA-256 |
| --- | --- |
| Two whole generations, refreshed x86-64 seed and whole build from split compiler | `75e11b0782e83e7f443e69dcb60f1e0a25ef9aea214a576f372f1ca864393e07` |
| Two modular generations and relocated link | `e06eed0277418584dc2d150481dcdd330d303e7214e782a6395b278c66d036a5` |
| Five split functions, original and source-free link | `d6705aca717e5ee887a2ae9260180f874dbb8712767f29ac21fec889cc13390b` |

All 149 default libraries, manifests and 2,642 non-runtime symbol rows
agreed. All eight package layers stayed acyclic across the four graphs.
Repeated stage-zero builds reused 148 ordinary units or 153 split units.
The [split test](../../coffee/driver/tests/test_function_units.cf)
also passed after adding damaged-library and interpolation checks.

- Tea ran 377 test files with zero failures. Counts by package were
  driver 78, IR 120, parser 19, ownership 12, linker 30, JIT 17,
  Tea 28, LSP 15 and standard library 58.
- Differential testing ran 64 cases, 128 native executions and eight
  diagnostics. The [optimizer matrix](../../coffee/driver/tools/check-optimizer.sh)
  tested both signed and unsigned clients at two optimization levels on
  x86-64 and under AArch64 and RV64 QEMU. Six cross configurations passed
  191 cases each. Two compiler generations also matched at each of
  `--strength=5` and `--strength=7`. Both resulting compilers built and
  ran the joint pipeline and ownership fixtures on all three targets.
  The two guest compilers relinked source-free distributions,
  edited strings and restored their original output.
- The [host module fixture](../../coffee/driver/tools/host-module-checks.sh)
  rebuilt one split definition and reused two for PE and Mach-O on both
  x86-64 and ARM64. Fresh links from those distributions matched the
  producer images. The callback fixture generated both Mach-O images.
- Wine x86-64 ran the unsigned client (exit 42). A directory could replace
  a file when the Windows adapter always requested replacement. Restricting
  that flag to files fixed exit 7. Two successive runs of the Unicode
  [rename test](../../library/std/tests/test_rename_path.cf) passed.
  Linux x86-64 and the two Linux QEMU targets passed as well.
- [Managed JIT leases](../../coffee/jit/tests/leases/host.cf) ran against
  both static and shared Linux libraries. Tests covered retired importers,
  overlapping calls, replacement and fallback to exclusive execution.
  [Async resources](../../library/std/tests/test_async_group_resources.cf)
  covered success, error and cancellation. LSP alternating targets reused
  three unchanged importers on the third search. Tea packed, unpacked and
  verified a Linux deployment and executed the restored application.
- Coverage here stops at cross-building Windows ARM64, macOS and FreeBSD.
  The CI workflow includes native checks. No remote result is implied.

## Modular stage zero and optimizer handoffs · 2026-12-15

The [normal build](../../coffee/driver/tools/build-from-seed.sh) now runs
the compiler built from runtime CFL2 units. On Linux x86-64 the two final
whole-program generations and the refreshed seed matched
`7b55cd7b9b5b491b6cb76c3f90e813a42f871e81a72bbc3b68620d2586a4c80b`.
The modular image, relocated source-free link and next modular generation
matched `8dffcbce992cdc476dfb6e08499b2e51c36a0928f0c51e3dda51665f5883d96d`.
All 149 members, both manifests and 2,638 source-to-source symbol edges
matched. All eight package layers were acyclic for imports, objects, live
symbols and code. A repeated development build reused 148 compilation
units. Editing only the jump threading pass rebuilt one and reused 147.

- [Graph lifetime](../../coffee/ir/tests/test_opt_dom.cf) covers an equal-size
  redirect and a new preheader. A first prototype tried to inspect a vacant
  slot and crashed during self-compilation. The optimizer now unconditionally
  initializes the first graph round. A [second regression](../../coffee/ir/tests/test_opt_graph_orders.cf)
  reproduced an extension that changed a successor on a rejected redirect
  (exit 6). Checking external uses before extending the block fixed it (exit 0).
- The [joint matrix](../../coffee/driver/tools/check-optimizer.sh) ran
  `-O0` and `-O1` on Linux x86-64 and QEMU AArch64 and RV64. Signed
  fields, a borrowed private generic instance and owner transfer coexist in
  one library. Each client returned 42. Each pipeline and machine-specific
  test returned zero. Both guest compilers reproduced themselves and
  relinked their own source-free distributions. The differential run
  (seed 20261222) covered 64 programs, 128 executions and eight diagnostics.
- Integration ran 357 test files with no failures across IR (112),
  driver (72), linker (28), ownership (11), parser (18), LSP (15),
  Tea (28), JIT (17) and standard library (56). These counts span
  revisions. After the path and redirect fixes, four affected driver and
  eight IR tests ran again, along with the final self-builds, profile
  checks, differential and joint matrix. The earlier cross run passed
  six sets of 191 cases, including two sandbox sets.
- The [driver byte test](../../coffee/driver/tests/test_cache_bytes.cf)
  distinguishes two UTF-8 names of the same byte length. An on-disk copy
  with spaces and Chinese characters in the source path built twice,
  hit the manifest, relinked without sources and ran a second program
  with a UTF-8 name and cache directory (exit 42).
- The [shared ELF check](../../coffee/ld/tests/shared_panic/README.md)
  validated hash chains for three targets and ran a Linux x86-64 host.
  Wine executed x64 PE source-free linking, cache recovery, an absent
  library rejection, a signed-layout client and directory removal. PE
  and Mach-O images linked on both CPUs in the host checks. These runs
  preceded the last driver and optimizer fixes. Windows ARM64 compiler,
  Tea and LSP and the macOS compiler and LSP were cross-built as objects.
  Native macOS, Windows and FreeBSD execution remains unverified locally.
- The [JIT test](../../coffee/jit/tests/test_embed_churn.cf) retained a
  callable importer during 320 replacements. The sampled export-table
  peak fell from 190,624 to 13,464 bytes after warmup. This excludes RSS
  and mapped code. [Reference queries](../../coffee/lsp/tests/test_workspace_index.cf)
  reused three unchanged disk candidates and rescanned one after a change.
  Renames still validate the complete snapshot.

See [costs and limits](performance-paths.md), [the modular gate](modular-bootstrap.md)
and [the remaining work](roadmap.md).

## PE, Mach-O and ELF module sets · 2026-12-15

The integrated Linux x86-64 compiler (`a8d390037ad5`) reached a fixed
point. [Modular bootstrap](../../coffee/driver/tools/modular-bootstrap.sh)
produced 149 libraries and a manifest. The direct build, relocated link
and next generation matched (`7d5e2411b4a4`). The modular compiler
reproduced the whole-program compiler. Both graph views yielded 2,627
non-runtime symbol rows. Eight compiler packages remained acyclic under
each of the four edge selections.

* [Cross bootstrap](../../coffee/driver/tools/cross-modular-bootstrap.sh)
  reproduced AArch64 and RV64 Linux images under QEMU. Both guest
  compilers replayed an equal-length string edit and its reversal.
  Both results matched uncached links and returned the expected values.
  Six static or sandbox configurations passed 191 cases each. Differential
  checks with seed `20261219` passed 64 cases, 128 native runs and eight
  diagnostic checks. The profile and module graph checks passed.
* [Host modules](../../coffee/driver/tools/host-module-checks.sh) compared
  PE and Mach-O, each on x86-64 and AArch64, from Linux. All four rebuilt
  byte-identical images after removing producer paths. Warm manifests,
  image restoration, a one-object refresh, wrong targets and missing
  libraries were checked. Wine ran the Windows x64 compiler with a
  Unicode work path, moved sources, a missing library and a restored
  application returning 42. The Mac and Windows ARM64 compiler objects
  were cross-built. The native runner steps still need execution.
* [Mixed byte records](../../coffee/driver/tests/portable/octets.cf)
  ran with Linux static and shared clients, QEMU AArch64 and RV64,
  and Wine x64. Valgrind reported no errors for the x64 shared client
  or the [libc string client](../../coffee/ld/tests/shared_cstr/README.md).
  [Directory creation](../../library/std/create-dir.md) ran on Linux,
  QEMU and Wine. FreeBSD coverage here stops at object generation.
* [Restoration](../../coffee/driver/tests/test_restore.cf) failed with
  the baseline driver and passed with both integrated cache modes.
  The previous detached-body test required a stack slot for another
  function's borrow. It now requires both address paths to exclude that
  site. An independent [interpolation test](../../coffee/ir/tests/test_addr_handoff.cf)
  exercises a real borrow with a token past EOF. See the
  [paired results](performance-paths.md) for the full compiler input.
* The 65-module Linux JIT fixture retained 7,704 bytes of per-module
  name and index capacity, down from 440,152. This excludes code pages,
  allocator overhead and the context-wide table. Retired modules keep
  their imports and executable memory until release. The
  [churn test](../../coffee/jit/tests/test_embed_churn.cf) exercises
  publication, retained generations and pinned calls.

Local package coverage across integration and targeted reruns reached
341 distinct test files. The final compiler covered driver (70), IR
(102, including the corrected detached-body assertion) and linker (26).
The integration run also covered parser (17), ownership (11), LSP (15),
standard library (55), JIT (17) and Tea (28). Selected async, filesystem,
JIT and shared-library tests ran again with the final compiler.
Real macOS, Windows and FreeBSD execution is outside this local result.

## Source-free bootstraps and mixed layouts · 2026-12-15

The [bootstrap gate](../../coffee/driver/tools/modular-bootstrap.sh)
compared 149 Linux x86-64 libraries and their manifest between generations.
The direct modular build, the link after moving just the distribution and
the second generation had SHA-256 prefix `d9d2c2e6cac3`. The modular
compiler reproduced the single-object compiler (`2af93e1e0f1a`).
The two [graphs](../../coffee/driver/tools/module_graph_distribution.md)
had identical 2,602 cross-unit symbol rows after excluding the runtime.
All eight compiler packages were acyclic for import, object, live and
code edges. The unchanged source build took the validated manifest path.

* [Cross bootstrap](../../coffee/driver/tools/cross-modular-bootstrap.sh)
  matched the host and guest links on Linux AArch64 and RV64 under QEMU.
  Wrong targets and missing members failed. Both guests reproduced their
  own whole compiler. Six static and sandbox configurations passed 191
  cases each. Differential testing used seed 20261217, 64 cases, 128
  native runs and eight rejection diagnostics.
* The [seven-pair study](performance-paths.md) and the independent
  [modular runner](../../coffee/driver/tools/measure_modules.md) checked
  edit, restore and executable equality. The latter ran one pair,
  including cold source-free links and native image hits. Tests damage
  objects, keys, libraries, manifests and executable images. An unchanged
  build can intentionally bypass replay. The multi-edit test now removes
  the build manifest before checking the linker underneath it.
* [Mixed boolean fields](../../coffee/driver/tests/portable/switches.cf)
  returned 42 with both optimization levels and through a Linux shared
  library. Read-only mutation failed with E303. Valgrind reported zero
  errors and zero bytes retained at exit for both the shared class client
  and [string operations](../../coffee/ld/tests/shared_strings/run.sh).
  QEMU AArch64 and RV64 and Wine x86-64 passed the class client and
  [Unicode file removal](../../library/std/tests/test_remove_file.cf).
  The macOS and Windows ARM64 images and FreeBSD removal object were
  cross-built locally. Native execution belongs to the CI jobs.
* Local coverage comprised 327 distinct test files across driver (67),
  IR (97), linker (26), parser (17), ownership (10), JIT (16), Tea (27),
  LSP (14) and std (53). One driver assertion originally expected a
  linker visit on an unchanged input. It passed after the fixture change
  above. The final object-validation change passed a 21-file driver
  rerun. The counts exclude retries and standalone harnesses.
* Regression checks include [nested mutable receivers](../../coffee/own/tests/test_nested_paths.cf),
  [fixed arrays in suspended owners](../../library/std/tests/test_async_array_fields.cf),
  [concurrent JIT retirement](../../coffee/jit/tests/test_embed_swap.cf),
  [deployment manifests](../../coffee/tea/tests/test_deploy.cf),
  [workspace symbols](../../coffee/lsp/tests/test_workspace_folders.cf)
  and [imported class completion](../../coffee/lsp/tests/test_cflib.cf).
  The JIT tests exercise existing lifetime rules with static and shared
  C hosts. They do not establish a bound on long-running process memory.

## Optimizer scheduling and backend checks · 2026-12-15

The [optimizer study](optimizer.md) lists the twenty experiments, the
rejected variants and the fixed-input timing protocol. The two builds
below differ in the x86-64 selection rule for 8-bit and 16-bit masks.

- The integrated candidate passed 95 IR, 66 driver, 16 JIT and 51 standard
  library test files on Linux x86-64. This includes the
  [272 block orders and parallel edges](../../coffee/ir/tests/test_opt_graph_orders.cf),
  [cleanup counterexample](../../coffee/ir/tests/test_opt_cleanup.cf)
  and [clone barriers](../../coffee/ir/tests/test_opt_ownership.cf).
  The six cross suites each passed 191 cases. The x86-64 freestanding
  smoke test printed `CF42` and exited 85 under QEMU.
- The [destructor trace](../../coffee/ir/tests/test_opt_interleave.cf)
  and [integer boundaries](../../coffee/ir/tests/test_native_integer_patterns.cf)
  ran at `-O0` and default on Linux x86-64, under QEMU on AArch64,
  RV64, RVA22 and RVA23, and under Wine on x86-64 Windows. After the
  mask rule changed, both x86-64 Linux modes ran again. Three Win64
  images matched their tested bytes and the remaining image passed
  again under Wine. Native Windows and Mac results belong to CI.
- On the final build, nine targeted IR tests passed, including
  [fixed register homes](../../coffee/ir/tests/test_x86_binops.cf).
  The eleven benchmark outputs passed their oracles and the final
  executables matched the pre-optimizer baseline. The differential runner
  used seeds 20261212 and 20261215 on the candidate and final build
  respectively, with 64 cases, 128 runs and eight diagnostics per seed.
- The final x86-64 generations two and three matched (`bcaa0de032d1`).
  Both compressed seeds matched their build outputs. The AArch64 and
  RV64 self-compiles and guest-to-x86-64 object and shared library
  comparisons passed again. The [modular build](modular-bootstrap.md)
  reproduced its 149 libraries and manifest, both generations and the
  source-free image (`4a8092986652`). That compiler regenerated the
  full compiler byte for byte.

## Bounded reads, fixed arrays and slot digests · 2026-12-15

The next Linux build (`16c29b13195e`) reproduced both seeds, the native
profile and the whole-program compiler from 149 libraries. Both modular
generations and the source-free link matched (`2125e01cef69`).
The [hash tests](../../coffee/driver/tests/test_cache_bytes.cf) compare
odd chunk sizes, empty input, truncation boundaries and generated slot
bytes with independent hashes. All eleven selected driver cases passed.

The [borrowed descriptor reproducer](../../coffee/ir/tests/test_bufptr.cf)
previously produced two IR verifier errors. Both optimization levels
now compile and run. Six selected IR tests, 17 parser tests and 51 std
tests passed. Two leak checks and five loopback tests needed a host run.
Valgrind found no errors in the extended async buffer, limited read and
radix cases (408, 148 and 4 allocations, all released). Wine ran those
three Win64 cases successfully after the directory test distinguished
CRT open errors from POSIX read errors. QEMU cross gates, the x86 boot
test, portable object checks, CFL2 integration and 32 differential cases
passed. Native hosts remain separate CI jobs.

## Nested ownership and source replay · 2026-12-15

The [paired build report](performance-paths.md) identifies both compilers
and the fixed input. Local Linux x86-64 coverage included these checks.

- Ordinary gen1 and gen2 matched. Both compressed seeds matched generated
  binaries. The native-only profile also reproduced itself. A source-free
  link with no tools on PATH used 149 libraries and a manifest.
  It matched both modular generations (`673419084f42`). The resulting
  compiler reproduced the whole-program compiler (`06ca2408854f`).
- The driver passed 66 test files, including the regression for
  [two hosted syscall users](../../coffee/driver/tests/test_dynamic_nocc.cf).
  Before that fix, the host linker could not resolve `cf_syscall` in
  `test_modules_from`. The earlier integrated pass covered IR (92),
  parser (17), linker (25), Tea (27), LSP (14), JIT (16) and std (49).
  Five affected IR cases were repeated after the link fix. Binding tests
  covered 15 Python and 13 Rust cases. Differential checks ran 32 cases
  at two optimization levels plus eight diagnostic cases.
- The [parcel library](../../coffee/driver/tests/portable/parcels.cf)
  returned 42 at both optimization levels. The checker rejected a moved
  argument and a write through a read-only path. Valgrind reported 335
  allocations, 335 frees and zero errors on the optimized
  [async buffer fixture](../../library/std/tests/test_async_buffer_lifetime.cf).
- QEMU ran 191 cases in each of four static Linux and two sandbox
  configurations. AArch64 and RV64 self-compiles passed. The x86-64
  freestanding test printed `CF42` and exited 85. The object checks
  covered macOS, Windows ARM64, FreeBSD and freestanding targets.
  Local Wine checks covered the x86-64 multi-object PE, nested owners
  and path queries. Native platform jobs have separate CI results.

These checks cover a jointly typed compiler. Independent package interfaces,
arbitrary destructor imports and portable isolation remain open.

## Portable class owners and modular replay · 2026-12-14

The integrated Linux x86-64 build used `27467e3` as its starting point.
[Timing and size data](../explanation/performance.md#class-measurements)
include the full compiler's SHA-256. Local gates covered the following.

- The two ordinary generations matched each other. Both compressed seeds
  matched their generated executables. Full and native-only profiles
  reproduced themselves. A [source-free build](modular-bootstrap.md)
  with no commands on PATH reproduced both modular generations, their
  148 libraries, manifest and the ordinary compiler. All four dependency
  graphs covered eight layers with no cycles between layers.
- [Multi-object replay](../../coffee/driver/tests/test_unit_relink_many.md)
  checked two and three changes, full-link byte equality, late fallback,
  damaged slots and short writes. [Class ABI checks](../../coffee/ir/tests/test_portable_records.cf)
  covered read, update, transfer, the eighth parameter, mixed views, invalid
  layouts and modified directory entries with recomputed checksums.
- [Static and shared clients](../../coffee/driver/tools/check-cflib.sh)
  returned 42. Valgrind checked both shared ownership examples. QEMU ran
  the static class client on AArch64 and RV64. Wine ran the Win64 compiler,
  produced the same class library bytes and ran its client after the binary
  library was moved away. [Tea host checks](../../coffee/tea/tests/check-host-cflib.sh)
  passed under Wine, including the same-name sidecar case.
- 283 test programs passed across driver (64), IR (90), linker (24),
  parser (16), sema (7), types (11), ownership (9), JIT (16), LSP (14),
  Tea (26) and the selected async standard-library tests (6). The ownership
  corpus passed 143 compiler entries and 46 standard-library entries.
  Differential testing ran 32 cases in two modes and checked 8 diagnostics.
  Python and Rust binding tests passed 15 and 13 cases respectively.
- Six cross-target suites exercised 191 cases apiece. AArch64 and RV64
  guest compilers regenerated x86-64 objects and shared libraries.
  The Windows x86-64 SDK packaged successfully. The portable build emitted
  Mac and Windows ARM64 threaded JIT objects. Linux ran concurrent calls,
  replacement, busy close, draining, worker failure recovery and Darwin
  mapping doubles. These are trusted hosts. The subprocess API requires
  a single-threaded caller and supplies no cross-platform sandbox.
- Both Mach-O client bind tables contained `_malloc`, `_memcpy` and `_free`.
  The separate output probe bound `_puts` and `_strlen`. CI verifies ad hoc
  signatures, stdout and exit status on both Macs, and runs the ARM64 PE
  client on Windows. Cross-linking alone does not establish native execution.
## Windows ARM64 DLL exit status · 2026-12-14

The [Windows job](https://github.com/nostalgiatan/coffee/actions/runs/49323539385/job/151773954163)
observed exit code 0 instead of 42 in the DLL caller. The three COFF inputs
from `90e7990` and `208ede2` compared byte for byte locally. The old test
returned directly from a raw PE entry without a CRT. The observed zero
alone cannot identify why the runner reported that value.

The [caller](../../coffee/driver/tests/portable/check.cf) now calls
`ExitProcess` with the DLL result after the signed and wide integer checks.
LLD builds a single-entry import library without an SDK. Local inspection
confirmed imports of `score` and `ExitProcess`. The native job still requires
42. Separate steps also run the built-in PE clients and native tools even
when the DLL probe fails.
## Portable ownership and modular replay · 2026-12-14

The [previous matrix](https://github.com/nostalgiatan/coffee/actions/runs/49315668218)
finished with ten successful jobs. The following checks cover the subsequent
changes locally. Native CI results are attached to the matching commit.

- The [modular gate](../../coffee/driver/tools/modular-bootstrap.sh) compared
  two generations, a link from the relocated manifest and 147 CFL2 units,
  then the whole-program compiler. The modular executables share SHA-256
  `e9937b5ab5a129f776a1832e3366af93cb8b611c166e8899af4c0d73e9db6aa6`.
  All four graph views have eight components with no cross-layer cycle.
  [Measurements](../explanation/performance.md#transfer-measurements)
  distinguish editing, restoring an output and building from scratch.
- All 63 driver tests passed, including GDB and sampling on a host allowing
  process tracing. The differential runner checked 32 cases in two modes
  and eight diagnostics. The cross gate ran six sets of 191 cases,
  two guest self-builds and the three scalar targets.
- [String transfer](../../coffee/driver/tests/portable/owned.cf) returned
  42 with static and shared linking on x86-64 and under AArch64 and RV64
  QEMU. Valgrind saw three allocations and three releases in the x86-64
  shared client. Borrowed transfers and use after transfer reported E302.
  A pointer in place of an owner reported E100.
- The Linux suites passed 26 Tea, 13 LSP and 16 JIT tests. Python passed
  15 binding tests and Rust passed 13. The [scheduler](../../library/std/tests/task_subtrees.md)
  covers 1,024 nested tasks. Its socket-dependent companion ran separately.
- The [portable gate](../../coffee/driver/tools/portable-checks.sh) built
  PE and Mach-O clients that update a global before calling a CFL2 export.
  The native jobs run those images and exercise string cleanup and LSP
  requests on their respective hosts.
## Target alignment after cross compilation · 2026-12-14

The [first native AArch64 job](https://github.com/nostalgiatan/coffee/actions/runs/49314983387/job/151742417644)
passed the modular bootstrap, then rejected the x86-64 PIC object in
the shared-library test. The host's four-byte minimum survived a target
change. QEMU reproduced the failure. The x86-64 section header specified
four bytes instead of one. The target selector now recomputes the default
and preserves explicit `--align`.

The [cross gate](../../coffee/driver/tools/cross-gates.sh) compares x86-64
objects and DSOs from both guest compilers against native output with
default and explicit alignment. All eight comparisons passed locally.
An AArch64 guest also built and ran the native shared-library client.
Target selection and JIT configuration tests passed. The full compiler
(1,789,040 bytes) and native-only build (1,510,696 bytes) reached fixed
points. The 147-library bootstrap reproduced the full compiler, SHA-256
`c460d5895c2506bf386eca8ac583ef18594b42b544f84493d1b5e2f44e646977`.
Performance measurements below refer to the earlier `846a308` build.
## Integrated modular compiler and libraries · 2026-12-14

- The [bootstrap](modular-bootstrap.md) compared both modular generations,
  the relocated source-free executable and every library. The ordinary
  compiler reproduced the seed. Full and native-only builds reached their
  respective fixed points. See [timings and sizes](../explanation/performance.md#modular-measurements).
- The [graph](../../coffee/driver/tools/module_graph.md) found eight packages
  and zero cyclic package groups for imports, object references, live
  references and code. Every global had storage in its declaring unit.
  The reference and invalidation graphs each still have a cyclic group.
- Linux tests covered 25 driver files, 23 linker files, 11 IR files plus
  sanitizer checks for async owners, three async parser files, 25 Tea files,
  12 LSP files, 14 library files, four JIT files and both rule-service tests.
  The final binding suite reported 15 Python and 13 Rust tests. The address
  and async owner tests needed an environment where LeakSanitizer can start.
  The loopback tests needed local socket access. A repeated process ID
  initially collided with a previous headers fixture. The test now chooses
  a fresh path and passed on retry.
- The corpus checked 141 entries. Differential checks ran 32 cases twice
  and eight diagnostic checks. Lexer fuzzing made 10,000 comparisons.
- QEMU checked six sets of 191 native and sandbox cases and both AArch64
  and RV64 compiler fixed points. The [dynamic ELF check](../../coffee/driver/tests/dynamic_elf/README.md)
  ran both guest loaders against their glibc, libm and a Coffee shared
  library. It checked startup arguments, output, function slots, globals
  and copy relocations. The test uses guest libc packages only for validation.
- Local cross-builds produced the Win64 SDK, the Windows ARM64 and macOS
  tools and a FreeBSD file test object. Native execution is a separate CI
  step. No power-loss, arbitrary cross-library owner transfer or multi-thread
  coroutine scheduling guarantee follows from these checks.
## Modular bootstrap · 2026-12-14

Starting from `2c5113f`, the [Linux bootstrap gate](../../coffee/driver/tools/modular-bootstrap.sh)
compared the first modular compiler, a link from a relocated directory
containing only the manifest and 146 CFL2 libraries, and the next modular
generation. All three were identical. The modular compiler reproduced the
ordinary seed. This count is specific to the initial compiler graph.

Changing the driver's usage exit from 2 to 3 rebuilt one unit and reused
144. The incremental linker replayed one object and its output matched a
fresh link from the updated libraries. The two-source test with a borrowed
class argument returned 42 on QEMU AArch64 and RV64. Both refused an
x86-64 link request using the same manifest. See the [scope and
reproduction commands](modular-bootstrap.md).

## Tea guest selection and tool synchronization · 2026-12-14

The [Linux detection follow-up at `00e1fae`](https://github.com/nostalgiatan/coffee/actions/runs/49299256615)
passed all ten jobs. The remaining mismatch occurred before JIT startup.
With a runner and no target, Tea could compile a host-specific branch
and cache it for a guest. [Tea](../../coffee/tea/src/cmd_jit.cf) now
[reads the guest ELF header](../../coffee/driver/src/elf_target.cf) before
building its cache key. `--no-run` never needs to launch a target process.

- The [cross gate](../../coffee/driver/tools/cross-gates.sh) guest section
  passed locally on Linux x86-64. The same `when target.arch` project
  returned 42 under RV64 and 41 under AArch64. Both QEMU guests ran 191
  sandbox cases each without an explicit JIT target or base-mode flag.
  Changing a symlink at the same path produced the same pair of results.
- [Tea's JIT test](../../coffee/tea/tests/test_jit.cf), the RV64 JIT test,
  both guest sandbox suites and the [binary library checks](../../coffee/driver/tools/check-cflib.sh)
  passed. A short header, seven malformed or unsupported ELF fields and
  a conflicting runtime target all returned 2. A wrapper requires an
  explicit target if Tea cannot inspect the guest executable.
- Both comparison harnesses returned failure on an empty selection.
  The shell comparison also rejected a deliberately different result.
  The seed build reproduced the compiler, LSP and profiler byte for byte.
  The newly built Tea and JIT matched the tools used for the tests.

Run `coffee/driver/tools/build-from-seed.sh target/bin` and
`coffee/driver/tools/cross-gates.sh target/bin target/cross` with the
[required emulators](../../coffee/ir/tools/cross_cases.md). This tests
Linux guest executables. The Windows and macOS embedding APIs have
separate platform checks.

## Linux runtime architecture detection · 2026-12-14

The [initial CFL2 CI run](https://github.com/nostalgiatan/coffee/actions/runs/49297504429)
passed all ten jobs. A follow-up QEMU test exposed two gaps. The standalone
JIT defaulted to x86-64 even when running as an AArch64 or RV64 executable.
Linux runtime modules could also contain syscall numbers for another CPU.
[The CLI](../../coffee/jit/src/main.cf) now shares the running executable
detector with workers and embedded hosts. Runtime records retain a CPU
constraint when their functions reference `cf_syscall`.

On Linux x86-64 and under QEMU AArch64 and RV64, a callback-field switch
with an exclusive integer borrow and an owned string returned 42 at `-O0`
and `-O1`. All 18 runs across automatic selection, explicit matching target
and sandbox passed. Six mismatched inputs failed before code generation.
Four further guest tests exercised the automatic sandbox mode twice each
with a cache. The [ARM64](../../coffee/jit/tests/test_sandbox_a64.cf) and
[RV64](../../coffee/jit/tests/test_jit_rv.cf) suites omit the CPU flag.
The console path still needs a readable command line. The fallback for a
missing ELF header is tested independently.

The updated x86-64 compiler reproduced its own bytes with SHA-256
`19ba57a0455f2c24ad578e0cf2b07948464be8427cbad86c958bb5c4952f6d75`.
Both guest compilers reproduced themselves. Native profile and library
checks, seven affected JIT suites, the loopback service and both language
bindings passed after the detector change.

<a id="cfl2"></a>

## CFL2 libraries and module lifetime · 2026-12-14

- [Format](../reference/ir-object.md) and [measurements](../explanation/performance.md#cfl2).
  The x86-64 compiler reproduced itself in generations 1 and 2 with SHA-256
  `939c9d693ccd004c606772255d78c700f45deb432ddc924d64e011c4151f790c`.
  The AArch64 and RV64 compilers reached fixed points under QEMU. The six
  static and sandbox target runs each passed 191 cases.
- The [binary consumer test](../../coffee/driver/tools/check-cflib.sh)
  checked identical portable bytes and matching native objects for five
  targets, selective linking, cache repair, shared output and a JIT call.
  A client using `bool` and integer borrows returned 42. Overlapping
  borrows produced E401 in both the compiler and the LSP.
- Ten affected packages passed 234 test files on Linux x86-64. This total
  includes the JIT host rerun. Its first run depended on an unused runtime
  helper. The fixture now references the helper explicitly. The [swap
  test](../../coffee/jit/tests/embed_swap.c) ran against static and shared
  hosts. Python passed 13 tests and Rust passed 11, including reclamation
  on success and preservation after failure. Both native JIT benchmark
  scripts also completed.
- Compiler and standard library corpora passed 137 and 39 entries.
  Differential testing passed 32 cases, 64 executions and eight diagnostics.
  Wasm, target object checks, profile checks, the README example, Coffee
  formatting and Windows x86-64 cross-builds of the compiler, Tea and LSP
  passed. Cross-built binaries alone do not demonstrate native execution.

Measurements below use the formats and tool revisions named in each entry.

<a id="portable-ir"></a>

## Indexed libraries and task ownership · 2026-12-14

- [Reproduce the integration checks](../../coffee/driver/tools/check-cflib.sh)
  with the built tool directory and a scratch directory on Linux x86-64.
  The two-function example occupied 209 bytes at `-O0`. Five targets
  produced identical library bytes and target-specific native objects.
  Direct, Tea and shared clients returned 42. The JIT worker returned 40.
  Changing roots selected 2/3 then 1/3 functions. Rebuilding hit the native
  cache, truncating the object forced regeneration and changing only the
  library body changed the result. The [IR test](../../coffee/ir/tests/test_portable_ir.cf)
  also distinguishes an unread bad body from an invalid index.
- The same library fed static clients on Linux x86-64 and under QEMU
  AArch64 and RV64. The [portable matrix](../../coffee/driver/tools/portable-checks.sh)
  now generates each target's helper from one library. Local cross builds
  cover both Macs, Windows ARM64, FreeBSD and freestanding objects.
- [Two JIT owners](../../coffee/jit/tests/isolated/task_module.cf) lived in
  different cooperative tasks. Cancelling one closed its context. The other
  replaced its module, returned 22 and closed on return. The full host
  test returned 73. The [scheduler tests](../../library/std/tests/test_scheduler_close.cf)
  cover reverse cancellation, reentrancy, scope exits and repeated close.
  These tests make no claim about concurrent foreign callbacks.
- All 275 test files in parser, types, IR, driver, linker, JIT, Tea,
  LSP and std passed after fixing an explicit import and rerunning the
  affected LSP case. Two corpora covered 133 and 39 entries. The
  differential smoke test ran 32 cases twice and checked eight diagnostics.
  Six cross gates ran 191 cases each. Both QEMU self-builds reproduced.
- The full x86-64 compiler was 1,738,960 bytes, native-only 1,464,520.
  Both reproduced byte for byte. Full SHA-256 was
  `5608cca4f077d0e73bd793015fecce708064183f95d1c241e517d03f07d664c6`.
  These are local correctness and size checks. The earlier edit-time
  measurements remain historical.

<a id="library-bindings"></a>

## Library binding experiment · 2026-12-14

The [isolated probe](examples/cflib/check.sh) ran on Linux x86-64 using
the `480c274` tools. A single PIC object exposed `scale` and hid `triple`.
The same Coffee client returned 42 for a direct object, an indexed static
archive and a startup-loaded `libscale.so`. `readelf` confirmed a dynamic
dependency on that library. A separate C host called two distinct function
addresses through the same ABI prefix, rejected an incompatible major and
an oversized request and reused the built-in implementation after closing
the loaded handle. The CIR worker returned 40 for `scale(11)`. These checks
exercise existing primitives, without a `.cflib` reader or LSP integration.

In a separate size check the [embedded profile](../reference/profiles.md)
produced a 2,021,856-byte ELF relocatable file. GNU `size` counted 1,116,919
bytes of text and read-only content, 432 of data and zero BSS. Linking the
portable `host.c` and `io.c` with that object and `cc -Wl,--gc-sections`
produced a 336,752-byte executable. Its two CIR fixtures passed the native
host checks, including crash, timeout and recovery. This is the size of
one complete test executable, excluding shared dependencies. Measuring the
incremental cost for another host requires its own before and after builds.

## Integrated target selection and native links · 2026-12-14

The full Linux x86-64 seed and two generations matched SHA-256
`63b2a28721ba5ca23616a14460769c8a5bc5cd4e78bf3b33814ceb906c67be8d`.
[Profile checks](../reference/profiles.md) verified a native-only fixed
point, full vs. single-backend ELF output, disabled targets and the C host's
success, crash, timeout and recovery cases. [Measurements](../explanation/performance.md#profile-builds)
separate the fixed input from the new checkout.

Local package tests passed 258 files across parser (15), linker (20),
driver (58), LSP (10), IR (80), std (38), Tea (23) and JIT (14).
The feature case also passed after Tea forwarded test mode to the editor.
Ownership corpora covered 131 compiler and 38 std entries. Six QEMU
configurations passed 191 cases each, including two sandbox configurations.
RV64 and AArch64 reproduced their compilers under QEMU.

Linux produced Windows x86-64 tool executables, ARM64 Windows and both Mac
tool objects, plus two Mach-O executables from three objects each. Native
execution and signature verification belong to the platform CI jobs.
See also the separate [library selection experiment](cflib.md).

## Compile-time selection

The [driver test](../../coffee/driver/tests/test_conditions.cf) builds the
same entry with different feature sets, test mode and a shared cache. It
checks results and a subsequent manifest hit, CRLF, nested suites, inactive
missing imports, target and host separation, and invalid conditions. The
first seed with this grammar reached a byte-identical fixed point before
the compiler itself started using conditional imports.

## Linkers, native hosts and suspended owners · 2026-12-14

On Linux x86-64 the two self-built generations were identical, with SHA-256
`41d9e0850ea8ffae04aca362069684afe13b1a50b61d08f6505803794dd63e4a`.
The eight affected packages passed 251 files across parser (15), linker
(17), driver (56), LSP (9), IR (80), std (38), Tea (22) and JIT (14).
The LSP worker test passed separately after its import moved to `lsp_posix`.
Ownership checks covered 131 compiler and 38 std entries. Six Linux QEMU
configurations passed 191 cases each. ARM64 and RV64 also ran the owner
fixture and reached compiler fixed points. See the [timings](../explanation/performance.md#host-builds).

| Boundary | Reproduction and required result |
|---|---|
| Wasm | [Node suite](../../coffee/driver/tests/test_wasm.mjs) checks integer arithmetic, strings, buffer reuse, host imports and rejection diagnostics at multiple optimization levels. |
| No OS | [x86-64 boot](../../coffee/driver/tools/bare-x86_64.sh) passed under QEMU TCG with the exact serial line `CF42` and exit 85. No physical hardware was tested. |
| Native hosts | [Cross builds](../../coffee/driver/tools/portable-checks.sh) produce ARM64 PE, two Mach-O partial links and compiler, Tea, LSP and JIT objects. Linux LLD checked all eight Mac tool objects. Linux also ran the [C lifecycle and mapping doubles](../../coffee/jit/portable/test-linux.sh). |
| Platform CI | [The workflow](../../.github/workflows/ci.yml) separately links and runs the tools and trusted embedding on each Mac architecture and Windows ARM64. The FreeBSD x86-64 guest links and runs a C caller with clock and environment adapters. Check the run for the exact revision before claiming a native pass. |

[The first native run](https://github.com/nostalgiatan/coffee/actions/runs/49273411376)
passed Windows ARM64 tool and embedding checks, both Mac embedding probes
and the FreeBSD guest. Both Mac compilers exited after the SDK link because
a Coffee optimizer function exported the POSIX name `unlink`. A Linux host
double reproduced the wrong call. Renaming the instruction helper fixed the
reproduction without changing either Linux seed. The Linux JIT test now
checks the symbol table and the Mac smoke test checks temporary file removal.

<a id="portable-targets"></a>

## Portable targets and suspended match arms · 2026-12-14

The local Linux x86-64 run passed **245 test files** across parser (15),
linker (15), driver (54), LSP (9), IR (79), std (37), Tea (22) and JIT (14).
The [corpus checker](../../coffee/driver/tools/corpus.md) checked the driver
and 129 compiler test entries plus all 37 std entries through ownership.
Include `library/std/examples` so the filter test resolves `jsonl_filter`.
The README checks covered both languages. Valgrind reported no leaks or
errors for the new clock and async tests. Both ran in static AArch64 and
RV64 programs under QEMU and compiled to Windows x86-64 executables.

| Check | Scope |
|---|---|
| [Portable objects](../../coffee/driver/tools/portable-checks.sh) | Nine pairs linked independently on Linux with LLD. The test selects Darwin and Windows via `ld.lld -flavor` so it also works without separate command aliases. These checks cover x86-64 and ARM64 Mach-O, Windows ARM64 COFF, and x86-64, AArch64 and RV64 ELF for FreeBSD and freestanding hosts. |
| Native fixtures | The Linux x86-64 C host called the freestanding pair and exercised the POSIX clock and environment code with Linux libc. CI separately runs the C fixture on both Mac architectures and invokes a Coffee DLL from a Coffee executable on Windows ARM64. |
| [WebAssembly](../../coffee/driver/tests/test_wasm.mjs) | Node loaded and ran standalone modules at `-O0` through `-O3` and a 131-function module. Four unsupported programs failed compilation. |
| [Scalar ELF](scalar-objects.md) | Coffee and LLD each linked 12 combinations of CPU, input order and optimization level. All 24 QEMU runs returned 60. |
| Linux cross gates | Four static and two sandbox groups each passed 191 cases. Both RV64 and AArch64 reached byte-identical self-compilation under QEMU. |
| [Suspending matches](../../library/std/tests/test_async_match.cf) | Repeated waits, side effects of subjects and guards, nested loops, cleanup and cancellation. [Parser tests](../../coffee/parser/tests/test_async_match.cf) reject pattern bindings and unsupported owners across suspension. |

The [compiler comparison](../explanation/performance.md#portable-builds)
holds the input fixed at `3de0197`. Native FreeBSD, board startup, full
macOS and ARM64 Windows toolchains and arbitrary C ABIs remain unverified.

<a id="nested-resume"></a>

## Nested suspension and incremental parsing · 2026-12-14

The Linux x86-64 run passed 216 test files across parser (14), sema (7),
types (10), ownership (9), linker (13), IR (77), driver (51) and std (35).
The differential smoke test ran 32 cases in two modes plus 8 diagnostic
checks. The [paired measurements](../explanation/performance.md#method-reuse)
use the same input for both compilers and include the cold-cache regression.

| Area | Checks |
|---|---|
| Resume paths | [Nested branches and loops](../../library/std/tests/test_async_flow.cf) check guard side effects, repeated suspension, early exits, cancellation and slot reuse. [Integer ranges](../../library/std/tests/test_async_range.cf) check one evaluation per bound, empty ranges, strings, booleans and exact destructor order. |
| Lifetimes | [Frame tests](../../library/std/tests/test_task_frame.cf) check identity across growth and release on cancellation. These and both control-flow tests ran under Valgrind with no errors or live heap blocks at exit. [Parser cases](../../coffee/parser/tests/test_async.cf) reject cross-step borrows and waits in nested functions and unsupported statements. |
| Incremental builds | [Aliased async imports](../../coffee/driver/tests/test_async_control.cf) check executable results 42 and 43 before and after an edit. [Methods](../../coffee/driver/tests/test_incremental_methods.cf) check cold and warm bytes, truncated receipts and changed return origins. [Header diagnostics](../../coffee/driver/tests/test_incremental_headers.cf) compare scope, type and effect errors with fresh builds. |
| Reuse boundaries | [Member layouts](../../coffee/ir/tests/test_prepared_layout.cf) check inheritance, generic substitution and refreshed symbol rows. [Static replay](../../coffee/driver/tests/test_replay_output.cf) checks modified executables and trailing bytes in sidecar files. |
| Targets | The three task tests ran under QEMU on AArch64 and RV64 and linked as Win64 PE executables. [Cross gates](../../coffee/driver/tools/cross-gates.sh) passed scalar checks, four static and two sandbox sets of 191 cases, and byte-identical AArch64 and RV64 self-compiles. Native ARM64 and Windows jobs run the task tests separately. |

The scheduler remains cooperative. Only initialized integers, booleans
and owned strings can live across a suspension. The standard string-slot
transfer uses the 64-bit runtime representation. See the [task contract](../reference/async.md#function-and-state-rules).

## Tasks, protocols, recovery and live rules · 2026-12-14

Linux x86-64 local checks used the refreshed, statically linked compiler.
The two self-hosted generations matched. See the [four paired builds](../explanation/performance.md#incremental-imports--2026-12-14)
for the fixed input and the cold-cache cost.

| Area | Check | Scope |
|---|---|---|
| Compiler | [Parser rejection cases](../../coffee/parser/tests/test_async.cf) and 15 selected driver tests | Import aliases across suspension, edit and replay, hash boundaries, malformed and stale records, ownership and relinking |
| Networking | [Task scheduling](../../library/std/tests/test_tasks.cf), reactor, sockets, HTTP parser and WebSocket tests, [HTTP exchanges and connection reuse](../../library/std/tools/http_client_loopback.cf) | Loopback, binary bodies, chunking, slow peers, deadlines, masking, UTF-8 and fragmented frames |
| Optional OpenSSL 3 | [TLS and HTTPS](../../library/tls/tests/test_tls.cf) | Private CA, certificate and name rejection, truncation, timeout, SNI and binary chunked HTTPS |
| Tools | Nine [LSP tests](../../coffee/lsp/tests) | Incremental UTF-16 edits, cancellation, unsaved imports, references, alias edits, collisions and analysis cache |
| Application | Two [cfrules tests](../../apps/cfrules/tests) and an incremental Tea build | Rejected modules, invalid signatures, failed probes, 18 replacements and request limits |
| Windows | [53 interruptions](../../coffee/tea/windows/tests/test_update_publish.cf) with Linux test adapters and a separate [Windows harness](../../coffee/tea/windows/tests/recover.ps1) in CI | Includes an interruption during recovery. Physical power loss remains untested. |

The runtime is cooperative and single-threaded. Only direct function-body
waits suspend. TLS currently targets Linux LP64. WebSocket support is
server-side. Workspace edits cover open files. Rules are trusted local code.

## Reactor, editor cache and offline updates · 2026-12-14

Local integration on Linux x86-64 used the compiler built from the refreshed
seeds. The [paired compiler measurements](../explanation/performance.md)
use `b548a63` as input. The two new generations matched. All eleven selected
lexer, parser, symbol, type and IR tests passed.

| Component | Evidence and scope |
|---|---|
| Event loop and HTTP | Four standard library tests and three server tests passed. [The stress client](../../apps/cfserver/tools/stress.cf) verified sequential reuse, fragmented binary data, ordered replies and the 100-request cap. A further 128 waves of 32 connections completed in 487,254 µs. The slowest wave took 4,480 µs. |
| Language server | All five Linux suites passed. [Four diagnostic calls](../../coffee/lsp/tests/test_analysis_cache.cf) ran the front end twice, with two hits. After a body edit the server replayed two imported units. Warm and cold reports agreed on a cycle with wildcard imports and CRLF. |
| Offline updates | The Linux update and version tests passed. The [Windows publisher](../../coffee/tea/windows/tests/test_update_publish.cf) ran against simulated handles on Linux with eight injected failures, a missing lock and unchanged files. The SDK cross-built as Win64 PE. |

The [native checks](../../coffee/platform/windows/tests/native.ps1) exercise
real Windows sharing rules, locked execution before and after an update,
diagnostic versions, timer cancellation and persistent HTTP. An interrupted
two-file update still requires inspection. The server supports local IPv4
without TLS. The editor uses full document synchronization.

## Extended CI · 2026-12-14

The [manual workflow](https://github.com/nostalgiatan/coffee/actions/runs/49187641414) passed all five jobs.
Each native platform completed 128 waves of 32 local connections, with
full response bodies checked in reverse order. The Linux x86-64 JIT
also passed one million hot calls and 1,000 cycles each of unload,
replacement, failed replacement with rollback, and close. The native
AArch64 run confirmed the static runtime fix described below.

| Platform | Responses verified | Elapsed time for all waves |
|---|---:|---:|
| Linux x86-64 | 4,096 | 407,884 µs |
| Linux ARM64 | 4,096 | 251,448 µs |
| Windows x86-64 | 4,096 | 682,468 µs |

Runner hardware and system load differ. Use these figures as a record of
one successful run. They do not establish a performance ranking.
The x86-64 Linux job also measured 0.98 s and 0.96 s for the bootstrap
generations, 1.28 s for a cold incremental build and 0.12 s each for
the edit and restore. Keep these hosted results separate from the
[local baseline](../explanation/performance.md).

## Release and stress coverage · 2026-12-14

The [v0.10.0 release](https://github.com/nostalgiatan/coffee/actions/runs/49186196182)
passed the Linux suite, cross checks and native AArch64 bootstrap. The
packaging job verified all five archive digests and ran the extracted
Linux x86-64, AArch64 and RV64 compilers. A Windows runner extracted the
same SDK ZIP and ran `smoke.cmd`, including AOT, JIT and two embedding hosts.
The release published five packages and their five SHA-256 files.

For the following [CI additions](../../DEVELOPMENT.md#platform-checks-and-stress-tests),
local x86-64 Linux checks covered 4,096 loopback requests, 1,000,000 hot
JIT calls and 1,000 cycles each of unload, replace, rollback and close.
The subsequent [native Windows job](https://github.com/nostalgiatan/coffee/actions/runs/49187287222/job/151314145102)
passed 512 requests in waves of 32, async sockets, a locked offline rebuild
and identical repacking. Both attempts to write through an NTFS directory
junction were rejected and left the destination empty.

The first native AArch64 network check exposed an incorrect Linux test flag.
Dynamic linking via the system linker left `cf_syscall` unresolved. Use
`--static` for the Linux client, server and socket test to include the Coffee
runtime. The Windows SDK uses its PE linker with `--no-cc`.

## Concurrent I/O, offline builds and editor snapshots · 2026-12-14

This round started at `c6c7000`. Windows results below use the x86-64 SDK under
Wine. Native Windows, macOS and a full run of remote CI remain unverified.

| Area | Checks and outcomes |
|---|---|
| TCP | Blocking and [nonblocking tests](../../library/std/tests/test_net_async.cf) passed on Linux x86-64, QEMU AArch64 and RV64, and Win64 under Wine. Checks included partial I/O, backpressure, would-block, EOF, refused connections and handle cleanup. |
| HTTP | Both server test files and the [loopback](../../apps/cfserver/tools/loopback.sh) and [concurrency](../../apps/cfserver/tools/concurrent.sh) scripts passed. Linux and Win64 served a GET while a fragmented POST was paused, handled 40 disconnects, completed 32 clients in reverse order, echoed 1 MiB and accepted new traffic after a timeout. These tests establish correctness under overlap. Throughput and latency percentiles remain unmeasured. |
| Tea | Seven Linux test files covered packing, vendoring, standard library installation, locks, versions and updates. The [Windows archive checks](../../coffee/tea/windows/tests/check-pack.sh) round-tripped both formats against Linux and rejected corrupt data, invalid paths, device names, case collisions, duplicates and existing destinations. Wine did not expose the junction as a reparse point, so that check was skipped. |
| Offline rebuild | Both editions of Tea unpacked the same `cfserver` sources, regenerated the lock and ran a locked build. Repacking with `--deps` reproduced the input archive. Locks matched, as did each executable against the corresponding Linux or cross-built Windows binary. |
| Editor | All four Linux LSP test files passed. The [stdio session](../../coffee/lsp/tests/test_session.cf) exercised 48 completion requests, including 30 new ones. Win64 checks included field completion through the SDK. |
| Windows SDK | [Nine portable tests](../../coffee/platform/windows/tests/portable.sh), the [host checks](../../coffee/platform/windows/tests/check.sh), ZIP integrity and the extracted `smoke.cmd` passed. Coverage includes COFF self-compilation, embedding, worker, Tea and LSP. |
| Compiler | 17 driver test files and the IR lowering and member-name tests passed. The [move tests](../../coffee/driver/tests/test_binding_moves.cf) checked 128 edit and capacity combinations. Successive x86-64 and emulated AArch64 generations matched byte for byte. [Four paired runs](../explanation/performance.md) compared identical inputs and verified output bytes at each step. |

The static x86-64 compiler has SHA-256
`4a53ca51b1f88493dced7c71ef7871b5a3a850fb896c25d47d9a1dc014354dac`.

## TCP、HTTP 和离线服务（2026-12-14）

| 范围 | 实测结果 |
|---|---|
| [TCP 回环](../../library/std/tests/test_net.cf) | Linux x86-64 原生、QEMU AArch64 和 RV64、Wine Win64 通过。仅监听 `127.0.0.1` 动态端口，覆盖无效地址、分片、二进制、EOF、超时和析构。Wine 向监听套接字直接发送时曾阻塞，跨平台负例改为对已关闭的句柄发送。 |
| [HTTP](../../library/std/tests/test_http.cf) 和 [服务](../../apps/cfserver/tests/test_server.cf) | Linux 各 1 项通过，覆盖逐字节截断、头部和正文上限、路由、错误及二进制回显。[回环脚本](../../apps/cfserver/tools/loopback.sh)分别在 Linux 和 Wine 启动真实服务，逐字节核对健康响应、含 NUL 和 Ctrl-Z 的回显、重复 Content-Length 的 400 响应。 |
| [便携库](../../coffee/platform/windows/tests/portable.sh) | Win64 Tea 用 Linux 锁执行 8 项通过，含 TCP 和 HTTP。cfquery 仍能读取带 Ctrl-Z 的二进制输入。 |
| 工具包与离线复建 | ZIP 校验、解压对照和 Wine `smoke.cmd` 通过。Linux 使用 `tea pack --deps` 归档 cfserver，解包、锁定、重建并重新打包，程序和两份源码包各自一致。Windows Tea 从同一解包目录校验锁并重新生成 EXE，与 Linux 交叉编译版逐字节一致。 |

以上是受影响组件的定向验收。尚未验证 Windows 真机、外部网络或多客户端并发。Windows 主机尚需验证目录联接行为。

## 项目补全与 Windows 依赖锁（2026-12-14）

- Linux 运行 [LSP 会话](../../coffee/lsp/tests/test_session.cf)在内的全部 4 个测试文件。18 个补全请求覆盖未保存的导入、局部遮蔽、点号触发、UTF-16 范围和残缺源码。Wine 下直接启动与经 Tea 启动的响应逐字节一致，核对补全、诊断与定义跳转。
- Linux Tea 的锁、依赖、版本、带依赖打包与更新测试共 5 项通过。[Win64 锁测试](../../coffee/tea/windows/tests/check-lock.sh)在 Wine 下对照同一份 Linux 锁，成功构建、运行、测试并启动指定服务器。验证缺锁、测试依赖和传递依赖变化、文件增删、二进制内容变化、原生库拒绝及硬链接写入失败后保留旧锁。Wine 未暴露目录联接的重解析点，该项跳过。
- [Windows 项目测试](../../coffee/tea/windows/tests/check.sh)覆盖显式选择、零选中、编译及运行失败。另运行 [SDK 检查](../../coffee/platform/windows/tests/check.sh)，验证自编译 COFF、主机适配、Unicode 路径与独立 worker。以上仅在 Wine 中运行。

## 模块记号复用与 PE 导入（2026-12-14）

- 从 `f5bc61d` 的种子构建，两代静态 x86-64 编译器逐字节一致，1,552,096 字节，SHA-256 为 `3ae3bf6c607ec351f8e4ed128067315b0ccd282ed1f00c13923e124f82fff250`。同步刷新 AArch64 种子，并在 QEMU 下用它再次自编译，字节一致。
- 驱动 16 项定向测试通过，覆盖绑定回放、增量修改、解析复用、模块展开及 Win64 链接。重复运行暴露上次生成的 Windows 测试模块影响“无回退”用例，现于用例开始时移除这一个测试文件，复测通过。新增 PE 检查在无外部链接工具的环境下核对 `ws2_32.dll` 导入表及未知符号拒绝。
- [固定源码四对测量](../explanation/performance.md)覆盖整编、增量首次构建、命中、单改与还原。每个阶段与旧版对应的输出逐字节相同。入口单改中位数由 230 降至 200 ms，改名由 54 降至 24.5 ms。

## 平台标准库、离线项目和 cfquery（2026-12-14）

从上一版种子构建后，两代 x86-64 编译器和正式工具逐字节相同。静态 `coffee2` 为 1,549,776 字节，SHA-256 为 `15653ae83b570416a1ce12b81c14dfe95db72ec3db79e5a63dc7f1be48ced4fd`。x86-64 和 AArch64 种子均已更新。[性能记录](../explanation/performance.md)包含同输入对照和本轮自编译数据。

| 验收 | 结果 |
|---|---|
| Linux x86-64 | 标准库 25、Tea 22、LSP 4、cfquery 1、驱动定向 5 个测试文件通过。驱动覆盖平台选择及缺失实现、CLI 输出、PE 链接、模块自举和增量修改。 |
| 离线构建 | [cfquery](../../apps/cfquery/README.md) 用 `tea pack --deps` 在 Linux 打包，解包后重新锁定、离线编译并再次打包，两份归档相同。Win64 Tea 从同一解包目录生成的 EXE 与 Linux 交叉编译结果相同。 |
| Win64 预览 | [标准库测试](../../coffee/platform/windows/tests/portable.sh)在 Wine 中由 Windows Tea 运行 6 项。另一组 [Tea 用例](../../coffee/tea/windows/tests/check.sh)覆盖零选中、自动发现、显式文件、编译失败、运行失败和旧产物。进程参数保留空串、中文、引号和尾随反斜杠。长 Unicode 值和空环境变量在 Linux 与 Wine 下均通过。 |
| 标准流 | 修复前 Win64 计数输出带 CR。入口设为二进制后，包含 Ctrl-Z 的输入继续读取，两个系统的标准输出和错误报告逐字节相同。 |
| 语言服务器 | [Linux 会话](../../coffee/lsp/tests/test_session.cf)覆盖传递、循环、遮蔽、过期版本和无关缓冲区。[Win64 集成](../../coffee/platform/windows/tests/check.sh)验证导入缺失、打开提供者后清除错误、关闭后恢复诊断。解压后的 SDK 通过 smoke 和既有 worker 用例。 |
| AArch64 与 RV64 | QEMU 用户态运行时钟、环境变量、编码测试及 cfquery 计数样例。 |

未跑全仓测试或 Windows、ARM、RISC-V 真机。Windows 仍需从 Linux 版 Tea 获取解包后的源码。两种系统均未新增远程包下载或签名验证。

## Win64 EXE、Tea、LSP 与独立 worker（2026-12-14）

Linux x86-64 从种子重建的 `coffee2` 为 1,547,744 字节，第一、二代逐字节一致，SHA-256 为 `89fe1bef7ec27579635e4018b59d092692ab5b262244db8e57b1536602463ccd`。更新 x86-64 和 AArch64 种子。Linux 通过驱动的两个定向测试文件、Tea 21 个、LSP 4 个、JIT 14 个。未重跑全仓测试。

按 [Win64 指南](../reference/windows-backend.md)构建工具包，在 Linux 上用 Wine 运行[集成检查](../../coffee/platform/windows/tests/check.sh)，另在全新解压目录运行 `smoke.cmd` 及 README 命令。

| 环节 | 结果 |
|---|---|
| 编译与链接 | 两个宿主生成的编译器 COFF 一致。内置链接器的 [PE 结构](../../coffee/driver/tests/test_win64_link.cf)和[运行测试](../../coffee/platform/windows/tests/win64_link.cf)通过。Win64 ABI 专项两档优化均返回 73。README 程序输出 `count = 2`。 |
| Tea | 新项目经 deps、fmt、check、build、run 输出 `Hello, Coffee!`。检查重复初始化、中文与空格路径、格式化写回及本地依赖。 |
| LSP | 同一组请求经 `tea.exe lsp` 与 `cflsp.exe` 的响应逐字节相同，覆盖定义跳转、修改后诊断和关闭。 |
| 嵌入和进程 | C 宿主输出 `ok`，内置链接的 Coffee 宿主输出 `Coffee host: 750 cents`。[worker 用例](../../coffee/jit/tests/win64/worker_test.cf)零失败，独立调用结果为 `i64 750`，主动退出、崩溃、超时分别返回 14、15、124。 |

Windows 真机、SEH 和系统权限隔离未验证。生成受支持的 EXE 无需外部链接器，构建整套工具包仍需 MinGW-w64。

## Windows x86-64 宿主预览（2026-12-13）

以 `d3d3f20` 为基线，在 Linux x86-64 用自举编译器和 MinGW-w64 构建 [Win64 工具包](../../coffee/platform/windows/README.md)。[复现步骤](../reference/windows-backend.md#windows-宿主预览)使用 Wine。未在 Windows 真机运行。

| 范围 | 结果 |
|---|---|
| [宿主适配](../../coffee/platform/windows/tests/host.c) | 验证二进制 I/O、排他创建、追加、截断、当前目录、参数边界、空参数、反斜杠、双引号、UTF-8、子进程退出码及启动失败。 |
| [编译器](../../coffee/platform/windows/tests/check.sh) | `coffee2.exe` 在 Wine 下编译自身的驱动源码，COFF 与 Linux 交叉编译逐字节一致，SHA-256 为 `54e2b06d5087776d21bf519c37f0bec3bce35809890699034bf07d25872f1b79`。从 COFF 链接 PE 仍使用 MinGW-w64。多文件程序经中文和带空格路径编译，JIT 输出 `Coffee on Win64: -17.25`，与独立程序一致。 |
| [嵌入库](../../coffee/jit/tests/win64/host.c) | DLL 的 12 个导出都能按名加载。两个实例分别注册回调，覆盖八参数、共享调用和忙状态、四线程批处理、替换失败回滚、卸载及关闭。VirtualQuery 检查代码页为 RX，卸载后原地址为 MEM_FREE。 |
| [解压运行](../../coffee/platform/windows/smoke.cmd) | ZIP 校验通过。解压后从四份源码重建 CIR，与交叉生成结果逐字节一致。独立程序输出 42，动态加载的 C 宿主输出 `ok`，链接导入库的 [Coffee 宿主](../../coffee/jit/tests/win64/coffee_host.cf)输出 `Coffee host: 750 cents`。两个命令行程序仅导入 KERNEL32、MSVCRT 和 SHELL32，DLL 只导入前两者。 |
| [拒绝路径](../../coffee/ir/tests/test_cflib_windows.cf) | 跨系统 CIR、伪造运行时标志后仍带有 Linux 系统调用的模块、缺失入口、未知导入、写入失败、直接链接、增量和多进程请求均被拒绝。单独验证无参入口返回 73。 |
| Linux 回归 | `gen1` 与 `gen2` 相同，刷新 x86-64 和 AArch64 种子。JIT 全包 14 个测试文件、驱动定向 14 个（含[输出失败测试](../../coffee/driver/tests/test_cli_outputs.cf)）、IR 定向 4 个全部通过。QEMU 通过三个实验性标量目标、四组静态和两组沙盒各 191 个用例，以及 AArch64 和 RV64 自编译对照。 |

本轮未验证 MSVC、SEH、Windows ARM64 或 Windows 原生调试。Windows 的进程启动接口仅测试子进程传参和退出，未提供故障隔离、超时回收和沙盒。未重复执行历史的 191 个 Windows 兼容程序。

## 原生语言服务器与离线包（2026-12-13）

以 `1448095` 为基线。在 Linux x86-64 上从种子构建，`gen1` 与 `gen2` 逐字节一致。新增 [Flat.source_reader](../../coffee/driver/src/flat.cf) 让编辑器提供未保存的模块内容，命令行仍读磁盘。两份压缩种子均已刷新，解压核对一致。静态 `coffee2` 从 1,527,104 增至 1,527,136 字节，`tea` 从 223,872 增至 271,936 字节，`cflsp` 为 468,616 字节。

| 范围 | 实测结果 |
|---|---|
| [Tea](../../coffee/tea/tests/) | 20 个测试文件分轮通过。全包首轮 19 个通过，更新用例因前一次留下同名归档失败，隔离目录后单独复验通过。确认拒绝不兼容版本、同名异址和非法归档，写锁失败恢复清单原 inode，离线更新后程序从 42 变为 43。 |
| [语言服务器](../../coffee/lsp/tests/) | 4 个测试文件分轮通过。独立启动与 `tea lsp --locked` 响应一致。覆盖 CRLF、UTF-16、中文文件名、批量全文同步、别名、遮蔽和未保存的依赖。关闭依赖后恢复磁盘定义。锁失效和非法启动参数只写标准错误。 |
| [驱动](../../coffee/driver/tests/) | `test_modules`、`test_modules_from`、`test_modules_bootstrap`、`test_module_tokens`、`test_incremental_edits`、`test_incremental_cache`、`test_incremental_origins` 共 7 项通过。[corpus](../../coffee/driver/tools/corpus.md) 对 Tea、cflsp 和 Win64 独立示例的入口通过所有权检查。 |
| 最小 PATH | 仅含 `coffee2`、`tea`、`cflsp` 和 `cfjit`。从两份交叉生成的标准库归档完成解包、锁定、测试缓存命中、更新、检查、原生运行、两次 JIT 运行和 LSP 启动。原生程序最后一行及两次 JIT 输出均为 `coffee`。原生增量构建还打印编译计数。 |
| 交叉验证 | [打包脚本](../../coffee/driver/tools/package.sh)生成 x86-64、AArch64 和 RV64 Linux 包，三份归档校验通过。后两者用 QEMU 执行，均能逐字节重建各自的编译器。三端独立生成的标准库源码包完全相同，均可解包。LSP 对 E100、E200、E301 和修复后清空诊断的响应逐字节一致。打包检查后单独复验相对输出目录，并在三端核对最后新增的 LSP 参数错误分流。 |
| [Win64 预编译嵌入](../reference/windows-backend.md#交付独立程序与宿主库) | Wine 下独立 EXE 以及 DLL、静态库两种 C 宿主均返回 0。Linux x86-64 共享库通过同一宿主。新编译器重新生成的 COFF 与实际链接的对象一致。 |

未在 Windows、AArch64 或 RV64 真机复验。未运行远端发布流程、完整兼容语料或编辑器图形界面。语言服务通过真实的标准输入输出协议测试。此次未引入网络下载、版本求解器或 Windows JIT。

## 离线开发工具链（2026-12-13）

以 `71c1a74` 为基线，Linux x86-64 本机使用同一份 `coffee2`。更新 [Tea 构建入口](../../coffee/driver/tools/build-from-seed.sh) 的标准库搜索目录，从独立工作目录编译 Tea，与仓库根目录启用 `--verify --static` 的产物逐字节一致。静态 Tea 从 165,312 增至 223,872 字节，增加 58,560 字节。编译器和种子未改动。

- **分组回归。** [标准库](../../library/std/tests/) 22 个测试文件通过，Tea 15 个测试文件通过。首轮 Tea 有一个超时测试与被测模块同名，改为 [test_timeout.cf](../../coffee/tea/tests/test_timeout.cf) 后定向复验通过。整合共用文件写入、依赖图和缓存发布后复验相关 11 项通过。驱动的配置、JSON 解码、模块导入、绑定复用和绑定工作量 5 项通过。未重复全量编译器和 JIT 测试。
- **独立应用。** 在只含 `tea` 和 `coffee2` 的 `PATH` 中执行 `init`、`std install`、`lock`、`fmt --check`、`check --locked`、`test --locked`、`build` 和 `run`。把 [JSONL 示例](../../library/std/examples/jsonl_filter.cf) 作为入口，`--field 价 --equals -1.5` 只输出第 1、4 行，跳过字符串和相邻小数并报告第 3 行的语法错误。独立核对了锁中的 16 个 SHA-256 摘要。只复制清单、锁、源码、测试和本地依赖到第二个目录，使用同一编译器和 `--whole -j 1` 重建得到字节相同的程序。这只验证该样本和环境。
- **边界。** [包锁测试](../../coffee/tea/tests/test_lock.cf)覆盖测试依赖隔离、传递依赖、新增来源、损坏及失败不覆盖。[本地原生测试](../../coffee/tea/tests/test_native_deps.cf)覆盖声明、对象、归档及依赖边。格式化器检查幂等性、插值、CRLF、注释和拒绝改写。测试运行器验证捕获输出、正常退出、信号退出、1 秒超时杀掉同组后代并继续运行。外部测试夹具可使用额外工具。
- **跨架构。** 分别用 QEMU 用户模式运行 AArch64、RV64 静态 Tea，检查新项目初始化、锁、格式化、检查和运行。最终按打包参数复验带本地标准库的锁、格式写回及各 2 个并发测试。两组均调用本机 x86-64 `coffee2` 生成和执行测试程序，未在外架构真机运行。

## Rust 与 Python 宿主绑定（2026-12-13）

使用 `ebd2f9f` 的 [C 宿主测试](../../coffee/jit/tests/test_embed.cf)生成的同一份可执行文件、库和三个 CIR 模块。运行 [test-bindings.sh](../../coffee/jit/tools/test-bindings.sh)，Linux x86-64 上 Python 3.14.4 **12/12** 通过，Rust 1.98.0 **10/10** 集成测试通过，其中实例 4 项、进程 5 项、回收 1 项。Rust 使用离线调试构建，Python 使用标准库。两份 README 示例分别在独立 Rust 应用与 Python 进程得到 42。`cargo fmt --check` 和 `cargo clippy --all-targets -- -D warnings` 通过。未将语言绑定加入编译器自举。

两个宿主均验证了并发调用、签名错误、负数结果、热替换、失败后复用、超时和回收。对相同的导入请求，沙盒返回 -8。堆限额 1 MiB 返回 -5，8 MiB 时结果为 7。未发布到外部包仓库，未验证其他系统或架构的绑定。

## 统一按名调用与沙盒验收（2026-12-13）

基线 `6f13a40`，Linux x86-64，Ryzen 9 8945HX。JIT 包分组检查 14 个测试文件，全部通过。统一子进程调用后复测 `test_worker.cf`、`test_embed.cf` 和 `test_isolated.cf`，3/3 通过。没有改动编译器或种子。

- [C 宿主](../../coffee/jit/tests/embed_modes.c)同时链接测试静态库和动态库，核对 0、2、8 个参数、i64 两端、-1 与 -2、void、参数错误、超时和后续调用。宿主导入被拒绝、沙盒堆超限、显式退出分别返回 -8、-5 和 -4，失败保持输出不变。四个线程混合运行两种模式，检查了描述符与子进程回收。POSIX 两个库各导出 25 项，独立 Coffee 对象仍为 22 项。C 与命令行文档示例均得到 42。
- [跨目标测试](../../coffee/jit/tests/test_worker.cf)覆盖 x86-64 原生、QEMU AArch64、RV64 的命令行和二进制请求。首次对照发现模块带 `main` 时普通模式会裁掉另一个导出。改用请求入口追踪依赖后，两种模式均返回 42，拒绝直接按名请求 `main`。1 MiB 堆限额触发陷阱，8 MiB 时正常返回。未做非 x86 真机、跨平台宿主绑定或外部权限隔离验证。
- 静态 `cfjit` 从 493,648 降到 469,936 字节。固定逻辑核 7，用预读的 [sample.cir](../../coffee/jit/tests/isolated/sample.cf)（91,310 字节）调用 `two(i, 2)`，检查每次结果。基线静态库使用 `cfjit_run_i64v_worker`，新版使用 `cfjit_run`，均不设置超时。前后版本交替四轮，新版轮换两种模式。各模式每轮预热 2 次、记录 25 次。计时包含启动、加载编译、执行和回收，不包含读文件。

| 独立进程请求 | 次数 | 中位数 | P95 |
|---|---:|---:|---:|
| 基线普通模式 | 100 | 7.205 ms | 7.537 ms |
| 新版普通模式 | 100 | 3.844 ms | 4.033 ms |
| 新版沙盒模式 | 100 | 3.822 ms | 4.353 ms |

本例只需一个很小的入口。两种新版模式的中位数接近。该结果不能外推到大型模块、常驻热调用或有并发负载的宿主。

## 同实例并发、静态批处理与进程故障隔离（2026-12-13）

基线 `627a124`，Linux x86-64，Ryzen 9 8945HX。只修改 JIT 及相关测试、工具和文档。使用已有的自举编译器，未更新种子。

- JIT 包 **14 个测试文件全部通过**。调整内部请求长度校验并加入同实例批处理对照后，定向复验 `test_worker.cf` 和 `test_embed.cf`，2/2 通过。[分类测试](../../coffee/jit/tests/test_parallel.cf)在 `-O0` 和 `-O1` 下均检查了纯整数、条件分支、共享状态、宿主回调和间接依赖。核对 [C11 声明](../../coffee/jit/tests/embed_abi.c)、[Coffee 声明](../../coffee/jit/include/cfjit.cfc)和全局定义。独立对象 22 项，两种 POSIX 库各 24 项，差异仅为两个 `*_worker` 接口。
- [静态与动态 C 宿主](../../coffee/jit/tests/embed_shared.c)用信号量确认两个调用同时停留在同一个回调中。先放行其中一个，剩余调用仍阻止卸载、替换与关闭。普通回调继续独占。[批处理测试](../../coffee/jit/tests/embed_map.c)覆盖相同和不同实例并发、原位输入、1 至 16 线程的边界，以及第二次创建线程失败时回收已启动线程、输出不变、后续调用正常。另在静态 Coffee 客户端中用 `ulimit -v 24576` 限制虚拟内存，连续 20 轮交替执行 4 线程成功和 16 线程启动失败，逐项核对失败输出不变。最后 4 线程原位调用和关闭成功。
- [快照任务](../../coffee/jit/tests/isolated/jobs.cf)在本机和 QEMU AArch64、RV64 上通过满表、取消、超时、乱序收取、卸载与过期句柄检查。三目标还分别通过 [Coffee 批处理](../../coffee/jit/tests/isolated/map.cf)的 1、2、4、16 线程用例和 [worker 帧测试](../../coffee/jit/tests/test_worker.cf)的截断输入与有效回复。两个交叉验证对象用 Clang 汇编 Linux 入口、LLD 合并对象。未做对应架构真机或跨架构 pthread 验证。
- [多线程进程隔离](../../coffee/jit/tests/embed_worker.c)由四个宿主线程并发启动请求。插件 panic、退出、信号 9 和死循环超时后，后续请求正常。核对了文件描述符数量和可等待子进程。这里只监督直接子进程，未测试权限隔离。另将 [README](../../coffee/jit/README.md) 的批处理与 worker 片段分别放入静态 Coffee 和 C 宿主，得到 `[36, 44, 52, 60]` 和 `42`。
- Valgrind 对 `shared_calls` 的 Helgrind 和 Memcheck 均报 0 错。批处理第一次运行 Helgrind 在 glibc 线程栈复用和 TLS 初始化中报告 448 次冲突，涉及 3 处。设置 `GLIBC_TUNABLES=glibc.pthread.stack_cache_size=0` 后，同一测试及扩充后的并发测试均为 0 错。两种宿主的 Memcheck 均无确定泄漏。此对照仅覆盖测试中的调用顺序，不能证明所有调度下无竞争。

### 计算与调用成本

[静态 Coffee 基准](../../coffee/jit/tools/bench_map.cf)使用 `--static --no-cc`，4,096 项各做 20,000 次整数递推。每种线程数轮换运行 5 次并核对所有结果，采样 `/proc` 观察到 1、2、4、8 个线程。计时包括线程创建、等待及提交结果，详见[复测方式](../../coffee/jit/ISOLATION.md)。

| 线程数 | 中位耗时 | 相对单线程 |
|---:|---:|---:|
| 1 | 167.285 ms | 1.00× |
| 2 | 85.051 ms | 1.97× |
| 4 | 42.077 ms | 3.98× |
| 8 | 21.229 ms | 7.88× |

该结果只适用于此计算密集型批次。另以同一 [C 宿主](../../coffee/jit/tests/embed_churn.c)和同一 CIR 在逻辑核 7 交替加载前后两版动态库，各 4 轮，每轮 10 批。按批均值的中位数计，热按名调用每批 100,000 次，每次 0.301 → 0.295 µs。加载并卸载每批 20 次，每次 5.515 → 5.592 ms，增加约 1.4%。原生静态 `cfjit` 从 482,672 增到 493,648 字节。未重跑无关的编译器、标准库或其他平台测试。

## 同进程多实例与静态回放集成（2026-12-13）

基线 `11624f0`，Linux x86-64，Ryzen 9 8945HX。[编译性能](../explanation/performance.md)与 JIT 宿主分别计时。

### 并发执行与资源回收

- [C11 签名](../../coffee/jit/tests/embed_abi.c)覆盖 16 个函数，`cfjit.o`、`libcfjit.a` 和 `libcfjit.so` 的全局定义与 [Coffee 声明](../../coffee/jit/include/cfjit.cfc)逐名一致。只有后两者支持多线程。最终编译器重新打包的 5 个文件与受测文件逐字节一致。
- [线程宿主](../../coffee/jit/tests/embed_threads.c)分别链接静态库和动态库。每版 4 线程 × 12 轮 × 128 次热调用，另测并发首次初始化、同名回调同时停留、错误导入、热替换、重绑定、卸载和关闭。执行时注册、再调用、加载、替换和关闭均返回 -6，卸载返回 -2。另测[回调重入](../../coffee/jit/tests/embed_test.c)，可信和隔离两条路径都保留返回地址。
- 独立 C 宿主验证 0–8 参数、i64 两端、void、状态保留、错误输出槽和诊断截断。另一宿主让调用与关闭、替换各竞争 120 轮，最后一次运行中分别有 43 和 58 次写操作收到忙状态，等待调用返回后均可重试。调度分布不作为性能指标。
- 第一次 Helgrind 发现打包入口与配置模块各自解析出同名的不同实现，导致并行编译仍写全局配置。把实现选择集中到嵌入入口后，静态库线程宿主在 Helgrind、Memcheck 下均为 **0 个错误**。Memcheck 记录 880,685 次分配，确定、间接、可能泄漏字节均为 0。退出时仍可达 19,928 字节，含库初始化状态。见[复测命令](../../coffee/jit/ISOLATION.md)。
- 在逻辑核 7 运行 [bench-embed.sh](../../coffee/jit/tools/bench-embed.sh)，四类单线程操作各 1,000 次，四组从第 100 到第 1,000 次的 RSS 与映射数首尾均相同。失败回滚组中间有波动，最高采样为 13,772 KiB，结束时 4,144 KiB。单次观测不代表长期上界。
- 独立动态库宿主首次创建 **66.805 µs**、加载简单加一函数的 CIR **5.864 ms**、首次调用 **2.034 µs**。首次数值各取一个样本，不含文件读取、进程及动态装载时间。热调用十批，每批十万次，批均单次中位数 **0.300 µs**，范围 0.299–0.340 µs，RSS 采样均为 4,120 KiB。没有测多线程吞吐或请求尾延迟。

### 编译器和工具链

x86-64 两代自举相同，AArch64 和 RV64 均在 QEMU 下自编译并逐字节比对。AArch64 与更新后的种子一致。

| 目标 | SHA-256 |
|---|---|
| x86-64 | `1f629604ad53acdc55c452aa2de9e3ae83cd8102c0d7483048d050e5d56178ce` |
| AArch64 | `1d286373180229ae8923487fa3c1249a1a3edf15bd54d75a77934ef23207b644` |
| RV64 | `2505396d5ad62a6edcbe006530206f5e28c7eb9a74f407cfb9e2b32f89fcf3e2` |

- 分批核对 **6 包 217 个测试文件**的通过状态，IR 74、驱动 39、兼容 63、JIT 13、标准库 18、Tea 10。见[寄存器分配回归](../../coffee/ir/tests/test_reg_hoist.cf)。最初在缺失对象时错误跳过正文，加入提前检查后又读到空槽。显式初始化空记录后重新执行 7 个增量测试，均通过，含[缺失对象](../../coffee/driver/tests/test_incremental_suites.cf)、[损坏依赖与截断布局](../../coffee/driver/tests/test_incremental_relink.cf)。
- 差分种子 20261216 的 32 个案例、64 次原生运行、8 组诊断通过。所有权语料覆盖 123 个编译器及测试入口和 20 个标准库入口，C 声明检查 173 个函数、1 个类型。
- [跨架构检查](../../coffee/driver/tools/cross-gates.sh)中四种静态配置、两种沙盒各 191 例，另有三个标量目标。调整增量缺失对象处理后单独重验三目标固定点。Coffee 宿主按名调用和 worker 覆盖本机、QEMU AArch64、QEMU RV64。pthread 并发只在本机 x86-64 验收。其他包、Wine、非本机硬件和远端 CI 未重跑。

## JSONL 字段选择（2026-12-13）

[参数解析测试](../../library/std/tests/test_args.cf)覆盖中英文值、默认值、未知参数、重复、缺值和空白值。将[应用](../../library/std/examples/jsonl_filter.cf)用静态模式和 `--verify` 编译。同一份四行输入，默认输出第 2、4 行，`--field 有效` 输出第 1、4 行，均在第 3 行报告无效 JSON 后继续。关闭标准输入后 `--help` 仍成功，重复 `--field` 返回 64 且标准输出为空。标准库 18 个测试文件、20 个所有权语料入口通过。

## IR 转发与模块绑定集成（2026-12-13）

以 `93d579d` 为基线，整编、空缓存、单改、还原和别名密集工程见[同输入测量](../explanation/performance.md)。x86-64 两代自举产物相同。AArch64 与 RV64 在 QEMU 下分别自编译并比对，AArch64 同时与刷新后的种子一致。

| 目标 | SHA-256 |
|---|---|
| x86-64 | `607bd787c1010ecc9bb3e14cdb002b129acd2a0561644284c2e2fd4066b469a0` |
| AArch64 | `71f1c5697e85c3906cc3d00881ad9725f600196751f72fe4c60362ff332d69df` |
| RV64 | `d7473228f7a2499be33f43c795939681d341f7980d6935aaeafe03b12fab54fa` |

- 分轮核对 **6 包 216 个文件**的最终状态，IR 73、驱动 39、兼容 63、JIT 13、标准库 18、Tea 10，全部通过。新增或扩展了[转发链与范围分析](../../coffee/ir/tests/test_follow.cf)、[嵌套遮蔽](../../coffee/driver/tests/test_alias_inline.cf)及[校验和有效的截断记录](../../coffee/driver/tests/test_binding_reuse.cf)回归。
- 差分种子 20261215，32 个案例、64 次原生运行与 8 组诊断通过。所有权语料覆盖 122 个编译器和测试入口，另有 19 个标准库测试与示例入口。C 声明核对 173 个函数、1 个类型。
- [跨架构检查](../../coffee/driver/tools/cross-gates.sh)通过，含四种静态配置和两种沙盒各 191 个案例，以及三个实验标量目标。未重跑其余八个包、Wine 和远端 CI，未验证跨目标真机。

## JIT 多实例隔离与资源回收（2026-12-13）

基线 `93d579d`，Linux x86-64，单线程 C 宿主。运行 [bench-embed.sh](../../coffee/jit/tools/bench-embed.sh) 的四个独立进程，每组 10 批，每批 100 次。使用同一份 [C 宿主](../../coffee/jit/tests/embed_churn.c)对比两版静态库。表中为第 1,000 次减第 100 次的进程 RSS，初次加载和分配器预热不计入增量。

| 固定负载 | 基线增量 | 新版增量 | 新版采样时保留的模块 |
|---|---:|---:|---:|
| 加载、调用、卸载 | +5,800 KiB | 0 KiB | 0 |
| 成功替换并卸载旧版本 | +5,648 KiB | +172 KiB | 2 |
| 失败替换并回滚 | +5,596 KiB | +172 KiB | 2 |
| 带模块关闭并重建实例 | 0 KiB | 0 KiB | 0 |

新版四组进程的映射数量首尾相同。两组替换的 RSS 仍有台阶变化，观察窗口内没有基线连续九批增长的现象。单次实验不能推断长时间运行的绝对内存上限。

- [C 宿主回归](../../coffee/jit/tests/embed_test.c)覆盖 16 个上下文上限、同名回调和导出、跨实例操作、重复关闭、失效句柄、回调中尝试释放、失败回滚恢复别名和旧调用方依赖。另一次同时加载 33 个模块，复用空槽、逐步缩容，检查旧句柄、地址、调用和签名。独立复现的旧调用方提前失去提供方的问题已修复。
- [编译配置](../../coffee/jit/tests/test_embed_config.cf)在三个实例间切换宿主目标，检查本机代码、错误出口、统计、寄存器分配设置、隔离调用、卸载和句柄耗尽。[导出表](../../coffee/jit/tests/test_exports.cf)用超长名称和 32,768 个绑定验证缩容。单个长名称卸载后表容量从 1,082,480 B 降至 1,680 B。
- 在独立的 C 宿主中用 Valgrind 跟踪系统调用和分配，另用链接器包装分配函数。存活模块关闭、失败加载、失败替换、多实例、缩容和大别名回滚六组共 38 次模块映射全部解除，关闭后实例分配字节为 0。库初始化仍保留 19,928 字节及已关闭槽的零长度缓冲。将等待状态缓冲移至父进程后，严格检查下父子进程均无内存错误。
- JIT 包 13 个文件分轮通过。最初合并 C 夹具时多出一行 `main` 声明，修正后定向复验。最终隔离调用与 worker 均通过原生、QEMU AArch64 和 QEMU RV64 测试。压力和分配跟踪限 Linux x86-64。未验证同进程多线程，直接地址的调用生命周期仍由宿主负责。

## 逐行写入与短写处理（2026-12-13）

Linux x86-64。[write_line_fd](../../library/std/src/io.cf) 通过标准库 18 项和 Tea 10 项回归。[输入输出测试](../../library/std/tests/test_io.cf)核对 1,048,579 字节正文、空行、NUL、原有换行，以及向 `/dev/full` 写正文或只写 LF 的失败。独立副本另用文件大小限制触发 4,096 字节短写和正文恰好成功、LF 失败，已写前缀一致。更新后的 [JSONL 示例](../../library/std/examples/jsonl_filter.cf)能继续处理坏行，关闭标准输入返回 2，写入 `/dev/full` 报告行号并返回 3。

## 流式逐行读取与 JSONL 筛选（2026-12-13）

Linux x86-64。新增 [LineReader 测试](../../library/std/tests/test_line_reader.cf)后复跑标准库 18 个文件和 Tea 的标准库安装测试，全部通过。所有权检查通过 18 个测试入口和一个示例入口。下方整编回归的 282 个文件加上新增的逐行读取测试，分轮共覆盖 283 个文件。

- 与 `split_lines` 对照空输入、空行、NUL、独立 CR、跨 8 KiB 块的 CRLF 与 UTF-8、末行无换行。另测零上限、超长行后继续、连续 EOF、关闭的描述符和丢弃读取器后原文件仍可读。
- 在 `ulimit -v 16384` 下分别输入 33,579,031 字节的长行样本和 2,097,153 条短行。[筛选示例](../../library/std/examples/jsonl_filter.cf)的命中行和诊断与提取接口前的参考输出一致。65,536 字节加 CRLF 的记录保留，多一个字节时只报告一次，下一条仍能命中。关闭标准输入后退出 2，向 `/dev/full` 写入时报告行号并退出 3。使用 `tea std install` 在独立目录构建的示例与直接使用仓库标准库的产物逐字节一致。

## JIT 宿主打包和按名调用（2026-12-13）

Linux x86-64。原始 PIC 对象与使用 f-string 的 Coffee 宿主静态链接时会重复定义格式化函数。[打包脚本](../../coffee/jit/tools/build-lib.sh)将隐藏符号改为局部绑定后，用 `nm` 检查对象、静态库和共享库，三者对外定义的名称都与 [cfjit.cfc](../../coffee/jit/include/cfjit.cfc) 的 13 个声明一致。定向复跑 [test_embed.cf](../../coffee/jit/tests/test_embed.cf) 通过。Coffee 宿主使用内置链接器，包含同名 `boot` 和 f-string，返回预期的 73。C 静态宿主和 Python ctypes 动态宿主也通过。

[调用对照](jit-ecosystem.md#同一模块的三种按名调用)共 18 组 × 3 条路径。用最终打包的对象重跑其中 36 次库调用，输出和诊断与打包前的无格式化宿主逐字节一致。另测 worker 超时。尚未验证同进程多线程或沙盒按名调用。

## 支配分析、增量扫描和静态回放（2026-12-13）

基线 `059bace`，Linux x86-64。运行 [build-from-seed.sh](../../coffee/driver/tools/build-from-seed.sh) 刷新两份种子并核对解压后的产物。第一代和第二代逐字节一致。AArch64 和 RV64 在 QEMU 用户态重新生成自身，分别与输入相同。耗时、RSS、磁盘开销和 C 对照见[性能实测](../explanation/performance.md)。

| 编译器 | 字节 | SHA-256 |
|---|---:|---|
| x86-64 | 1,523,472 | `70cf7e496d95fd6bdfbad54bd97e892c5c90b58c85ddf057467e6f178d39e5b0` |
| AArch64 | 1,679,104 | `93f446b7b6cbd843a53ef79b82452899983415200e5f3674cc766a0f6b06fa34` |
| RV64 | 1,771,008 | `39816f21822938230a8733b9f26276a8af9b0ec71644bdf437b9fb0a4d28a768` |

使用本轮工具执行 `tea test --compiler "$W/coffee2" -j 2` 并核对每个文件的状态。**14 个包、282 个测试文件全部通过**。lexer 9、parser 13、sema 7、types 10、own 9、ir 72、rt 6、ld 12、jit 12、prof 3、driver 39、tea 10、compat 63、std 17。IR、驱动和兼容套件在允许进程跟踪和泄漏检查的环境中运行。

| 验收项 | 结果与边界 |
|---|---|
| 整编与增量 | 旧、新工具在相同基线上生成的主对象、整编、冷增量、修改与还原产物分别相同。当前源码的 126 个增量单元使用 `--verify` 与 `-j 1`、`-j 2` 生成相同程序，输出用法一致，退出 2 |
| 前端 | [重名诊断](../../coffee/sema/tests/test_decls.cf)覆盖哈希冲突和别名遮蔽。[分段记号](../../coffee/driver/tests/test_module_tokens.cf)对照完整分词、续行、跨段注释、CRLF、插值、损坏与等长编辑。独立审查发现写缓存可能截断同名程序，修复后另验 `-o cache/tokens-1` 遇 E200 仍保留原程序 |
| IR | [SSA 封块](../../coffee/ir/tests/test_lower_predecessors.cf)验证失效边与参数顺序。[支配分析](../../coffee/ir/tests/test_opt_dom.cf)覆盖跳转穿透、新建前置块、不可达环和 switch 平行边。[CSE](../../coffee/ir/tests/test_opt_cse.cf)检查兄弟分支与加载失效。[寄存器](../../coffee/ir/tests/test_lscan_int.cf)检查区间端点和寄存器合并 |
| 回放 | [大文件回放](../../coffee/driver/tests/test_incremental_relink.cf)检查 64 KiB 边界、第二块损坏和截断，保留写后逐字节回读。独立副本的 x86-64、AArch64、RV64 回放均与强制全链产物相同 |
| x86-64 | [指令选择](../../coffee/ir/tests/test_x86_mask_select.cf)保留除法等有风险的分支。候选生成的条件移动被沙盒拒绝，集成版在两种沙盒保留原分支并通过验证。[4,096 组输入](../../coffee/ir/tests/test_x86_mask_select_run.cf)通过原生测试，去除失败打印的同一负载也通过 JIT 和两种沙盒 |
| 差分与语料 | 种子 20261214，32 例、64 次原生运行、8 组诊断、10,000 次词法随机对照，均无差异。所有权语料通过 121 个编译器与测试入口、17 个标准库入口。C 声明核对 173 个函数和 1 个类型 |
| 跨平台 | [跨架构检查](../../coffee/driver/tools/cross-gates.sh)通过。四组静态目标和两个沙盒各 191 例，另含三个实验目标共 60 次直接执行、15 次对象检查、12 次 LLD 链接执行、105 次预期拒绝。Win64 [专项](../reference/windows-backend.md)在 Wine 通过，191 个兼容 COFF 和两档 ABI 专项均与旧版一致，未运行这些兼容 PE。未验证远端 CI 或交叉目标真机 |

## JIT 启动、计算与资源回收（2026-12-13）

在 Linux x86-64 的逻辑核 7 上运行 [bench-native.sh](../../coffee/jit/tools/bench-native.md)。集成工具生成一个 CIR 和一个静态程序。分别核对运行模式、退出码、10,000 步结果 1043618065 和 10,000,000 步结果 1768507984。前五轮各四项取中位数，第六轮单独测整个进程的峰值 RSS，24 次均通过。

| 场景 | 计时范围 | 耗时 | 峰值 RSS |
|---|---|---:|---:|
| 空镜像缓存 | 新进程启动至退出，含生成、写缓存和短计算 | 7.703 ms | 3,592 KiB |
| 镜像缓存命中 | 新进程启动至退出，含短计算 | 3.804 ms | 2,056 KiB |
| JIT 长计算 | 缓存命中后的循环 | 57.118 ms | 2,056 KiB |
| 静态程序长计算 | 同一循环 | 57.010 ms | 256 KiB |

以上是 CLI 路径。还没有测量常驻实例的调用延迟、并发吞吐与完整资源回收。集成后的 JIT 12 个、cfprof 3 个测试文件均通过。以下两项来自基于 `059bace` 的独立副本。

- [导出索引](../../coffee/jit/tests/test_exports.cf)在保留一个宿主名称的情况下分批装卸 131,072 个不同名称，最终保存 131,073 → 257 个，所计缓冲区容量 25.0 MiB → 50.6 KiB。同一组 1,024 个名称重复装卸 256 次无需重建。跨模块依赖、失败回滚和成功重绑定通过。嵌入层另存的模块历史仍会增长。
- [cfprof](../../coffee/prof/tests/test_report.cf)先比较完整地址，再取缓存 ID，二分查找对非负中点使用右移。每组 60,000 条、每条 16 帧，五轮报告耗时中位数分别为重复栈 7.83 → 7.76 ms、低重复 113.29 → 102.39 ms、先冷后热 60.57 → 55.52 ms。报告和折叠栈六份输出均一致。与同样优化二分查找的无缓存对照相比，低重复报告仍慢约 5.9%。

## 分阶段优化集成（2026-12-13）

从 `bccca0d` 的种子自举。第一代由旧运行时链接，第二代起使用新版。x86-64 第二代、第三代与三次当前源码自编译产物逐字节相同。AArch64 和 RV64 在 QEMU 用户态自举达到固定点。两份压缩种子解压后与产物分别一致。

| 目标 | 字节 | SHA-256 |
|---|---:|---|
| x86-64 | 1,516,600 | `875505394d1dc47ee55f4a283902a157ce926b5301363b643373098eeb6224e2` |
| AArch64 | 1,668,024 | `628c3c7fa34f4e600023af5137d226086bae2a1e2c3d8b2035fcd4b9d2541407` |
| RV64 | 1,759,544 | `cb5891a90326683146e6d13395b19c9f300ba7e14e36b81fb0900194def4effe` |

逐包执行 `tea test --compiler "$W/coffee2" -j 2` 并逐个核对状态文件。**14 个包、275 个测试文件全部通过**。lexer 9、parser 13、sema 7、types 10、own 9、ir 66、rt 6、ld 12、jit 12、prof 3、driver 38、tea 10、compat 63、std 17。已含下一节的 42 个文件。IR、驱动与兼容套件在允许跟踪子进程和泄漏检查的环境中执行。

| 验收项 | 结果 |
|---|---|
| 等价性 | 新旧工具对基线和当前源码生成的两对 x86-64 主对象分别逐字节相同。`test_generic.cf` 的 `-g --pic` 对象在 `-O0`、`-O2` 下也分别一致。[四对测量](../explanation/performance.md)覆盖整编、空缓存、无修改、修改和还原。当前源码的 125 个增量单元在 `-j 1` 和 `-j 2` 下生成相同程序，用法输出一致，均退出 2 |
| 前端 | [字符分类](../../coffee/lexer/tests/test_tokens.cf)覆盖 256 个字节。[函数声明](../../coffee/types/tests/test_call_params.cf)覆盖重名、哈希冲突、缺失的类型实参、导入和前向引用。[所有权](../../coffee/own/tests/test_liveness.cf)覆盖嵌套循环带回的已删除状态和借用 |
| IR 和后端 | [定义表](../../coffee/ir/tests/test_lower.cf)验证覆盖、扩容与高位块号。[循环识别](../../coffee/ir/tests/test_opt_loops.cf)验证嵌套、多回边、双入口和自环。[寄存器](../../coffee/ir/tests/test_reg_masks.cf)对照 512 组限制。[静态镜像](../../coffee/ld/tests/test_image.cf)包含空节、BSS 和未分配节 |
| 运行时 | [内存复制](../../coffee/rt/tests/test_memcpy.cf)用分组字节模型核对 9,010 组长度、对齐、重叠与返回地址。独立候选另测 x86-64 的 `-O0` 和 QEMU AArch64、RV64 |
| 差分与语料 | 种子 20261213，32 例、64 次原生执行、8 组诊断，词法随机对照 10,000 例，均无差异。所有权语料通过 115 个编译器及测试入口和 17 个标准库入口。C 声明核对 173 个函数和 1 个类型 |
| 跨架构 | [cross-gates.sh](../../coffee/driver/tools/cross-gates.sh) 通过，AArch64、RV64、RVA22、RVA23 静态和两个沙盒各 191 例。三个实验目标包含 60 次直接执行、15 份对象结构检查、12 次 LLD 链接后执行和 105 次预期拒绝，未跳过 |
| Win64 | Wine 10.0 分别运行 `-O0`、`-O2` 的 [PE 专项](../../coffee/ir/tools/winabi/pe.cf)，退出 73，35 字节输出精确相同。两档专项和 191 个兼容程序的 COFF 对象均与旧版一致。191 个兼容 PE 本轮未执行 |

独立副本中，所有权求解的块执行次数从 73,778 降至 42,335，边传播次数从 96,015 降至 53,114。1,315,265 项状态、可达性和借用父关系数据完全相同。链接器单独构建内存镜像，11 对中位数从 15,260 降至 10,717 微秒，每轮包含 24 次构建。两组独立对照均未计入整编加速比。未验证 Windows 或交叉目标真机及远端 CI。

## JIT、项目工具和标准库（2026-12-13）

下列数据来自以 `bccca0d` 为起点的独立对照，计时范围各不相同。集成后用同一个自举编译器重建并运行 JIT 12、Tea 10、cfprof 3、标准库 17 个测试文件，42 项全部通过。

| 组件 | 验收边界 | 独立测量 |
|---|---|---|
| [JIT 导出](../../coffee/jit/tests/test_exports.cf) | 按哈希定位后比较完整名称。第一个有效定义优先，卸载只清除相应地址，名称编号留到上下文释放 | 4,096 个符号的导出阶段中位数 113.08 → 2.02 ms。未测整个应用的启动时间 |
| [Tea 测试缓存](../../coffee/tea/tests/test_cache.cf) | 从项目目录批量解析三个路径，仍在测试目录解析 `timeout`。相同内容指向不同真实路径时失效 | 149 个源文件，20 对命中中位数 65.57 → 59.05 ms |
| [cfprof](../../coffee/prof/tests/test_report.cf) | 每次遍历独立使用 1,024 槽地址表，碰撞时核对完整地址。含 ELF、JIT、地址零和基址变化。两组合成输入的报告和折叠栈与旧版逐字节相同 | 各 6 万条、每条 16 帧，五轮中位数。重复栈报告 41.45 → 16.69 ms，低重复报告 **116.32 → 122.62 ms**。折叠栈分别为 152.20 → 129.77 和 252.02 → 255.72 ms |
| [标准库 JSON](../../library/std/tests/test_json_errors.cf) | 无转义键按字节直接比较，遇到首个转义时补入前缀。校验匹配后的其余字段、重复键、非法 UTF-8 和错误偏移，数组释放后结果仍有效 | 128 字段、12,000 次查询，三对均为 0.52 → 0.29 s。转义密集输入未测速，读取 K 个字段仍需 K 次扫描 |

## 整编分段与解析存储（2026-12-13）

基线 `bccca0d`。仅加计时的候选编译同一份基线源码，产物与旧种子逐字节相同。一次 `-j 1 --time` 的 `object` 为 2,255 ms，七项明细依次为 84、172、166、580、685、403、165 ms。只用它定位热点。集成候选的 [计时范围](../../coffee/driver/tests/test_time.cf)、[解析复用](../../coffee/driver/tests/test_parse_reuse.cf)和[插值记号对照](../../coffee/parser/tests/test_source_bytes.cf)三项通过。覆盖计时开关前后的静态产物、单元计时、多字节字符、嵌套插值、错误位置和增量命中。

## 增量前端与静态链接回放（2026-12-13）

`6754181` 的 x86-64 种子可直接编译本轮源码，结果与最终自举第一代、第二代逐字节相同。两份压缩种子解压后分别与构建产物一致。AArch64、RV64 交叉构建的编译器在 QEMU 用户态再次编译自身，产物分别与各自输入一致。

| 目标 | 字节 | SHA-256 |
|---|---:|---|
| x86-64 | 1,517,872 | `97624085ac5c9904d4ec444bcf363cf2171ec1fcd347613f25624248fb626da2` |
| AArch64 | 1,668,576 | `8ecbad1704c95dde99d290eb192c4936b495f5fd0eff46d3c4245cae7a68fa9a` |
| RV64 | 1,760,016 | `5193e62f5d9ded092a2f38ac1db717a011eeef50db325b439af92eb2033c69e0` |

用同一套自举工具在各包运行 `tea test --compiler "$W/coffee2" -j 2`，逐项核对状态文件。**14 个包、269 个测试文件全部通过**。lexer 9、parser 13、sema 7、types 9、own 9、ir 64、rt 5、ld 12、jit 11、prof 3、driver 37、tea 10、compat 63、std 17。driver、ir、compat 运行环境允许 GDB、内存泄漏检查和跟踪子进程。

| 验收项 | 结果 |
|---|---|
| [数据流与编辑序列](dataflow.md#编辑序列回归) | 17 步编辑、22 对热冷构建。另有[声明索引](../../coffee/driver/tests/test_binding_reuse.cf)、[语法记录](../../coffee/driver/tests/test_incremental_suites.cf)、[记号归组](../../coffee/driver/tests/test_incremental_keys.cf)、[文件读写](../../coffee/driver/tests/test_file_io.cf)和[字节摘要](../../coffee/driver/tests/test_cache_bytes.cf)回归。 |
| [单行遮蔽](../../coffee/driver/tests/test_alias_inline.cf) | 修复前单行循环后的别名误调同名函数，返回 43。修复后普通展开和增量结果均选中预期函数。只改被遮蔽的函数后仍返回 7，重用两份别名改写。覆盖单行函数参数、异常绑定、嵌套循环和插值。 |
| [输出保护](../../coffee/driver/tests/test_incremental_relink.cf) | 输出与 `build.manifest`、`build.relink` 重名或通过路径别名、软硬链接指向同一文件时，原候选四例均覆盖程序。修复后四例都能执行并返回 7。 |
| 静态 ELF | x86-64、AArch64、RV64 各三轮。非入口代码立即数编辑 9 次均回放，等长只读数据编辑 9 次均完整链接。18 对产物与强制重链接结果逐字节相同，含首次构建共执行 45 次，退出码均符合预期。 |
| 并行与整编 | 当前源码分别使用空缓存和 `-j 1`、`-j 2` 编译 124 个单元，可执行文件与用法输出相同，均返回 2。固定输入的三对测试中，整程序、原始增量、编辑后增量产物分别与同模式基准字节相同。见[性能实测](../explanation/performance.md)。 |
| 差分和语料 | [差分](../../coffee/driver/tools/differential.cf)种子 20261213，32 例、两档优化、64 次原生执行、8 组诊断通过。语料通过 112 个编译器与测试入口、17 个标准库入口，C 声明核对 173 个函数、1 个类型。 |
| [跨目标](../../coffee/driver/tools/cross-gates.sh) | AArch64、RV64、RVA22、RVA23 静态及 AArch64、RV64 沙盒各 191 例，共 1,146 例。三个实验目标共 60 次直接执行、54 次拒绝，15 份 ELF 对象结构通过检查。LLD 独立链接后 QEMU 运行 12 次均返回 60，另有 6 次缺符号、45 次驱动拒绝。无跳过。 |
| [Windows](../reference/windows-backend.md) | Wine 10.0、MinGW-w64 GCC 13-win32，两档优化的 PE 专项及 191 个兼容程序通过。 |

候选版另外修改了编译器自身的非入口文件。私有正文只重编 1 个对象，常用接口重编 26 个，两次均与同参数空缓存逐字节一致。接口改动触发完整重解析时发现 `suites` 沿用旧记录，最终版补上了重新发布及回归检查。该候选实验与上表最终版分开计。未验证远端 CI、Windows 或交叉目标真机、并发写同一缓存。

## 词法、可重定位对象和工具集成（2026-12-13）

用 `912f379` 的种子构建。Linux x86-64 的第一代与第二代逐字节一致。下表按解压后的静态程序统计。AArch64 和 RV64 交叉产物分别在 QEMU 用户态编译同一份源码，与各自输入逐字节一致。AArch64 还与仓库种子一致，RV64 不提交种子。

| 目标 | 字节 | SHA-256 |
|---|---:|---|
| x86-64 | 1,494,432 | `8877bd8c0a4671f07ff9c5078e3873383e0a64c7701fbb8d4416d006fb3d175a` |
| AArch64 | 1,643,808 | `548063e77765e767fa9577de11cc932ea9abb7706261ceff83958eb572aea98d` |
| RV64 | 1,734,192 | `59b9245475c9416002fe418b87c7346f0e94586929d34332a1b7d4e5db5033e9` |

[包测试](../how-to/run-the-tests.md)使用同一编译器，关闭测试结果复用，各包 `-j 2`。需要泄漏检测、GDB 或跟踪子进程的包在允许跟踪的环境中执行。共 **14 个包、260 个测试文件**。lexer 9、parser 13、sema 7、types 9、own 9、ir 64、rt 5、ld 11、jit 11、prof 3、driver 29、tea 10、compat 63、std 17。首次 Tea 有一个旧测试将含分号的字符串作为 `--top` 传入。保留拒绝该数值的检查，另用含单引号和分号的路径核对实际参数。受影响文件单独复验通过。追加末行截断的采样映射测试也通过，所有文件最终状态均为 0。

| 范围 | 验收结果 |
|---|---|
| 词法和导入 | 独立新旧词法对照覆盖 907,934 个真实记号、65,536 个双字节组合与 10,000 组随机输入，五列相同。修复最后一条候选导入末尾漏读 LF 导致的续行误报。[回归](../../coffee/driver/tests/test_binding_work.cf)涵盖 CRLF 和通配导入。独立 32 组对照一致。 |
| 前端和原生执行 | 固定种子 20261212，词法随机 10,000 例零差异，编译器差分 32 例、64 次运行、8 组诊断通过。语料检查通过 112 个编译器与测试入口、17 个标准库入口。内置 C 声明核对 173 个函数和 1 个类型。 |
| 并行确定性 | 当前编译器源码在两个空缓存中分别以 `-j 1`、`-j 2` 编译 120 个单元。两个增量产物及用法输出相同，均返回 2。整程序性能及固定旧输入的三对测量见[报告](../explanation/performance.md)。 |
| [跨目标脚本](../../coffee/driver/tools/cross-gates.sh) | AArch64、RV64、RVA22、RVA23 静态及 AArch64、RV64 沙盒各 191 例，共 1,146 例。三个实验目标另有 60 次直接执行、54 次拒绝。15 份 [ELF 对象](scalar-objects.md)通过结构检查，LLD 两种布局下 12 次 QEMU 执行均返回 60，另有 6 次缺符号和 45 次驱动拒绝，无跳过。 |
| [Windows 后端](../reference/windows-backend.md) | Wine 10.0，MinGW-w64 GCC 13-win32，两个 PE 专项及 191 个兼容程序通过。 |
| [JIT](../../coffee/jit/tests/test_cim.cf) 与[采样](../reference/cfprof.md) | CIM3 检查 16 次生成、12 次命中。新旧工具、验证开关、目标和输入均有反例。真实原生采样捕获 1,396 个样本。两次 `tea prof --jit --hz 120 --seconds 1` 各 119 个样本，均定位到循环第 4 行、返回 124，映射已清理，第二次沿用首次写出的映像。 |
| [项目工具](../reference/tea.md)和[标准库](../../library/std/README.md) | 离线安装、两层静态库和 FileWriter 在同一项目运行。只替换静态实现后复用 8 个单元，重链接结果从 42 变 43，测试重跑再命中。带测试产物打包的 x86-64 归档含 35 个库文件，无测试缓存，校验和及安装通过。另用前一阶段编译器交叉验证写入、短写和离线安装，AArch64、RV64 在 QEMU 下均通过。 |

本地未运行远端 CI，未验证 Windows、ARM、RISC-V 及三个实验目标的真机。实验目标限固定 64 位整数调用，LLD 只用于独立检查，尚未接入 Coffee 通用链接器。

## 导入、取址复用和静态链接集成（2026-12-13）

从 `766c99f` 的种子引导。x86-64 第二代和第三代逐字节相同，1,484,736 字节，SHA-256 前缀 `bdb6dd79183a`。AArch64 交叉种子 1,632,112 字节。采用 [Tea 的常规测试流程](../reference/tea.md)，不启用结果缓存，每包 `-j 2`。

- 13 个包 **250 个文件通过**。lexer 8、parser 13、sema 7、types 9、own 9、ir 64、rt 5、ld 11、jit 10、driver 28、tea 8、compat 63、std 15。198 个直接通过。沙箱的进程跟踪限制影响 IR 35、compat 15、GDB 和采样各 1 个，使用同一工具和测试二进制在原目录复验，52 个全部通过，保留泄漏检测。
- [导入回归](../../coffee/driver/tests/test_binding_work.cf)覆盖隐式标准库、插值、遮蔽、重复路径和损坏索引。[取址交接](../../coffee/ir/tests/test_addr_handoff.cf)和[逐单元优化](../../coffee/ir/tests/test_selected.cf)分别验证事实不足时的回退以及外部候选的可达性。字段和方法同名的测试覆盖语义、类型及实际执行。
- [静态库依赖](../../coffee/tea/tests/test_native_deps.cf)曾复现只更换归档后仍命中测试缓存。现在 Tea 和驱动共用对象选择函数。命中后把一个归档成员改为返回 24，应用退出码由 42 变为 43，测试重跑并按预期失败。
- 追加同目录 `.o` 覆盖归档、原地替换对象、移除对象后回到归档的回归，单项复验通过。另用两个空缓存分别以 `-j 1` 和 `-j 2` 编译当前编译器，每次 119 个单元。生成物逐字节一致，均输出用法并返回 2。两份压缩种子解压后也各自与对应构建产物一致。

## 借用摘要、指令选择和静态堆集成（2026-12-13）

从 `7799c01` 的工具开始，以 `build-from-seed.sh --refresh` 生成两份种子。x86-64 自举第二代与第三代逐字节一致，解压两份提交种子分别与所建文件比较通过。x86-64 为 1,471,776 字节，SHA-256 为 `76c58b4ce645d693dbc2c2cc3cf30b8651b1f20af03ee0bedf5e0a7c5e553098`。AArch64 交叉种子为 1,615,408 字节。

在工具目录优先的 PATH 下执行 `tea test --compiler "$W/coffee2" -j 2`。合成版本的首轮定向验证 **54 个测试文件通过**。

| 范围 | 结果 |
|---|---|
| driver | 6/6，包含三个增量测试、解析复用、标量后端和宽整数。新增 [16 次构建](../../coffee/driver/tests/test_incremental_origins.cf)覆盖借用转发、方法、编号变动、互递归、坏记录和失败后恢复。 |
| tea、parser、rt、ld、own | 分别为 7、13、5、10、9 个文件，全部通过。包括选择性测试缓存、短树与整树对照、堆回收、重定位后原地整理文件和借用来源固定点。 |
| ir | 4/4，`test_scalar_branches`、`test_x86_binops`、`test_x86_binops_run`、`test_coff`。 |
| 附加核验 | 三个标量目标的运行日志为 60 次 PASS、54 次 REJECT，无跳过。[差分](../../coffee/driver/tools/differential.md)种子 20261212 的 32 例共 64 次原生执行、8 项诊断均通过。 |

本轮计时见[同输入对照](../explanation/performance.md)。本节不代表全部包、Wine 或跨架构自举已针对该快照复验。

## 宽整数修复后的复验（2026-12-13）

独立检查发现，`704459c` 把超过有符号上限的正整数字面量统一读成了 `-1`。给 `u64` 赋值时，合法高位丢失，越过 2⁶⁴−1 的输入也能通过。[类型检查](../../coffee/types/src/typer.cf)现用无符号数累积，乘加前检查溢出，单独处理有符号最小值。各后端读取相同的 64 位值。

| 检查 | 结果 |
|---|---|
| [宽整数和循环回边](../../coffee/driver/tests/test_wide_literals.cf) | x86-64 本机及三个实验目标各跑两档优化、每档 8 例。修复前 48 例失败，修复后 56 次运行和 8 次溢出拒绝全通过，无跳过。 |
| [完整跨平台脚本](../../coffee/driver/tools/cross-gates.sh) | 本地退出 0。三个新目标的基础矩阵通过。AArch64 与 RV64、RVA22、RVA23 静态各 191 例，AArch64 与 RV64 沙盒各 191 例，共 1,146 例通过。 |
| 自举 | 两份种子已刷新，重建报告 `seed is current`。x86-64 原生、AArch64 与 RV64 在 QEMU 下均逐字节复现，体积分别为 1,448,832、1,583,088、1,670,544 字节。 |
| 定向回归 | 类型包 8 个文件，驱动缓存、增量语义、模块自举 3 个文件，语料检查 101 个入口均通过。差分种子 20261212 的 32 例、64 次原生执行、8 项诊断通过。 |

本次更新后未重跑下表的全部包、Wine 或计时。x86-64 编译器 SHA-256 为 `b31f4f5262e1266d7c1a88812a017ec73b7ae437c3ab2670c7f9689102e6af4e`。

## 集成版 704459c 验收记录（2026-12-13）

主仓库在 `dc27ead` 上集成。复验时按[自举说明](../../coffee/driver/README.md#bootstrap-on-linux)将对应版本的工具构建到 `W`，设置 `export PATH="$W:$PATH"`，在各包目录执行 `tea test --compiler "$W/coffee2" -j 2`。包目录为 `coffee/<包名>`，标准库为 `library/std`。下文的 `target/join` 路径是当次测量使用的临时目录，未随源码保留。

首轮计数取自 `target/join/accept/test-*.log` 各文件末行，文件名中的 `*` 对应下表包名。**共 230 项，沙箱内首轮通过 180 项，余下 50 项在沙箱外逐一重跑原二进制，全部退出 0。** 复跑未重新编译，不重复计入总数。

| 包 | 选中 | 首轮通过 | 首轮失败 | 沙箱外复跑通过 |
|---|---:|---:|---:|---:|
| lexer | 8 | 8 | 0 | 0 |
| parser | 12 | 12 | 0 | 0 |
| sema | 6 | 6 | 0 | 0 |
| types | 8 | 8 | 0 | 0 |
| own | 8 | 8 | 0 | 0 |
| ir | 58 | 25 | 33 | 33 |
| rt | 2 | 2 | 0 | 0 |
| ld | 9 | 9 | 0 | 0 |
| jit | 10 | 10 | 0 | 0 |
| driver | 25 | 23 | 2 | 2 |
| tea | 6 | 6 | 0 | 0 |
| compat | 63 | 48 | 15 | 15 |
| std | 15 | 15 | 0 | 0 |
| **合计** | **230** | **180** | **50** | **50** |

`ir` 的 33 项和 `compat` 的 15 项受沙箱内 LeakSanitizer（LSan）的 `ptrace` 限制影响。`driver` 的两项分别是 [test_gdb.cf](../../coffee/driver/tests/test_gdb.cf)（GDB）和 [test_perf.cf](../../coffee/driver/tests/test_perf.cf)（cfprof）。首轮日志保留原始失败记录。

| 专项 | 集成版结果 |
|---|---|
| [差分](../../coffee/driver/tools/differential.cf) | `seed=20261212 cases=32 native_runs=64 diagnostics=8`，全部通过。重放命令见下节。 |
| 引导种子 | `--refresh` 后在 `target/join/accept/refresh-check` 重新构建，`gen1 = gen2` 逐字节一致，`target/join/accept/bootstrap.log` 报告 `seed is current`。 |
| QEMU 自举 | AArch64 直接使用交叉种子，RV64 用本轮驱动交叉编译。模拟执行各自的编译器再生成自身，分别为 1,582,784 和 1,670,272 字节，均逐字节相同。 |
| [本地依赖示例](../../coffee/tea/examples/local/app/coffee.toml) | 测试 1 项通过，原生冷构建 10 单元，第二次命中整个清单。两次原生和 JIT 均输出 `coffee:4096`。 |
| Win64 | [test_coff.cf](../../coffee/ir/tests/test_coff.cf) 检查普通 `main` 与导出 `c def` 的非易失寄存器保存约定。[pe.cf](../../coffee/ir/tools/winabi/pe.cf) 的 `-O0`、`-O2` 两个 PE 在 Wine 10 下均精确输出 `win64 1.25 -7 3.50 9.75 12345678901`，退出码均为 73。 |
| [三个实验目标](../../coffee/driver/tests/test_scalar_targets.cf) | `loongarch64-linux`、`ppc64le-linux`、`mips64el-linux` 各通过 6 次 QEMU 运行和 9 项预期拒绝，共 18 次运行、27 项拒绝。 |

专项按验证内容列出，包内用例不另加到 230 项中。跨平台结果仅覆盖上述 COFF 检查、Wine 和 QEMU 等已列项目。目标平台真机和远端 CI 未验证。[性能结果与测量条件](../explanation/performance.md)按各自标注的版本查阅。

## 最小复验

以下保留 `dc27ead` 的 `-j 1` 基线。在独立源码副本根目录用 Bash 执行，工具目录只读，每轮用新的工作目录。先在仓库根目录按[构建指南](../how-to/build-the-compiler.md)准备当前工具，再设置 `C` 和 `PATH`，确保按名字调用的工具也来自同一版。

| 编译器 | SHA-256 |
|---|---|
| 基线 `dc27ead` | `d8e9415fda01b10a2052e2b21326525c6a1c7f57e58a35efd3211fe374b7ecb7` |
| 集成版 `target/join/accept/final/coffee2`（与刷新后 `refresh-check/gen1`、`gen2` 一致） | `25f044e32f27bb8725e069e5db1c416c6f81b42fc6ccb79672533456c76e1c95` |

```bash
set -eu
W="$PWD/target/coffee-seed"
mkdir -p work
D=$(mktemp -d "$PWD/work/validation.XXXXXX")
export TMPDIR="$D" TMP="$D" TEMP="$D"
C="$W/coffee2"
export PATH="$(dirname "$C"):$W:$PATH"
sha256sum "$C"
(cd coffee/driver && tea test --compiler "$C" -j 1 tests/test_config.cf tests/test_diagnostics.cf)
```

核对包内 `target/test/list` 选中这两项，再看各自的 `status`、`compile.log` 和 `run.log`。零选中、跳过、工具缺失都不能记通过。下表的包测试沿用上述命令，换包和文件名即可。新增用例用现行 Coffee 语法。

| 范围 | dc27ead 可复验的入口 | 候选版通过条件 |
|---|---|---|
| 导入、改写与诊断 | driver 的 [test_modules.cf](../../coffee/driver/tests/test_modules.cf)、[test_json_decode.cf](../../coffee/driver/tests/test_json_decode.cf)、[test_diagnostics.cf](../../coffee/driver/tests/test_diagnostics.cf) | 同名遮蔽、重复导入、生成代码绑定正确。错误仍拒绝，核对错误码、原文件、行列和顺序。解析复用另记每份源码的扫描、解析次数及新增声明 |
| 移动、借用与错误出口 | own 的 [test_origins.cf](../../coffee/own/tests/test_origins.cf)、[test_error_flow.cf](../../coffee/own/tests/test_error_flow.cf)，ir 的 [test_propagation.cf](../../coffee/ir/tests/test_propagation.cf)、[test_catch.cf](../../coffee/ir/tests/test_catch.cf) | 对照 [load_config 四条路径](baseline.md) 的资源取得、转移、逆序清理和错误传播。[test_config.cf](../../coffee/driver/tests/test_config.cf) 检查成功、缺文件和字段类型错，读失败另查 IR 或注入故障。每份已取得且未转移的资源只释放一次 |
| 降低与优化 | ir 的 [test_verify.cf](../../coffee/ir/tests/test_verify.cf)、[test_opt_ownership.cf](../../coffee/ir/tests/test_opt_ownership.cf)、[test_opt_edge.cf](../../coffee/ir/tests/test_opt_edge.cf) | `--verify` 无错，`-O0` 与默认优化的输出、退出码、陷阱和副作用一致。对象消除要测逃逸和别名，循环要测尾部、重叠和越界。另记分配点、代码大小与程序运行时间 |
| CIR、JIT 与位置 | ir 的 [test_cflib.cf](../../coffee/ir/tests/test_cflib.cf)、[test_lines.cf](../../coffee/ir/tests/test_lines.cf)，tea 的 [test_jit.cf](../../coffee/tea/tests/test_jit.cf) | 同目标原生与 JIT 行为一致，`-g --emit-cir` 的 `.map` 随源码更新。记录实际使用的 cfjit 版本，跨目标重新选择运行时 |
| 项目与标准库 | tea 的 [test_build.cf](../../coffee/tea/tests/test_build.cf)，library/std 的 [test_fs.cf](../../library/std/tests/test_fs.cf)、[test_strings.cf](../../library/std/tests/test_strings.cf) | 项目依赖接入后再测相对路径、菱形、重名、环和仅测试依赖。核对实际搜索顺序及 build、test、JIT 的选包结果 |

集成版新增的 `test_parse_reuse.cf`、`test_incremental_cache.cf`、`test_incremental_semantics.cf`、`test_private_objects.cf`、`test_opt_jam.cf`、`test_deps.cf` 和 `test_maps.cf` 等已计入各包，均不计入 `dc27ead` 的测试数。解析入口变更还要核对 `--emit-flat`、`--emit-obj`、`--emit-cir` 和用候选源码重建的 [corpus](../../coffee/driver/tools/corpus.md)。

涉及多阶段时，可按 [CI](../../.github/workflows/ci.yml) 补 [Coffee 差分测试](../../coffee/driver/tools/differential.cf)，比较参考解释器、默认优化和 `-O0`。失败保留种子与用例编号，用 `--case N` 替换 `--cases 32` 重放。

```bash
"$C" coffee/driver/tools/differential.cf -j 1 --no-cc -o "$D/differential"
"$D/differential" "$C" --seed 20261212 --cases 32 --diagnostics
```

## 缓存与并发

**基线 `dc27ead`。** 按源文件生成对象，`key_current` 检查键和对象非空。[Tea 回归](../../coffee/tea/tests/test_incremental.cf)覆盖注释、小函数、签名和传递依赖。即使报告 `0 compiled`，也仍须展开、解析、算键和链接。

**集成版。** 按[增量缓存说明](../../coffee/driver/INCREMENTAL.md)区分各层复用，单看 `0 compiled` 无法判断是否跳过链接。

- 内置静态链接成功后可发布 `build.manifest`，用于复用**最终产物**。[清单检查](../../coffee/driver/src/incr_hit.cf)核对编译器、工作目录、命令行、源文件内容、搜索时未命中的路径、缓存记录与输出。命中时报告 `(manifest hit)`，开启 `--time` 还会显示 `cache hit`。此时跳过依赖展开、解析、对象键计算和链接。
- 清单未命中时可复用各文件的**导入索引** `.imports`，继续搜索路径并检查语义。`bindings` 在图形状和声明稳定时复用位置与替换，`suites` 可以跳过已获语义批准的长函数正文。`--time` 的 `modules: P parsed, R reused` 分别统计导入索引的重建尝试和复用。
- **返回借用来源**由 `ownership` 保存，`--time` 单列函数检查、恢复和参与来源求解的数量。改变返回的形参时，要求热构建和空缓存均检出调用方的错误。
- [incr.cf](../../coffee/driver/src/incr.cf) 在复用**对象**前校验对象键、对象内容摘要和运行时标志，按需重编。静态链接时，`build.relink` 能验证对象不变或单对象等布局更新。对照时移走清单和重链接记录，逐字节比较强制完整链接的产物。动态链接和外部库仍走正常链接流程。回归见 [test_incremental_cache.cf](../../coffee/driver/tests/test_incremental_cache.cf) 和 [test_incremental_semantics.cf](../../coffee/driver/tests/test_incremental_semantics.cf)。

`tea test -j 2` 限制并发运行的测试数。集成版 `tea build` 已转发 `-j`，基线未转发。严格单进程测量直接调用 `coffee2 -j 1`。

每例从已成功的构建出发，只改一项，沿用原缓存和输出路径重建，再与**同版本、同输入、新空缓存**的结果对照，最后还原再测。记录实际重编集合及原因，另用整程序构建对照行为。两种编译模式可有不同的对象划分和内联结果。

| 扰动 | 预期与反例 |
|---|---|
| 无修改、等长改字节、只加空行 | 清单命中须证明跳过解析和链接。内容变化不能只查时间或长度。空行可复用语义，诊断和调试位置必须移动 |
| 调换 `-I`、新增再删除优先级更高的同名文件 | 旧文件即使未动也要重新选源，用不同返回值验证绑定，覆盖隐式标准库 |
| 普通函数体、可内联体、泛型、布局、借用来源或 `raises` | 接口和摘要稳定时记录多重编了谁。展开体变化须更新消费者，契约变化须重查调用方，故意留下不合法调用应失败 |
| 换编译器、目标或 ABI、优化、调试、运行时、`.cfc`、外部对象 | 隔离不兼容结果。无法验证动态链接、外部依赖或附属产物时走正常构建，核对真实架构和链接结果 |
| 损坏非空对象、删除输出、构建中断再试 | 新缓存须识别损坏并重编或重链。失败不能发布成功记录，旧文件仍在也不能当作新结果 |

**编译并发确定性单独验收。** 本次包测试的 `-j 2` 不覆盖此项。基线只有增量路径在共享前端之后按待编单元 `fork`。复验时在内存预算内将下节增量命令的 `-j 1` 分别换成 `-j 2`、`-j 4`，各用独立空缓存重复至少三次，确认实际有多个工作进程。覆盖菱形导入、互递归、同一泛型的多处实例化和多处错误。固定路径和选项，比较诊断顺序、初始化顺序、输出与退出码，对同模式静态产物用 `cmp`。时间行单列。当前每个缓存和输出只允许一个构建进程写入。

## 四条性能路径

用同一份编译器源码，固定机器、搜索顺序、默认优化和链接方式。计从启动到可执行文件可用的墙钟时间，实际执行链接时计入链接耗时。基线与候选分别使用新的 `D`，交替测量。对照[性能实测](../explanation/performance.md)时核对工具哈希、输入和环境，分开记录清单命中和仅对象全复用。

```bash
src=coffee/driver/src/main.cf
inc=()
for pkg in driver ir ld own types sema parser lexer; do
    inc+=(-I "coffee/$pkg/src")
done
measure_build() {
    /usr/bin/time -f 'wall_s=%e user_s=%U rss_KiB=%M exit=%x' \
        "$C" "$src" "${inc[@]}" -j 1 --time "$@"
}
measure_build -o "$D/whole"
measure_build --incremental "$D/cache" -o "$D/app"
measure_build --incremental "$D/cache" -o "$D/app"
```

1. **完整构建**不用增量缓存。**空缓存**用全新目录，单列首次成本。文件页缓存的冷热另记。
2. **无修改**原样重复最后一行，保留输出和缓存。**单文件修改**只在副本中把 `usage()` 的 `return 2` 改为 `return 3`，重跑最后一行，再还原重跑。无参数执行 `"$D/app"`，用 `rc=0; "$D/app" || rc=$?; echo "$rc"` 核对 2 → 3 → 2。
3. 各路径保留原始样本和范围，至少三对报中位数。无修改建议 21 次，另报 P95 和最大值。毫秒级用单调时钟包围整个命令，GNU time 的百分之一秒精度不足。单列 `--time` 阶段和编译、复用数，工作进程耗时不能相加当墙钟。
4. 单进程 RSS 用 KiB 除以 1024 得 MiB。并行另测独立 cgroup 的 `memory.peak`，避免累加共享页。按[路线表](roadmap.md)分别核对完整自举接近 1 秒、无修改静态构建低于 100 毫秒、完整编译峰值低于 200 MiB。分代列峰值，另列从原种子开始的全链峰值。

## 各目标与引导种子

按 [target.cf](../../coffee/ir/src/target.cf) 分目标记录生成对象、链接、模拟运行和真机运行。缺少工具时只填已验证层级。

| 目标 | 复验 |
|---|---|
| `x86_64-linux` | 本机跑上述正反例。涉及运行时或链接时分别核对静态与动态路径 |
| `aarch64-linux`、`riscv64-linux`、后者的 `-rva22`、`-rva23` | 在根目录设 `t=aarch64-linux`，逐个换目标运行 `(cd coffee && "$W/cross_cases" "$C" test_concat_two_variables --target="$t" --expect=1 -j 1)`。扩大覆盖时按 [QEMU 用例说明](../../coffee/ir/tools/cross_cases.md) 分开测原生代码和沙盒 |
| `x86_64-linux-ms`、`x86_64-windows` | 前者在 ELF 上核对 Win64 调用约定。后者跑 [test_coff.cf](../../coffee/ir/tests/test_coff.cf)，用 `"$C" coffee/ir/tools/a64progs/calls.cf --target=x86_64-windows -j 1 -o "$D/calls.exe"` 经 MinGW 链接。分别记录 Wine 和 Windows 的输出、退出码，另查入口保存寄存器 |
| 集成版 Win64 专项 | 按 [Wine 复验说明](../reference/windows-backend.md)构建 [wine_cases.cf](../../coffee/ir/tools/wine_cases.cf)，传入集成版编译器，省略 `--compat`，核对两档优化的输出和退出码 |
| 集成版三个实验目标 | 在 `coffee/driver` 运行 `tea test --compiler "$C" -j 2 tests/test_scalar_targets.cf`，检查 `run.log`。缺少相应 QEMU 时测试可跳过执行，只检查 ELF 的用例不计入运行次数 |

影响自举时，在副本根目录运行 [引导脚本](../../coffee/driver/tools/build-from-seed.sh)。脚本走整程序路径。先检查退出状态，再查种子状态。

```bash
coffee/driver/tools/build-from-seed.sh "$D/bootstrap" > "$D/seed.log" 2>&1
grep -F 'seed is current' "$D/seed.log"
```

记录 `gen1 = gen2` 或 `gen2 = gen3` 的字节比较。达到固定点仍可能报告种子旧。x86-64 主机同时比对本机和交叉生成的 AArch64 种子，AArch64 本机只核对自身。按 CI 另验 AArch64 真机自举及返回 42 的程序。只在明确更新种子时用 `--refresh`，随后从新目录复验。

## 短 AST 试验

按[三种方案](short-ast.md)先比 A 整树复用与 B 函数短树，再比 B 与 C 直接生成 SSA。B 的正文省略已有增量实现，逐函数释放与重开仍在实验，C 已暂停。对 `affine`（退出 42）、配置程序和自举分别记录函数总数、适用数、成功数、回退原因、重复读取字节、峰值存活节点、墙钟和 RSS。B 先追踪释放后回读，泛型、内联、诊断等依赖未解决时保留定义。C 对未支持结构回退且不残留写入，真实错误仍拒绝。用 [verify.cf](../../coffee/ir/src/verify.cf) 和运行结果对照，允许块号变化。语义差异立即停止，真实负载收益落在波动内则保留较简单方案。

## 结果记录模板

```text
日期 / 负责人 / 独立副本或集成版 / 改动与退出条件
基线与候选版本、入口、工具 SHA-256 / 输入版本与变更 / 工作目录
数据的生产者、消费者、失效条件与释放点 / 实际命中路径
主机、CPU、内存限制 / 目标、ABI、运行环境 / 完整命令、-I 顺序、-j、缓存初态
用例与反例 | 预期 | 基线 | 候选 | 通过/失败/未测及原因 | 日志路径
选中/通过/跳过数 / 输出、诊断、退出码 / 产物字节数与比较 / 重编与复用集合
路径 | 样本数 | 墙钟中位数、范围、P95 | RSS、整组峰值 | 阶段与计数 | 原始数据
目标验证层级 / 自举各代、固定点与种子状态 / 未覆盖风险
结论（保留、缩小或撤回）及依据 / 待复验项
```

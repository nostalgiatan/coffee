# Linux runtime comparisons

The [workflow](../../../../.github/workflows/runtime-performance.yml) uses
only files in the public Coffee repository, system tools and the Rust standard
library. It has read-only repository access and no external test data. Push
changes under the tracked paths on a `perf/**` branch or run locally from the
root of a clean clone with full history.

```sh
bash coffee/jit/tools/perf/run.sh /tmp/coffee-first 1
bash coffee/jit/tools/perf/run.sh /tmp/coffee-second 2
```

Use fresh output directories and a trusted checkout. These tests execute
native code from the selected commits. Each run builds the compiler from
the committed seed, checks the fixed point, builds static and shared JIT
libraries and builds each revision's Rust host and driver offline. The
candidate is HEAD. The default baseline is its first parent. Pass an
explicit trusted baseline commit as argument three to compare across
several changes. Both jobs verify both committed compiler seeds and
test the image builder, C embedding ABI, bindings, failures, timeouts
and cleanup before measurement. To replay the initial four-revision
comparison, use the scripts from the measured commit `c26af0b`.

Run on Linux x86-64 with glibc 2.33 or newer, procfs, pidfd support, Git,
GNU build tools, taskset, GNU time, Python 3.10+ and current stable Rust.
The workflow uses Ubuntu 24.04. Each runner builds independently. Within
a runner the measured processes inherit affinity to one allowed CPU.
Ten process pairs alternate order, starting in opposite directions on the
two runners. Keep the two comparisons separate when hardware differs.

## Reading the artifacts

* Each CSV gives nanoseconds per operation, sample counts, median, nearest
  rank P95 and P99, percentage change relative to A, and the number of
  pairs in which B had a lower median. The JSON files hold all observations.
  A negative change means less time. Check both runs and the pair counts
  before attributing a change to code. For ten observations P95 and P99
  both select the maximum. The reported tails of batch averages describe
  batches, not individual requests.
* Compiler time includes launching the process, verifying and emitting a
  small module. Runtime comparisons use the same candidate-built modules
  on both sides. The dynamic C probe reads bytes before timing. Its
  startup total includes opening the library through the first checked
  call. Teardown includes context close and unloading the library.
* The Rust driver links the archive, creates an owner, registers a callback,
  loads a module, checks the result and closes the owner. The separate
  checked call timer averages 4,096 calls. The serial map includes output
  allocation and writing 65,536 integers. Verification of every element
  and vector destruction follow the timed section.
* The wide module has 128 exported functions sharing a long name prefix.
  Each run checks rejection of a corrupted image and successful reuse of
  that owner. All exports are called and verified between load and close
  timers. Each side has 120 timed observations after warm-up.
* Worker and sandbox timings include process startup, transfer, execution,
  waiting and reaping. The driver checks the child list after every call
  and verifies descriptor counts at exit. Host timings use the shipped
  Python client on TCP loopback. New connections include a ping. Persistent
  request throughput is 1e9 divided by tcp_stream_per_request in ns.
* Each .time file contains user CPU seconds, system CPU seconds and peak
  RSS in KiB for one command. The Rust measurement includes children.
  The .heap files compare live glibc allocations across 512 library reloads
  after 128 warm-ups. Both revisions must pass the heap gate.
  Hashes, revision IDs, tool versions and CPU details accompany the data.

Timing changes are diagnostic on shared runners. A failed semantic check,
wrong result, timeout, missing probe or resource assertion fails the job.
Application-specific loading, input validation, data layout and callback
work still need separate end-to-end measurements.

# Paired modular self-builds

Run the test from the source root on Linux. It needs procfs, a native Coffee
toolchain, a POSIX shell, GNU coreutils and `cmp`. Supply an existing directory
on disk outside the source packages and the absolute paths of two trusted
compilers. The smoke test uses the same compiler for both sides of one pair.

```sh
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
a=$(command -v coffee2)
b="$a"
"$a" coffee/driver/tools/test_measure_modules.cf -j 1 --verify --no-cc -o work/test_measure_modules
work/test_measure_modules
"$a" coffee/driver/tools/measure_modules.cf -j 1 --verify --no-cc -o work/measure-modules
work/measure-modules "$a" "$b" "$PWD/work" 1
```

For a comparison, set `b` to the candidate and pin the runner to an available
CPU with a command such as `taskset -c 7`. Request 1 to 100 pairs. The runner
alternates A/B order and starts each compiler with empty build and native caches.
Both use the same private snapshot, include order and paths, with
`--static --verify --time -j 1`. The runner leaves the OS page cache alone.

* **cold, edit, restore** run `--modules`. Change the invalid invocation's
  `return usage(2)` to `return usage(3)` and back. The [Coffee runner](module_sample.cf)
  and [shell fixtures](edit-usage.awk) require exactly one matching line. The
  [entry-only test](check-import-view.sh) also checks that `--help` still succeeds.
  Both changes must compile one unit and replay the static link.
* After each build copy only the manifest and libraries into a separate
  directory, as in [modular-bootstrap.sh](modular-bootstrap.sh). Run
  `--link-modules . --incremental ../slots` there. **prime** generates all
  native slots. **replay-edit** and **replay-restore** regenerate one each.
  **hot** repeats the restored link with the executable present and requires
  an image hit.
* Check exit codes 2 → 3 → 2 and compare each result byte for byte with
  that compiler's own cold original or clean edited build. Also check an
  uncached source-free link for each input. Reuse these references across
  pairs. Different compilers may emit different bytes.

Use the printed directory from a successful run. `samples.tsv` records
monotonic wall nanoseconds from fork through wait, including launch and
logging. Copying, reference builds and checks are outside each sample.
`link_ms` is the driver's integer `--time` link phase. A dash means the
driver reported no phase. `summary.tsv` shows wall range and median in
milliseconds and a separate link median. Keep `logs/` for full diagnostics
and `*.sha256` for tool, source and reference identities. A failed check
stops the run and leaves its scratch files for inspection.

<a id="如何运行测试"></a>

# Run the tests

[简体中文](run-the-tests.zh-CN.md)

<a id="先跑一个文件"></a>

## Start with one file

Run the tests in Bash from the repository root. If the tools are missing,
[build them from the seed](build-the-compiler.md). The optimizer test
below also needs Clang and the AddressSanitizer (ASan) runtime.

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$W" TMP="$W" TEMP="$W"
(cd coffee/ir && tea test --compiler "$W/coffee2" -j 1 tests/test_opt.cf)
```

Run [`tea test`](../reference/tea.md#tea-test) in the package directory
so Tea can read its `coffee.toml`. The `--compiler` option selects the
compiler that builds each test program. The programs themselves may look
up `coffee2`, `tea`, `cflsp` or `cfjit` on `PATH`.

Tea schedules the test workers and limits how long each program can run.
Use `-j 1` to run one file at a time. Keep the same shell for the rest of
this guide. The parentheses keep each `cd` local to its command.

```bash
# Select several files in one run.
(cd coffee/ir && tea test --compiler "$W/coffee2" -j 1 tests/test_opt.cf tests/test_cflib.cf)
# Omit the filenames to run the package's tests/*.cf files.
(cd coffee/compat && tea test --compiler "$W/coffee2" -j 1)
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 1)
(cd library/std && tea test --compiler "$W/coffee2" -j 1)
```

<a id="判断结果"></a>

## Read the results

Look for each file you selected and check the pass count. For the
optimizer test, expect `tests/test_opt.cf ... ok` and `1 passed`.
Tea records the selection in `target/test/list` under the package directory.

Each file is a separate test program and counts once in the summary.
A file can contain many assertions. For example, the
[compatibility suite](../../coffee/compat/README.md) groups 1,023 cases
ported from the Rust compiler into 63 files.

The [test runner](../../coffee/tea/src/cmd_test.cf) compiles each file
with `coffee2 --verify` and runs it in `target/test/<name>/` under the
package directory. Here `<name>` is the filename without `.cf`. On
failure, Tea prints up to 30 lines from the last 16 KiB of the relevant
log. For `tests/test_opt.cf`, the full logs are in
`coffee/ir/target/test/test_opt/`.

| Result | What to check |
| --- | --- |
| `FAILED (compile)` | Open `compile.log`. Check the compiler path, module search directories and diagnostics. |
| `FAILED (exit N)` | Check `run.log` and `status`. Exit code `124` can mean the test exceeded its 600-second time limit. This limit applies only to execution. |
| `FAILED (no result)` | Tea couldn't read a status record. Check the test directory and `compile.log` to see whether the compiler started. |

The [IR test helpers](../../coffee/ir/src/drive.cf) link the object file
for each embedded program with `clang -fsanitize=address`. If you see
`FAIL: got 99`, check `ir_lower_err` in the test's working directory.
It contains the embedded program's standard error. A later case can
overwrite it. The `expect_exit_early` helper disables only leak detection.

<a id="扩大验证范围"></a>

## Run more checks

To run the compiler packages and standard library in sequence, run this
loop from the repository root. It stops at the first failure.

```bash
(
  set -e
  for pkg in coffee/{lexer,parser,sema,types,own,ir,rt,ld,jit,prof,driver,tea,compat} library/std; do
    printf '== %s\n' "$pkg"
    (cd "$pkg" && tea test --compiler "$W/coffee2" -j 1)
  done
)
```

[CI](../../.github/workflows/ci.yml) also runs `tea test` in `coffee/lsp`,
`apps/cfquery` and `apps/cfserver`. Choose additional checks based on what
you changed.

- Use [`corpus`](../../coffee/driver/tools/corpus.md) to check many files
  through a front-end stage you choose. It stops before running the input
  programs.
- To check the bundled C declarations,
  [build `gen_c_names`](../../coffee/sema/README.md#checking-the-bundled-signatures)
  and run `"$W/gen_c_names" --check` from the repository root.
- Run the [differential tests](../../coffee/driver/tools/differential.md)
  to compare the results of compiled programs with those of a reference
  interpreter. CI also fuzzes the lexer and checks that the committed
  seeds are current.
- To compare exit codes across targets, run
  [`cross_cases`](../../coffee/ir/tools/cross_cases.md) from `coffee/`.
  Set `--target` and specify the expected case count with `--expect`. The
  [`cross-gates.sh` script](../../coffee/driver/tools/cross-gates.sh)
  also builds the JIT for the target, runs sandbox tests and compares
  successive compiler builds. It requires QEMU and uses `ld.lld` to
  check relocations independently on experimental targets. Track skipped
  cases, QEMU runs and runs on real hardware separately.

For changes to the introduction, run
`coffee/driver/tools/readme-example.sh "$W/coffee2"` at the repository root.
It compares both README examples, checks the output and verifies E302.
See [platform and stress checks](../../DEVELOPMENT.md#platform-checks-and-stress-tests)
for native Windows checks and larger workloads.

To cover a new case, [add a regression test](add-a-test.md).

# Portable libraries in Windows executables

Run the Linux cross-driver regression from the checkout root with the
compiler under test first on `PATH`. Use a fresh disk-backed directory for
the test output. The commands below assume `work` is available for that use.

```bash
set -e
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
coffee2 coffee/driver/tests/test_pe_portable.cf \
  -I coffee/driver/src -I coffee/rt/src -I coffee/ir/src -I coffee/ld/src \
  -I coffee/own/src -I coffee/types/src -I coffee/sema/src \
  -I coffee/parser/src -I coffee/lexer/src \
  -j 1 --verify --no-cc -o work/test_pe_portable
(cd work && ./test_pe_portable)
```

The test resolves `coffee2` before hiding external tools. It builds two
portable libraries once, then links clients for both Windows targets with
`-I pe_portable/quant.cflib -I pe_portable/score.cflib --no-cc`. Each library
has a private helper, an exported caller and an unused export. The test
checks selective decoding and four direct call targets in the final PE.
A second client imports `GetLastError` and checks that omitting an unused
library leaves the entire image unchanged.

Duplicate portable exports, collisions with client definitions or active
CRT imports, and an explicit external link via `--dynamic` must fail with
diagnostics and leave no executable. The test expects a PASS line for
each CPU. Windows execution is a separate check. On a matching Windows
host, the generated `pe_portable/x86_64.exe` or `pe_portable/aarch64.exe`
should exit with 42.

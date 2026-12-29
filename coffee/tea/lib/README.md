# libtea

Build an in-process Tea library from this directory with the compiler and Tea
from the same checkout. The command uses Coffee's native shared linker.
Only host builds are supported by this Tea command.

```sh
tea build --native-lib
tea build --native-lib --features all
tea build --native-lib --no-default-features --features fmt
```

Each build replaces the previous library after the compiler succeeds and
Tea checks the native header. Output in `target/build` is named `tea.dll`,
`libtea.so` or `libtea.dylib`. The existing `--lib` flag selects CFLIB.
Do not combine `--native-lib` with `--lib`, `--shared`, `--debug` or `--target`.

## Discover the interface

Declare features in [coffee.toml](coffee.toml). The default is `fmt` and
`syntax`. Tea checks names and resolves groups, then Coffee selects the
matching imports and exports with `when build.feature`. A build without
any selected features exports only the two discovery functions.

Load the library once and look up `tea_abi_version` and `tea_capabilities`.
Require ABI 1 and check the appropriate bits before looking up optional
symbols. [tea.h](tea.h) lists the signatures. The following Python example
uses the default profile.

```python
import ctypes as c
import sys
from pathlib import Path

name = {"win32": "tea.dll", "darwin": "libtea.dylib"}.get(sys.platform, "libtea.so")
tea = c.CDLL(str((Path("target/build") / name).resolve()))
for fn in (tea.tea_abi_version, tea.tea_capabilities):
    fn.argtypes, fn.restype = [], c.c_int64
if tea.tea_abi_version() != 1 or not tea.tea_capabilities() & 1:
    raise RuntimeError("need libtea ABI 1 and fmt")
check = tea.tea_fmt_check
check.argtypes, check.restype = [c.c_void_p, c.c_int64], c.c_int64
source = b"let x=42\n"
assert check(source, len(source)) == 1
```

| Feature | Bit | Scope |
| --- | ---: | --- |
| fmt | 1 | Check or format an in-memory document with the Tea formatter |
| syntax | 2 | Parse one document and read parser error codes and byte ranges |
| init | 4 | Render one of three project templates without creating files |
| lock-record | 8 | Generate one source digest record without resolving a graph |
| test-filter | 16 | Check a printable ASCII basename for discovery, without running tests |

Syntax diagnostics do not establish semantic validity. Codes track the
parser in this checkout. Test discovery still needs host file type and path
checks. The record API never reads a path. Callers must validate paths
before using them for I/O.

## Ownership

Pass readable byte spans. The library retains no input pointers. Call with
a null output and zero capacity to get the required length, then pass a
caller-owned buffer. Short buffers remain untouched. Sizes count bytes
except for `tea_syntax`, which counts 24-byte records. Negative values
indicate errors. Source or content inputs are limited to 1 MiB per call.
The host must supply valid memory for each nonempty span and keep the
library loaded for the entire call. Use isolated processes for untrusted
inputs. These in-process APIs provide no sandbox.

## Test the source checkout

Run from the repository root. The optional `--tea` argument tests the native
CLI with a temporary copy of this package and checks failed publication.
The matrix exercises all 31 nonempty feature sets in separate processes.

```sh
python3 -B coffee/tea/tools/check_libtea.py /path/to/coffee2 --tea /path/to/tea --matrix
```

For cross compilation, pass `--target=aarch64-macos --output=OUT` instead
of `--tea`. Copy the resulting binaries to the target and use
`python3 -B coffee/tea/tools/check_libtea.py --probe OUT/31/libtea.dylib 31`
to check the full build there.

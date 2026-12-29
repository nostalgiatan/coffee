# libtea

Build an in-process Tea library from this directory with the compiler and Tea
from the same checkout. Check that `tea help build` lists `--native-lib`.
The published v0.13.0 SDK lacks this option. Tea uses Coffee's native
shared linker for the host platform. Choose one build below.

```sh
tea build --native-lib
tea build --native-lib --features all
tea build --native-lib --no-default-features --features frontend
tea build --native-lib --no-default-features --features tokens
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
requires `fmt`. Run `tea build --native-lib` first for the default profile.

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
| tokens | 32 | Lex one source buffer, including indentation, errors and EOF |
| nodes | 64 | Read parser rows and their links before class hoisting |

## Read source from a host

The `frontend` group selects `tokens`, `nodes` and `syntax` (mask 98 with
defaults disabled). Each export is independent. For example, a highlighter
can select only `tokens` and leave out the parser. With the group enabled,
try the [Python binding](examples/tea_host.py) from this directory.

```python
from examples.tea_host import Tea

tea = Tea("target/build/libtea.so")  # Use tea.dll or libtea.dylib on other hosts.
source = b"def answer() -> int:\n    return 42\n"
assert not tea.syntax(source)
name = tea.tokens(source)[1]
assert source[name.start:name.end] == b"answer"
nodes = tea.nodes(source)
function = nodes[nodes[0].child]
body = nodes[function.link_c]
assert body.child >= 0
```

Offsets are half-open byte spans. Use the lexer’s one-based line and column
for display. Token kinds follow [Tk](../../lexer/src/token.cf). Row zero of
the node table covers the entire input. Follow `child` then `next` for a list.
The `link_a`, `link_b` and `link_c` fields expose only node references from
the [Nk payloads](../../parser/src/ast.cf). For example, a function's
`link_b` points to its return type and `link_c` to its body. Check for
`-1` before following an absent link. Parser spans start at token anchors,
so a member access can start at the field name. Recovery can leave detached
rows. Check `tea_syntax` for errors before relying on a complete tree.

Syntax diagnostics do not establish semantic validity. Codes track the
parser in this checkout. Test discovery still needs host file type and path
checks. The record API never reads a path. Callers must validate paths
before using them for I/O.

## Ownership

Pass readable byte spans. The library retains no input pointers. Call with
a null output and zero capacity to get the required length, then pass a
caller-owned buffer. Short buffers remain untouched. Sizes count bytes
except for `tea_syntax`, `tea_tokens` and `tea_nodes`, which count records
of 24, 40 and 64 bytes respectively. Each call processes the input afresh.
Reuse an output buffer and retry only when the returned count exceeds
capacity to avoid repeating the work on every edit. Negative values
indicate errors. Source or content inputs are limited to 1 MiB per call.
The host must supply valid memory for each nonempty span and keep the
library loaded for the entire call. Use isolated processes for untrusted
inputs. These in-process APIs provide no sandbox.

## Test the source checkout

Run from the repository root. The optional `--tea` argument tests the native
CLI with a temporary copy of this package and checks failed publication.
The matrix exercises all 127 nonempty feature sets in separate processes.
Without `--matrix`, the smoke run includes discovery with no features.

```sh
python3 -B coffee/tea/tools/check_libtea.py /path/to/coffee2 --tea /path/to/tea --matrix
```

For cross compilation, pass `--target=aarch64-macos --output=OUT` instead
of `--tea`. Copy the resulting binaries to the target and use
`python3 -B coffee/tea/tools/check_libtea.py --probe OUT/127/libtea.dylib 127`
to check the full build there.

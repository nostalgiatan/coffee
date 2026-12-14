# Coffee language server

English · [简体中文](README.zh-CN.md)

`cflsp` links the Coffee compiler front end directly. It analyzes unsaved
buffers and their dependencies without writing temporary source files.

<a id="接入编辑器"></a>

## Connect an editor

On Linux, [build the tools](../../docs/how-to/build-the-compiler.md) and put
`tea` and `cflsp` on your editor's PATH. On Windows, use the
[SDK](../platform/windows/README.md) and point your client at `tea.exe`.
Configure a stdio language server for `.cf` files. Use the directory containing
`coffee.toml` as its working directory. Exact config keys vary by editor.

```json
{
  "command": "tea",
  "args": ["lsp"],
  "transport": "stdio"
}
```

- `tea lsp` passes extra `-I` paths, project search directories and dependencies
  in that order. Add `--test` for test dependencies and `--locked` to verify
  the dependency lock before startup. Use `--server PATH` to select a binary.
  Restart the server after changing the project manifest.
- For individual files, start `cflsp -I /path/to/library/std/src` directly.
  Repeat `-I` for more directories. On Linux, the working directory and search
  paths follow the compiler's printable ASCII restriction. Document URIs can
  contain percent-encoded spaces and Unicode. Windows supports drive URIs
  such as `file:///C:/demo/main.cf`. UNC paths and `.cfc` search roots are unsupported.
- Stdout is reserved for JSON-RPC with Content-Length framing. Startup errors
  go to stderr. The [VS Code syntax extension](../../editors/vscode/README.md)
  provides highlighting. Configure an LSP client separately.

<a id="已支持"></a>

## Supported requests

| Request or notification | Behavior |
|---|---|
| `initialize`, `shutdown`, `exit` | Advertise UTF-16 positions, full synchronization, definitions and completion. Send shutdown before exit. |
| `textDocument/didOpen`, `didChange` | Publish versioned diagnostics. Ignore stale versions and use the last full text in a batch. |
| `textDocument/didClose` | Clear diagnostics and discard the snapshot. Future imports read from disk. |
| `textDocument/definition` | Find local or directly imported top-level declarations, including aliases and interpolation references. Unresolved targets return null. |
| `textDocument/completion` | Complete parameters, locals, top-level names, imports and members. A dot triggers completion. Each text edit replaces the whole identifier at the cursor. |

## Instance members

```coffee
class Widget:
    width: int

    def doubled(self) -> int:
        return self.width * 2

def measure(item: Widget) -> int:
    return item.width
```

Place the cursor just after `item.` to see the field `width` and method
`doubled`. [Completion](src/completion.cf) uses module bindings, declarations
and receiver types from the editor snapshot. It follows annotations,
constructors, imported aliases, `self` and inheritance. A local binding can
shadow a module. Candidates distinguish fields (5) from methods (2) and omit
static methods and `__drop__` on instances. Strings and comments are skipped,
except for expressions inside interpolations.

If a type is ambiguous, an import fails or syntax recovery would be unreliable,
member completion may return no candidates. Some pattern bindings remain
incomplete. Go to Definition currently targets top-level declarations.

## Analysis and limits

[Framing](src/wire.cf) limits headers to 8 KiB and bodies to 16 MiB.
[Analysis](src/frontend.cf) runs serially. Linux forks a short-lived child on
a cache miss. The [Windows adapter](windows/lsp_host.cf) runs in process, so a
front-end crash requires restarting the server. Both use the compiler's
[module search](../driver/src/flat.cf) and [declaration index](../driver/src/module_scope.cf).

The [analysis cache](src/analysis_cache.cf) holds up to 32 replies across
requests, including diagnostics with errors. Each slot allows 256 KiB for
the reply, dependency probes and optional import index. It keys results by
source content, path, search order, request kind and cursor offset. A hit
rechecks unsaved and on-disk dependencies, including previously missing
paths. Passing a `.cfc` file with `-I` disables caching.

A body edit can reuse the [import index](src/import_index.cf) when the
import prefix and dependencies still match. The server rebuilds bindings
and checks the edited text. If discovery changed, it searches again.
[Regression tests](tests/test_analysis_cache.cf) compare cold and reused
results, including missing paths, cycles and edits to transitive imports.

Opening, changing or closing a file rechecks its open direct and indirect
importers once, including previously missing paths. External changes on disk
alone do not trigger diagnostics. Range edits, background workspace scans and
request cancellation remain unsupported.

<a id="验证"></a>

## Verify

Run from the repository root after building the tools.

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$W" TMP="$W" TEMP="$W"
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 2)
```

The [session test](tests/test_session.cf) compares direct and Tea-launched
responses. Additional suites cover [diagnostics](tests/test_diagnostics.cf),
[framing and coordinates](tests/test_wire.cf) and
[definitions and shadowing](tests/test_definition.cf).

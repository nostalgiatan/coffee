# Coffee language server

English · [简体中文](README.zh-CN.md)

`cflsp` analyzes unsaved buffers and their dependencies through a direct
link to the Coffee compiler front end. It writes no temporary source files.

<a id="接入编辑器"></a>

## Read editor diagnostics

The server uses the [compiler's structured findings](../../docs/reference/cli.md#source-diagnostics)
and maps byte positions to UTF-16 ranges in the open document. When available,
diagnostics include a numeric code and help text.

For a type mismatch (E100), the message names both types. The fields
`data.expected` and `data.actual` preserve those names. If the server can
locate a move or release in the same document, `relatedInformation` points
to the original use. For errors in an imported file, the message keeps the
file's path and line number. Offsets refer to that file.

## Read a portable library

Pass `-I vendor/scale.cflib` directly or use `tea lsp` with a
[static dependency](../../docs/architecture/cflib.md). The server reads the
export index for type checks and completes explicit imports and aliases
as classes (7) or functions (3). The completion edit uses the local name.
Its `detail` shows the exported declaration. For example, given
`from handles import Handle, pass_on as forward of c`, selecting `forward`
inserts `forward` and shows `c def pass_on(take p0: Handle) -> Handle`.

The index stores parameter positions, so the server uses `p0`, `p1` and so on.
For class arguments, `p0: Handle` denotes a shared borrow, `p0: &mut Handle`
an exclusive borrow and `take p0: Handle` an ownership transfer. Classes
with a direct or nested portable release hook show `(resource)` in their detail. A local
binding that shadows an import gets its own completion without the signature.
The server follows nested fields and class-valued call results using the
same declarations as diagnostics. The binary index provides no source
location for Go to Definition.

[Hover](src/hover.cf) over either spelling in the import or over a visible
use of `forward` to see the same declaration as plain text. The returned
UTF-16 range covers the identifier under the cursor, including inside an
interpolation in an active `when` suite. Hover also shows the signature of a top-level source function
in the current file or a direct import, including wildcard imports, renamed
functions and module-qualified calls. Source signatures retain generics and
`raises`. Shadowed or ambiguous names, instance members and literal text return `null`.
In `let forward = forward(h)`, the call still refers to the import.

The server rechecks the file digest on the next request. A broken library yields
a diagnostic and is retried on the next analysis. No file watcher is needed
for a new request to see changes.

## Signature help

Type `(` or `,` or request [signature help](src/signature_help.cf) manually.
For `from nums import combine as mix of c`, typing `mix(1, ` shows
`c def combine(p0: int, p1: int) -> int` with `p1: int` active.
Portable functions use the same declaration, local visibility and library
digest checks as hover. Top-level Coffee functions keep their source names
and types, including through direct imports, wildcards and module aliases.
The server reads unsaved buffers and selects the active `when` suites.

The result contains one signature with string parameter labels and
`activeSignature` set to zero. The zero-based `activeParameter` counts
commas in the current argument list, stays on the last parameter for
extra arguments and is omitted for a function with no parameters.
An unfinished call can end at the cursor. Nested calls, grouping, indexes,
strings and comments keep their own commas. Moving past a closing
parenthesis restores the enclosing call, if any.

Use a direct name or a source module alias followed by a function name.
Constructors, instance methods, function values and explicit type arguments
are outside this scope. Unresolved, ambiguous or shadowed names and cursors
in comments or literal text return `null`. Calls inside interpolation
expressions are supported.

## Select a build

`cflsp --target=aarch64-windows --features=fast,trace --test -g` selects
the same `when` suites as the compiler. All flags are optional. The server
keys analysis by configuration and maps selected ranges to the original
buffer. Conditional imports bypass unfiltered prefix reuse. Launch through
[Tea](../../docs/reference/tea.md#select-dependencies-and-features) to expand
project defaults, feature groups and target dependencies. Restart on changes.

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
  in that order. Add `--test` for test paths and dependencies and `--locked` to verify
  the dependency lock before startup. Use `--server PATH` to select a binary.
  Restart the server after changing the project manifest.
- For individual files in an installed SDK, start `cflsp` directly. Like
  `coffee2` it looks for `library/std/src` in its own kit. Use
  `cflsp -I /path/to/library/std/src` for a custom copy.
  Repeat `-I` for more directories. On Linux, the working directory and search
  paths follow the compiler's printable ASCII restriction. Document URIs can
  contain percent-encoded spaces and Unicode. Windows supports drive URIs
  such as `file:///C:/demo/main.cf`. UNC paths and `.cfc` search roots are unsupported.
- Stdout is reserved for JSON-RPC with Content-Length framing. Startup errors
  go to stderr. The [VS Code extension](../../editors/vscode/README.md)
  provides highlighting and Tea commands. Configure an LSP client separately.

<a id="已支持"></a>

## Supported requests

| Request or notification | Behavior |
|---|---|
| `initialize`, `shutdown`, `exit` | Advertise UTF-16 positions, incremental sync (`textDocumentSync.change = 2`), definition, hover, signature help, completion, references and rename with preparation. Send `shutdown` before `exit`. |
| `workspace/didChangeWorkspaceFolders` | Update workspace folders between requests. The server advertises `workspace.workspaceFolders.changeNotifications = true`. |
| `workspace/symbol` | Find top-level declarations and type members by name across open buffers and workspace folders. The server advertises `workspaceSymbolProvider: true`. |
| `textDocument/didOpen`, `textDocument/didChange` | Publish versioned diagnostics on open and after each accepted batch of edits. |
| `textDocument/didClose` | Clear diagnostics and discard the snapshot. Future imports read from disk. |
| `textDocument/definition` | Find top-level declarations in the current file or a direct import, including through aliases and interpolation expressions. Unresolved targets return `null`. |
| `textDocument/hover` | Show a source function signature or portable library declaration and the identifier range. |
| `textDocument/signatureHelp` | Show the active argument of a portable or source function call. The trigger characters are `(` and `,`. |
| `textDocument/completion` | Complete parameters, locals, top-level names, imports and members. A dot triggers completion. Each text edit replaces the whole identifier at the cursor. |
| `textDocument/references` | Return locations in open documents and indexed workspace sources. Set `context.includeDeclaration` to `true` to include the defining declaration when available. An unresolved target returns `[]`. |
| `textDocument/prepareRename` | Return the identifier's UTF-16 range or `null` if the target is ineligible. |
| `textDocument/rename` | Return a `WorkspaceEdit` with `changes` grouped by URI, or `null` for an ineligible target. The client applies the edits. |
| `$/cancelRequest` | Send a notification with the original request ID in `params.id`. A cancelled request receives error `-32800`. |

## Incremental synchronization

For an open document, send a higher version and a nonempty `contentChanges`
array. A [batch](src/changes.cf) can mix range edits and full replacements.
Each range addresses the text left by the previous item. To replace the
whole document, send only `text` in that item.

Lines and columns start at zero. Columns count UTF-16 code units.
If supplied, `rangeLength` must match the removed text in those units.
A CRLF is one line break but counts as two units. If any item is invalid,
the server rejects the entire batch. Examples include reversed ranges and
endpoints inside surrogate pairs. The text and version stay unchanged, so
the client can retry the corrected batch with the same version. The server
ignores duplicate or older versions and empty batches.

Opening, changing or closing a file rechecks its open direct and indirect
importers once, including those that previously failed to find the file.
External changes on disk alone do not trigger diagnostics.

## Workspace symbols

Send `{"jsonrpc":"2.0","id":7,"method":"workspace/symbol","params":{"query":"val"}}`
to find names such as `value` and `LiveValue`. The required string matches a
substring, ignoring ASCII case. An empty string lists all declarations.
A missing or non-string query returns `-32602`.

The [search](src/workspace_symbols.cf) needs no open document. It returns
an array of `SymbolInformation` with a name, kind, URI and UTF-16 identifier
range. Functions, classes, interfaces, enums, type aliases and top-level
variables follow the driver's declaration rules for the active build.
Type aliases use the class kind.

Class methods and interface signatures have kind `6` (Method). Class fields
have kind `8` (Field). Each member has a `containerName` with its declaring
type's name. The query matches the member name alone. For example, searching
for `size` finds both `Box.size` and `Sized.size` under the name `size`.
Classes with the same name in separate files keep distinct member locations.
Only direct declarations count. Imports, parameters, local variables,
comments and string contents are excluded.

Each request reads open `.cf` buffers first, then the unopened sources in
all current folders under the [discovery limits](#references-and-rename)
below. Open buffers win even when the disk copy is unreadable. With no
roots, only open buffers participate. Search never follows imports or
loads libraries from `-I`. An incomplete scan, failed conditional selection
or oversized result returns `-32803` without partial results.

The [symbol index](src/symbol_index.cf) stores declaration kinds and byte
offsets for unopened files, including declarations that did not match the
last query. Each request still walks the current folders and reads the
sources. A matching path, content fingerprint and build configuration let
the server skip lexing and conditional selection. It applies the new filter
and computes UTF-16 ranges from the current text. Folder changes allow
reuse in folders that remain in scope.

All files share a 256 KiB serialized budget, separate from the reference
index. A file that does not fit is searched in full and left uncached.
After a successful search and cancellation check, the new index replaces
the previous one, dropping deleted, newly opened and out-of-scope files.
Open buffers are always scanned directly. Closing a buffer restores the
current disk version on the next request.

## References and rename

Start [reference search](src/references.cf), prepareRename or rename in an
open buffer or at an indexed `.cf` location returned by `workspace/symbol`.
For an unopened entry the server converts the UTF-16 position using the
same workspace snapshot it searches. Missing, excluded or out-of-scope
disk entries return `[]` for references and `null` for either rename request.
Open buffers override disk contents, including unsaved imports.
Closing a buffer restores its disk version on the next request. The client
applies edits. The server never writes a source file.

Set `workspaceFolders` at initialization to an array of folders with local
file URIs, such as `[{"uri":"file:///repo/app","name":"app"},{"uri":"file:///repo/lib","name":"lib"}]`.
A request inside any folder searches all of them. Duplicate and nested
folders are scanned once. Import lookup keeps the
compiler's search order. For example, pass `-I /repo/lib` to resolve imports
from the app. Adding a folder does not add an import path, and external
`-I` paths do not expand the search. A declaration must be open or indexed
to be renamed.

If `workspaceFolders` is missing or null, the server uses `rootUri`, or its
working directory when `rootUri` is missing. An empty array, a malformed or
nonlocal entry, a filesystem or drive root, an explicit null fallback root,
or a request outside all folders limits the search to open documents.

After initialization, send a notification without an ID to change the list.
This example replaces a library folder while keeping the app open.

```json
{
  "jsonrpc": "2.0",
  "method": "workspace/didChangeWorkspaceFolders",
  "params": {
    "event": {
      "removed": [{"uri": "file:///repo/lib", "name": "lib"}],
      "added": [{"uri": "file:///repo/shared", "name": "shared"}]
    }
  }
}
```

Both arrays are required. Use `[]` for an empty side. The server removes
exact normalized paths first, then adds folders. Duplicate additions and
unknown removals have no effect. Removing a parent leaves explicitly added
children active. Removing a child still allows discovery through a remaining
parent. Removing the last root keeps only open documents in scope, without
falling back to the working directory.

A malformed event, invalid URI or more than 64 distinct roots in either
array or the resulting set leaves the entire previous state intact. If the
initial list exceeded the limit, restart with a valid list. A change to
the root set clears cached replies, import indexes and disk snapshots.
Open buffers keep their text, versions and import subscriptions. The next
search checks the new folders on disk.

The server builds a [bounded source snapshot](src/workspace_index.cf)
for each request. It uses the driver's declaration index to check the
resolved module, original spelling and declaration line for the selected
build. Before returning a project rename, it checks
the file list and contents in every folder again. The next request sees
creations, deletions and same-size changes without a watcher. Edits use unversioned
`changes`, so clients should still check for changes before applying them.

Discovery skips symlinks, dot-prefixed names, `target`, `build`, `dist` and
`node_modules`. [Windows](windows/index_windows.cf) also skips hidden entries
and reparse points, including junctions. Use the same path spelling in the
editor and on disk. Only Windows drive letters are case-normalized.
[macOS](src/index_macos.cf) and [Linux](src/index_linux.cf) open each
directory relative to its parent without following links.

Discovery allows up to 64 distinct normalized roots and 12 levels below
each. All folders share a budget of 16,384 directory records, 1,024 unopened
regular sources and 16 MiB of source text. Paths may contain up to 4,096
bytes and each source up to 1 MiB. A failed walk in any folder, invalid
UTF-8 or NUL in a disk source, or a limit violation returns `-32803` for
the entire request.
Excluded files and inactive `when` suites receive no disk edits.

For example, suppose `lib.cf` defines a top-level function `value` and an
open file contains the following code.

```coffee
from lib import value as pick
import lib as m

def run() -> str:
    return f"{m.value()} {pick()}"
```

- Searching for references on `pick` or the `value` in `m.value` finds the
  same symbol. Results include both names in the import and both calls.
- Rename `value` to update its declaration, the imported name and
  `m.value`. The explicit alias `pick` and its calls keep their spelling.
- Rename `pick` to change only the alias and its uses in this file.
- Rename the module alias `m` to update its declaration and qualifiers in this file.
  The imported module path and member names stay unchanged.

These operations follow unique top-level bindings, including wildcard
imports. They skip shadowed uses, comments and literal string text. Locals and
instance members are unsupported targets. C exports
cannot be renamed. An invalid Coffee identifier in `newName` gives `-32602`.
A conflicting binding, a rename that cannot be verified during the scan or
an oversized reference or edit list gives `-32803`.

## Request cancellation

[Cancellation](src/cancel.cf) is best effort for definition, hover, signature help, completion,
workspace symbols, references, `prepareRename` and `rename`. IDs must match in type and value
(`1` and `"1"` differ). The server reads ahead without applying later edits
early. It pauses read-ahead once it queues 128 messages or at least 16 MiB
of bodies. A cancellation sent before its request does not carry over.
Document notifications and diagnostics run to completion.

On [Linux](src/lsp_host.cf), the server can stop and reap a running analysis
child. On [Windows](windows/lsp_host.cf), it checks for cancellation before
and after in-process analysis. A request can finish before the server sees
the cancellation.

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
[Analysis](src/frontend.cf) runs serially. Diagnostics check syntax, scope,
types and ownership without running user code. If no error maps to the
current file, the server reports the failure at the start of the file.
Linux forks a short-lived child for uncached analysis. On Windows a
front-end crash requires restarting the server. Both use the compiler's
[module search](../driver/src/flat.cf) and [declaration index](../driver/src/module_scope.cf).

The [analysis cache](src/analysis_cache.cf) holds up to 32 replies for
diagnostics (including errors), definition, hover, signature help and completion. Workspace symbols,
references and both rename requests bypass it. Each slot allows 256 KiB for
the reply, dependency probes and optional import index. It keys results by
source content, path, search order, request kind and cursor offset. A hit
rechecks unsaved and on-disk dependencies, including previously missing
paths. Passing a `.cfc` file with `-I` disables caching.

References have a separate [per-file index](src/reference_index.cf).
Up to 32 targets share **256 KiB in total** for serialized worker reports,
including headers, paths, locations and dependency probes. A target combines
the defining file, declaration line and spelling with the working directory
and build options. Switching targets leaves earlier searches available until
the server needs space and evicts the least recently used target.

On each search the server can skip parsing and binding an unopened importer
when its content and all dependency probes still match the recorded snapshot.
This includes transitive imports, editor overlays and previously missing
paths. A file that binds a different declaration can reuse its empty
result. Changing `includeDeclaration` still allows reuse because the defining
file and all open documents are checked again. Every search still walks the
folders and reads the source snapshot.

The worker skips storage for oversized rows, failed expansions, library
inputs tracked outside the source reader and paths that change under
normalization. After checking for cancellation, a successful search replaces
only its own target's rows. This drops deleted and newly opened importers.
Other targets validate their rows on their next search. Changing the folder
set clears all targets. Prepare Rename and Rename always resolve bindings
afresh.

A body edit can reuse the [import index](src/import_index.cf) when the
import prefix and dependencies still match. The server rebuilds bindings
and checks the edited text. If discovery changed, it searches again.
[Regression tests](tests/test_analysis_cache.cf) compare cold and reused
results, including missing paths, cycles and edits to transitive imports.

<a id="验证"></a>

## Verify

The [binary signature test](tests/test_cflib_signatures.cf) exercises two
libraries, aliases, shadowing, an import from the wrong library and a
same-size rebuild that changes the borrow mode. It constructs the libraries
in memory and writes only their binary files. Run it from `coffee/lsp` with
`tea test --compiler "$(command -v coffee2)" -j 1 tests/test_cflib_signatures.cf`.

The [hover test](tests/test_cflib_hover.cf) checks shadowing, source import
conflicts, library replacement and recovery. It also starts a stdio server
to check `hoverProvider`, UTF-16 ranges and `null` results. From `coffee/lsp`,
run `tea test --compiler "$(command -v coffee2)" -j 1 tests/test_cflib_hover.cf`
with the rebuilt `cflsp` on PATH or its absolute path in `CFLSP`.

The [signature help test](tests/test_signature_help.cf) checks nested
arguments, aliases, shadowing, active suites and cache invalidation.
Its stdio session verifies the advertised triggers, UTF-16 positions and
a change from a portable import to a local function. With the rebuilt
server on PATH or in `CFLSP`, run this from `coffee/lsp`.

```sh
tea test --compiler "$(command -v coffee2)" -j 1 tests/test_signature_help.cf
```

Run these focused tests on Linux from the repository root after building
`coffee2`, `tea` and `cflsp` from the current sources.

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$PWD/target" TMP="$PWD/target" TEMP="$PWD/target"
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 1 \
  tests/test_changes.cf tests/test_cancel.cf tests/test_cancel_worker.cf \
  tests/test_references.cf tests/test_workspace_index.cf tests/test_workspace_session.cf \
  tests/test_workspace_folders.cf tests/test_analysis_cache.cf tests/test_symbol_index.cf)
```

These nine tests cover [edit batches](tests/test_changes.cf),
[cancellation and version handling](tests/test_cancel.cf),
[Linux worker cleanup](tests/test_cancel_worker.cf),
[references and rename](tests/test_references.cf) and
[workspace discovery](tests/test_workspace_index.cf).

The workspace test checks unopened declarations, near and distant namesakes, overlays,
conditional imports, disk changes, conflicts and size limits.
It compares incremental and cold reference results byte for byte.
With
three unopened candidate importers, searches for A, B, then A report
0/3, 0/3 and 3/0 hits/scans. After a same-length edit to one importer,
each target reports 2/1. Opening, closing and reopening that importer
with different text at the same version gives 2/0, 2/1 and 2/0 for A.
These counts exclude open documents and the defining file.

The [symbol index test](tests/test_symbol_index.cf) compares cold and reused
results across overlapping roots. A different filter reuses all three
unopened files. A same-length edit rescans one. It also checks deletion,
recreation, buffer shadowing, build selection, failed scans and an oversized
declaration list.

The [workspace session](tests/test_workspace_session.cf) alternates between
two declarations in one module over stdio, reopens a nested Unicode importer
and checks that closing it restores the on-disk results. The [multi-root session](tests/test_workspace_folders.cf)
checks overlapping folders, cross-folder imports, same-named declarations,
live folder changes, invalid batches and shared limits through a pair of
pipes. It also checks symbol filters, class and interface members, same-named
containers, active suites, exact UTF-16 ranges and overlay changes through
close. The [cancellation test](tests/test_cancel.cf) retries a member search
with the cancelled request ID. The [cache test](tests/test_analysis_cache.cf) checks cold analysis
after a root swap and cache retention after rejected or redundant events.

To exercise the single-root session on Win64 under Wine, run its compiled
Linux test in a private directory containing the newly built `cflsp.exe`
with `CFLSP_WINE=1`, `wine64` on PATH and the default Z: mapping.
The [session test](tests/test_session.cf) compares direct and Tea-launched
responses. Additional suites cover [diagnostics](tests/test_diagnostics.cf),
[framing and coordinates](tests/test_wire.cf) and
[definitions and shadowing](tests/test_definition.cf).

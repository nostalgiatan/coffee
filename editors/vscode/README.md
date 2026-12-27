<img align="right" src="images/coffee.png" width="80" height="80" alt="">

# Coffee Language (VS Code / Cursor)

[TextMate grammar](syntaxes/coffee.tmLanguage.json) for Coffee source (`.cf`)
and C declaration files (`.cfc`). See the [language reference](../../SYNTAX.md).

The extension bundles the [256 px Coffee icon](images/coffee.png) for both
light and dark themes. File icon themes can override the language icon.

Coffee uses the scope `source.coffee-lang` so the extension can coexist with CoffeeScript (`*.coffee`).

`.cf` / `.cfc` may already be claimed by ColdFusion extensions. If highlighting looks wrong, disable that extension or in the status bar set the language mode to **Coffee**.

## Project tasks

Put `tea` and the Coffee toolchain on the editor's PATH. Open a local folder
and trust the workspace if you trust its code. Restricted Mode keeps the
grammar available and disables project tasks. No package install or build
step is needed.

Save your changes, then use the Command Palette or **Tasks: Run Task**.
Each task starts [Tea](../../docs/reference/tea.md) directly using VS Code's
`ProcessExecution`. Paths containing spaces stay one argument.

| Command | Process |
| --- | --- |
| Coffee: Check Project | `tea check -j 1` |
| Coffee: Run Project | `tea run -j 1` |
| Coffee: Test Project | `tea test -j 1` |
| Coffee: Check File Formatting | `tea fmt --check ./path/to/file.cf` |

Commands use the closest `coffee.toml` above the active file, up to its
workspace folder. The task picker also lists projects with a manifest at
each workspace root. With no editor open, commands require a single root
project. No recursive scan runs. Directory links below a root, linked
manifests and paths containing `${` task variables are skipped.

Formatting checks the active on-disk `.cf` file only. Tea prints the path
and exits with status 1 if changes are needed. It leaves the file untouched.
Run and Test execute project code.

Open **Problems** to jump to a compiler error such as
`src/main.cf:2: scope error E200`. The `$coffee` matcher handles parse,
scope, type and ownership errors as well as missing modules.
The terminal keeps column pointers, notes
and other output. For nested projects keep the project file active while
starting the task so `$coffee-nested` resolves relative diagnostics from
the manifest directory. For live diagnostics and navigation, configure a
separate client for [`tea lsp`](../../coffee/lsp/README.md#connect-an-editor).

## Offline tests

Run `node extension.test.js` in this directory with Node.js 18 or later.
The tests use temporary local projects and a VS Code API stub. They
require neither VS Code nor Tea. To check the integration manually, open
two projects in one trusted workspace, put an undefined name in the
second project's entry file and run **Coffee: Check Project**. Select
E200 in **Problems** and verify it opens the second project's source.

## Check highlighting

```coffee
from libc import write of c

def inc(mut x: int) -> void:
    x += 1

def reset(x: &mut int) -> void:
    *x = 0

def main() -> int:
    let value = 41
    reset(&mut value)
    inc(value)
    let result = take value
    return result
```

Use **Developer: Inspect Editor Tokens and Scopes**. Expect `keyword.other.coffee-lang`
for `from`, `import`, `of` and `take`. Each `&mut` has two scopes, `keyword.operator.borrow.coffee-lang`
for `&` and `storage.modifier.coffee-lang` for `mut`. The parameter modifier `mut`
uses that same scope. The names `takeaway` and `mutable` should stay plain.

```coffee
#word is a comment
def on_error(err: Error) -> bool:
    return False

@catch(on_error)
def valid(n: int) -> bool:
    /* Check the input */
    return not n == 0 and n != 2 or False
```

The handler name should be highlighted as a function. The comparison `!=` is one token.
In a `.cfc` file, try `c def puts(s: str) -> int(4)+:` from the
[bundled libc declarations](../../library/cfc/libc.cfc). Toggle line and block
comments to insert `#` and `/* ... */`. TextMate does not check whether a handler is defined.

The grammar also highlights `interface`, `raises`, `try`, `except` and the trailing `?` in `read()?`. These words can still be plain names in other contexts. The editor uses token patterns and may highlight such names as keywords.

## Install (local, unpublished)

From this repo:

```bash
# VS Code
mkdir -p ~/.vscode/extensions
ln -sfn "$(pwd)/editors/vscode" ~/.vscode/extensions/coffee-lang

# Cursor
mkdir -p ~/.cursor/extensions
ln -sfn "$(pwd)/editors/vscode" ~/.cursor/extensions/coffee-lang
```

Reload the window (`Developer: Reload Window`). Open any `library/std/src/*.cf` file and you should see Coffee in the language picker.

To pack a VSIX later: `npx @vscode/vsce package` in this directory.

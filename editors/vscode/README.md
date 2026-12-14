<img align="right" src="images/coffee.png" width="80" height="80" alt="">

# Coffee Language (VS Code / Cursor)

[TextMate grammar](syntaxes/coffee.tmLanguage.json) for Coffee source (`.cf`)
and C declaration files (`.cfc`). See the [language reference](../../SYNTAX.md).

The extension bundles the [256 px Coffee icon](images/coffee.png) for both
light and dark themes. File icon themes can override the language icon.

For diagnostics and go-to-definition, configure an LSP client to launch
[`tea lsp`](../../coffee/lsp/README.md) in the project directory on Linux.
This grammar does not launch the server.

This is **not** CoffeeScript (`*.coffee`). Scope name is `source.coffee-lang` so the two do not clash.

`.cf` / `.cfc` may already be claimed by ColdFusion extensions. If highlighting looks wrong, disable that extension or in the status bar set the language mode to **Coffee**.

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

# Non-entry edits in a compiler build

Run [check-component-edits.sh](check-component-edits.sh) from a source
checkout. Pass the compiler's absolute path and a private directory on disk.
The script creates a directory for the run and prints its path.

```bash
bash coffee/driver/tools/check-component-edits.sh "$PWD/work/coffee2" "$PWD/work"
```

The default mode copies the same eight source packages as
[check-import-view.sh](check-import-view.sh). It builds the real driver
with the original include order and these options throughout:

```
--modules units --function-units -j 1 --static --verify --time -o app
```

For each incremental edit and restoration it moves every other package,
including the entry, outside the project. The only extra arguments are
`--frozen-imports --edit-module coffee/lexer/src` or
`--frozen-imports --edit-module coffee/parser/src`, appended after `app`.
There is no fallback to reading the full source tree on failure.

To establish the reference behavior with a compiler lacking that option,
run explicitly with all sources visible:

```bash
COMPONENT_MODE=live bash coffee/driver/tools/check-component-edits.sh \
    "$(command -v coffee2)" "$PWD/work"
```

## Checks

Both edited helpers have only file-local callers in the driver build and
exceed the 60-token small-function limit. Each edit changes one return
expression in a copied body, preserving the signature. Every generated
compiler builds the same static program whose main returns `10 | 7 & 6`.

| State | Interpretation | Required exit |
| --- | --- | ---: |
| Initial and restored | 10 OR (7 AND 6) | 14 |
| Lexer `op1_kind` returns `Tk.Caret` for the pipe | 10 XOR (7 AND 6) | 12 |
| Parser `bin_prec` raises pipe priority from 5 to 8 | (10 OR 7) AND 6 | 6 |

The cold build must publish an import view and uniquely named lexer and
parser CFL2 units listed in the manifest. Each incremental build must
compile one unit and reuse others. The selected unit must change on edit.
Restoration must reproduce both baseline compiler and baseline unit.

After each step the script restores the full tree, sets aside the entire
incremental cache and executable, and builds again at the same paths with
an empty cache. It compares compiler and selected unit bytes with `cmp`,
runs the probe through the clean compiler, and brings back only the
incremental state for the next step. The directory retains the logs,
source variants, probes and final incremental project. A failure leaves
intermediate state available for inspection. Live mode checks the oracle
only. A frozen pass requires a compiler implementing module selection.

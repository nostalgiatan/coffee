# coffee/tea

[tea](src/main.cf) reads the current project's configuration and invokes
`coffee2`, `cfjit` and `cfprof`. [Bootstrap](../driver/README.md#bootstrap-on-linux)
builds all four tools. From the repository root, put them on `PATH` before
changing directories. Some tests invoke the tools by name.

```bash
W="$PWD/target/coffee-seed"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
(cd coffee/tea && tea test --compiler "$W/coffee2" -j 1)
(cd coffee/lexer && tea run --debug --whole)
```

## Projects and commands

[Project loading](src/project.cf) reads `coffee.toml`. The entry is `[build] main`
(default `src/main.cf`) and the output name is `[package] name` (default `a.out`).
Use `[build] include` for module directories shared by builds and tests, and
`[test] include` for extra test paths. These lists are passed as `-I` arguments.
If neither list exists, tea checks `[test] include` in the older `tea.toml` and
prints a migration notice when it uses that list.

| Command | What it runs |
| --- | --- |
| [`tea build`](src/cmd_build.cf) | Incremental compilation to `target/build/<name>` with objects in `target/obj`. `--whole` compiles the whole program together. `--debug` selects `target/debug`, `-g` and, unless overridden, `-O0`. |
| `tea run` | Builds and runs the entry. Use `--` before program arguments. |
| [`tea jit`](src/cmd_jit.cf) | Writes `.cir` under `target/jit` and runs `cfjit --cache`. Use `--no-run` to stop after producing IR. |
| [`tea prof`](src/cmd_prof.cf) | Builds with debug information under `target/prof` and runs `cfprof`. `--jit` profiles generated code. |
| [`tea test`](src/cmd_test.cf) | Compiles and runs individual test programs. |

`tea jit` and `tea prof` also accept an explicit `file.cf`. See the
[command reference](../../docs/reference/tea.md) for tool overrides and options.

## Tests

```text
tea test [-I dir]... [--compiler path] [-j N] [file.cf]...
```

With no filenames, tea selects `tests/*.cf`. To rerun one test, pass its
project-relative path, for example `tea test -j 1 tests/test_tokens.cf` in
`coffee/lexer`. Tea uses `coffee2 --verify` and runs up to four tests concurrently
by default via `xargs -P`.

Each compiled test runs under `timeout 600` in `target/test/<stem>/` with
`bin`, `compile.log`, `run.log` and
`status`. Check those logs for the full failure output. `target/test/list` records
the selection. Exit status is 0 for success, 1 for failed or missing tests and
2 for invalid arguments.

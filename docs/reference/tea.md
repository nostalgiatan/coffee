# tea 参考

`tea` 是编译器外面的工具。命令是模块:每个命令一个文件,在 `coffee/tea/src/` 下。

```
tea <command> [options]
```

## 命令

| 命令 | 作用 |
|---|---|
| `deps [--test]` | 校验本地项目依赖，按搜索顺序列出包名与源目录。 |
| `test` | 运行当前目录 `tests/` 里的测试。 |
| `build` | 编译 `coffee.toml` 的入口,得到 `target/build/<包名>`。 |
| `run` | 先 `build`,再运行程序;`--` 后面的词交给程序。 |
| `jit` | 用 JIT 运行程序:`coffee2 --emit-cir` 做 `.cir`,`cfjit` 在内存里生成代码并运行。 |
| `prof` | 通过 `cfprof` 采样原生程序或 JIT 代码。 |

## tea test

```
tea test [-I dir]... [--compiler path] [-j N] [file.cf]...
```

| 选项 | 含义 |
|---|---|
| `-I dir` | 增加一个模块搜索目录,可重复,传给 `coffee2`。 |
| `--compiler path` | 用哪个 `coffee2`。默认 `PATH` 里的 `coffee2`。 |
| `-j N` | 同时运行几个测试。默认 4。 |
| `file.cf` | 只运行这些文件。省略时运行 `tests/*.cf`。 |
| `--one file.cf` | 内部使用:编译并运行一个测试,结果写进它的目录。 |

## tea build 和 tea run

```
tea build [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug]
tea run   [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug] [-- 程序参数...]
```

编译 `[build] main`（默认 `src/main.cf`）。`-j N` 将正整数并发数传给编译器。`run` 返回程序退出码，编译失败返回 1。Tea 每次都将有序搜索路径交给 driver，由 driver 校验原生缓存。带内容清单的 driver 会核对编译器、工作目录、完整参数、源码、搜索中缺失的候选和产物。调整 `-I` 顺序或 `-j` 可能触发重建。

默认增量构建，按源文件缓存对象。加 `--whole` 关闭增量构建，一次编译整个程序。未指定包名时使用 `a.out`。

| 模式 | 输出目录 | 对象缓存 | 编译选项 |
|---|---|---|---|
| 默认 | `target/build/` | `target/obj/` | `--align`，默认 `-O1` |
| `--debug` | `target/debug/` | `target/obj-debug/` | `-g`，默认 `-O0` |

## coffee.toml

`tea` 读当前目录的 `coffee.toml`:

```toml
[package]
name = "ir"

[build]
main = "src/main.cf"
include = ["../ir/src", "src"]

[test]
include = ["kit"]
```

`[build] include` 同时用于构建和测试;`[test] include` 只加给测试。列表可以写成一行或分成多行,注释以 `#` 开头。`coffee2` 不读 toml,只认命令行参数,`tea` 拼好 `-I` 再交给它。


## 本地依赖与 tea deps

```toml
[dependencies]
settings = "../settings"

[test-dependencies]
kit = "../dev's kit"
```

`tea deps` 按声明顺序深度优先输出 `包名 -> 目录/src`，先列父包，共享包只列一次。加 `--test` 还会追加根项目测试依赖及其普通依赖。依赖只导出 `src`，其 include 和测试依赖保持私有。测试父进程解析一次，将结果传给各测试进程。参见[三包示例](../../coffee/tea/examples/local/app/coffee.toml)。

- 键由 ASCII 字母、数字、下划线和连字符组成，须匹配被引用项目的 `[package] name`。每项用一行非空双引号字符串，可用绝对路径或相对**声明该项的目录**的路径。支持空格、单引号和井号，路径限可打印 ASCII，不支持反斜杠或内嵌双引号。根包输出名须为单个文件名，不含单引号，不能是点或双点。
- 搜索参数依次为命令行 `-I`、根 build include、测试时的根 test include、解析出的依赖目录。普通导入优先查导入文件所在目录。包名不隔离模块，`std.*` 遵循 driver 的 `std/src` 布局。
- 重复键或依赖段、同名异址、循环、超过 64 条边、缺少清单或源码目录均返回 1。仅支持本地项目，不下载包。

## 测试结果

每个测试文件一行，结果为 `ok`、`FAILED (compile)`、`FAILED (exit N)` 或 `FAILED (no result)`。失败时显示相应日志的最后 30 行。汇总按文件计数。

全部通过返回 0，有测试失败或默认目录找不到测试文件返回 1，命令行错误返回 2。

## 目录

每个测试一个目录 `target/test/<名字>/`:

| 文件 | 内容 |
|---|---|
| `bin` | 编译出的程序。 |
| `compile.log` | 编译器的输出。 |
| `run.log` | 程序的标准输出和标准错误。 |
| `status` | `compile`,或程序的退出码。 |

执行器用 `xargs -P` 分派文件，编译时加 `--verify`，在上述目录执行 `timeout 600 ./bin`。超时通常返回 124。`target/test/list` 是本次运行的测试清单。同名文件即使位于不同目录也共用输出路径，需分开运行。

## 相关

- 操作:[如何运行测试](../how-to/run-the-tests.md)

## tea prof

```
tea prof [file.cf] [-I dir]... [-O0|-O1] [--jit] [--hz N] [--top N] [--folded 文件] [--compiler path] [--prof path] [--cfjit path] [-- 程序参数...]
```

省略文件时用 `[build] main`。每次重新编译，默认 `-O1`，加 `-g`，返回采样程序的退出码。原生模式加 `--static`，行号表在 `target/prof/<主文件名>.lines`。JIT 模式经 `cfjit --lines` 生成 `.cir.lines`，再用 `--perf-map` 写出函数映射。该映射使用固定系统临时路径，不能写入该路径时请使用原生模式。采样条件见 [cfprof](cfprof.md)。

## tea jit

```
tea jit [file.cf] [-I dir]... [--compiler path] [--jit path] [--target name] [--runner cmd] [--no-run] [-- 程序参数...]
```

省略文件时用 `[build] main`。模块放在 `target/jit/<主文件名>.cir`。`--no-run` 只准备模块。

`--emit-cir` 不走原生链接清单。Tea 用旁边的 `.cir.inputs` 校验工作目录、完整编译命令（含入口、有序搜索路径和目标）、编译器内容、入口、入口目录与搜索目录及默认 `library/std/src` 下的 `.cf`、`.cfc` 路径与内容，以及 CIR 内容。保留时间戳的修改、新增覆盖和删除都会触发重建。扫描失败时禁用复用，未引用文件变化也可能重建。同一输出目录按单写者使用。

`--jit path` 指定 `cfjit`，默认从 `PATH` 查找。`--target name` 传给编译器和 JIT，切换目标自动重建。跨架构时需提供目标版 `cfjit`，用 `--runner cmd` 指定单个模拟器可执行文件。`cfjit --cache` 在模块旁缓存 `.cim`，按模块内容和运行模式复用。返回程序退出码，前端失败时返回 1。

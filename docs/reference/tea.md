# tea 参考

`tea` 是编译器外面的工具。命令是模块:每个命令一个文件,在 `coffee/tea/src/` 下。

```
tea <command> [options]
```

## 命令

| 命令 | 作用 |
|---|---|
| `std install --from DIR --to DIR/std` | [离线安装标准库](tea-std-install.md)，拒绝覆盖，输出可加入 `[dependencies]` 的本地路径。 |
| `deps [--test]` | 校验本地项目依赖，按搜索顺序列出包名与源目录，再按静态链接顺序列出原生库。 |
| `test` | 运行当前目录 `tests/` 里的测试。 |
| `build` | 编译 `coffee.toml` 的入口,得到 `target/build/<包名>`。 |
| `run` | 先 `build`,再运行程序;`--` 后面的词交给程序。 |
| `jit` | 用 JIT 运行程序:`coffee2 --emit-cir` 做 `.cir`,`cfjit` 在内存里生成代码并运行。 |
| `prof` | 通过 `cfprof` 采样原生程序或 JIT 代码。 |

## tea test

```
tea test [--cache] [-I dir]... [--compiler path] [-j N] [file.cf]...
```

| 选项 | 含义 |
|---|---|
| `--cache` | 显式复用校验通过的成功结果。省略时每个选中的测试都会重新编译、运行，并清除其旧记录。 |
| `-I dir` | 增加一个模块搜索目录,可重复,传给 `coffee2`。 |
| `--compiler path` | 用哪个 `coffee2`。默认 `PATH` 里的 `coffee2`。 |
| `-j N` | 同时运行几个测试。默认 4。 |
| `file.cf` | 只运行这些文件。省略时运行 `tests/*.cf`。 |
| `--one file.cf` | 内部使用:编译并运行一个测试,结果写进它的目录。 |

### 测试结果缓存

对输入固定、可以跳过整次执行的测试，连续运行 `tea test --cache -j 1 tests/test_settings.cf`（在 `coffee/tea/examples/local/app` 下）。首次成功后保存记录。再次命中显示 `ok (cached)`，计入通过，跳过编译和运行，保留原有日志。去掉 `--cache` 可强制复验。

每个工作进程独立校验下列内容。

- 项目与运行目录、测试路径、Tea、编译器和 `timeout` 的路径与文件内容，实际编译和运行命令、有序 `-I`、`-j`。
- 根项目及解析出的本地依赖清单、入口和入口目录、搜索目录及默认 `library/std/src` 下的 `.cf`、`.cfc`、`coffee.toml` 与本地链接文件（`.o`、`.a`、`.so` 和 `.so.*`）。对文件形式的 `-I name.cfc`，额外检查同目录实际选中的 `name.o` 或 `libname.a`。按路径和内容扫描，新增覆盖、删除和保留时间戳的修改都会失效。未引用的文件或同目录其他测试变化也可能触发重跑。
- 成功记录、值恰为 `0` 的 `status`、非空可执行的 `bin` 及两份日志的内容。记录损坏、缺件或扫描不完整时重新执行。仅在编译和运行均成功、输入和编译产物复核一致后才原子替换记录。编译失败、运行失败和超时都不会缓存，下次重新尝试。

缓存仅适用于可信的本地目录，要求测试期间输入稳定。它不会跟踪任意环境变量、编译器包装器调用的其他程序、系统库、外部数据、时间、网络或服务状态，也不会重放文件写入等副作用。依赖这些条件或需要每次产生副作用时，省略 `--cache`。扫描使用 GNU `find` 和 `realpath`，无法扫描时仍正常编译运行。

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

### 本地 C 静态库

在项目或其本地包清单的 `[dependencies.c_libraries]` 下添加 `greet = "../greet"`。对应目录放 `greet.cfc` 和 `greet.o` 或 `libgreet.a`。原生库可在自己的清单中声明下一层依赖。Tea 在所有使用者之后传入共享归档，同一库只链接一次。测试依赖只在测试时带入。仅适用于内置静态链接器。示例、查找顺序和错误处理见[原生依赖](../../coffee/tea/NATIVE_DEPS.md)。

## 测试结果

每个测试文件一行，结果为 `ok`、`ok (cached)`、`FAILED (compile)`、`FAILED (exit N)` 或 `FAILED (no result)`。失败时显示相应日志的最后 30 行。汇总按文件计数。

全部通过返回 0，有测试失败或默认目录找不到测试文件返回 1，命令行错误返回 2。

## 目录

每个测试一个目录 `target/test/<名字>/`:

| 文件 | 内容 |
|---|---|
| `bin` | 编译出的程序。 |
| `compile.log` | 编译器的输出。 |
| `run.log` | 程序的标准输出和标准错误。 |
| `status` | `compile`,或程序的退出码。 |
| `result.cache` | 显式启用缓存后写入的成功记录。删除它可使该测试下次重新执行。 |
| `result.cache.hit` | 本次命中时供父进程汇总的标记，不作为成功依据。 |

执行器用 `xargs -P` 分派文件，编译时加 `--verify`，在上述目录执行 `timeout 600 ./bin`。超时通常返回 124。`target/test/list` 是本次运行的测试清单。共享 `target/test` 的多次调用通过 Linux `flock` 排队，单次调用仍按 `-j` 并行。输出名 `list` 保留给清单，同一批中去掉目录和 `.cf` 后重名的文件会被拒绝，需分开运行。

## 相关

- 操作:[如何运行测试](../how-to/run-the-tests.md)

## tea prof

```
tea prof [file.cf] [-I dir]... [-O0|-O1] [--jit] [--hz N] [--top N] [--seconds N] [--folded 文件] [--compiler path] [--prof path] [--cfjit path] [-- 程序参数...]
```

省略文件时用 `[build] main`。每次重新编译，默认 `-O1`，加 `-g`，返回采样程序的退出码。原生模式加 `--static`，行号表在 `target/prof/<主文件名>.lines`。JIT 模式经 `cfjit --lines` 生成 `.cir.lines`，再由采样器在 `target/prof/` 新建一次性的 `jit-<进程号>.map`。已有同名文件时停止，采样结束后删除映射。`--seconds N` 到时终止被测程序，输出报告并返回 124。`--hz`、`--top`、`--seconds` 在编译前按 [cfprof 的取值范围](cfprof.md)校验。

## tea jit

```
tea jit [file.cf] [-I dir]... [--compiler path] [--jit path] [--target name] [--runner cmd] [--no-run] [-- 程序参数...]
```

省略文件时用 `[build] main`。模块放在 `target/jit/<主文件名>.cir`。`--no-run` 只准备模块。

`--emit-cir` 不走原生链接清单。Tea 用旁边的 `.cir.inputs` 校验工作目录、完整编译命令（含入口、有序搜索路径和目标）、编译器内容、入口、入口目录与搜索目录及默认 `library/std/src` 下的 `.cf`、`.cfc` 路径与内容，以及 CIR 内容。保留时间戳的修改、新增覆盖和删除都会触发重建。扫描失败时禁用复用，未引用文件变化也可能重建。同一输出目录按单写者使用。

`--jit path` 指定 `cfjit`，默认从 `PATH` 查找。`--target name` 传给编译器和 JIT，切换目标自动重建。跨架构时需提供目标版 `cfjit`，用 `--runner cmd` 指定单个模拟器可执行文件。`cfjit --cache` 在模块旁缓存 `.cim`，按 [CIM3](../../coffee/jit/README.md) 校验工具、模块内容、验证设置、目标和运行模式。返回程序退出码，前端失败时返回 1。

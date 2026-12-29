# tea 参考

[English](tea.md)

Tea 从 `.cflib` 文件名取得二进制依赖的模块名，区分大小写。在选定的依赖图中，每个模块名只能对应一个依赖键。即使两个库导出的符号完全不同，也不能让同一模块名对应不同的键。

## 检查安装

用 `tea --version` 和 `coffee2 --version` 核对版本。本版两个工具都应显示 `0.13.1`。Linux SDK 中的 `cfjit`、`cfld`、`cflsp` 和 `cfprof` 也支持 `--version`。`tea --help` 列出本机可用命令。用 `tea help build` 和 `tea build --help` 查看单个命令的用法。`tea run --` 之后的参数原样传给程序。

Linux 和 macOS 的 `tea doctor` 列出 `PATH` 中的工具，检查当前目录或实际 `coffee2` 所在 SDK 的标准库入口 `std.cf` 是否可读。Linux 会解析编译器符号链接。Windows 在 `tea.exe` 同目录查找编译器，再检查项目或 SDK 的标准库。缺少编译器或标准库时返回 1，其他工具可选。检查过程不会启动编译器或读取 `coffee.toml`。项目依赖和 `-I` 可以另选标准库。

`tea build --lib` 先暂存并验证新 `.cflib` 的索引，再替换上次成功的产物。即使自定义编译器返回 0，输出缺失、为空或索引无效时构建也会失败。

已发布的 v0.13.0 SDK 没有 `tea toolchain` 和 `tea build --native-lib`。如需并排安装多个版本，使用0.13.1 SDK 中的[原生管理器](../../coffee/tea/toolchain/README.md)。即使选中了旧 SDK，启动器仍会处理 `tea toolchain`。用 `tea toolchain which tea` 定位负责项目命令的 Tea。构建 [libtea](../../coffee/tea/lib/README.md) 前，先用 `tea help build` 确认它支持 `--native-lib`。

## 结构化测试结果

Linux、macOS 和 Windows 都可执行 `tea test --json -j 1`，每个测试文件输出一行 [JSON](tea.md#machine-readable-tests)。三个平台都支持 `--cache`。Linux 还支持并行测试，macOS 和 Windows 串行执行。

`status` 的四个值为 `success`、`exit`、`compile` 和 `missing`。编译失败或没有结果时 `exit_code` 为 `null`。Windows 保留完整的无符号进程退出码。`output` 最多保留日志末尾 16 KiB 中的 30 行，转义回车并将非法 UTF-8 字节替换为 U+FFFD。任一测试失败，命令仍会以非零状态退出。

## 原生动态库

在导出 C ABI 函数的项目里，运行 `tea build --native-lib`。Tea 调用 Coffee 内置链接器，在 `target/build/` 生成当前平台的动态库。Linux 生成 `lib<包名>.so`，macOS 生成 `lib<包名>.dylib`，Windows 生成 `<包名>.dll`。

例如，在 [coffee/tea/lib](../../coffee/tea/lib/README.md) 运行 `tea build --native-lib --no-default-features --features frontend`，宿主就能读取词法单元、语法节点和语法诊断。只做词法分析时，把 `frontend` 换成 `tokens` 即可。宿主应先确认 `tea_abi_version()` 返回 1，再查询 `tea_capabilities()`，按需查找导出函数。

## 可移植库

Linux 可用 [`tea build --lib --shared --locked -j 1`](../../coffee/tea/README.md#build-a-linux-shared-library) 在 `target/build/` 生成 `<包名>.cflib`，并从同一份库导出 `<包名>.cfc` 和 `lib<包名>.so`。仅支持本机目标和源码依赖。发布失败时尝试回滚，三个文件无法保证断电时原子更新。

Linux、Windows 和 macOS 上运行 `tea build --lib` 可将满足可移植约定的函数（支持整数借用、只读长度、定长数组、字符串与无环嵌套类转移）写成 `target/build/<包名>.cflib`。使用方在 `[dependencies]` 下添加 `scale = { path = "vendor/scale.cflib", link = "static" }`，源码使用 `from scale import scale of c`。文件名决定模块名，`link` 可省略。`tea lock` 记录 SHA-256，构建、检查与 LSP 都收到文件级 `-I`。二进制依赖按摘要锁定，暂不支持版本约束。`pack --deps` 保留链接模式。详见[可移植库](../architecture/cflib.zh-CN.md)。

Linux x86-64、AArch64 或 RV64 的完整原生工具链下，可设 `link = "shared"`，执行 `tea lock` 和 `tea run --locked`。将可执行文件与 `lib<模块>-<sha256>.so` 放在同一目录，由 glibc 加载器按 `$ORIGIN` 查找。不同库可混合静态与共享方式，同一库的模式冲突会报错。`check`、`lsp` 只读声明。`build --lib`、`jit`、`prof` 拒绝共享依赖。

## 条件依赖与特性

根清单的 `[features]` 支持 `default = ["fast"]`、`fast = ["math"]`、`math = []` 这样的传递关系。每个名称只展开一次。`tea check --no-default-features --features math` 关闭默认组并选择指定特性。源文件使用 `when build.feature("math"):`。`test` 和 `lsp --test` 同时启用 `build.test`。切换条件后重启语言服务器。

`build`、`check`、`run`、`test`、`lsp`、`deps` 和 `lock` 均接受选择参数。`[target.windows.dependencies]` 和 `[target.linux.test-dependencies]` 只在目标系统匹配时加入普通依赖图，也支持 `macos`、`freebsd`、`none`。依赖图改变后重新执行相应目标的 `tea lock`。Windows 和 macOS 宿主用 `check` 和 `lsp` 查看其他目标。Linux 显式指定目标时使用整编。`pack --deps` 暂拒绝带特性或条件表的清单。详见[完整示例](tea.md#select-dependencies-and-features)。

## 部署 Linux 共享应用

```sh
tea deploy target/build/client --write-manifest client.manifest
# 对照独立清单校验单独存放的共享库
tea deploy target/build/client --check --providers ../providers --manifest client.manifest
tea deploy target/build/client --to ../release --with-manifest --manifest client.manifest
tea deploy --verify ../release --manifest client.manifest
tea deploy --pack ../release --to client.cfd --manifest client.manifest
tea deploy --unpack client.cfd --to ../installed --manifest client.manifest
```

[Linux 部署归档](../../coffee/tea/README.md#transfer-a-deployment-as-one-file)包含程序、直接依赖的共享库和内置清单。解包时先检查归档，再校验暂存目录，全部通过才发布。请独立保存外部清单。目标机器需支持对应架构与动态加载器。

`--with-manifest` 将 `coffee.deploy` 与程序和依赖一同发布。`tea deploy --verify DIR` 离线检查唯一可执行文件、依赖、清单和多余文件。若要发现整个目录被替换，还需保留目录外独立的 `--manifest FILE`。

[可选部署清单](../../coffee/tea/README.md#pin-a-release-for-offline-deployment)记录可执行文件和直接依赖的名称、顺序与 SHA-256。用可信构建生成清单后单独保管。内容不一致时，Tea 在创建暂存目录前停止。省略清单参数仍会检查 ELF 和依赖信息。

[部署命令](../../coffee/tea/README.md#publish-or-check-a-shared-linux-application)静态检查程序的 `$ORIGIN` 搜索路径、依赖和库名中的 SHA-256。使用无符号链接的路径，总计最多 32 MiB。目标目录必须尚不存在。一次禁止覆盖的重命名让程序和库同时可见，断电持久性仍取决于文件系统。库本身不能再有 `DT_NEEDED`。程序还可使用 `libc.so.6` 和 `libm.so.6`，检查范围不含系统库解析。

## 项目命令

macOS 提供 `toolchain`、`init`、`deps`、`doctor`、`fmt`、`lock`、`check`、`build`、`run`、`test` 和 `lsp`。构建和测试使用 `-j 1`。

[Windows x86-64 预览](../../coffee/platform/windows/README.zh-CN.md)支持 `toolchain`、`init`、`deps`、`doctor`、`fmt`、`lock`、`update`、`recover`、`pack`、`pack --deps`、`unpack`、`check`、`build`、`run`、`test`、`lsp`。它读取本地 Coffee 依赖及版本约束，在 `tea.exe` 旁查找 `coffee2.exe` 和 `cflsp.exe`，单进程整编为 `target/build/<项目名>.exe`。`fmt` 省略路径时扫描 `src/` 和 `tests/`。`test` 按顺序编译和运行 `tests/*.cf` 或指定的相对路径，限 `-j 1`，每个测试进程限时 600 秒，可用 `--cache` 复用成功结果。`--debug` 和原生静态依赖暂限 Linux。下文未特别说明时以 Linux 为准。

`tea` 在当前目录管理 Coffee 项目。各命令的入口见 [main.cf](../../coffee/tea/src/main.cf)。

```
tea <command> [options]
```

## 命令

| 命令 | 作用 |
|---|---|
| `init [NAME]` | 在当前目录创建清单、程序和测试。 |
| `lock [--check]` | 生成本地依赖锁或只读核验。 |
| `pack [--deps] --to FILE`、`unpack FILE --to DIR` | [离线分发源码包](#版本与离线更新)。 |
| `update NAME --path PATH [--test] [--sha256 HEX]` | 切换到指定的本地包或可移植二进制库，并刷新锁。 |
| [`recover`](#tea-recover) | 在当前目录恢复中断的 `tea update`，仅限 Windows。 |
| `lsp [--test] [--locked]` | 使用项目搜索目录[启动语言服务器](#tea-lsp)。 |
| `doctor` | 检查工具路径和标准库入口。 |
| `check [--json] [--locked]` | 编译并验证项目入口，不链接，不生成项目产物。 |
| `fmt [--check] [PATH...]` | 格式化指定源码或列出需要修改的文件。 |
| `std install --from DIR --to DIR/std` | [离线安装标准库](tea-std-install.md)，拒绝覆盖，输出可加入 `[dependencies]` 的本地路径。 |
| `deps [--test]` | 校验本地项目依赖，按搜索顺序列出包名与源目录，再按静态链接顺序列出原生库。 |
| `test` | 运行当前目录 `tests/` 里的测试。 |
| `build` | 编译 `coffee.toml` 的入口,得到 `target/build/<包名>`。 |
| `run` | 先 `build`,再运行程序;`--` 后面的词交给程序。 |
| `jit` | 用 JIT 运行程序:`coffee2 --emit-lib=runtime` 做 `.cflib`,`cfjit` 在内存里生成代码并运行。 |
| `prof` | 通过 `cfprof` 采样原生程序或 JIT 代码。 |

## 新项目

从一个空目录开始，Linux 上的纯 Coffee 示例只需在 `PATH` 里提供 `tea` 和 `coffee2`。

```sh
tea init hello
tea lock
tea fmt --check src/main.cf tests/test_main.cf
tea check --locked
tea test --locked -j 1
tea run --locked -j 1
```

[`tea init`](../../coffee/tea/src/cmd_init.cf) 使用当前目录名作为默认包名，不合规则时回退到 `app`。显式名称为 1 到 255 个 ASCII 字母、数字、下划线或连字符，首字符不能是连字符。它在现有目录中创建 `coffee.toml`、`src/main.cf` 和 `tests/test_main.cf`，保留其他文件。任何一个目标已存在时拒绝覆盖。普通创建失败时尝试回滚，强制终止可能留下部分文件。

## tea lock

Windows 与 Linux 共用本地 Coffee 源码包的锁格式及校验规则。可在两端执行 `tea lock`、`tea lock --check`，或给 `check`、`build`、`run`、`test`、`lsp` 加上 `--locked`。移动项目时保留路径拼写、换行和所有平台源码。源码记录要求可打印 ASCII 路径，项目根目录可含中文。Windows 拒绝原生库依赖及检测到的重解析点，写入前比对旧文件，在同目录替换。跨平台验收见[锁文件测试](../../coffee/tea/windows/tests/check-lock.sh)。

[`tea lock`](../../coffee/tea/src/cmd_lock.cf) 从非空 `coffee.toml` 解析全部本地依赖，将确定性的 SHA-256 清单写入 `coffee.lock`。应把锁和清单一起提交。只有明确接受依赖改动时才重新生成锁。相同的锁保持原样，新锁在当前目录写完后一次重命名发布。

- 用 `tea lock --check` 核验锁文件。给 `tea build`、`run`、`check`、`test` 或 `lsp` 加上 `--locked`，Tea 会在启动命令前做同样的检查。锁文件缺失、损坏或过期时，Tea 返回 1，不会自动更新。省略这个选项，Tea 就按本地清单解析依赖。
- 锁文件首行是 `coffee-lock 1 sha256`。后续各行依次记录十六进制摘要、种类和路径。路径可以包含空格。Tea 按清单的原始字节计算摘要，所以只改注释也会使锁失效。相对路径会保留原样。使用相对依赖时，只要保留目录布局，就能把整个项目移到别处。
- Tea 记录根项目和依赖包的清单、依赖包 `src/` 下的 `.cf`、`.cfc`、`.o`、`.a` 文件，以及各个本地 C 库的声明文件和选定的对象或归档。它在每个目录内按文件名的字节顺序排序，拒绝源码树内的链接和特殊文件。锁文件也记录测试专用依赖，但只有测试和 `tea lsp --test` 会收到这些搜索路径。
- 可以自由编辑根项目的源码。锁文件不跟踪额外的 `-I` 路径、`include` 目录内容、系统库和工具链本身。它能检测本地输入的变化，无法恢复缺失的包或验证来源。构建期间请勿修改依赖。要离线携带标准库，可用 [tea std install](tea-std-install.md)。

## tea check 与 tea fmt

`tea check [--json] [--locked] [-I dir]... [--compiler path] [-j N]` 使用构建入口和包搜索路径，把 `-O0 --verify --emit-obj -o /dev/null` 交给编译器。它会检查语法、类型、所有权和 IR，也会生成目标代码。未解析的链接符号等问题仍要用 `tea build` 检查。

`tea check --json` 为每条源码错误输出一行 [JSON](cli.zh-CN.md#源码诊断)，检查成功时没有记录。参数、项目配置和部分编译器错误仍会输出文本，请同时检查退出状态。

[`tea fmt`](../../coffee/tea/src/cmd_fmt.cf) 在 Linux、macOS 和 Windows 上都接受文件和目录。省略路径时递归扫描当前目录下的 `src/` 和 `tests/`，跳过链接、隐藏项、嵌套项目、`target`、`node_modules`、`dist` 和 `build`。可以显式传入嵌套项目目录。扫描不到文件或递归深度超过 64 层时返回 1。

格式化器处理行尾空白、末尾换行、分隔符、括号、赋值和返回箭头间距，保留缩进、续行、注释及字符串与插值内容。算术运算符、构造器命名参数和换行布局不作统一重排。重写前重新分词，核对记号、首列和泛型及 `?` 的紧邻关系。词法错误或无法确认等价时拒绝写入，不替代完整语法检查。

`tea fmt --check` 逐行打印有差异的路径，不写文件。全部符合返回 0，有差异或处理失败返回 1，参数错误返回 2。写回时每个文件单独原子替换并保留普通权限，拒绝链接和特殊模式。多文件操作中已完成的文件不会因后续错误而回滚。

## tea test

```
tea test [--locked] [--json] [--cache] [-I dir]... [--compiler path] [-j N] [file.cf]...
```

| 选项 | 含义 |
|---|---|
| `--cache` | 显式复用校验通过的成功结果。省略时每个选中的测试都会重新编译、运行，并清除其旧记录。 |
| `-I dir` | 增加一个模块搜索目录,可重复,传给 `coffee2`。 |
| `--compiler path` | 用哪个 `coffee2`。默认 `PATH` 里的 `coffee2`。 |
| `-j N` | 同时运行几个测试。默认 4。 |
| `file.cf` | 只运行这些文件。省略时运行 `tests/*.cf`。 |
| `--locked` | 在调度任何测试前验证 [coffee.lock](#tea-lock)。 |

### 测试结果缓存

对输入固定、可以跳过整次执行的测试，连续运行 `tea test --cache -j 1 tests/test_settings.cf`（在 `coffee/tea/examples/local/app` 下）。首次成功后保存记录。再次命中显示 `ok (cached)`，计入通过，跳过编译和运行，保留原有日志。去掉 `--cache` 可强制复验。

Windows 和 macOS 共用[串行缓存](../../coffee/tea/windows/serial_cache.cf)。Tea 核对编译命令、工作目录、工具文件、测试与搜索目录、清单和标准库源码。命中前还会检查可执行文件、两份日志及退出状态。只有输入与编译产物复核一致时才保存成功记录。使用文件形式的 `-I`、路径不安全或编译器位置无法确认时，Tea 会重新编译运行。Windows 优先使用同目录的编译器，也可指定以 `.exe` 结尾的绝对路径。macOS 按 `PATH` 查找未带目录的编译器。请在同一台机器上复用结果。

Linux 上每个工作进程独立校验下列内容。

- 项目与运行目录、测试路径、Tea 和编译器的路径与文件内容、有序 `-I`、`-j`。
- 根项目及解析出的本地依赖清单、入口和入口目录、搜索目录、默认 `library/std/src` 及编译器 SDK 标准库下的 `.cf`、`.cfc`、`coffee.toml` 与本地链接文件（`.o`、`.a`、`.so` 和 `.so.*`）。对文件形式的 `-I name.cfc`，额外检查同目录实际选中的 `name.o` 或 `libname.a`。按路径和内容扫描，新增覆盖、删除和保留时间戳的修改都会失效。未引用的文件或同目录其他测试变化也可能触发重跑。
- 成功记录、值恰为 `0` 的 `status`、非空可执行的 `bin` 及两份日志的内容。记录损坏、缺件或扫描不完整时重新执行。仅在编译和运行均成功、输入和编译产物复核一致后才原子替换记录。编译失败、运行失败和超时都不会缓存，下次重新尝试。

Linux 上使用[共享库的测试](../../coffee/tea/README.md#cache-a-shared-test-on-linux)须同时加 `--locked --cache` 才能复用。Tea 校验锁文件、静态和共享依赖以及可执行文件中 `DT_NEEDED` 指向的库，写入成功记录前再检查一次。有 `LD_*` 环境变量、库丢失或损坏、部署无法核验时不复用。同目录中无关的旧版本不影响命中。

缓存仅适用于可信的本地目录，要求测试期间输入稳定。它不会跟踪任意环境变量、编译器包装器调用的其他程序、系统库、外部数据、时间、网络或服务状态，也不会重放文件写入等副作用。依赖这些条件或需要每次产生副作用时，省略 `--cache`。Linux 上[测试与 JIT 共用扫描逻辑](../../coffee/tea/src/cache_scan.cf)，通过 Linux 目录描述符、`statx` 和 `/proc/self/fd` 检查输入。无需 `find`、`realpath` 或临时列表。遇到循环、不可读输入或超过 64 层的目录时，放弃缓存，照常编译运行。

## tea build 和 tea run

Linux 上可通过 [`tea build --session`](../../coffee/tea/README.md#linux-build-sessions)保持编译器进程，依赖与特性只解析一次。收到 `R` 后每次发送 `B` 请求构建，逐次检查 `0` 成功或 `1` 失败。发 `Q` 退出。每条消息为单字节，不带换行。修改项目配置后重启会话。

```
tea build [--lib [--shared] | --native-lib] [--locked] [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug]
tea run   [--locked] [-O0..-O3] [-I dir]... [--compiler path] [-j N] [--whole] [--debug] [-- 程序参数...]
```

编译 `[build] main`（默认 `src/main.cf`）。`-j N` 将正整数并发数传给编译器。Tea 用 `std.process.Command` 直接传递参数，`--` 后保留空参数和非 ASCII 字节。`run` 返回程序退出码，编译失败返回 1。Tea 每次都将有序搜索路径交给 driver，由 driver 校验原生缓存。带内容清单的 driver 会核对编译器、工作目录、完整参数、源码、搜索中缺失的候选和产物。调整 `-I` 顺序或 `-j` 可能触发重建。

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

- 键由 ASCII 字母、数字、下划线和连字符组成，须匹配被引用项目的 `[package] name`。路径写成非空双引号字符串，可用[带版本的行内表](#版本与离线更新)，可用绝对路径或相对**声明该项的目录**的路径。支持空格、单引号和井号，路径限可打印 ASCII，不支持反斜杠或内嵌双引号。根包输出名须为单个文件名，不含单引号，不能是点或双点。
- 搜索参数依次为命令行 `-I`、根 build include、测试时的根 test include、解析出的依赖目录。普通导入优先查导入文件所在目录。包名不隔离模块，`std.*` 遵循 driver 的 `std/src` 布局。
- 重复键或依赖段、同名异址、循环、超过 64 条边、缺少清单或源码目录均返回 1。仅支持本地项目，不下载包。

### 本地 C 静态库

在项目或其本地包清单的 `[dependencies.c_libraries]` 下添加 `greet = "../greet"`。对应目录放 `greet.cfc` 和 `greet.o` 或 `libgreet.a`。原生库可在自己的清单中声明下一层依赖。Tea 在所有使用者之后传入共享归档，同一库只链接一次。测试依赖只在测试时带入。仅适用于内置静态链接器。示例、查找顺序和错误处理见[原生依赖](../../coffee/tea/NATIVE_DEPS.md)。

## 版本与离线更新

在已有的本地路径旁声明需要的版本。下例中，Tea 读取 `vendor/std/coffee.toml` 的 `[package] version` 并逐条检查约束。共享包从另一条路径再次被引用时也要满足那条边的要求。

```toml
[dependencies]
std = { path = "vendor/std", version = "^0.1.0" }
```

版本必须有三个十进制分量，每项在 0 至 2147483647 之间，不得有前导零。暂不支持预发布标记、构建后缀或组合条件。只写路径时不要求声明版本。

| 要求 | 接受范围 |
|---|---|
| `1.2.3` 或 `=1.2.3` | 恰好 1.2.3 |
| `^1.2.3` | 从 1.2.3 起，低于 2.0.0 |
| `^0.2.3`、`^0.0.3` | 前者从 0.2.3 起，低于 0.3.0。后者仅 0.0.3 |
| `~1.2.3` | 从 1.2.3 起，低于 1.3.0 |
| `>=1.2.3` | 至少 1.2.3 |

### 离线分发单个源码包

Windows 和 Linux 都可用 `tea pack --to FILE` 打包单个源码包，用 [`tea pack --deps --to FILE`](#连同依赖离线复建) 连同本地源码依赖一起打包。`tea unpack FILE --to DIR` 自动识别两种格式。打包、解包都要求目标的父目录已存在，且不会覆盖已有目标。

Windows 打包时拒绝同一目录中仅 ASCII 字母大小写不同的名称。解包时，若忽略 ASCII 字母大小写后有归档路径重名，Windows 也会拒绝解包。

以下 Linux 示例在仓库根目录打包标准库，再在应用目录解包。请将 `APP` 设为已声明 `std` 的应用目录，并确保仓库的 `target/` 和应用的 `next/` 已存在。示例使用绝对路径传递归档，依赖本身保留相对路径。

```bash
archive="$PWD/target/std.cfp"
(cd library/std && tea pack --to "$archive")
cd "$APP"
tea unpack "$archive" --to next/std
tea update std --path next/std
tea check --locked
```

Linux 和 Windows 可用 `tea update math --path next/scale.cflib --sha256 "$SCALE_SHA256"` 更新[本地库](../../coffee/tea/README.md#update-a-portable-library-offline)。可选摘要由提供方另行确认，使用 64 位小写十六进制数。更新前校验库目录、导出冲突和本次锁定的原始字节。函数体由编译器加载时验证。

- [pack 与 unpack](../../coffee/tea/src/cmd_pack.cf) 使用确定性的 `coffee-pack 1 sha256` 格式。包含一份 `coffee.toml` 和 `src/` 下的 `.cf`、`.cfc`，排除 `.git`、`target`、原生对象和测试。清单限制 1 MiB，正文 32 MiB，源码目录下至多 16,384 项，递归深度上限 64。拒绝链接、特殊文件、越界路径和重复项。Linux 上，`unpack` 校验整个正文后，在目标父目录暂存并一次发布。
- SHA-256 用来发现损坏。归档没有签名，使用前仍需确认来源。默认只携带单个包，移动时保持清单中相对路径有效。

### 连同依赖离线复建

以下 Bash 示例从仓库根目录开始，要求 `cfquery.cfp` 和 `restored/` 均不存在。只需已安装的工具链，不下载依赖。

```bash
archive="$PWD/cfquery.cfp"
(cd apps/cfquery && tea pack --deps --to "$archive")
tea unpack "$archive" --to restored
(cd restored && tea lock && tea build --locked -j 1)
```

构建依赖中含可移植库时，[`--deps`](../../coffee/tea/src/pack_deps.cf) 写入 `coffee-pack 3 sha256`。每个库只存一份，路径为 `vendor/<依赖键>/<模块名>.cflib`。归档保留静态或共享链接选项，按新路径生成锁文件。解包前校验库索引、内容和新锁，解包后可直接 `tea build --locked`。共享库由目标 Linux 宿主生成。32 MiB 上限包含锁文件。见[混合依赖测试](../../coffee/tea/tests/test_pack_cflib.cf)。

只有源码依赖时写入 `coffee-pack 2 sha256`，解包时自动识别。构建入口与搜索路径必须在 `src` 内。按首次深度优先访问顺序收集本地源码依赖，重写清单中的路径，传递依赖放在根目录的 `vendor/<名称>`。共享包只存一份，每条边都要满足版本约束。拒绝循环、包身份冲突和原生依赖。至多 1,024 个包、16,384 条边，正文上限 32 MiB。归档只保存构建所需的规范化清单和源码，不含原有锁、测试依赖及其他资源。

### 用 tea update 切换本地依赖

- [update](../../coffee/tea/src/cmd_update.cf) 只改根项目对应条目的路径，保留版本要求、注释与换行。默认操作 `[dependencies]`，加 `--test` 改 `[test-dependencies]`。指定本地目录即可，不会扫描候选版本或联网。原生库仍使用独立的 [C 依赖表](../../coffee/tea/NATIVE_DEPS.md)。
- Tea 先检查整个候选依赖图，再发布清单并刷新整份锁。请一起审阅两个文件的差异。如果锁文件发布失败，Tea 会尝试恢复原清单。两个文件分别重命名，同一时间只允许一个进程写入。在 Linux 上，如果中途断电或进程终止，可以用 `tea lock --check` 检查一致性。先检查遗留的 `.tea-update-*` 文件，再决定恢复还是更新锁。
- [Windows 实现](../../coffee/tea/windows/update_publish.cf)在发布前通过打开的句柄核对原始内容，拒绝覆盖格式错误的锁、被占用而无法替换的文件和链接目标。缺锁时可创建新锁。格式损坏时先检查，再显式运行 `tea lock`。

## tea recover

**仅限 Windows。** 若 `tea update` 意外中断，保留原处的所有 `.tea-update-*` 文件，使用原 Windows 账户在原项目目录运行 [`tea recover`](../../coffee/tea/windows/update_host.cf)，不加参数。若 `.tea-update-pending` 待处理或不安全，Tea 会阻止 `tea init`、`tea update` 和 `tea lock`。仍可运行只读的 `tea lock --check`，但它无法修复未完成的更新。

移动任一目标文件前，Tea 先将日志发布为 `.tea-update-pending`。[Windows 适配层](../../coffee/tea/windows/update.c)使用当前用户范围的 DPAPI，禁止交互提示，并将卷序列号、目录 ID 和日志文件 ID 作为附加输入。Tea 必须能访问原用户的 DPAPI 密钥。即使在原目录中复制日志，副本的文件 ID 也会改变。复制整个项目后同样无法在副本中恢复。DPAPI 只保护日志，同一用户运行的其他进程也能使用这些密钥。若无法保护日志，Tea 会在移动任何目标文件前停止发布。

[恢复逻辑](../../coffee/tea/windows/update_recover.cf)在修改前先根据日志核对 `coffee.toml`、`coffee.lock` 及其暂存文件和 `.old` 备份，检查文件标识、大小、SHA-256 摘要和所在位置。

| 状态 | 结果 |
|---|---|
| 没有日志 | 返回 0，保留未登记的暂存文件和备份。 |
| 两个文件均符合更新后的预期 | 保留更新，清理剩余备份后返回 0。 |
| 更新未完成且状态通过校验 | 恢复原状后返回 0，原先没有锁文件时仍保持无锁。 |
| 日志不可读或无效、文件被占用或存在链接、内容被改动或状态不一致 | 返回 1，保留文件以便检查。 |

Tea 最后才删除日志。若回滚或清理失败，返回 1。排除文件访问冲突后可重试 `tea recover`。传入任何额外参数（包括 `--force`）均返回 2。恢复后请检查两个文件，若存在锁文件，再运行 `tea lock --check`。旧锁在更新前可能已经失效。

Tea 对暂存文件和日志调用 `FlushFileBuffers`，清单和锁仍分别重命名。恢复机制处理的是进程中断。物理断电可能导致重命名或文件数据丢失、落盘顺序变化，因此不保证可恢复。

## tea lsp

从项目根目录启动 `tea lsp [--test] [--locked] [-I DIR]... [--server PATH]`。编辑器通过标准输入输出收发 JSON-RPC。启动时解析与构建相同的搜索目录，`--test` 加入测试专用目录，`--locked` 在启动前校验依赖。Linux 默认从 `PATH` 寻找 `cflsp`，Windows 默认在 `tea.exe` 旁寻找 `cflsp.exe`。项目清单变更后请重启服务。支持范围及编辑器配置见[语言服务器](../../coffee/lsp/README.zh-CN.md)。

Windows 版支持增量同步，在分析前后检查取消请求，无法中途打断正在进行的分析。模块级符号的查找引用和重命名仅覆盖已打开的文档。

## 测试结果

每个测试文件一行，结果为 `ok`、`ok (cached)`、`FAILED (compile)`、`FAILED (exit N)` 或 `FAILED (no result)`。失败时显示相应日志最后 16 KiB 中的至多 30 行。汇总按文件计数。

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

Tea 按字节序发现普通测试文件，显式文件按给定顺序。父进程直接派生至多 `-j` 个工作进程，编译时加 `--verify -j 1`。[运行器](../../coffee/tea/src/test_runner.cf) 在测试目录执行 `./bin`，超过 600 秒终止其进程组并回收直接子进程，返回 124。自行脱离进程组的后代不在此范围内。编译阶段没有这个时限。`target/test/list` 是本次运行的测试清单。共享 `target/test` 的多次调用通过 Linux `flock` 排队，单次调用仍按 `-j` 并行。输出名 `list` 保留给清单，同一批中去掉目录和 `.cf` 后重名的文件会被拒绝，需分开运行。

## 相关

- 操作:[如何运行测试](../how-to/run-the-tests.md)

## tea prof

```
tea prof [file.cf] [-I dir]... [-O0|-O1] [--jit] [--hz N] [--top N] [--seconds N] [--folded 文件] [--compiler path] [--prof path] [--cfjit path] [-- 程序参数...]
```

省略文件时用 `[build] main`。每次重新编译，默认 `-O1`，加 `-g`，返回采样程序的退出码。原生模式加 `--static`，行号表在 `target/prof/<主文件名>.lines`。JIT 模式经 `cfjit --lines` 生成 `.cflib.lines`，再由采样器在 `target/prof/` 新建一次性的 `jit-<进程号>.map`。已有同名文件时停止，采样结束后删除映射。`--seconds N` 到时终止被测程序，输出报告并返回 124。`--hz`、`--top`、`--seconds` 在编译前按 [cfprof 的取值范围](cfprof.md)校验。

## tea jit

```
tea jit [file.cf] [-I dir]... [--compiler path] [--jit path] [--target name] [--runner cmd] [--no-run] [-- 程序参数...]
```

省略文件时用 `[build] main`。模块放在 `target/jit/<主文件名>.cflib`。`--no-run` 只准备模块。

`--emit-lib=runtime` 不走原生链接清单。Tea 用旁边的 `.cflib.inputs` 校验工作目录、完整编译命令（含入口、有序搜索路径和目标）、编译器内容、入口、入口目录与搜索目录、默认 `library/std/src` 及编译器 SDK 标准库 下的 `.cf`、`.cfc` 路径与内容，以及 CFL2 内容。保留时间戳的修改、新增覆盖和删除都会触发重建。扫描失败时禁用复用，未引用文件变化也可能重建。同一输出目录按单写者使用。

默认从 `PATH` 查找 `cfjit`，可用 `--jit path` 指定另一个可执行文件。在 Linux 上准备好对应架构的 JIT 后，可通过 QEMU 运行。

```bash
qemu-aarch64 ./cfjit.aarch64 --print-target
tea jit --runner qemu-aarch64 --jit ./cfjit.aarch64
tea jit --runner qemu-riscv64 --jit ./cfjit.riscv64
```

使用 `--runner cmd` 时，Tea 在编译前直接读取给定路径的来宾文件，识别 x86-64、AArch64 和 RV64 的 64 位小端 Linux ELF 可执行文件。检测结果进入构建记录，切换架构自动重建。`--no-run` 只读取文件头，不启动模拟器或 JIT。

使用包装脚本时可显式传入 `--target name`，跳过推断。若目标未指定且文件不可读或无法识别，Tea 会在编译前以状态码 2 退出。JIT 运行时会核对传入目标与自身架构。用 `tea jit --help` 查看选项。

`cfjit --cache` 在模块旁缓存 `.cim`，按 [CIM4](../../coffee/jit/README.md) 校验工具、模块内容、验证设置、目标和运行模式。返回程序退出码，前端失败时返回 1。

# 命令行参考:`coffee2`

[English](cli.md)

运行 `coffee2 --help` 查看可用选项，运行 `coffee2 --version` 查看工具链版本。单独执行这两条命令时，成功都返回 0。

查找 `std` 和 `std.*` 时，编译器先搜索显式指定的路径，再查工作目录下的 `library/std/src`，最后查[工具所在 SDK](../../coffee/driver/src/sdk_path.cf)。在 Linux 上，安装在 `PREFIX/bin/coffee2` 的编译器会查找 `PREFIX/library/std/src`。Windows 和 macOS 也支持把 `library` 直接放在工具旁。移动 SDK 时请保留整个目录结构。

普通模块和 C 导入不走这条额外的搜索路径。`std.platform` 仍按编译目标选择。单独构建的工具可以用 `-I /path/to/library` 指定标准库。切换 SDK 根目录会使增量缓存失效。

```
coffee2 input.cf [-o output] [-I dir] [-O0|-O1|-O2|-O3] [--emit-obj|--emit-flat|--emit-lib=runtime|--emit-lib|--shared] [--emit-ir] [--have-c] [--lines file] [--stats] [--lint-perf] [--incremental dir|--modules dir] [--function-units] [--dev-link] [--diagnostics=json] [--frozen-imports [--edit-module PATH]] [-j n] [--static|--dynamic|--no-cc] [-g] [--align] [--verify] [--time|--time=trace] [--pic] [--target=TARGET]
coffee2 --link-modules dir -o output [--incremental cache [--dev-link]] [--target=TARGET]
coffee2 -c header.h [-o output.cfc]
```

`coffee2` 从一个入口编译程序。[tea](tea.zh-CN.md) 读取 `coffee.toml` 管理本地项目。外部模块通过 `-I` 或项目中的 include 目录查找。目前没有远程包管理。

下表以 Linux 宿主为准。[Windows 预览版](../../coffee/platform/windows/README.zh-CN.md)默认生成 Win64 EXE，可选 `--emit-obj`、`--emit-lib=runtime` 或 `--emit-flat`。支持 `-I 目录`、`--verify` 和 `-j 1`，原生 Windows 和 macOS 可用 `--incremental`、`--modules` 和带缓存的 `--link-modules`。头文件转换和多进程并行仍需 Linux 宿主。

## 源码诊断

`coffee2 main.cf --diagnostics=json` 逐行输出[结构化错误](cli.md#source-diagnostics)。模块或 C 声明缺失、导入语法错误及名称冲突使用 `category=import`、`code=600`，指向导入行第 1 列。`tea check --json` 直接转发这些记录。普通编译写标准输出，Linux 常驻会话把诊断写到标准错误。行号和字节列从 1 开始。`category` 与数字 `code` 一起标识错误。E100 使用 `expected` 和 `actual`，同名导入用定义文件区分。缺少信息时字符串可为空。E300、E301 能确定移动或释放位置时附带 `origin`，其余情况为 `null`。参数、文件读取和链接错误仍可能输出纯文本。请同时检查退出状态。

## 选项

| 选项 | 含义 |
|---|---|
| `input.cf` | 源文件。必须有且只有一个。 |
| `-o output` | 输出路径。省略时见下表。 |
| `-I path/name.cfc` | 绑定指定模块的 C 声明及同目录的 `name.o` 或 `libname.a`，对象优先。只适用于常规 Linux 内置静态链接。 |
| `-I dir` | 增加一个模块搜索目录和 `.cfc` 搜索目录,可重复。 |
| `--pic` | 目标文件给共享库用:不是 `c def` 的符号都是隐藏可见性,链接器因此可以在共享对象里解析对它们的引用。默认不开,开了才改目标文件。 |
| `--target=名字` | 选择[代码生成目标](#代码生成目标)。默认读取编译器自身的 ELF 头，识别 Linux x86-64、AArch64 或 RV64。 |
| `--sandbox` | 启用沙盒代码生成。执行沙盒模块见 [cfjit](../../coffee/jit/README.md)。 |
| `-O0` | 关闭 IR 优化器。 |
| `-O1` | 默认级别。开启 IR 优化，内联候选函数最多含 12 条 IR 指令。 |
| `-O2` | 循环内的调用可内联最多含 24 条指令的函数，循环外的上限仍为 12 条。 |
| `-O3` | 内联上限提高到循环内 40 条指令、循环外 24 条指令。每个函数最多可成功执行 8 轮向量化，前两级为 4 轮。 |
| `--strength=N` | (调试用)N 是 0 到 7 的一位数,按位选循环优化:1 乘积强度削弱,2 地址强度削弱,4 常量线程化;覆盖目标的默认值。 |
| `--emit-obj` | 写出 `.o` 后停止,不链接。 |
| `-c` (`--gen-cfc`) | 输入是 C 头文件(`.h`),写出 `.cfc`:每个函数声明一行 `c def`。输出默认是 `<头文件去掉扩展名>.cfc`,`-o` 指定别的。不编译。类型对应:`char`/`short`/`int` 是 `int(1)+`/`int(2)+`/`int(4)+`,`unsigned` 加上写成 `-`,`long`/`long long`/`size_t`/`ssize_t` 是 `int`(`unsigned long` 是 `int(8)-`),`float` 是 `float(4)`,`double` 是 `float`,`_Bool` 是 `bool`,`char *` 和 `const char *` 参数是 `str`、结果是 `object`(和 `library/cfc/libc.cfc` 一样),`void *`、别的指针、函数指针是 `object`，数组参数按相应的指针类型转换,`...` 是 `args: object`,`enum` 是 `int(4)+`,`struct`/`union`(含 `typedef` 出来的名字)是 `type 名: object`,指向它的指针写成这个名字。写不出的(按值的结构体、`long double`)变成 `# skipped` 注释,`static` 函数不输出。头文件是当文本读的:不预处理、不跟 `#include`、不展开宏。 |
| `--have-c` | 编译前,为输入文件里带函数体的 `c def` 写 `<输入去掉.cf>.h`(没有就只给出警告)。`int` 写成 `long long`,`int(4)+` 是 `int`,`int(N)-` 是对应的 `unsigned`,`float` 是 `double`,`str` 是 `const char*`,`object` 是 `void*`,`type X: object` 声明的名字是 `X*`(头文件里有 `typedef struct X X;`)。只看输入文件本身,不看它导入的模块;类不导出。 |
| `--lines file` | 把每个函数里"某段机器码从哪一行源码开始"的表写到 `file`：`F 函数名`，然后每行 `L 函数内偏移 文件:行`。只在单文件编译（不带 `--incremental`）时给出；无法映射到源码的指令（包括生成的运行时代码）会跳过。配合 `-g`（符号表）和 `coffee/driver/tools/cfline.sh exe file 地址` 把地址换成 `函数+偏移 文件:行`。 |
| `--emit-flat` | 写出模块展开和源码改写后的单文件文本。 |
| `--emit-lib` | 从支持标量、整数借用、只读长度、定长数组、`take str` 和无环嵌套类所有权转移的函数生成[可移植库](../architecture/cflib.zh-CN.md)。`foo.cf` 默认生成 `foo.cflib`。 |
| `-I name.cflib` | 读取导出签名，按需链接。Linux 使用 `--static`，Windows 和 macOS 使用 `--no-cc`。macOS 内置链接器支持[部分 libSystem 调用](../../coffee/ld/tests/mach-imports.md)。`--emit-obj` 直接读取库声明，保留未解析符号。Linux 的 `--incremental` 缓存原生对象。 |
| `--shared` | 完整编译器接受源码或 `--emit-lib` 生成的可移植 `.cflib`，不接受 runtime 模块。[Linux 链接器](../../coffee/ld/src/shared_elf.cf)处理一个 Coffee PIC 对象（x86-64、AArch64 或 RV64），只允许导入指定的内存操作、`write`、`exit`、`strlen` 和 `strcmp`。默认输出 `<输入>.so`。Windows x64 和 ARM64 可从单个对象生成[导出具名函数的 DLL](../../coffee/ld/tests/pe-shared.md)，默认输出 `<输入>.dll`。macOS 的 x86-64 与 ARM64 目标默认输出 `<输入>.dylib`，支持[部分 libSystem 导入](../../coffee/ld/README.md#mach-o-links)。 |
| `-c name.cflib` | 从索引生成 `name.cfc`。使用 `--emit-obj` 单独生成目标对象。 |
| `--inspect-lib FILE` | 从运行时模块读取目标信息并完整解码。可选参数与 `--check-lib` 相同。显式传入 `--target` 时严格核对目标。 |
| `--check-lib FILE [--target=NAME] [--features=a,b] [--entry=NAME [--signature=SIGNATURE]]` | [检查 CFL2](ir-object.md#check-a-library-before-transfer) 的目标、构建特性集合和入口的 IR 签名。不会链接或执行。 |
| `--emit-lib=runtime` | 输出可供 `cfjit` 加载的 [CFL2](ir-object.md)，加 `-g` 会另写 `.map`。 |
| `--emit-ir` | 打印文本 IR，便于检查生成的指令。 |
| `--diagnostics=json` | 每条解析、作用域、类型或所有权错误输出一行 JSON。不能和 `--time`、`--stats`、`--lint-perf`、`--emit-ir` 同用。 |
| `--dev-link` | [开发时保留布局](../architecture/compilation-sessions.zh-CN.md)。源码模式搭配 `--modules DIR --function-units`，无源码模式搭配 `--link-modules DIR --incremental CACHE`。Linux x86-64 静态链接也支持 `--incremental DIR --function-units`，可为符合条件的函数保留入口跳转。PE 和 Mach-O 可将超出容量的代码移到末尾。省略该开关使用紧凑布局。 |
| `--function-units` | 将入口文件中的普通顶层函数拆成[独立编译单元](../architecture/modular-bootstrap.md#function-units)。与 `--incremental` 或 `--modules` 一同用于源码构建，不支持 `-g`。拆出的函数不会内联到调用方。 |
| `--edit-module PATH` | 与 `--frozen-imports` 同用，只读取导入图中的指定文件或目录下的已记录依赖，入口也可离线。需要重建选区外单元时拒绝。 |
| `--frozen-imports` | 首次用 `--modules dir` 联合构建，在相同命令上加此选项，可用[本地导入记录](../architecture/modular-bootstrap.md#checked-imports)离线修改入口。忽略依赖源码和搜索候选的变化，缺少记录或契约不符时失败。恢复源码并去掉此项即可更新依赖。 |
| `--modules dir` | 构建自包含的 Linux 静态、Windows PE 或 macOS Mach-O 程序并导出[模块集合](../architecture/modular-bootstrap.md)，后续编辑可复用对象。Windows 和 macOS 宿主使用 `-j 1`。 |
| `--link-modules dir -o output` | 仅读取 `modules.manifest` 和对应的运行时库生成程序。目标与函数对齐参数需要和导出时一致。加 `--incremental cache` 可复用经过校验的机器码，恢复缺失的可执行文件，或在 Linux ELF 回放布局兼容的代码和等长活跃字面量修改。开发模式可复用兼容的 PE 代码布局和 Mach-O 代码区容量。 |
| `--incremental dir` | 在本地目录保存构建清单、导入索引、借用摘要和逐文件对象。清单命中可直接复用可执行文件。见[增量缓存](#增量缓存)。 |
| `-j n` | 增量构建里同时编译 `n` 个文件(进程,共享前端的结果);默认是在线的处理器数,最多 16。产物和 `-j 1` 逐字节相同。 |
| `--dynamic` | 强制用 `cc` 链接。 |
| `--no-cc` | Windows 目标强制使用内置 PE 链接器，无法解析的外部导入会报错。在 Linux x86-64、AArch64 和 RV64 上由 `cfld` 动态链接(`PT_INTERP`、`DT_NEEDED`、导入桩和 GOT、`BIND_NOW`、复制重定位),可用 glibc 和 `.so`。机器上没有 `cc` 时不加这个选项也自动如此。 |
| `--stats` | 编译后在标准输出打印一张表:代码量最大的 30 个函数,每个函数的字节数、IR 指令数、基本块数、循环数、load/store/调用/分配数、陷阱数(越界和除零检查)、放进栈帧的值的个数、保存的寄存器数、栈帧大小,最后是合计。只统计程序本身,不含链接进来的运行库。`--incremental` 下不可用。 |
| `--lint-perf` | 编译后在标准输出打印性能和无意义行为的发现,每条是 `文件:行: perf\|pointless: in '函数': 说明`:循环里分配或 memcpy(每次迭代复制字符串/聚合)、循环里除以循环不变量、同一地址紧接着 load 两次、只写不读的变量、分配后只释放没用过的块、与 0 相加或乘 1、值与自身比较、栈帧里的值超过 16 个(寄存器压力)。用法见 [如何找热点和无意义的代码](../how-to/find-hot-spots.zh-CN.md)。 |
| `-g` | 输出文件保留符号表(函数和数据的名字、大小、地址)和节头,gdb、perf 能显示名字,并生成 DWARF(版本 4):每个函数一个子程序、一段行号序列、`.debug_frame` 调用帧信息(所以断在函数第一条指令也能 `bt`),gdb 能按源码行下断点、单步、`bt` 显示 `文件:行`,valgrind/callgrind 的报告里有 `文件:行`。文件名是各 `.cf` 源文件(相对路径加编译时的 `PWD`),不是展开后的文本。变量和类型:每个参数和局部变量放在栈帧里,`info args`、`info locals`、`print x`、`print *p`、`ptype` 可用(任何 `-O` 级别都一样,代价是变量不再进寄存器,所以 `-g` 的代码比不带 `-g` 的慢);类的变量显示为指向结构体的指针,`&类` 与类变量是同一个指针,`str` 显示为字符串,`buf`/切片/元组显示为结构体,带 payload 的 enum 显示为 `tag` 加各变体的字段(只有 `tag` 所指的变体有值)。`--static`:DWARF 由自带的链接器生成。`--dynamic`(`cc` 链接):链接后用可执行文件自己的符号表补 DWARF,有变量。`--incremental`:每个文件的目标文件带行号表,链接后补 DWARF,只有行号和回溯,没有变量(各文件分开编译,类型编号不一致)。JIT 见 `cfjit --gdb`。不给 `-g` 时输出没有符号表也没有节头(`--static`),用 `cc` 链接时加 `-s`。 |
| `--verify` | 常规后端在翻译每个函数前运行 IR 验证器，默认关闭，`tea test` 会开启。实验标量目标始终验证保留的每个函数。 |
| `--align` | 每个函数从 16 字节边界开始(`tea` 的发布构建加这个)。不给时函数紧挨着放,文件更小。 |
| `--dll-entry=NAME`, `--dll-def=FILE` | 仅用于 Windows `--shared`。前者指定私有加载入口，后者按名称选择公开函数并指定序号，见 [DLL 示例](../../coffee/ld/tests/pe-shared.md#select-a-loader-callback-and-public-abi)。 |
| `--dll-crt=NAME` | 仅用于 Windows `--shared`。指定 DLL 直接导入的 C 运行库，可选 `msvcrt`（默认）、`ucrtbase` 或 `ucrt-heap`（只将堆分配、调整和释放交给 UCRT），详见[支持的符号](../../coffee/ld/tests/pe-shared.md#choose-the-windows-c-runtime)。 |
| `--coff-order=source` | 在 Windows COFF 函数节名中加入发射序号，适用于非增量的 `--emit-obj` 或 `--shared` 构建。详见 [Windows 后端](windows-backend.zh-CN.md)。 |
| `--static` | 实验标量目标默认直接写静态 ELF，`--static` 不能与 `--emit-obj` 同用。常规 Linux 目标把程序与 `rt/src/min.cf` 里用 Coffee 写的 C 库（`malloc`、`calloc`、`free`、`memcpy`、`strlen`、`strdup`、`strcmp`、`open`、`read`、`write`、`close`、`remove`、`access`、`getcwd`、`chmod`、`fork`、`waitpid`、`system`、`clock_gettime`、`exit` 等）通过内置链接器静态链接，可与 `--incremental` 一起使用。显式静态链接也支持有限的 `printf`，可格式化整数、字符和字符串。没有可用静态定义的符号（如 libm 的 `sqrt`）会报 `undefined symbol`。 |
| `--time` | 按阶段报告墙钟毫秒。原生整编中缩进的七行细分 `object`，统计总耗时只加外层。增量构建报告复用量，单进程时按阶段汇总各文件耗时，多进程时用 `units` 显示总耗时。 |
| `--time=trace` | 用 `coffee2 main.cf --time=trace -o app > build.trace` 保存标准输出，Linux 上用 `cfprof --trace build.trace` 查看。Windows 和 macOS 请构建[独立读取器](../../coffee/prof/README.md#analyze-compiler-phases-offline)。每行记录按制表符分为五列，依次为 `CFTRACE`、版本 `1`、深度、耗时（纳秒）和阶段名。忽略其他行。子阶段先于父阶段输出。`object` 已包含深度 1 的子阶段，汇总时只加深度 0 的记录。阶段名中的空格转换为下划线。不能和 `--diagnostics=json` 同用。 |

## 代码生成目标

| `--target=` 名称 | 产物与用法 |
|---|---|
| `x86_64-linux`、`aarch64-linux`、`riscv64-linux` | 可省略 `-linux`。`--emit-obj` 生成 ELF 对象，`--static` 链接可执行文件。交叉运行见 [AArch64](aarch64-backend.md) 和 [RV64](riscv64-backend.md)。 |
| `riscv64-linux-rva22`、`riscv64-linux-rva23` | RVA22 启用 Zba、Zbb，RVA23 另启用向量扩展。 |
| `x86_64-windows`（也可写 `x86_64-windows-gnu`） | [Windows 目标](windows-backend.zh-CN.md) 使用 Win64 调用约定，默认内置链接单个 Coffee COFF 对象。Linux 交叉构建可加 `--dynamic` 使用 MinGW-w64。 |
| `x86_64-linux-ms` | 在 ELF 中测试 Win64 调用约定。 |
| `loongarch64-linux`、`ppc64le-linux`、`mips64el-linux` | [实验标量目标](../architecture/targets.md) 须写全名。默认生成静态 ELF64 可执行文件，`--emit-obj` 生成[受限的 ELF64 对象](../architecture/scalar-objects.md)。 |

用 `--features=fast,trace`、`--test` 和 `-g` 控制 `when` 条件。导入按输出目标选择。仅需单个后端时参见[构建预设](profiles.zh-CN.md)。Intel 与 ARM64 macOS 支持 `--no-cc` 直接链接纯函数、常量、可写全局量和部分系统调用入口，也可配合 `--link-objects` 使用。

[可移植目标](portable-targets.zh-CN.md)包含独立模块 `wasm32-none` 和九个原生对象目标。`--emit-obj` 可选择 `x86_64-macos`、`aarch64-macos`、`aarch64-windows`，或将 `x86_64`、`aarch64`、`riscv64` 之一与 `-freebsd` 或 `-none` 组合。`--target=aarch64-windows --no-cc` 直接生成 EXE。用 `--target=aarch64-macos --link-objects a.o b.o --emit-obj -o combined.o` 合并部分 Mach-O 对象，也可选择 Intel macOS。

### 实验标量目标

默认直接生成 `ET_EXEC`，`--static` 可省略。程序需要无参 `main`，支持循环、模块内直接调用和递归，拒绝跨对象调用。可用 `--emit-ir` 查看 SSA，
或用 `--emit-flat` 只输出展开源码。以下命令适用于满足[指令和栈槽限制](../architecture/targets.md#从-ssa-生成-elf)的程序。

```bash
coffee2 input.cf --target=loongarch64-linux -O1 --emit-ir -j 1 -o app
qemu-loongarch64 ./app
```

用 `--emit-obj` 分别编译[示例中的调用方和库](../architecture/scalar-objects.md#如何分开编译)。驱动写出小端 ELF64 `ET_REL` 后停止，省略 `-o` 时输出名保留输入扩展名，如 `client.cf.o`。

```bash
coffee2 client.cf --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o client.o
coffee2 calc.cf   --target=loongarch64-linux --emit-obj --verify -O0 -j 1 -o calc.o
```

- 调用方用 `from calc import twice of c` 读取用户 `calc.cfc` 中的 `c def` 声明。参数个数须固定，每个参数和返回值都须为 64 位整数。普通 Coffee 导入会把实现展开到同一模块。
- 对象至少定义一个函数，所有函数的 IR 参数和返回值都须为 `I64`。若定义 `main`，它必须无参。不接受全局数据、内置库调用、`cf_syscall` 或可变参数。库可省略 `main`。有 `main` 的对象会定义保留符号 `_start`，链接时只放入一份。
- `coffee2 --target=x86_64-windows --link-objects a.obj b.obj --no-cc -o demo.exe` 可直接链接同目标的多个 Coffee COFF 对象，也可改用 `aarch64-windows`。详见 [Windows 链接](windows-backend.zh-CN.md)。
- 在 Linux 上运行 `coffee2 --target=loongarch64-linux --link-objects client.o calc.o -o app`，内置链接器接受受限的 Coffee 标量对象布局。测试另用 LLD 独立核对结果。链接器只按符号名解析，声明须与另一对象的定义匹配。

三个实验目标均拒绝 `--emit-lib=runtime`、`--incremental`、`--dynamic`、`--no-cc`、`--pic`、`--sandbox`、`-g`、`--lines`、`--stats`、`--lint-perf`、`-c`（`--gen-cfc`）、`--have-c` 和显式静态库绑定 `-I 路径/库名.cfc`。查找声明可用 `-I 目录`。`--emit-obj` 还拒绝 `--static`、`--emit-flat`、`--align` 和生效的非零 `--strength` 设置。

### 在 Linux 上执行 JIT 模块

用 `cfjit --print-target` 确认 JIT 架构。QEMU 下显示来宾架构。在当前目录准备好 AArch64 版 JIT 后，第一条命令应输出 `aarch64-linux`。

```bash
qemu-aarch64 ./cfjit.aarch64 --print-target
coffee2 app.cf --target=aarch64-linux --emit-lib=runtime -o app.cflib
qemu-aarch64 ./cfjit.aarch64 app.cflib --sandbox
```

`coffee2 --target=TARGET` 选择产物架构。在 `cfjit` 的模块名后加 `--target=TARGET` 可核对当前架构，不匹配时返回 2。运行时库的系统、CPU、ABI 或指令集配置不匹配时需重新生成。[Tea](tea.zh-CN.md#tea-jit) 配合 `--runner` 可自动选择编译目标。用 `cfjit --help` 查看程序及 worker 选项。

## 增量缓存

`--time` 的 `signatures` 统计声明段的检查和恢复，`local AST` 统计在局部语法树上检查的区段，`body symbols` 累计这些区段导入的符号行数，同一声明可被多段导入。`typed bodies` 统计恢复和写入的函数体记录。[本地类型记录](../architecture/compilation-sessions.zh-CN.md#本地类型记录)可重放方法和隐式借用改写，所有权证明单独校验。

Windows 和 macOS 可连续运行两次 `coffee2 main.cf --incremental cache --verify --time`。目标系统和架构须与编译器宿主一致。驱动使用与 `--modules` 相同的单进程缓存、经校验的库和 `modules.manifest`，只走内置 PE 或 Mach-O 链接器，不回退到 `cc`。可省略 `-j` 或使用 `-j 1`，也可加 `--no-cc` 或 `--function-units --dev-link`。不支持对象、库、展开源码或调试输出、外部库输入、`--static` 和使用外部链接器的 `--dynamic`。`--frozen-imports` 仍需显式使用 `--modules`。切换两种参数写法会改变缓存键。

`--incremental dir` 在展开依赖前检查 `dir/build.manifest`。适用于 Windows 和 macOS 的自包含本机程序，以及 Linux 的内置静态链接。
自动选择静态链接也适用。编译器内容、工作目录、原始命令行、全部源码、曾经查找失败的路径、
缓存对象及记录和可执行文件都通过校验时，驱动直接返回，跳过展开、解析、对象键计算和链接。
`--time` 会显示 `cache hit`。比较两次构建时应保持参数及顺序一致，包括 `-j`、`-o` 和 `--time`。

清单未命中时，驱动重查模块搜索路径，按需复用 `.imports` 导入索引、`bindings` 声明位置和改名记录。非调试构建还可通过 `suites` 省略未变的长函数正文。
声明环境稳定时，驱动可以从 `ownership` 恢复未变函数的返回借用来源。可能携带引用的正文改变时，沿调用关系重查。摘要缺失或损坏时检查全部正文。`--time` 单列检查、复用和来源求解的函数数。Linux 上 `-j N` 同时限制[并行所有权检查](../../coffee/driver/tools/check-loan-workers.sh)的进程数。`loan units` 显示执行函数检查的区段数、总轮次（含诊断收集）和并行进程峰值（含父进程）。常驻会话保持串行。
对象键决定哪些文件需要重新生成机器码。内置静态链接可在对象字节相同时沿用输出，也可在一个或多个对象的代码变化且全部通过布局验证时局部更新。动态链接、外部库和额外输出等限制见
[增量编译与模块导入缓存](../../coffee/driver/INCREMENTAL.md)。

## 默认输出

| 选项 | 没有 `-o` 时 |
|---|---|
| 无 | Windows 目标用 `a.exe`，其他目标用 `a.out` |
| `--emit-obj` | `<input>.o` |
| `--emit-flat` | `<input>.flat` |
| `--emit-lib` | `input.cflib` |
| `--emit-lib=runtime` | `input.runtime.<目标>.cflib`，保留 `-ms`、`-rva22` 或 `-rva23` 后缀 |

## 模块与 C 库

导入的 Coffee 模块先在源文件所在目录找,再依次在各 `-I` 目录找。模块文本放在导入它的文件前面,每个模块只放一次,移除 `from … import …` 和 `import … as …` 行，保留 C 导入 `from … import … of c`。

显式传入 `-I 路径/库名.cfc` 时，声明优先于目录查找。声明的静态输入都参与链接，依赖方要排在被依赖方之前。[Tea](../../coffee/tea/NATIVE_DEPS.md) 可以按原生依赖图生成这一组参数。

libc 和 libm 的签名内置在编译器里。其他 C 库要有 `<库名>.cfc`,先查源文件目录和各 `-I` 目录，再按同样顺序查这些目录的 `lib/` 子目录。用 `cc` 链接时，命令带上找到它的目录的 `-L` 和 rpath,以及 `-l<库名>`。

## 退出码

| 值 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 前端报错、不能翻译的函数、链接失败 |
| 2 | 命令行用法错误 |

## 限制

- Linux 驱动从 `/proc/self/cmdline` 读取参数。Windows 驱动从宽字符命令行读取参数，转换为 UTF-8，拒绝 ASCII 控制字符。
- 机器码目标与宿主支持不同,见[平台现状](../explanation/status.md)。
- 前端诊断优先显示原文件与行号，例如 `lib/part.cf:2: scope error E200`。可定位时附源码、指示符和从 1 起算的字节列号，常见错误附修复提示。无法恢复原列时标记展开列号。详见[诊断示例](../../coffee/driver/DIAGNOSTICS.md)。
- 目标切换会重设默认函数对齐。x86-64 为 1 字节，AArch64 和 RV64 为 4 字节。显式指定 `--align` 时保持 16 字节，不受参数顺序影响。
- 常规 Linux 目标在内置 C 库和随 `.cfc` 提供的 `<库>.o` 或 `lib<库>.a` 能满足导入时，默认使用内置静态链接器。其余情况通常调用 `cc`。这三个平台没有 `cc` 或加 `--no-cc` 时可由内置链接器动态链接。交叉构建时可用 `-I` 补充目标 glibc 路径，运行时仍需对应的加载器。[实验标量目标](#实验标量目标)直接写出可执行文件或可重定位对象，不参与上述自动链接。

## 相关

- 操作步骤:[构建编译器](../how-to/build-the-compiler.zh-CN.md)、[链接 C 库](../how-to/link-a-c-library.zh-CN.md)、[生成机器码](../how-to/emit-machine-code.zh-CN.md)

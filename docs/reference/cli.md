# 命令行参考:`coffee2`

```
coffee2 input.cf [-o output] [-I dir] [-O0|-O1|-O2|-O3] [--emit-obj|--emit-flat|--emit-cir] [--emit-ir] [--have-c] [--lines file] [--stats] [--lint-perf] [--incremental dir] [-j n] [--static|--dynamic|--no-cc] [-g] [--align] [--verify] [--time] [--pic] [--target=TARGET]
coffee2 -c header.h [-o output.cfc]
```

`coffee2` 从一个入口编译程序。[tea](tea.md) 读取 `coffee.toml` 管理本地项目。外部模块通过 `-I` 或项目中的 include 目录查找。目前没有远程包管理。

## 选项

| 选项 | 含义 |
|---|---|
| `input.cf` | 源文件。必须有且只有一个。 |
| `-o output` | 输出路径。省略时见下表。 |
| `-I dir` | 增加一个模块搜索目录和 `.cfc` 搜索目录,可重复。 |
| `--pic` | 目标文件给共享库用:不是 `c def` 的符号都是隐藏可见性,链接器因此可以在共享对象里解析对它们的引用。默认不开,开了才改目标文件。 |
| `--target=名字` | 为哪台机器生成代码。默认是编译器运行所在的机器(读自己的 ELF 头:x86-64、aarch64 或 riscv64 的 Linux)。`x86_64-linux`(可写成 `x86_64`),`aarch64-linux`(可写成 `aarch64`,见 [aarch64 后端](aarch64-backend.md):`--emit-obj` 得到目标文件,`--static` 链接出可执行文件,在 qemu-aarch64 下运行),`x86_64-windows`(COFF 对象、Win64 调用约定,由 MinGW-w64 链接,见 [Windows 目标](windows-backend.md)),`riscv64-linux`(可写成 `riscv64`,见 [riscv64 后端](riscv64-backend.md):同 aarch64,在 qemu-riscv64 下运行;`riscv64-linux-rva22` 用 Zba、Zbb,`riscv64-linux-rva23` 再加向量扩展),或 `x86_64-linux-ms`(Win64 约定放进 ELF,测试用);别的名字报未知目标。 |
| `--sandbox` | 启用沙盒代码生成。执行沙盒模块见 [cfjit](../../coffee/jit/README.md)。 |
| `-O0` | 关闭 IR 优化器。 |
| `-O1` `-O2` `-O3` | 打开 IR 优化器。默认 `-O1`。 |
| `--strength=N` | (调试用)N 是 0 到 7 的一位数,按位选循环优化:1 乘积强度削弱,2 地址强度削弱,4 常量线程化;覆盖目标的默认值。 |
| `--emit-obj` | 写出 `.o` 后停止,不链接。 |
| `-c` (`--gen-cfc`) | 输入是 C 头文件(`.h`),写出 `.cfc`:每个函数声明一行 `c def`。输出默认是 `<头文件去掉扩展名>.cfc`,`-o` 指定别的。不编译。类型对应:`char`/`short`/`int` 是 `int(1)+`/`int(2)+`/`int(4)+`,`unsigned` 加上写成 `-`,`long`/`long long`/`size_t`/`ssize_t` 是 `int`(`unsigned long` 是 `int(8)-`),`float` 是 `float(4)`,`double` 是 `float`,`_Bool` 是 `bool`,`const char *` 参数是 `str`、结果是 `object`(和 `library/cfc/libc.cfc` 一样),`void *`、别的指针、函数指针、数组参数是 `object`,`...` 是 `args: object`,`enum` 是 `int(4)+`,`struct`/`union`(含 `typedef` 出来的名字)是 `type 名: object`,指向它的指针写成这个名字。写不出的(按值的结构体、`long double`)变成 `# skipped` 注释,`static` 函数不输出。头文件是当文本读的:不预处理、不跟 `#include`、不展开宏。 |
| `--have-c` | 编译前,为输入文件里带函数体的 `c def` 写 `<输入去掉.cf>.h`(没有就只给出警告)。`int` 写成 `long long`,`int(4)+` 是 `int`,`int(N)-` 是对应的 `unsigned`,`float` 是 `double`,`str` 是 `const char*`,`object` 是 `void*`,`type X: object` 声明的名字是 `X*`(头文件里有 `typedef struct X X;`)。只看输入文件本身,不看它导入的模块;类不导出。 |
| `--lines file` | 把每个函数里"某段机器码从哪一行源码开始"的表写到 `file`：`F 函数名`，然后每行 `L 函数内偏移 文件:行`。只在单文件编译（不带 `--incremental`）时给出；运行时库里的代码标 `(runtime)`。配合 `-g`（符号表）和 `driver/tools/cfline.sh exe file 地址` 把地址换成 `函数+偏移 文件:行`。 |
| `--emit-flat` | 写出模块展开和源码改写后的单文件文本。 |
| `--emit-cir` | 输出可供 `cfjit` 加载的 [CIR](ir-object.md)，加 `-g` 会另写 `.map`。 |
| `--emit-ir` | 打印文本 IR，便于检查生成的指令。 |
| `--incremental dir` | 缓存每个源文件的对象，仍进行整程序展开、解析、依赖检查和链接。源文件记号、依赖接口、编译器、C 声明或优化级别变化会影响缓存。缓存命中的大函数跳过函数体检查，小函数可跨文件内联。 |
| `-j n` | 增量构建里同时编译 `n` 个文件(进程,共享前端的结果);默认是在线的处理器数,最多 16。产物和 `-j 1` 逐字节相同。 |
| `--dynamic` | 强制用 `cc` 链接。 |
| `--no-cc` | 不用 `cc`:x86-64 Linux 上由 `cfld` 动态链接(`PT_INTERP`、`DT_NEEDED`、导入桩和 GOT、`BIND_NOW`、复制重定位),可用 glibc 和 `.so`。机器上没有 `cc` 时不加这个选项也自动如此。 |
| `--stats` | 编译后在标准输出打印一张表:代码量最大的 30 个函数,每个函数的字节数、IR 指令数、基本块数、循环数、load/store/调用/分配数、陷阱数(越界和除零检查)、放进栈帧的值的个数、保存的寄存器数、栈帧大小,最后是合计。只统计程序本身,不含链接进来的运行库。`--incremental` 下不可用。 |
| `--lint-perf` | 编译后在标准输出打印性能和无意义行为的发现,每条是 `文件:行: perf\|pointless: in '函数': 说明`:循环里分配或 memcpy(每次迭代复制字符串/聚合)、循环里除以循环不变量、同一地址紧接着 load 两次、只写不读的变量、分配后只释放没用过的块、与 0 相加或乘 1、值与自身比较、栈帧里的值超过 16 个(寄存器压力)。用法见 [如何找热点和无意义的代码](../how-to/find-hot-spots.md)。 |
| `-g` | 输出文件保留符号表(函数和数据的名字、大小、地址)和节头,gdb、perf 能显示名字,并生成 DWARF(版本 4):每个函数一个子程序、一段行号序列、`.debug_frame` 调用帧信息(所以断在函数第一条指令也能 `bt`),gdb 能按源码行下断点、单步、`bt` 显示 `文件:行`,valgrind/callgrind 的报告里有 `文件:行`。文件名是各 `.cf` 源文件(相对路径加编译时的 `PWD`),不是展开后的文本。变量和类型:每个参数和局部变量放在栈帧里,`info args`、`info locals`、`print x`、`print *p`、`ptype` 可用(任何 `-O` 级别都一样,代价是变量不再进寄存器,所以 `-g` 的代码比不带 `-g` 的慢);类的变量显示为指向结构体的指针,`&类` 与类变量是同一个指针,`str` 显示为字符串,`buf`/切片/元组显示为结构体,带 payload 的 enum 显示为 `tag` 加各变体的字段(只有 `tag` 所指的变体有值)。`--static`:DWARF 由自带的链接器生成。`--dynamic`(`cc` 链接):链接后用可执行文件自己的符号表补 DWARF,有变量。`--incremental`:每个文件的目标文件带行号表,链接后补 DWARF,只有行号和回溯,没有变量(各文件分开编译,类型编号不一致)。JIT 见 `cfjit --gdb`。不给 `-g` 时输出没有符号表也没有节头(`--static`),用 `cc` 链接时加 `-s`。 |
| `--verify` | 每个函数翻译前跑 IR 验证器(`tea test` 加这个);不给时不跑,编译快约 9%。 |
| `--align` | 每个函数从 16 字节边界开始(`tea` 的发布构建加这个)。不给时函数紧挨着放,文件更小。 |
| `--static` | 不用 `cc` 和 C 库:程序加上 `rt/src/min.cf` 里用 Coffee 写的 C 库(`malloc`、`calloc`、`free`、`memcpy`、`strlen`、`strdup`、`strcmp`、`open`、`read`、`write`、`close`、`remove`、`access`、`getcwd`、`chmod`、`fork`、`waitpid`、`system`、`clock_gettime`、`exit` 等,走 Linux 系统调用;没有 `printf`、`fopen`,因为它们要变长参数),由 `ld/` 的链接器在本进程里链成静态可执行文件。程序不能用别的 C 函数(`printf`、`fopen` 等),否则链接报 `undefined symbol`。可以和 `--incremental` 一起用。程序只导入 `min.cf` 有的 libc 函数时,不加选项也是这样链接;导入了别的 C 函数或别的 C 库就用 `cc`。 |
| `--time` | 每个阶段花的毫秒数:展开、改名、解析、哈希、前端、逐文件的降低/代码生成/写对象(或并行时合在一起)、链接。 |

## 默认输出

| 选项 | 没有 `-o` 时 |
|---|---|
| 无 | `a.out` |
| `--emit-obj` | `<input>.o` |
| `--emit-flat` | `<input>.flat` |
| `--emit-cir` | `<input>.cir` |

## 模块与 C 库

导入的 Coffee 模块先在源文件所在目录找,再依次在各 `-I` 目录找。模块文本放在导入它的文件前面,每个模块只放一次,移除 `from … import …` 和 `import … as …` 行，保留 C 导入 `from … import … of c`。

libc 和 libm 的签名内置在编译器里。其他 C 库要有 `<库名>.cfc`,在源文件目录、其 `lib/`、`-I` 目录或其 `lib/` 里。链接命令带上找到它的目录的 `-L` 和 rpath,以及 `-l<库名>`。

## 退出码

| 值 | 含义 |
|---|---|
| 0 | 成功 |
| 1 | 前端报错、不能翻译的函数、链接失败 |
| 2 | 命令行用法错误 |

## 限制

- 只在 Linux 和 Android 上能用:参数从 `/proc/self/cmdline` 读取。
- 机器码目标与宿主支持不同,见[平台现状](../explanation/status.md)。
- 前端诊断优先显示原文件与行号，例如 `lib/part.cf:2: scope error E200`。可定位时附源码、指示符和从 1 起算的字节列号，常见错误附修复提示。无法恢复原列时标记展开列号。详见[诊断示例](../../coffee/driver/DIAGNOSTICS.md)。
- 链接:只用内置 C 库的程序,以及 C 库以 `<库>.o`/`lib<库>.a` 放在 `.cfc` 旁边的程序,由自带的链接器静态链接(三个目标);其余默认调用 `cc`,x86-64 上没有 `cc` 或加 `--no-cc` 时由自带链接器动态链接。

## 相关

- 操作步骤:[构建编译器](../how-to/build-the-compiler.md)、[链接 C 库](../how-to/link-a-c-library.md)、[生成机器码](../how-to/emit-machine-code.md)

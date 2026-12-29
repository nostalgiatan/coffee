# Windows 目标参考

[English](windows-backend.md)

用完整编译器运行 `coffee2 api.cf --shared --target=x86_64-windows -o api.dll`，从源码或单个可移植库生成 [DLL](../../coffee/ld/tests/pe-shared.md)。为 ARM64 构建时，将目标换成 `aarch64-windows`。DLL 只导出具名 `c def` 函数，不生成导入库。默认没有加载入口。可用 `--dll-entry=NAME` 指定入口，用 `--dll-def=FILE` 选择可见函数并固定导出序号。客户端如何解析函数名，见[运行时加载示例](../../coffee/ld/tests/pe/client.cf)。

从源码构建 x86-64 DLL 并指定 `--dll-def` 时，加上 `--time` 可查看跳过机器码生成的函数数量。编译器会保留导出函数或加载入口能用到的回调、克隆和析构函数。

`--target=x86_64-windows`（别名 `x86_64-windows-gnu`）复用 x86-64 指令选择，采用 Win64 调用约定和 COFF 目标文件。默认由 [Coffee PE 链接器](../../coffee/ld/src/pe.cf)把整编生成的单个 COFF 对象写为 PE32+ 控制台程序。对象名默认为 `prog.cf.o`，可执行文件名为 `a.exe`。

用 `--no-cc` 强制使用内置链接器。在 Linux 上交叉构建时，可加 `--dynamic` 使用 MinGW-w64。要链接其他外部库，也需要外部链接器。Windows 目标拒绝 `--static`。

内置链接从 `main` 追踪引用，只解析可达代码使用的导入。支持指定的 MSVCRT、Kernel32、Shell32 及 [Winsock 2](../../library/std/src/platform/windows/ws2_32.cfc) 函数和 `cfjit.dll` 接口，写入导入表、IAT 和基址重定位。EXE 入口将标准输入输出和错误流设为二进制，保留 LF 与 Ctrl-Z 字节。暂不接收任意 COFF 文件、静态库或第三方 DLL，也不生成 SEH 展开信息。

```bash
coffee2 prog.cf --target=x86_64-windows --emit-obj -o prog.obj
coffee2 prog.cf --target=x86_64-windows --no-cc -o prog.exe
```

## 链接多个 Coffee 对象

```bash
coffee2 --target=x86_64-windows --link-objects score.obj entry.obj host.obj --no-cc -o demo.exe
```

[COFF 读取器](../../coffee/ld/src/pe_objects.cf)接受同一架构、由 Coffee 生成且合计有一个 `main` 的对象。ARM64 构建需把全部对象与链接目标换成 `aarch64-windows`。先解析跨文件定义，再跟踪可达代码。声明与实现须使用相同签名。原始对象不含 Coffee 的库清单，默认只导入 CRT。可在 `--link-objects` 后添加 `--import-lib=kernel32`、`--import-lib=shell32`、`--import-lib=ws2_32` 或 `--import-lib=cfjit`。每个库只能指定一次，链接器逐项检查[允许的符号](../../coffee/ld/src/pe.cf)。暂不支持归档、弱符号、COMDAT 和任意 DLL 导入。

[Windows 编译器自举](../../coffee/platform/windows/README.zh-CN.md#不用-c-编译器构建-coffee2)在 x64 和 ARM64 上用这条路径链接两个 Coffee 对象，仅依赖系统库。

## Windows 宿主预览

[工具包说明](../../coffee/platform/windows/README.zh-CN.md)包含 PowerShell 命令、导入列表和 C、Coffee 两个嵌入示例。Linux 上准备当前版本的 `coffee2` 和 MinGW-w64，在仓库根目录执行以下命令。构建无需 Wine，后续验收需要 Wine 的默认 Z 盘映射和磁盘上的专用前缀。

```bash
export PATH="$PWD/target/coffee-seed:$PATH"
export WINEPREFIX="$PWD/target/win64-wine" WINEDEBUG=-all
coffee/platform/windows/build.sh target/win64
(cd target/win64 && wine cmd /c smoke.cmd)
coffee/platform/windows/tests/check.sh target/win64 target/win64-tests
coffee/tea/windows/tests/check.sh target/win64 target/win64-tests
coffee/tea/windows/tests/check-pack.sh target/win64 target/win64-tests
coffee/platform/windows/tests/portable.sh target/win64 target/win64-tests
apps/cfserver/tools/concurrent.sh target/win64-tests wine target/win64/cfserver.exe
```

- **编译器**　`coffee2.exe` 使用 Windows 参数和文件适配层，默认输出 Win64 目标。默认生成 EXE，可选 `--emit-obj`、`--emit-flat` 或 `--emit-lib=runtime`。下文沿用 SDK 的显式输出名（`-o hello.cflib` 和 `-o plugin.cflib`）。省略 `-o` 时，runtime 文件名包含目标平台。自包含的本机可执行程序可用 [`--incremental DIR`](cli.zh-CN.md#增量缓存) 从源码增量编译，也可用 `--link-modules DIR --incremental CACHE` 无源码复用模块。两种方式都采用单进程。
- **项目与编辑器**　[Tea](tea.zh-CN.md) 支持 `init`、`deps`、`fmt`、`lock`、`update`、`recover`、`pack`、`unpack`、`check`、`build`、`run`、`test` 和 `lsp`。[cflsp](../../coffee/lsp/README.zh-CN.md) 可由 Tea 传入本地依赖路径，也可直接接收 `-I` 目录。`tea.exe lsp --locked` 在启动诊断、定义跳转和补全服务前校验本地依赖。
- **网络**　[cfserver](../../apps/cfserver/README.zh-CN.md) 通过 `std.net` 调用 Winsock 2，在 IPv4 回环地址提供 HTTP 健康检查和回显。内置 PE 链接器按需导入 `ws2_32.dll`，CFL2 运行器的宿主函数范围保持原样。
- **独立执行**　`cfjit.exe hello.cflib` 在当前进程运行无参 `main`。它从系统目录加载 MSVCRT，按允许列表注册函数，拒绝未知导入。Linux 和 Windows 使用不同的 [CFL2 标志](ir-object.md)。
- **子进程执行**　`cfjit.exe --worker --timeout-ms=5000 plugin.cflib price i64 price.txt 3 250` 启动单次子进程，成功后创建结果文件。可以区分退出、崩溃和超时，仅用于可信模块，不限制文件和网络访问。
- **嵌入执行**　`cfjit.dll` 只接受宿主显式注册的外部符号。通过 [C 接口](../../coffee/jit/include/cfjit.h)或随包生成的 `cfjit.cfc` 调用。进程内只应运行可信代码，模块出错可能终止宿主。x86-64 宿主可用 `cfjit_caps()` 查询工作进程、快照调用、异步任务和沙盒支持。用 `cfjit_run` 配合同版工作进程程序即可隔离调用。
- **验收范围**　[实测记录](../architecture/validation.md)覆盖 Wine 下从源码到运行、两种宿主、中文路径和编译器自编译的 COFF 对照。[v0.10.0 发布流程](https://github.com/nostalgiatan/coffee/actions/runs/49186196182)在 Windows 原生运行器解压 SDK 并通过了 `smoke.cmd`。

### 非阻塞 TCP 与本地 HTTP 服务

[cfserver](../../apps/cfserver/README.zh-CN.md) 只监听 `127.0.0.1`，默认端口为 8080。`--port 0` 由系统分配端口，`--once` 只处理一个请求。默认模式用 `std.reactor`同时处理最多 32 个连接，满载时暂停监听套接字的轮询，等有空位再接受新连接。接收请求与发送响应各限 5 秒，每个连接按顺序处理最多 100 个请求。`GET /health` 返回 `ok`，`POST /echo` 回显请求体。不提供 TLS。

[`std.net`](../../library/std/src/net.cf) 的 [Windows 实现](../../library/std/src/platform/windows/net_host.cf) 用 `ioctlsocket` 切换非阻塞模式，用 `WSAPoll` 等待就绪。

- 监听器先调用 `set_nonblocking(True)`。`try_accept()` 成功时返回非阻塞流，暂时无连接时返回 `fd == -1` 的空流。
- `poll` 忽略 `fd == -1` 的项。读、写、错误或挂断事件位分别为 1、2、4，可同时出现。挂断时仍可能有数据可读。
- `try_read` 报错码 11 表示稍后重试，空串表示 EOF。`try_write` 按返回的字节数推进偏移量。若仍有数据但返回 0，等待可写再试。
- 客户端调用 `TcpStream.connect_nonblocking` 后，即使立即连接成功，也要等到可写或出错，再调用一次 `finish_connect()` 检查连接结果。

### Tea 源码归档

在项目根目录用 `tea.exe update NAME --path DIR [--test]` 校验本地依赖改动并刷新锁。

在项目根目录运行 `tea.exe pack [--deps] --to FILE`，用 `tea.exe unpack ARCHIVE --to DIR` 解包。两者都要求目标尚不存在、父目录已存在。示例见[工具包说明](../../coffee/platform/windows/README.zh-CN.md#打包与解包)。

- [默认格式](../../coffee/tea/src/cmd_pack.cf)为 `coffee-pack 1 sha256`，保留原始 `coffee.toml` 和 `src/` 下的 `.cf`、`.cfc`，外部依赖仍需另行提供。
- [`--deps`](../../coffee/tea/src/pack_deps.cf) 写入 `coffee-pack 2 sha256`，将本地构建依赖及其传递依赖放到 `vendor/<包名>/`，重写清单中的路径。构建入口和搜索目录须位于 `src/` 内。不打包测试依赖。
- 两种格式均不含根目录下的 `tests/`、`coffee.lock` 或原生库。解包自动识别格式，检查 SHA-256 和目录结构。Windows 拒绝保留设备名和仅大小写不同的重名项。摘要可检测损坏，不能证明来源。

## 交付独立程序与宿主库

[可构建的 C 宿主示例](../../coffee/ir/tools/winembed/README.md)使用相同的 Coffee 源码生成独立程序、DLL 和静态库。在仓库根目录执行以下命令，`coffee2` 和 MinGW-w64 交叉工具需要在 PATH 中。

```bash
bash coffee/ir/tools/winembed/build.sh windows target/win64
```

`cf_embed.obj` 是 Win64 COFF 对象。`libcf_embed.a` 包含实现，`libcf_embed.dll.a` 是 DLL 的导入库。静态归档由 MinGW-w64 的 ar 创建，和驱动的 `--static` 选项用途不同。宿主可包含 [cf_embed.h](../../coffee/ir/tools/winembed/cf_embed.h)，链接其中一个库。

2026-12-13，在 Linux x86-64 下用 Wine 执行三个 PE。独立程序输出 `Coffee on Win64: -17.25`，动态宿主和静态宿主各验证 1,024 组输入，三者退出码均为 0。检查导出表只有 `cf_dot3`、`cf_clamp_i64`，静态宿主不导入 Coffee DLL。对应 Linux ELF 共享库也通过同一 C 宿主。未验证 Windows 真机、MSVC 或 Windows ARM64。

此示例将预编译的函数放入库中。需要热替换或在应用内加载 CFL2 时使用上文的 `cfjit.dll`。

## 条件选择验证

2026-12-13，`70cf7e496d95` 对 [i64 条件分支样例](../../coffee/ir/tests/test_x86_mask_select_run.cf)移除仅供 Linux 使用的失败打印后生成 Win64 对象。反汇编含 `cmove` 和 `cmovne`。MinGW-w64 链接的 PE 在 Wine 中对 4,096 组输入返回成功。Linux 上使用 Win64 调用约定也通过。191 个兼容样例和两档 ABI 专项的 COFF 分别与 `059bace` 一致，这轮没有重跑这些 PE 或 Windows 真机。

## 不依赖 Wine 的组合检查

2026-12-13，基于 `dc27ead` 合入私有对象消除、四列融合和 Win64 入口修复。组合编译器通过 [test_coff.cf](../../coffee/ir/tests/test_coff.cf) 的 25 项检查。对 [pe.cf](../../coffee/ir/tools/winabi/pe.cf) 的 `-O2` COFF 反汇编确认，普通 `main` 保存并恢复了 rsi、rdi 和 xmm6 到 xmm15。仅检查退出码无法发现遗漏保存寄存器的问题。

[calls.cf](../../coffee/ir/tools/a64progs/calls.cf) 在 `x86_64-linux-ms` 上输出 `476651289955841` 并返回 11。Windows 目标经 MinGW 交叉链接得到 x86-64 PE32+。本轮没有执行 PE。

## 在 Linux 上跑 Win64 PE

2026-12-13，编译器 `875505394d1d` 的两档 PE 专项在 Wine 10.0 下均返回 73，输出与下表一致。两档专项与 191 个兼容程序的 COFF 对象分别与 `97624085ac5c` 逐字节相同。本轮未执行 191 个兼容 PE。

2026-12-13，用自举编译器 `97624085ac5c` 复验。Wine 10.0 与 MinGW-w64 GCC 13-win32 下，`-O0`、`-O2` 两项专项均返回 73，另有 191 个程序通过退出码和输出检查。尚未在 Windows 真机验证。

2026-12-13，在合入两项优化之前，Win64 独立副本用 `dc27ead` 的种子编译器和仅修复入口的编译器分别运行了下表测试。两轮结果相同。主机使用 Wine 10.0 和 MinGW-w64 GCC 13-win32。

| 层次 | 验证结果 |
|---|---|
| COFF 与交叉链接 | MinGW 成功链接。运行器在启动 Wine 前检查 MZ、PE 签名、AMD64 机器号和 PE32+ 魔数。 |
| Wine 专项 | `ir/tools/winabi/pe.cf` 在 `-O0` 和 `-O2` 下均返回 73，输出严格等于 `win64 1.25 -7 3.50 9.75 12345678901`，无换行。 |
| Wine 兼容性 | `compat/tests` 的 191 个字面量 `exits` 全部通过。逐个检查退出码低 8 位和合并的标准输出、错误输出。两例未捕获错误均返回 1 并写出 `[E1]: Error` 和 CRLF。 |
| Windows 真机 | 工具包自检通过，栈保护、异常展开和调试器行为尚未核实。 |

专项覆盖七个混合参数、两种浮点宽度、奇数个栈参数、隐藏返回指针、栈上传入元组、递归大帧、MSVCRT 变参和 64 位整数。它还检查了字符串拼接、正常返回和抛错时的析构次序（21、2143）、错误码和动态错误消息。析构次序只能证明这些回调按预期执行，未做堆泄漏检测。`-O0` 的 `big` 反汇编中每帧有 27 次逐页探测，`-O2` 优化掉了大元组。

### 复现

从副本根目录运行，先让 `PATH` 指向种子工具，在磁盘上使用专属的空 `work`。只跑 `test_coff` 无需 Wine 或 MinGW。下列命令另行构建待测编译器，避免直接用种子验证后端改动。

```bash
set -e
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
mkdir -p "$TMPDIR"
cd coffee
I="-I ir/src -I ld/src -I own/src -I types/src -I sema/src -I parser/src -I lexer/src"
coffee2 driver/src/main.cf -I driver/src -I rt/src $I -j 1 --verify --no-cc -o "$TMPDIR/coffee2-winfix"
C="$TMPDIR/coffee2-winfix"
"$C" ir/tests/test_coff.cf $I -j 1 --verify --no-cc -o "$TMPDIR/test_coff"
"$TMPDIR/test_coff"
"$C" ir/tools/winabi/pe.cf --target=x86_64-windows --emit-obj -O2 --verify -j 1 -o "$TMPDIR/pe.obj"
# 可选，使用 MinGW 的 objdump 核对入口寄存器
x86_64-w64-mingw32-objdump -d -j '.text$main' "$TMPDIR/pe.obj"
"$C" ir/tools/wine_cases.cf -I driver/tools -I driver/src -I ld/src -I ir/src -I lexer/src \
    -j 1 --verify --no-cc -o "$TMPDIR/wine_cases"
```

接着在同一个 shell 的 `coffee/` 中运行。需要 Linux procfs 和 `wine`。当前运行器使用编译器的默认链接方式，历史记录中的 MinGW-w64 链接需另行指定 `--dynamic`。先初始化专属前缀，让首次配置的诊断留在测试输出之外。禁用 Mono 和 Gecko 安装提示。

```bash
export HOME="$TMPDIR/home" WINEPREFIX="$TMPDIR/wine"
export WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml='
mkdir -p -m 700 "$HOME"
wine cmd /c exit 0
"$TMPDIR/wine_cases" "$TMPDIR/coffee2-winfix" --compat
```

省略 `--compat` 只跑专项。工具复用 `cross_run.cf` 和 `cross_inputs.cf`，串行编译并逐个执行，每个子进程限时 120 秒。失败会返回非零并保留打印出的工作目录。兼容用例数量或输出变化时，同步更新 `wine_cases.cf` 中的计数和 `compat_output`。默认测试和 QEMU 工具均不调用 Wine。受限环境中 Wine 还可能需要独立映射系统运行目录。

## 历史验证

以下路径相对 `coffee/`。这些记录覆盖 Linux 上的 ABI 对照和交叉链接，未在 Windows 真机运行。

- 调用约定:`--target=x86_64-linux-ms` 是同一套 Win64 约定放进 ELF 对象,`--static` 链接时起始代码和 `cf_syscall` 也按 Win64。191 个 `compat` 的 `exits` 用例和 `a64progs/` 里的 11 个程序在 Linux 上直接运行(`ir/tools/winabi.py`),输出与 System V 版本逐字相同;和 gcc 的 `__attribute__((ms_abi))` 函数互相调用(`ir/tools/winabi/run.sh`)。
- 对象格式:`ir/tests/test_coff.cf` 从字节读回头、节、符号、字符串表和重定位;`llvm-objdump`、`lld-link`、MinGW 的 `ld` 都接受生成的对象;编译器自己的 1583 个函数编成一个 COFF 对象,除了 `fork`、`clock_gettime` 这类 POSIX 函数,所有引用都能解析;191 个用例用 `winabi.py link` 全部链接成功。

## 调用约定(Win64)

| | x86-64 System V | Win64 |
|---|---|---|
| 整数、指针参数 | rdi, rsi, rdx, rcx, r8, r9 | rcx, rdx, r8, r9 |
| 浮点参数 | xmm0 到 xmm7,与整数分开数 | xmm0 到 xmm3,**按位置**:第三个参数是 r8 或 xmm2,不管前两个是什么 |
| 其余参数 | 栈,8 字节一个 | 栈,但调用者在栈参数**下面**留 32 字节影子空间 |
| 返回聚合的隐藏指针 | rdi | rcx(占第一个位置) |
| 变参调用 | `al` = 用到的 xmm 个数 | 前四个位置的浮点同时放进对应的整数寄存器 |
| 被调用者保存 | rbx, rbp, r12 到 r15 | 另有 rsi, rdi, xmm6 到 xmm15 |

所有函数都用 Win64 参数位置。`gen_x86_fun.cf` 的 `g_win_entry` 让 **`main` 和导出的 `c def`** 额外保存 rsi、rdi 和 xmm6 到 xmm15。MinGW 的 C 运行库会调用普通 `main`，即使它没有 DLL 导出标记也得遵守这项约定。这些入口的序言多压两个寄存器，在帧底留 160 字节用 `movups` 存 xmm，尾声先还原再弹栈。内部函数沿用 Coffee 的调用者保存约定。`x86_64-linux-ms` 也使用这套 Win64 规则。

`target_x86.cf` 提供 `tg_win64()`、`tg_int_args()`、`tg_xmm_args()` 和 `tg_shadow()`。`gen.cf` 的 `int_reg(k)` 给出第 k 个位置的寄存器。`gen_x86_call.cf` 中的 `g_do_call` 先算每个参数的位置，再按 `g.al` 放置。

每次调用后调用者栈上多出的 32 字节影子空间在调用后一起弹掉;栈参数个数为奇数时仍先垫 8 字节,调用点的 rsp 保持 16 对齐。写寄存器的掩码(`g_site_mask`)里 r8、r9 现在是第三、第四个参数。

当剩余分配量超过一页时，序言逐页执行 `sub rsp, 4096` 并读 `[rsp]`，最后一次分配至多 4096 字节，避免跳过保护页。

## COFF 对象(`ir/src/coff.cf`)

在非增量 Windows 对象构建中，`--emit-obj --coff-order=source` 使用
`.text$hhhh$<名字>`。四位十六进制数表示本对象内从零开始的函数发射序号，
让 LINK 按节名排序后仍能将相邻函数排在一起。发射顺序可能与源码声明顺序
不同，多个对象的节也可能交错排列。符号、函数指令和重定位语义保持不变。
MSVC 的 JIT DLL 构建对核心对象启用此选项，默认节名不变。

`write_coff(o, a)` 与 `write_elf` 吃同一份 `Obj` 和 `Asm`,每个函数一个节 `.text$<名字>`(名字超过 8 字节的节名放进字符串表,头里写 `/偏移`),所以 `--gc-sections` / `/opt:ref` 能丢掉没人引用的函数;`.rdata`(含全零的 256 字节块和字符串)、`.data`;符号表头两项是 `.rdata` 的节符号加辅助记录,之后是 `Obj` 里的符号,编号和 ELF 写法一致(`2 + k`),代码生成器的重定位里 `.rodata`(1)换成 0。加 `--pic` 时多一个 `.drectve`,列出 `c def` 的 `/EXPORT:`。

| 代码生成器 | COFF |
|---|---|
| `R_X86_64_PLT32`、`R_X86_64_PC32` | `IMAGE_REL_AMD64_REL32`(4):COFF 把加数放在指令里,值是 ELF 加数加 4 |
| `R_X86_64_32` | `IMAGE_REL_AMD64_ADDR32`(2) |
| `R_X86_64_64` | `IMAGE_REL_AMD64_ADDR64`(1) |

一个函数的重定位超过 65534 个时用 `IMAGE_SCN_LNK_NRELOC_OVFL`。节数上限 65279。

## 还没有的

- **展开信息**(`.pdata`、`.xdata`):没有它,异常(结构化异常、调试器的栈回溯)不能穿过生成的函数;普通运行不需要。xmm 保存区的展开码(`UWOP_SAVE_XMM128`)与帧指针一起用时的偏移基准需要在真的 Windows 上核对,所以没有凭记忆写。
- 行表(`.cf_lines`)、DWARF。
- **运行时**　Windows 版 Tea 和 LSP 已可使用。独立 worker 可隔离插件退出和崩溃，但没有权限沙盒。尚无 Windows 异常陷阱处理或可供 `--static` 使用的 Coffee 运行时。
- Windows x86-64 的 `--sandbox` 会拒绝带导入的模块，并使用 Job Object 限制进程。文件与网络权限仍需单独管理。Linux 沙盒还会验证机器码。

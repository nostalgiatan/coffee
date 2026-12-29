# Coffee for Windows x86-64

[English](README.md)

把开发预览版 SDK 完整解压到可写目录，然后在该目录打开 PowerShell。编译和运行示例只需包内工具和 Windows 系统库。

Python、Rust 和 JS/TS 宿主可使用 `bindings` 下的源码，参见包内的 `bindings/js/README.md`。在包含 `cfjit.dll` 的 SDK 根目录执行 `$env:CFJIT_LIB_DIR = $PWD.Path`。

要在没有源码的情况下重建封闭应用，只需保留 `units/modules.manifest` 和对应的 `units/*.cflib`。第二条命令会重建应用，并单独缓存经校验的机器码和程序镜像。库发生变化时，链接器会重新计算 PE 布局。

```powershell
.\coffee2.exe hello.cf --modules units --no-cc -j 1 -o direct.exe
.\coffee2.exe --link-modules units --incremental slots -o rebuilt.exe
.\rebuilt.exe
```

## 编译和运行

```powershell
.\coffee2.exe hello.cf --no-cc --verify -o hello.exe
.\hello.exe
.\coffee2.exe hello.cf --emit-lib=runtime --verify -o hello.cflib
.\cfjit.exe hello.cflib
.\smoke.cmd
```

前两组命令分别执行 EXE 和 Windows CFL2，均打印 `Hello from Coffee on Windows! 42`。脚本会重建示例的两个 EXE 和四个 CFL2，测试两种嵌入宿主，成功后打印 `Win64 smoke passed`。如果修改过示例，请在运行脚本前另存一份。

`coffee2.exe` 默认将程序链接为 `a.exe`。内置 PE 链接器可以链接多个 Coffee COFF 对象，按需导入 MSVCRT、Kernel32、Shell32、Winsock 2 和 `cfjit.dll`。无需安装 MinGW-w64。

还可选择 `--emit-obj`、`--emit-flat` 或 `--emit-lib=runtime`。支持 Unicode 路径、`-I 目录`、`--verify`、`-j 1` 和 `-O0` 至 `-O3`。

使用内置 `print` 时加 `-I library/std/src`。标准库提供参数、环境变量、文件、子进程、时钟、编码、JSON、IPv4 TCP、HTTP 消息和 `std.tasks`。保留完整的 `library/std/src`，依赖锁涵盖全部平台源码。内置链接生成的程序按二进制读写标准流，输出 LF 时不会自动追加 CR。

### 链接对象并测量单个进程

```powershell
.\coffee2.exe hello.cf --emit-obj --verify -o hello.obj
.\cfld.exe hello.obj -o linked.exe
.\cfprof.exe -- .\linked.exe
```

Windows 版 `cfld` 把一个或多个 Coffee COFF 对象链接成 x64 PE 程序。输入为 ARM64 对象时，加 `--target=aarch64-windows`。默认允许导入 MSVCRT。其他库按需各指定一次 `--import-lib=kernel32`、`--import-lib=shell32`、`--import-lib=ws2_32` 或 `--import-lib=cfjit`。同样的选项也可配合 `coffee2 --link-objects` 和 `--no-cc` 使用。

Windows 版 `cfprof` 直接启动指定程序，等待它退出后打印经过时间、用户态和内核态 CPU 时间（微秒）、峰值工作集（字节）和退出码。它返回子进程的退出码，启动失败时返回 127。统计仅覆盖直接子进程。Windows 上暂不支持 Linux 版的调用栈采样和符号选项。

向 `coffee2`、`tea`、`cfjit`、`cfld`、`cflsp` 和 `cfprof` 分别传入 `--version`，可以核对六个工具的版本是否一致。

### 查询日志

包内的 `cfquery.exe` 逐行读取 JSONL。以下命令输出 `2`，字符串 `"2"` 不参与数值匹配。

```powershell
'{"level":2}', '{"level":"2"}', '{"level":20e-1}' | .\cfquery.exe --field level --equals 2 --count
```

使用 `--input 文件名` 读取 UTF-8 文件，支持中文和空格。每行最多 65,536 字节，默认跳过坏行并向标准错误报告，`--strict` 遇到坏行退出。

### 本地 HTTP 服务

在一个 PowerShell 窗口运行 `.\cfserver.exe --port 8080`，在另一个窗口运行 `Invoke-RestMethod http://127.0.0.1:8080/health`，应收到 `ok`。也可向 `/echo` 发送 POST 回显原始字节。用 `--port 0` 自动分配端口，按启动时打印的地址访问。用 `--once` 处理一个连接后退出。

`cfserver.exe` 只监听 IPv4 回环地址。它通过 `std.net` 的非阻塞套接字和 `std.reactor` 同时处理最多 32 个连接，满载时暂停接受新连接。每个连接按顺序处理最多 100 个请求，发送 `Connection: close` 可提前结束会话，接收请求和发送响应各限 5 秒。仅用于本地演示，未提供 TLS。

自行编写服务时，先对监听器调用 `set_nonblocking(True)`，再用 `poll` 等待就绪。`try_accept()` 返回的流若为 `fd == -1`，应继续等待。`try_read` 报错码 11 表示稍后重试，空串表示对端已结束发送。`try_write` 可能只写出一部分，按返回的字节数推进偏移量。仍有数据但返回 0 时，等待可写再试。

## 建立项目

```powershell
$tools = (Get-Location).Path
New-Item -ItemType Directory -Path demo
Set-Location demo
& "$tools\tea.exe" init demo
& "$tools\tea.exe" deps
& "$tools\tea.exe" doctor
& "$tools\tea.exe" fmt --check
& "$tools\tea.exe" lock
& "$tools\tea.exe" lock --check
& "$tools\tea.exe" check --locked
& "$tools\tea.exe" test --locked -j 1
& "$tools\tea.exe" build --locked
& "$tools\tea.exe" run
Set-Location $tools
```

预期输出 `Hello, Coffee!`，产物为 `demo/target/build/demo.exe`。Tea 在自身目录查找编译器和语言服务器，支持本地 Coffee 包及版本约束，单进程全量编译。去掉 `--check` 会写回格式化结果，避免同时编辑同一文件。`tea test` 按顺序运行 `tests/*.cf` 或指定的相对路径。`target/test/<名称>/` 保存编译日志、运行日志及退出状态。选中零项会报错。每个测试子进程限时 600 秒，仅管理直接子进程。使用 `tea test --cache` 可复用已核验的成功记录。暂不支持增量构建。

用 `tea.exe build --lib -j 1` 发布自包含 `.cflib`。`check`、`build`、`run` 和 `test` 均可直接读取[静态库依赖](../../tea/README.md#static-portable-libraries-on-windows-and-macos)。暂不支持共享库部署。

本地源码包与 Linux 共用 `coffee.lock`。清单、路径拼写、换行和依赖源码字节都要一致。`lock --check` 只检查，`check`、`build`、`run`、`test`、`lsp` 都可加 `--locked`。锁失效时先检查变化，再用 `tea.exe lock` 更新。

### 更新与恢复本地依赖

在项目根目录运行 `tea.exe update NAME --path DIR` 切换已有依赖。测试依赖加 `--test`。Tea 会先校验整张依赖图，再修改 `coffee.toml` 中的路径并刷新 `coffee.lock`。同一时间只允许一个写入者。

若进程意外退出，保留原处的所有 `.tea-update-*` 文件。使用原 Windows 账户在原项目目录运行 **`tea.exe recover`**，无需参数。Windows DPAPI 在无交互模式下保护日志，并将其绑定到卷、目录和日志文件的标识。复制日志或整个项目后无法在副本中恢复。

- 校验通过后，若更新已完成，Tea 保留更新并清理备份。若更新只完成了一部分，Tea 恢复更新前的状态，原先没有锁文件时仍保持无锁。恢复后如有锁文件，用 `tea.exe lock --check` 检查。
- 没有 `.tea-update-pending` 时，恢复命令成功退出，其他遗留文件保持原样。若无法校验日志或相关文件，保留现场以便检查。日志待处理或不安全时，Tea 会阻止 `init`、`update` 和写锁操作。

Tea 在替换前会将暂存文件和日志刷盘。清单和锁分别重命名，物理断电后不保证可恢复。

### 打包与解包

在项目目录使用 `tea.exe pack [--deps] --to FILE` 打包，用 `tea.exe unpack ARCHIVE --to DIR` 解包。接着上例，从工具包目录运行以下命令。请为归档和解包目录选择尚不存在的名称，父目录须已存在。

```powershell
Push-Location demo
& "$tools\tea.exe" pack --to demo.pack
& "$tools\tea.exe" pack --deps --to bundle.pack
& "$tools\tea.exe" unpack bundle.pack --to restored
Pop-Location
```

`demo.pack` 保存原始 `coffee.toml` 和 `src/` 下的 `.cf`、`.cfc` 源码。`--deps` 会重写清单，将本地构建依赖及其传递依赖放在 `vendor/<包名>/`，构建入口和搜索目录须位于 `src/` 内。上例的项目没有依赖，解包后可在 `demo/restored/src/main.cf` 查看源码。

纯源码包不包含根目录下的 `tests/`、`coffee.lock` 或原生库。含二进制依赖时使用 v3 归档，包含 `.cflib` 和重写后的锁文件。解包时自动识别格式并核对 SHA-256。摘要可检测损坏，不能证明来源。

### 编辑器设置

在编辑器中把语言服务器命令设置为 `tea.exe` 的完整路径，参数为 `lsp`，工作目录选项目根目录。也可直接启动 `cflsp.exe -I src`。两者用标准输入输出通信。支持本地盘符 URI 与 UTF-16 位置，暂不支持 UNC 路径。

Windows 版支持增量同步，在服务器进程内依次分析文档。服务器在分析前后检查取消请求，无法中途打断正在进行的分析。打开、修改或关闭导入文件时，编辑器会收到受影响文档的最新诊断。模块级符号的查找引用和重命名支持[多个工作区目录](../../lsp/README.zh-CN.md)。已打开的文档优先于磁盘内容。

支持定义跳转和名称补全。输入模块别名与 `.` 会列出其顶层声明。输入 `item.` 时，服务器按实例类型提示字段和方法，包含继承成员和未保存依赖的变化。

## 运行可信插件

`cfjit.exe hello.cflib` 在当前进程执行无参 `main`。如果需要在插件退出、崩溃或超时时保留调用方，可在工具包目录启动独立子进程。

```powershell
.\cfjit.exe --worker --timeout-ms=5000 plugin.cflib price i64 price.txt 3 250
Get-Content price.txt
```

结果为 `i64 750`。输出路径必须不存在，重复执行请换文件名。入口需为非 `main` 的命名函数，可传 0 到 8 个有符号 64 位十进制整数，返回类型为 `i64` 或 `void`。插件主动退出、崩溃、超时分别返回 14、15、124。父进程只管理直接子进程，默认无超时。**仅运行可信模块**，子进程仍有当前账号的文件和网络权限。

在 Windows x86-64 上，`--worker --sandbox` 会拒绝带导入的模块，并用 Job Object 将工作进程数限制为一个。正数 `--mem=N` 按 MiB 限制进程内存。文件和网络访问仍需由操作系统另行限制。Linux 沙盒还会验证生成的机器码。

运行器只解析系统 MSVCRT 的 `malloc calloc realloc free memcpy memmove memset memcmp strlen printf puts fflush` 和 `read write`（对应下划线版本）。需要额外函数时使用 DLL，由宿主注册。Linux 和 Windows 的 CFL2 不能互换。从 Linux 生成 Windows CFL2 时加 `--target=x86_64-windows`。Windows 不注入 Linux 最小运行时，不支持 `syscall`。

## 静态嵌入

### Coffee 宿主，无需外部 C 工具链

在源码仓库根目录运行以下命令。脚本清空 `PATH`，用 Coffee 自带的 COFF 链接器将宿主、源码前端与串行 JIT 编成一个程序。

```powershell
python -B coffee/jit/tools/build-serial.py --compiler "$env:COFFEE_SDK/coffee2.exe" --output out/serial --source --static-host coffee/jit/tests/win64/static_source.cf
./out/serial/cfjit-host-static.exe
```

[示例](../../jit/tests/win64/static_source.cf) 从源码树导入 `source_entry`，先编译可信源码，再拒绝错误输入，最后确认原函数仍返回 42。成功时退出码为零。运行时只需 Windows 系统库。此模式同步串行执行，不提供进程隔离、超时或托管上下文。Windows 上可以用 `python -B coffee/jit/tests/win64/check_static_source.py "$env:COFFEE_SDK/coffee2.exe"` 复查导入表与执行结果。

### 多线程 C 宿主

开发版 x64 SDK 附带 MinGW 静态库和示例。在解压目录运行以下命令。

```sh
gcc -std=c11 -O2 -static static_host.c libcfjit-static.a -Wl,--stack,33554432 -o static_host.exe
./static_host.exe
```

使用 MSVC 时，将 `COFFEE_SDK` 指向同一开发版 SDK。在 x64 Developer PowerShell 中进入源码根目录，选择新的输出目录，并保持宿主和静态库都使用 `/MT`。

```powershell
./coffee/jit/tools/build-win64.ps1 -Compiler "$env:COFFEE_SDK/coffee2.exe" -Output out/jit -Static
cl.exe /std:c11 /O2 /MT /Iout/jit coffee/jit/tests/win64/static_host.c out/jit/cfjit-static.lib /Fe:out/jit/host.exe /link /stack:33554432
./out/jit/host.exe
```

两种构建都用 `cfld --archive` 生成 COFF 静态库。线程与进程适配层仍需 C 工具链。请勿混用 MinGW 与 MSVC 的静态库。示例在内存中编译可信源码，检查失败回滚、四线程批处理和绑定失效。运行时无需 `cfjit.dll` 或编译器。快照调用和异步任务仍需把配套的 `cfjit.exe` 放在宿主旁。静态链接不提供进程隔离，不同运行库实例之间不能传递句柄。

## 嵌入应用

在进程内调用插件时，插件退出或崩溃可能终止宿主。选择执行方式前，请用 `cfjit_caps()` 查询支持的功能。x86-64 版 `cfjit.dll` 还支持快照调用和异步任务。要在新进程中运行并设置超时，可向 `cfjit_run` 传入同版本的工作进程程序。选择 `CFJIT_SANDBOX` 即可启用上面的 Windows 限制。

Windows x64 的异步任务在等待超时或取消时会终止并回收隔离进程树，超时返回 -7，结果缓冲区保持不变。已进入宿主的回调仍须自行返回。需要独立于宿主回调的时限时，请用 `cfjit_run` 启动新的工作进程。

| 示例 | 入口 | 验证内容 |
|---|---|---|
| C 动态加载 | `.\host.exe cfjit.dll first.cflib second.cflib` | 通过 `LoadLibrary` 和 `GetProcAddress` 在运行时解析 DLL 导出函数。检查独立实例、回调、并发、批处理、替换和卸载。成功打印 `ok`。 |
| Coffee 宿主链接 DLL | `.\coffee_host.exe` | 按名调用 `price(3, 250)` 并打印 `Coffee host: 750 cents`。随后通过绑定调用 `price(4, 250)`，确认结果为 1000 后关闭实例。 |

内置 PE 链接器支持本 SDK 的 `cfjit.cfc` 声明的全部 DLL 导出函数。调用 `cfjit_caps()` 可以查询当前 DLL 支持的执行模式。

重复调用整数函数时，可以用 `cfjit_bind_i64` 绑定一次，再把含五个整数的绑定传给 `cfjit_call_bound_i64v`。绑定无需单独释放。替换或卸载模块后，旧绑定就会失效，调用新模块前需要重新绑定。

C 或 C++ 宿主包含 `cfjit.h`。Coffee 宿主使用 `cfjit.cfc`。Coffee 可以直接链接 DLL，MinGW 宿主也可用导入库 `libcfjit.dll.a`，运行时将 `cfjit.dll` 放在程序旁。先创建实例，按需注册回调，再加载模块并按名调用。替换后保留旧模块，调用者确认不再使用旧代码后再卸载。关闭实例会释放所有剩余模块。入口签名、线程限制、错误码与句柄生命周期见头文件。示例源码为 `host.c` 和 `coffee_host.cf`。

MSVC 宿主可以链接随包提供的 `cfjit.lib`。Linux 打包脚本从同一份源码构建本机 `cfld` 来生成该文件。为自己的 x64 DLL 创建导入库时，可运行 `cfld --implib api.dll api.def -o api.lib`。定义文件首行写 `LIBRARY api.dll`，下一行写 `EXPORTS`，之后每行写一个 C 函数名和序号，例如 `price @1`。该命令只读取定义文件，部署前还需核对 DLL 的实际导出。0.13.1 已附带导入库，当时的 `cfld` 尚无此命令。

重建 Coffee 宿主可执行 `.\coffee2.exe coffee_host.cf --no-cc --verify -o coffee_host.exe`。若要修改并重建 C 宿主，可用 MinGW-w64 执行 `gcc -std=c11 host.c -o host.exe`。

<a id="从仓库构建"></a>

## 验证范围

以往在 Linux 的 Wine 环境验证过 Windows x86-64 的编译器、Tea、语言服务器、独立运行器和嵌入库。v0.10.0 的 ZIP 已在 [Windows 原生运行器](https://github.com/nostalgiatan/coffee/actions/runs/49186196182)通过 `smoke.cmd`，覆盖两种嵌入宿主。MSVC、SEH 和调试器回溯仍未验证。

## 不用 C 编译器构建 coffee2

在源码目录用 PowerShell 7 执行下面的命令。`$compiler` 指向同一提交的 Windows 编译器，或解压并赋予执行权限的 Linux 种子。构建 Windows ARM64 时把 `x86_64` 换成 `aarch64`。

```powershell
./coffee/platform/windows/builtin/build.ps1 -Compiler $compiler -Cpu x86_64 -Output target/driver
```

构建时脚本清空 PATH，用内置 PE 链接器组装两个 Coffee 对象。文件适配层处理 UTF-16 路径、二进制读写和文件描述符继承。在对应架构的 Windows 上，改用 `-Compiler target/driver/coffee2.exe` 和另一个输出目录 `-Output target/rebuilt`，加上 `-VerifyBootstrap` 即可连续自举两次并与输入逐字节核对。

Linux 上的 x64 SDK 打包流程采用同样的两个对象和内置 PE 链接器。只构建编译器时，在仓库根目录执行 `bash coffee/platform/windows/builtin/build.sh /path/to/coffee2 target/driver`。Windows CI 直接用 ZIP 内的编译器连续自举两次，核对每次输出与包内程序的哈希。打包完整 SDK 时，Tea、语言服务器和 JIT 工具仍需 MinGW-w64。

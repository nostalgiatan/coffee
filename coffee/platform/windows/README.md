# Coffee for Windows x86-64

这是开发预览版。解压到可写目录，在该目录打开 PowerShell。以下步骤只用包内程序和 Windows 系统库，无需安装 Linux、Wine、MinGW 或 Python。

```powershell
.\coffee2.exe hello.cf --emit-cir --verify -o hello.cir
.\cfjit.exe hello.cir
.\smoke.cmd
```

第一条命令把 Coffee 源码编译成 Windows CIR，第二条命令打印 `Hello from Coffee on Windows! 42`。脚本重建示例的四个 CIR 文件，并运行两个嵌入宿主。成功时最后一行是 `Win64 smoke passed`。脚本会覆盖同名示例 CIR，修改源码前可以另存副本。

## 用法和边界

- `coffee2.exe` 默认目标是 `x86_64-windows`。一次选择 `--emit-cir`、`--emit-obj`（COFF）或 `--emit-flat`。可以用 `-I 目录`、`--verify`、`-j 1`、`-O0` 至 `-O3`。参数使用 Unicode，路径允许空格和反斜杠。拒绝 ASCII 控制字符。
- `cfjit.exe` 接受一个可信的 Windows CIR 文件，调用无参 `main`，返回其整数退出码或在返回 void 时退出 0。它只解析系统 MSVCRT 的 `malloc calloc realloc free memcpy memmove memset memcmp strlen printf puts fflush` 和 `read write`（对应下划线版本）。其他导入报错。需要额外函数时使用 DLL，由宿主注册。
- Linux CIR 和 Windows CIR 不能互换。用 Linux 版编译器生成 Windows CIR 时须加 `--target=x86_64-windows`。Windows 不注入 Linux 最小运行时，CIR 中不支持 `syscall`。
- 此版本未提供原生 PE 链接、增量构建、静态运行时、Tea、语言服务器、Windows ARM64 或异常展开。要从 COFF 得到 EXE，可在 Windows 另装 MinGW-w64 后执行 `gcc hello.obj -o hello.exe`。生成对象的命令为 `.\coffee2.exe hello.cf --emit-obj -o hello.obj`。

## 嵌入应用

**仅使用可信模块。** DLL 在宿主进程里生成并执行代码。模块崩溃或主动退出可能终止宿主。Windows 版本没有进程快照、异步任务、超时 worker 或沙盒接口。不要把来自不可信来源的 CIR 交给这两个运行器。

| 示例 | 入口 | 验证内容 |
|---|---|---|
| C 动态加载 | `.\host.exe cfjit.dll first.cir second.cir` | 通过 `LoadLibrary` 和 `GetProcAddress` 调用 12 个导出。检查独立实例、回调、并发、批处理、替换和卸载。成功打印 `ok`。 |
| Coffee 宿主链接 DLL | `.\coffee_host.exe` | 加载 `plugin.cir`，调用 `price(3, 250)` 后关闭实例。成功打印 `Coffee host: 750 cents`。 |

C 或 C++ 宿主包含 `cfjit.h`。Coffee 宿主使用 `cfjit.cfc`。链接时可用 MinGW 导入库 `libcfjit.dll.a`，运行时将 `cfjit.dll` 放在程序旁。先创建实例，按需注册回调，再加载模块并按名调用。替换后保留旧模块，调用者确认不再使用旧代码后再卸载。关闭实例会释放所有剩余模块。入口签名、线程限制、错误码与句柄生命周期见头文件。示例源码为 `host.c` 和 `coffee_host.cf`。

在装有 MinGW-w64 的 Windows 上重建两个宿主可用下列命令。

```powershell
gcc -std=c11 host.c -o host.exe
.\coffee2.exe coffee_host.cf --emit-obj --verify -o coffee_host.obj
gcc coffee_host.obj libcfjit.dll.a -o coffee_host.exe
```

## 从仓库构建

从 Linux 仓库根目录运行，需要当前 Coffee 编译器和 MinGW-w64 交叉工具。选择一个新的输出目录。Wine 只用于 Linux 上的执行测试。

```bash
export PATH="$PWD/target/coffee-seed:$PATH"
coffee/platform/windows/build.sh target/win64
cd target/win64
WINEPREFIX="$PWD/../wine-coffee" wine cmd /c smoke.cmd
```

Windows x86-64 的编译器、独立运行器和嵌入库已在 Linux 的 Wine 环境验证。尚未验证 Windows 真机、MSVC、SEH 或调试器回溯。

# 把预编译 Coffee 函数嵌入 C 或 C++ 宿主

[cf_embed.cf](cf_embed.cf) 用 `c def` 导出两个函数，[头文件](cf_embed.h)和 [Windows 导出表](cf_embed.def)描述的是同一套接口。宿主直接调用预编译好的函数，无需安装 Coffee、启动 JIT 或加载源码。

在 Win64 上解压示例包，保留 DLL 与动态宿主的相对位置。打开 PowerShell，进入解压目录后运行以下命令。

```powershell
.\standalone.exe
.\host_dll.exe
.\host_static.exe
```

独立程序输出 `Coffee on Win64: -17.25`。两个 C 宿主都应输出 `cf_embed ok` 并返回 0。静态宿主不需要 `cf_embed.dll`，仍使用 Windows 系统库。

## 接入自己的程序

包含 `cf_embed.h`，用 MinGW-w64 的 GCC 链接。以下两条命令分别选择 DLL 导入库与静态库。

```sh
gcc host.c libcf_embed.dll.a -o host_dll.exe
gcc host.c libcf_embed.a -o host_static.exe
```

- `cf_dot3` 接收交错的三个 `int64_t` 与三个 `double`。Win64 上请勿把 64 位整数声明为 `long`。
- `cf_clamp_i64` 只在返回 `CF_OK` 时写入结果。调用方提供有效的、可写的 `int64_t` 地址，并持有这块内存。空指针返回 `CF_NULL_RESULT`，上下限倒置返回 `CF_INVALID_RANGE`。
- 示例不跨语言传递 Coffee 的字符串、容器或所有权。它不提供插件隔离，也不能在 Windows 中动态编译 CFL2。

## 在 Linux 上从源码重建

在当前目录运行。将 `coffee2` 放进 PATH，Windows 目标还需 MinGW-w64 交叉工具，Linux x86-64 示例需系统 C 编译器。Wine 仅用于在 Linux 上执行 PE。

```bash
bash build.sh windows target/win64
(cd target/win64 && wine standalone.exe && wine host_dll.exe && wine host_static.exe)
bash build.sh linux target/linux
target/linux/host_so
```

[host.c](host.c) 遍历 1,024 组输入，检查混合参数、宽整数、边界、错误状态及失败时输出不变。Windows 两种链接方式共享一个 COFF 对象。Linux 用 `--pic` 重新编译为 ELF 目标并链接共享库。

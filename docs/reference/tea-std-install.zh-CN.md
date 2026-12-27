# 本地安装 Coffee 标准库

[English](tea-std-install.md)

用 `tea std install --from PATH --to PATH/std` 把本地标准库复制到新的包目录。两个参数都要提供，顺序不限。Tea 会打印建议的依赖配置，不改动源包和项目里的 `coffee.toml`。整个过程无需联网，也不会写入全局目录。

## 在独立项目中使用

先把支持这条命令的 `tea` 和配套的 `coffee2` 加入 `PATH`。从 Coffee 源码根目录开始操作，为示例新建 `work/hello` 目录。

```sh
STD="$PWD/library/std"
mkdir -p "$PWD/work"
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
mkdir work/hello && cd work/hello
mkdir src tests
tea std install --from "$STD" --to vendor/std
```

在新项目的 `coffee.toml` 中声明依赖。对于已有项目，只需将 `std` 一行加进已有的 `[dependencies]`，避免重复声明。

```toml
[package]
name = "hello"

[dependencies]
std = "vendor/std"
```

将入口保存为 `src/main.cf`。

```coffee
from std import println
from std.numbers import format_int

def main() -> int:
    println(format_int(42))
    return 0
```

将测试保存为 `tests/number.cf`。

```coffee
from std.numbers import format_int

def main() -> int:
    if format_int(42) == "42":
        return 0
    return 1
```

```sh
tea deps
tea lock
tea check --locked
tea build --locked -O1 -j 1
./target/build/hello
tea test --locked -j 1 tests/number.cf
```

预期 `tea deps` 列出 `std -> vendor/std/src`，程序打印 `42`，测试通过。此时编译和测试只需要项目内的副本。[锁文件](tea.zh-CN.md#tea-lock)记录标准库清单和源码的内容摘要。无需设置额外的 `-I`。如项目本身配置了其他搜索目录，仍按 [Tea 本地依赖规则](tea.zh-CN.md#本地依赖与-tea-deps) 处理优先级和同名包冲突。

## 路径和内容

- `--from` 指向包含 `coffee.toml` 和 `src/` 的包根目录。清单须声明 `[package]` 下的 `name = "std"`，且 `src/std.cf` 须为非空普通文件。命令拒绝其他普通包依赖，以免搬移后相对路径指向不同的包。标准库自己的测试依赖和 include 配置保留在清单中，不作为项目依赖展开。
- `--to` 是最终包目录，可用 `std` 或 `vendor/std`。Tea 向依赖目录追加 `/src`，编译器按 `std/src` 识别标准库，因此末级目录须叫 `std`。缺失的父目录会自动创建。目标不能在源包内，也不能通过缺失目录再用 `..` 返回。
- 安装参数支持绝对路径和相对当前工作目录的路径。命令行使用可打印 ASCII，以短横线开头的相对路径前加 `./`。目标路径需能写入 Tea 的双引号字符串，可含空格、单引号和井号，不可含双引号或反斜杠。依赖路径相对声明它的清单解析。从其他目录安装时，应据此调整清单中的相对路径。
- 按原始字节复制包根的 `coffee.toml` 及 `src/` 下的 `.cf` 和 `.cfc` 文件，保留目录结构，跳过每一层的 `target` 和 `.git`。源码目录最多向下 64 层。拒绝路径组件、清单和所遍历源码树中的符号链接，拒绝 FIFO 等特殊文件。包根下的示例、测试、文档和构建产物不参与安装。

## 防覆盖和失败处理

安装先在内存中读取并检查源文件，再在目标父目录中新建私有暂存目录，通过 Linux `renameat2(RENAME_NOREPLACE)` 发布。已存在的文件、空目录、非空目录和悬空链接都会阻止发布。更新时请选择另一个新路径，例如 `vendor/v2/std`，验证后再切换项目中的依赖声明。

返回码 `0` 表示安装成功，`2` 表示参数或目标路径格式错误，`1` 表示包校验或文件操作失败。普通失败会尝试清理本次暂存内容，新建的父目录可能保留。强制终止可能留下 `.tea-std-<进程号>`。使用稳定的本地目录，安装期间避免并发修改源文件或替换目录。安装只检查包结构，实际可编译性由项目构建和测试验证。

需要支持 `statx` 和上述禁止覆盖重命名操作的 Linux 环境及文件系统。可复现范围为同一份稳定输入的文件路径和内容，不保留时间戳、权限或所有权，不记录版本或下载来源。

[命令实现](../../coffee/tea/src/cmd_std.cf) · [文件操作](../../coffee/tea/src/std_files.cf) · [独立项目测试](../../coffee/tea/tests/test_std_install.cf) · [边界测试](../../coffee/tea/tests/test_std_install_edges.cf)

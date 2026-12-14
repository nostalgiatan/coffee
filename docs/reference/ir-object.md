# IR objects and portable libraries

The `CIR1` module described below includes a target runtime. A
[`CFL1` library](../architecture/cflib.md#smallest-useful-contract) reuses
the function record codec and adds an export index. The reader can load
one entry and its transitive calls. The first version excludes runtime
services and target-specific storage. The two file headers are distinct.

## IR 对象格式(.cir)

格式实现见 [cir.cf](../../coffee/ir/src/cir.cf)，往返测试见 [test_cir.cf](../../coffee/ir/tests/test_cir.cf)。设计动机见 [JIT 后端的设计](../explanation/jit-design.md)。

`coffee2 prog.cf --emit-cir -o prog.cir` 写出模块，`cfjit prog.cir` 运行入口 `main`。Linux 合入最小运行时。Windows 只保留可达的格式化辅助函数，由宿主解析外部符号。加 `-g` 时另写 `prog.cir.map`。模块也可不定义 `main`，供其他模块加载或按入口调用。

Linux 和 [Windows](../../coffee/platform/windows/README.md) 的独立 worker 均支持按名调用与超时。Windows 使用 `cfjit.exe`，拒绝 `--sandbox` 和 `--mem`。

```text
cfjit --worker [--sandbox [--mem=N]] [--timeout-ms=N] MODULE.cir ENTRY i64|void RESULT [ARG ...]
```

[worker](../../coffee/jit/src/worker.cf) 按导出名调用入口，接收 0–8 个有符号 64 位十进制整数参数。返回类型须与入口一致，结果路径必须尚不存在。仅在正常退出且状态为 0 后读取结果文件，内容为一行 `i64 数值` 或 `void`。

把选项放在模块路径前，各出现一次。`--sandbox` 拒绝所选入口的宿主导入，关闭访客标准流并检查生成的机器码。只有沙盒模式接受 `--mem=N`，1–4096 MiB，用于收紧镜像的堆上限。`--timeout-ms=N` 取值为 1–2147483647 毫秒，省略时不设时限。计时从创建子进程前开始，覆盖子进程的加载、验证、代码生成、链接和执行，读入文件与写出结果不计入。超时只终止直接子进程，退出码为 124。使用条件见 [JIT 说明](../../coffee/jit/README.md)。

## 约定

- 小端。除非另说明,整数用 zigzag 加 LEB128(`varint`):`zz(v) = (v << 1) ^ (v >> 63)`,每字节低 7 位有效,最高位表示后面还有。
- `bytes(n)` 是 `n` 个原始字节。
- 一个文件是头加若干节,节按下表顺序出现,没有对齐填充。

## 头

| 字段 | 类型 | 含义 |
|---|---|---|
| magic | bytes(4) | `CIR1` |
| flags | varint | 位 0 表示 IR 已优化。位 1 至 3 选择运行时，0 为 Linux，1 为 Windows，2 为 macOS，3 为 FreeBSD。`x86_64-linux-ms` 仍属于 Linux。 |
| nsec | varint | 固定为 5 |
| 每节: tag, len | bytes(4), varint | 节标签和字节长度 |
| sum | bytes(4) | 以上所有节内容的 FNV-1a(32 位) |

## 节

标签各占四字节，必须依次为 `NAME`、`REPS`、`STRS`、`GLOB`、`FUNS`。增加、缺少或调换节都会触发格式错误。

### `NAME`:名字表

`count`(varint),然后每个名字 `len`(varint) 加 `bytes(len)`。名字号是它在表里的序号,从 0 起。它是调用目标和函数名字号的值域。

### `REPS`:聚合表示

`count`(varint),每项 `k`(varint) 加 `k` 个 varint(元素表示)。第 `i` 项的表示号是 `8 + i`。0 到 7 是标量,不入表。

### `STRS`:字符串

`len`(varint) 加 `bytes(len)`。内容与 `sbytes` 相同:每个字符串是 8 字节小端长度、正文、一个 NUL。读入时扫描一遍重建每个字符串的偏移。

### `GLOB`:全局变量

`count`(varint),每项 `name`(varint,名字号) 加 `size`(varint)。

### `FUNS`:函数

`count`(varint),然后每个函数:

| 字段 | 含义 |
|---|---|
| id | 名字号,未知为 -1(编码时加 1) |
| ret | 返回表示 |
| ni, nb, ne, np | 指令数、块数、边数、池大小 |
| nm | 名字长度，随后逐项用 varint 存储名字列的字节值 |
| 列 | 见下 |

列的顺序固定:

1. 指令列（各 `ni` 项），顺序为 `op rep ty a b c aux nx pv uses ln fwd blk`，每项 zigzag varint。`nx` 和 `pv` 存与自己下标的差，行号 `ln` 和块号 `blk` 各存与本列前一项的差（初值为 0），其余原样。
2. 块列(各 `nb` 项):`bfirst blast pfirst plast npar`。
3. 边列(各 `ne` 项):`efrom eto eargs eargn`。
4. 池(`np` 项)。

`uses` 按实际计数编码，读入后无需重新统计。`vn`、`attrs`、`f_fx`、`f_done` 不入盘。

## 读入时的检查

`read_cir` 对文件结构和部分索引做以下检查，失败时返回错误码。

- 运行时不匹配返回 5。非 Linux 模块的名字表若含保留符号 `cf_syscall`，返回 6。生成端和镜像链接端也拒绝该符号。头部标志不在校验和内，不能作为信任依据。[跨系统回归](../../coffee/ir/tests/test_cir_windows.cf)覆盖改写标志的情况。
- 魔数、节长度之和等于文件长度、校验和相符。
- 函数和全局变量的名字号、函数返回表示、聚合元素表示及字符串记录长度在允许范围内。聚合只能引用标量或先前登记的聚合。
- 各列计数受剩余字节数约束。`nx`、`pv`、`bfirst`、`blast` 位于 `[-1, ni)`，边端点位于 `[-1, nb)`。从块首沿 `nx` 遍历时，块号必须有效，步数不得超过 `ni`。

这些检查不覆盖完整的 IR 类型和支配关系。`coffee2 --verify` 在生成原生代码时检查函数，不能用它验证已有的 `.cir` 文件。

## 与 `Lib` 的对应

`FUNS` 的每个函数对应 `Lib.save` 存入的一行,`id` 对应 `f_id`,`ret` 对应 `f_ret`。读入就是反过来对每个函数调用 `Lib` 的列写入,再重建 `Names`、`Reps`、`sbytes`、`gl_*`。`ext_slot`(其他文件的小函数,只为内联)不入盘:要写的是整个模块优化后留下的函数。

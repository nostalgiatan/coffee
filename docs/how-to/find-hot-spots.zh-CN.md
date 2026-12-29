# 如何找热点和无意义的代码

[English](find-hot-spots.md)

先按[构建指南](build-the-compiler.zh-CN.md) 设置 `PATH` 和项目磁盘上的临时目录。如果只看编译统计，直接跳到第二节。要采样运行中的程序，需使用 Linux（x86-64、AArch64 或 RV64），并获得跟踪子进程的权限。

## 找热点

```bash
tea prof                 # 当前项目的入口,-O1,打印热点
tea prof app.cf --top 10 --hz 2000 -- 参数
tea prof app.cf --jit --seconds 5
```

`tea prof` 默认静态链接。加 `--jit` 时工具在 `target/prof/` 交换本次加载的函数地址，采样完成后清理映射。若进程异常终止，遗留的同名映射会阻止重用。

`tea prof` 和 `cfprof` 都支持用 `--seconds` 限制运行时间。需要系统动态库的程序去掉 `--static`。

```bash
coffee2 app.cf --static -g -O1 --lines app.lines -o app
cfprof --lines app.lines --seconds 5 -- ./app
```

先看 self% 最高的函数,再看它的 called from 和 line 表,确定是哪个调用点、哪一行。需要火焰图时加 `--folded out.txt`。程序卡住或太慢时用 `--seconds 5`,到时间杀掉并报告停在哪里。

## 检查生成的代码

```bash
coffee2 app.cf --emit-obj --stats --lint-perf -o "$TMPDIR/app.profile.o"
```

`--stats` 按生成的代码大小列出前 30 个函数和全部函数的合计。`spills` 较高时，结合栈帧大小和热点样本检查寄存器压力。`--lint-perf` 给出循环内分配、复制等提示。删除看似无用的操作前，先检查副作用和测试结果。

## 剖析编译器自己

```bash
coffee/driver/tools/profile-compiler.sh   # 用 -g 编译 coffee2,再剖析它编译自己
```

## 参考

- [cfprof](../reference/cfprof.zh-CN.md)
- [命令行](../reference/cli.zh-CN.md)(`--stats`、`--lint-perf`、`-g`)
- [tea](../reference/tea.zh-CN.md)(`tea prof`)

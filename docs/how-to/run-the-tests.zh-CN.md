# 如何运行测试

[English](run-the-tests.md)

## 先跑一个文件

在仓库根目录打开 Bash。如果还没有工具，先[从种子构建](build-the-compiler.zh-CN.md)。`--compiler` 指定编译测试程序的编译器，测试程序自己也可能通过 `PATH` 调用 `coffee2`、`tea`、`cflsp` 或 `cfjit`。

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$W" TMP="$W" TEMP="$W"
(cd coffee/ir && tea test --compiler "$W/coffee2" -j 1 tests/test_opt.cf)
```

在包目录里运行 [tea test](../reference/tea.zh-CN.md#tea-test)，它读取当前包的 `coffee.toml`。Tea 直接调度工作进程并限制测试时长。测试程序自身可能需要额外工具。以下命令沿用上面的环境，括号让每次命令执行后回到仓库根目录。

```bash
# 一次选多个文件
(cd coffee/ir && tea test --compiler "$W/coffee2" -j 1 tests/test_opt.cf tests/test_cflib.cf)
# 省略文件名，运行该包 tests/*.cf
(cd coffee/compat && tea test --compiler "$W/coffee2" -j 1)
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 1)
(cd library/std && tea test --compiler "$W/coffee2" -j 1)
```

## 判断结果

每个文件都是独立的测试程序。核对输出中列出的文件和通过数，`target/test/list` 记录本次选择。汇总按文件计数，一个文件可以包含多条断言。例如 [compat 的移植记录](../../coffee/compat/README.md) 中的 1023 是从 Rust 版移植的用例数。

[测试执行器](../../coffee/tea/src/cmd_test.cf) 用 `coffee2 --verify` 编译测试，在包内的 `target/test/<文件名去掉 .cf>/` 运行。失败时显示日志末尾 30 行。以 `coffee/ir/tests/test_opt.cf` 为例，完整日志在 `coffee/ir/target/test/test_opt/`。

| 结果 | 排查位置 |
|---|---|
| `FAILED (compile)` | 看 `compile.log`，核对编译器、导入目录和诊断。 |
| `FAILED (exit N)` | 看 `run.log` 和 `status`。测试程序运行时限为 600 秒，124 可能表示超时。编译阶段没有这个限制。 |
| `FAILED (no result)` | 没有读到有效的状态记录，先核对测试目录和子命令是否启动。 |

[IR 运行类辅助函数](../../coffee/ir/src/drive.cf) 还会把待测源码生成的目标文件用 `clang -fsanitize=address` 链接，需要 Clang 和 ASan 运行库。遇到 `FAIL: got 99` 时检查该测试目录的 `ir_lower_err`。这是内层程序的标准错误，后续用例可能覆盖它。`expect_exit_early` 只关闭泄漏检测。

## 扩大验证范围

需要复现 [CI](../../.github/workflows/ci.yml) 的各包测试时，在根目录沿用同一套环境，串行执行，遇到失败停止。

```bash
(
  set -e
  for pkg in coffee/{lexer,parser,sema,types,own,ir,rt,ld,jit,prof,driver,tea,compat} library/std; do
    printf '== %s\n' "$pkg"
    (cd "$pkg" && tea test --compiler "$W/coffee2" -j 1)
  done
)
```

其他检查按改动选择，包测试不包含所有 CI 步骤。

- 前端批量检查用 [corpus](../../coffee/driver/tools/corpus.md)，只检查到所选阶段，不运行输入程序。核对 C 声明时从根目录执行 `"$W/gen_c_names" --check`。
- 编译器差分检查见 [differential](../../coffee/driver/tools/differential.md)。CI 还单独执行词法模糊测试和种子同步检查。
- 跨目标退出码检查按 [cross_cases](../../coffee/ir/tools/cross_cases.md) 从 `coffee/` 运行，传入目标和预期数量。完整 [cross-gates.sh](../../coffee/driver/tools/cross-gates.sh) 还会构建目标版 JIT、跑沙盒用例和自编译比较，需要 QEMU 以及独立核对实验目标重定位的 `ld.lld`。可选依赖缺失而跳过的用例不能算作实机验证。

新增用例见[如何添加测试](add-a-test.zh-CN.md)。

修改首页示例后，在仓库根目录运行 `coffee/driver/tools/readme-example.sh "$W/coffee2"`。脚本会核对两种语言的示例、运行输出和 E302 所有权诊断。Windows 原生验证和更大规模负载见[跨平台与压力测试](../../DEVELOPMENT.md#platform-checks-and-stress-tests)。

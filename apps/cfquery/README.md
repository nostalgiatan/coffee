# cfquery

cfquery 逐行读取 JSONL。你可以输出匹配的原始行，也可以只统计匹配的行数。项目通过 [coffee.toml](coffee.toml) 引用本地 [Coffee 标准库](../../library/std/README.md)，无需下载依赖。

## 构建与测试

在 `apps/cfquery/` 下运行，确保 `tea` 和 `coffee2` 已在 `PATH` 中。以下命令适用于 Linux。

```sh
tea fmt --check src/main.cf tests/test_query.cf
tea check -j 1
tea test -j 1 tests/test_query.cf
tea build -j 1
```

Windows 工具包可直接运行 `cfquery.exe`。要在仓库中从源码编译，请在 `apps/cfquery` 下用 Windows 版 `tea.exe test -j 1` 和 `tea.exe build`。产物位于 `target/build/cfquery.exe`。也可用 [Linux Tea 打包](../../docs/reference/tea.md#连同依赖离线复建)，再用 Windows Tea 在解包目录构建。源码包不包含测试。

## 用法

```text
cfquery [--input FILE] [--field NAME] [--equals JSON] [--count] [--strict] [--help]
```

默认从标准输入读取，也可用 `--input FILE` 指定文件。每行匹配一个顶层字段，省略 `--field` 时使用 `keep`，省略 `--equals` 时匹配布尔值 `true`。`--help` 打印用法并退出。

```sh
printf '%s\n' '{"level":2}' '{"level":"2"}' '{"level":20e-1}' > data.jsonl
target/build/cfquery --input data.jsonl --field level --equals 2 --count
# 2

printf '%s\n' '{"state":"ok"}' '{"state":"pending"}' |
  target/build/cfquery --field state --equals '"ok"'
# {"state":"ok"}
```

`--equals` 接受一个 [JSON 标量](../../library/std/JSON.md#标量比较)，可以是字符串、数字、布尔值或 `null`。按类型和值精确比较，字符串先解码转义，数字按十进制值比较，不转为浮点数。上例中 `20e-1` 等于 `2`，字符串 `"2"` 不匹配。命令行中的字符串需保留 JSON 双引号。

## 流式处理与退出码

- 每行最多 65,536 字节，LF 和 CRLF 不计入上限。最后一行可以没有换行符。匹配时保留行内空白，每条输出以 LF 结尾。
- 空行、无效 JSON、非对象、所选字段缺失、重复或值为对象或数组，均按坏行处理。超长行会整行跳过。默认在标准错误报告行号和原因，再继续读取。
- `--strict` 遇到第一条坏行时报告并停止，已输出的行保留。`--count` 只在正常读完时输出总数和一个换行符，零匹配输出 `0`。
- 成功返回 `0`，严格模式遇坏行返回 `1`，打开或读取失败返回 `2`，输出失败返回 `3`，参数错误返回 `64`。

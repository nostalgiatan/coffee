# 参与 Coffee 开发

[English](CONTRIBUTING.md) · 简体中文

疑似安全漏洞请先[私密报告](SECURITY.md)，避免在公开反馈中披露细节。

先运行[第一个程序](docs/tutorials/first-program.zh-CN.md)，或下载[发行包](https://github.com/nostalgiatan/coffee/releases)试试自己的项目。你可以用中文或英文[反馈实际使用情况或报告问题](https://github.com/nostalgiatan/coffee/issues/new/choose)。如果程序只在某个平台上失败，请附上能复现问题的最小示例。诊断信息难懂、文档漏了步骤，也可以直接反馈。公开日志前请删除凭据、私有路径和未公开的源码。

## 构建和测试

在 Linux x86-64 或 AArch64 上使用 Bash，在不含空格的仓库根目录运行以下命令。仓库内的种子可以直接构建工具链。

```bash
W="$PWD/target/coffee-seed"
mkdir -p "$W"
export TMPDIR="$W" TMP="$W" TEMP="$W" PATH="$W:$PATH"
coffee/driver/tools/build-from-seed.sh "$W"
(cd coffee/parser && tea test --compiler "$W/coffee2" -j 1 tests/test_smoke.cf)
```

根据改动选择对应的包和测试。省略测试文件名可以运行该包的全部测试。核对选中的用例数量，为新增行为提供最小回归用例和预期结果。用 `tea fmt --check path/to/file.cf` 检查改过的 Coffee 文件。

- [编译器结构和测试依赖](DEVELOPMENT.md)介绍各阶段的入口。
- [自举说明](docs/how-to/build-the-compiler.zh-CN.md)介绍种子更新流程。保持上一版种子仍可编译新源码。
- [性能复现](docs/explanation/performance.md#reproduce-the-bootstrap)说明如何测量编译时间和对比生成的二进制。
- [Windows 指南](docs/reference/windows-backend.zh-CN.md)说明工具包构建与 Wine 验证方式。请注明实际测试环境。

## 提交拉取请求

每次聚焦一个改动，说明遇到的问题，关联已有议题，列出测试命令和未覆盖范围。行为改变时同步更新相关示例和说明。新文档以英文为主，已有中文版请一并更新。

Coffee 采用 [Apache License 2.0](LICENSE)。请确认你有权以该许可证提交贡献，并保留相关第三方声明。

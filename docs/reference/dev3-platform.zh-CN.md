# dev3 平台验收与性能数据

[英文报告、构建哈希和各平台 Actions 记录](dev3-platform.md)

开发分支沿用 dev2 的版本字符串。核对产物时请看提交号和 SHA-256。

两个候选版本各通过 10 项 CI 和 6 项统一 JIT 检查。第一版的 Apple Silicon 第一轮因未分配到机器，使用原构建产物与原脚本[单独补跑](https://github.com/nostalgiatan/coffee/actions/runs/52267376476/job/161635601426)。该任务上传 A/B 结果后，另一个安装名实验因 Bash 拒绝展开空数组而失败。报告只使用已核验的 A/B 数据，未得出安装名对性能的影响。

## 哪些构建能省掉 C 编译器

- `4fe5e67` 增加了 Mach-O 动态库链接。macOS 可执行文件默认优先用内置链接器，遇到不支持的导入时可以回退到系统工具。用 `--no-cc` 可以禁止回退。Windows PE 链接器现在能识别 cfjit.dll 的全部 47 个具名导出。
- `7924f1b` 支持用已有的 Coffee 编译器[构建 Windows 编译器](../../coffee/platform/windows/README.md#build-just-the-compiler-without-a-c-compiler)。Linux 交叉构建后，Windows x64 和 ARM64 分别在空 PATH 下连续自举两次。每个平台的三份编译器哈希相同。构建完整 SDK 和原生 JIT 探针仍需 C 工具。
- 用 `--inspect-lib` 查看 CFL2 记录的目标，用 `--check-lib` 验证能否加载。本地测试覆盖 13 个目标，全部 13 次匹配通过，156 次错配全部被拒绝。检查文件格式不代表目标机器实际执行过它。

## Windows 编译器

本地 x64 上每轮每项交替启动 100 对进程，第二轮颠倒场景顺序。计时包含进程启动和退出。[编译器分位数](dev3-compiler-windows.csv)以毫秒为单位。

| 场景 | 第一轮 dev2 → 7924f1b | 第二轮 dev2 → 7924f1b |
| --- | --- | --- |
| DLL 构建 P50 | 32.27 → 31.39 | 31.67 → 31.01 |
| DLL 构建 P99 | 56.21 → 36.54 | 60.11 → 47.78 |
| cfquery 构建 P50 | 120.36 → 119.87 | 120.22 → 119.53 |

两版编译器生成的 cfquery 和 cfserver 逐字节相同。只运行了 cfquery。它从 3 万行 JSONL 中匹配到 2 万行数值，排除了同名字符串，并在严格模式下拒绝了重复键。

## JIT 对照

两次提交均未修改 JIT 源码。Linux 和 Windows 的每对 JIT 库完全相同，macOS 的 Coffee 输入相同，动态库由 Clang 分别链接。[完整周期和分段耗时](dev3-timings.csv)以纳秒为单位，正百分比表示耗时增加。另有[新进程对照](dev3-fresh.csv)和[资源变化](dev3-resources.csv)。

Apple Silicon 的 512 函数模块完整周期 P99 两轮分别从 0.588 增至 0.994 毫秒、从 0.424 增至 1.428 毫秒。各取最慢的 5 次，加载耗时占比的中位数为 85.4% 和 85.5%。[相同二进制的历史对照](dev3-mac-control.csv)也有较大波动。需要在固定机器上复测加载阶段，目前无法确定根因。

最新候选每轮关闭 512 个实例后，Linux RSS 均增加 164 KiB，堆均增加 4,256 字节。Windows RSS 分别变化 −116 和 +88 KiB。Unix 文件描述符和 Windows 句柄的期末数量均与期初一致。另用 dev2 的 cfjit.dll 加载两版编译器各自生成的相同模块，各循环 2 万次，句柄保持 148，进程 RSS 均增加 708 KiB。这些结果仍不能排除缓慢泄漏。


## Apple Silicon 安装名复测

修复 Bash 空数组错误后，[后续实验](https://github.com/nostalgiatan/coffee/actions/runs/52430925236)重新构建 dev2 和 7924f1b。原始模式复现了两个不同的动态库哈希。安装名统一为 `@rpath/libcfjit.dylib` 后，两份文件逐字节一致。

每轮交替启动 6 对新进程，每个进程记录 100 个完整周期。512 函数模块的 P99 配对变化中位数在原始模式下为 +9.94% 和 +35.23%，统一安装名后为 +0.80% 和 −11.83%。这项对照消除了构建差异，相同二进制仍有波动，不能据此推算运行时提速。

# Reporting a security issue in Coffee

[Report a vulnerability privately](https://github.com/nostalgiatan/coffee/security/advisories/new) · [中文说明](#安全问题报告)

Use GitHub's private reporting form if a bug could compromise a user, a
host application, or an SDK installation. Examples include a generated
program violating a memory safety guarantee, an FFI call outliving its
module, a worker escaping an enforced restriction, or an installer writing
outside its destination.

Keep reproduction details out of public issues, pull requests and CI logs.
If the form is unavailable, [ask for a private contact](https://github.com/nostalgiatan/coffee/issues/new)
without describing the vulnerability. Use the [public feedback form](https://github.com/nostalgiatan/coffee/issues/new/choose)
for ordinary bugs and performance regressions.

## What helps us reproduce the problem

- Give the release or commit, SDK source, host OS and CPU, and compilation target.
- Describe the expected guarantee, what happened, and who could be affected.
- Include a minimal example and commands if safe to share. For JIT or FFI,
  include the host language, entry point, runtime mode, and relevant flags.
- Remove tokens, customer data, private source and identifying paths.
  Use synthetic inputs. Test only in environments you control.

Reports in English or Chinese are welcome. Include older versions if affected.
If you can reproduce the issue on the latest release or `master`, mention
that too. Coffee is pre-stable. There is no guaranteed backport schedule.
Please coordinate disclosure through the private report.

## Trust boundaries

In-process JIT modules, native libraries and registered callbacks run with
the host's privileges. Load only trusted code in process. A separate worker
can contain crashes, but a timeout alone does not restrict file or network
access. Check the [runtime documentation](coffee/jit/README.md) for the
restrictions of the selected mode and platform.

Use [official SDK releases](https://github.com/nostalgiatan/coffee/releases)
and verify the archive against a trusted SHA-256 digest before running it.
Keep SDK directories and launchers writable only by trusted users.

## 安全问题报告

如果问题可能危及使用者、宿主程序或 SDK 安装，请通过
[GitHub 私密报告入口](https://github.com/nostalgiatan/coffee/security/advisories/new)
提交。例如，编译后的程序违反内存安全保证，模块卸载后仍能通过 FFI 调用，
隔离进程绕过已启用的限制，或安装程序写入目标目录以外的位置。

请勿把复现细节发到公开 Issue、拉取请求或 CI 日志。入口不可用时，可以
[公开询问私密联系方式](https://github.com/nostalgiatan/coffee/issues/new)，
只询问联系渠道。一般缺陷和性能回退可走[公开反馈](https://github.com/nostalgiatan/coffee/issues/new/choose)。

请说明版本或提交、SDK 来源、操作系统、CPU、编译目标、预期保证、实际行为和影响范围。
如能安全分享，请附最小示例、命令，以及 JIT 或 FFI 的宿主语言、调用入口、运行模式和参数。
只在自己有权控制的环境里测试，用模拟数据替代真实数据，删去凭据、私有源码和可识别路径。

中英文报告均可。旧版本的问题也欢迎报告，如已在最新发行版或 `master` 复现，请一并注明。
Coffee 尚未稳定，旧版本没有固定的安全补丁回移计划。请在私密报告中协调披露时间。

进程内 JIT 模块、原生库和回调拥有宿主权限，只加载可信代码。独立进程可以隔离崩溃，
仅设置超时并不能限制文件或网络访问。各平台和模式的限制见[运行时文档](coffee/jit/README.md)。
请从[官方发行页](https://github.com/nostalgiatan/coffee/releases)获取 SDK，运行前用可信的
SHA-256 摘要校验，并限制工具链目录和启动器的写入权限。

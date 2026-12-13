# 编译流水线参考

[驱动入口](../../coffee/driver/src/main.cf) 解析参数、选择目标并组织各阶段。下表的路径相对 `coffee/`，描述从 `.cf` 到可执行文件的常规流程。`coffee2 -c header.h` 单独走 `driver/src/cheader.cf` 生成 `.cfc`。

| 阶段 | 实现 | 主要工作 |
|---|---|---|
| 导入和展开 | `driver/src/flat.cf`、`module_import.cf`、`module_scope.cf` | 按规范化路径识别模块，收集依赖、C 声明和链接信息，保留源文件与行号映射。依赖图完整后再解析导入名和别名。 |
| 词法和语法 | `lexer/`、`parser/` | 从源码得到词元列和 `Ast`。驱动按需改写嵌套类名、展开 JSON 解码调用，发生改写后重新解析。 |
| 名字解析 | `sema/` | 登记模块和用户 C 声明，检查作用域、名字和未使用变量等。 |
| 类型 | `types/` | 声明和检查类型，生成表达式类型及存储信息。 |
| 所有权 | `own/` | 结合语法树和类型信息检查移动、借用、作用域出口和引用寿命。 |
| IR 生成 | `ir/src/drive.cf`、`lower.cf` | `prepare_ast` 汇总前端诊断，`lower_prepared` 将函数和方法转换为带块参数的 SSA，处理泛型实例以及释放、克隆函数。 |
| 优化 | `ir/src/opt.cf`、`opt_*.cf`、`modopt.cf` | 单函数优化、跨函数效应分析和内联。默认 `-O1`，可用 `-O0` 对照。 |
| 机器码与目标文件 | `ir/src/target.cf`、`gen*.cf`、`asm*.cf`、`elf.cf`、`coff.cf` | 按目标生成机器码和重定位信息。Linux 输出 ELF64，x86-64 Windows 输出 COFF。 |
| 运行时与链接 | `driver/src/static_link.cf`、`ld/`、`rt/` | 选择内置链接器或外部工具链，生成可执行文件。 |

## 从哪里观察各阶段

- `--emit-flat` 写出驱动改写后的源码，适合排查导入和名字冲突。普通 Coffee 导入如 `from math_util import twice`，C 导入如 `from libc import write of c`。后续诊断能映射时使用原文件位置。批量检查到 parser、sema、types 或 own 可用 [corpus](../../coffee/driver/tools/corpus.md)。
- `--verify` 打开 IR 验证，`tea test` 编译测试文件时会加它。`--emit-ir` 用于查看文本 IR。详见 [IR 参考](ir.md)。
- `--emit-cir` 输出 [CIR 模块](ir-object.md)，加 `-g` 同时写出旁边的 `.map`。它交给 `cfjit` 生成和运行机器码，跳过常规目标文件链接。除运行 `main` 外，`cfjit --worker` 支持指定入口、0–8 个 i64 参数、i64 或 void 返回值和可选超时。
- `--emit-obj` 停在目标文件。构建可执行文件时，`--incremental 目录` 走 `driver/src/incr.cf` 按源文件缓存对象，结合引用的接口决定哪些文件需重编。[tea build](tea.md#tea-build-和-tea-run) 默认启用增量构建。
- Linux 上若导入只需要内置运行时且外部库有相应对象或归档，驱动自动尝试静态链接。显式 `--static` 要求静态链接成功。动态链接与跨目标条件见[链接 C 库](../how-to/link-a-c-library.md)。

## 规则与目标

- [类型规则](../../coffee/types/RULES.md)、[存储表](../../coffee/types/STORAGE.md)、[所有权与借用](../../coffee/own/RULES.md)
- [x86-64](x86-backend.md)、[aarch64](aarch64-backend.md)、[riscv64](riscv64-backend.md)、[Windows](windows-backend.md)
- [命令行](cli.md)、[构建编译器](../how-to/build-the-compiler.md)、[运行测试](../how-to/run-the-tests.md)

第一代 Rust/LLVM 编译器要求导入关系为树，驱动和 tea 曾按顺序显式列出共享模块。现行自举编译器在驱动中处理模块依赖，已移除 LLVM 文本后端。历史背景见[自举说明](../explanation/stage0.md)。

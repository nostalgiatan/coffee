# 编译流水线参考

[English](pipeline.md)

各项并行任务的依赖、设计和验证进度见[架构演进](../architecture/README.zh-CN.md)。

[驱动入口](../../coffee/driver/src/main.cf) 解析命令行参数，选择目标并协调各个编译阶段。下表中的路径相对 `coffee/`，对应从 `.cf` 源文件生成可执行文件的常规流程。转换头文件时，`coffee2 -c header.h` 单独调用 `driver/src/cheader.cf` 生成 `.cfc`。

| 阶段 | 实现 | 主要工作 |
|---|---|---|
| 增量入口 | `driver/src/incr_hit.cf` | 读入入口并处理 C 选项后，`incremental_hit` 在展开前检查构建清单。命中即返回。 |
| 导入和展开 | `driver/src/flat.cf`、`module_parse.cf`、`module_import.cf`、`module_scope.cf` | 按规范化路径收集依赖、C 声明和链接信息，保留源文件与行号映射。图完整后绑定导入名和别名。 |
| 词法和语法 | `lexer/`、`parser/`、`ir/src/drive.cf` | `parse_flattened` 复用与展开文本一致的记号。绑定改名后若能校正记号位置，仍可直接复用。没有可用记号时，先分词再解析。 |
| 改名与生成声明 | `driver/src/nested.cf`、`json_decode.cf`、`ir/src/drive.cf` | `specialize_calls` 直接修改嵌套类的名字记号和 JSON 调用节点。编译时用 `append_items` 只解析新增的解码器，`--emit-flat` 则按源码顺序写出替换后的文本。 |
| 名字解析 | `sema/` | 登记模块和用户 C 声明，检查作用域、名字和未使用变量等。 |
| 类型 | `types/` | 声明和检查类型，生成表达式类型及存储信息。建立当前模块的顶层函数索引，与降低阶段共用。 |
| 所有权 | `own/` | 结合语法树和类型信息检查移动、借用、作用域出口和引用寿命。在同一趟遍历中记录直接取址，供 IR 生成复用。 |
| IR 生成 | `ir/src/drive.cf`、`lower.cf` | `prepare_ast` 在同一棵树上完成名字、类型和所有权检查，汇总诊断。`lower_prepared` 将整程序或指定单元转换为带块参数的 SSA，处理泛型实例以及释放、克隆函数。 |
| 优化 | `ir/src/opt.cf`、`opt_*.cf`、`modopt.cf` | 逐单元优化从本地函数出发，沿调用、析构和克隆边选择外部候选。按调用关系做内联、逃逸分析和私有存储消除，在向量化前尝试整数矩阵乘的四列融合。默认 `-O1`，可用 `-O0` 对照。 |
| 机器码与目标文件 | `ir/src/target.cf`、`gen*.cf`、`asm*.cf`、`elf.cf`、`coff.cf` | 生成机器码和重定位信息。Linux 的 x86-64、AArch64 和 RV64 输出 ELF64 对象，x86-64 Windows 输出 COFF。 |
| 运行时与链接 | `driver/src/static_link.cf`、`ld/`、`rt/` | 内置静态链接器可对标记了 `.cf_gc1` 的对象压实可达数据。其他对象保守保留数据。外部链接器遵循其自身规则。 |

驱动准备 `Ast` 后，整程序和对象输出走 `build_ast`，运行时库走 `build_runtime_lib_ast`。两者按需追加数字格式化代码，Linux 运行时库只保留可达的隐式辅助函数。可移植库走 `build_portable_ast`，不合入操作系统运行时。增量构建通过 `build_incremental` 单独编译和缓存运行时对象。

## 实验目标的两种 ELF 输出

[实验目标](../architecture/targets.md) `loongarch64-linux`、`ppc64le-linux` 和 `mips64el-linux` 在导入展开和调用特化后进入 [`scalar_program`](../../coffee/driver/src/scalar.cf)。它通过 `module_ast` 完成检查、降低和优化，验证每个保留函数的 SSA。两条路径共用栈帧布局和参数搬运，均在函数内回填分支。

- 默认直接生成静态 `ET_EXEC`。入口桩调用无参 `main`，再以其结果退出。驱动在模块内解析并回填所有直接调用，支持递归，拒绝外部调用。
- `--emit-obj` 改由 [`scalar_object.cf`](../../coffee/driver/src/scalar_object.cf) 写出 `ET_REL`。每个保留的直接调用都有一条重定位，包括同一对象内的调用。有 `main` 才生成 `_start`。库可省略入口。对象中所有函数的参数和结果限于 `I64`，外部调用只接受用户 `.cfc` 中的定参声明，参数和返回值均须为 64 位整数。驱动写入并回读对象后返回。

[跨对象验收](../architecture/scalar-objects.md)另用 LLD 静态链接两个 Coffee 对象，再由 QEMU 运行。驱动不调用 LLD，也未接入 Coffee 链接器、运行时、JIT 或沙盒。

## 增量构建复用了什么

用 `--incremental 目录` 构建可执行文件时，驱动分别检查以下记录。

| 记录 | 命中条件与作用 |
|---|---|
| `build.manifest` | 仅适用于不依赖外部库、由内置链接器完成的静态构建。核对编译器内容、工作目录、完整参数、源文件、此前搜索失败的候选路径、对象及配套记录和可执行输出。命中时跳过展开、解析、对象键计算和链接。 |
| `.imports` | 按文件路径查找，以编译器和源码摘要校验。只复用顶层导入记号，重新搜索路径并绑定名字。只需对最后一个候选导入行之前及该行分词，前缀异常时回退到整文件扫描。 |
| `tokens-N` | [完整展开段](../../coffee/driver/INCREMENTAL.md#分段记号)按编译器和段内原文校验相对记号位置。跨段词法状态不明确时回退到整文扫描。 |
| `bindings` | [模块绑定](../../coffee/driver/src/module_binding.cf)核对导入与声明，复用未变段的声明位置和可重放的别名替换。 |
| `suites` | [增量解析](../../coffee/driver/src/incr_parse.cf)保留完整主记号流和函数头，在非调试构建中尝试省略未变的长正文。 |
| `ownership` | [增量前端](../../coffee/driver/src/incr_own.cf)核对声明、正文和传递调用关系，恢复未变函数的返回借用来源。不能证明可复用时重新检查，按需重建整树。 |
| `.o`、`.key`、`.rt` | `driver/src/incr.cf` 按单元核对对象键、对象内容和运行时标志。只有需要重编的单元进入后端，`-j` 可并行处理这些单元。 |
| `build.relink` | 所有对象相同时复用已验证的静态输出。一个对象的存活代码变化时尝试[回放布局](../../coffee/ld/src/relink.cf)，无法验证就完整链接。 |

原生整编加 `--time` 时，`rename` 包含首次解析与特化。缩进的 `sema`、`types`、`own`、`lower`、`optimize`、`codegen`、`encode` 分别计量作用域检查、类型检查、所有权求解、降低、模块优化、生成机器码及编码对象。它们均计入 `object`，不要重复相加。`sema` 还包含准备格式化函数和提升局部类。在 Linux 上，`link` 包含写盘和静态运行时编译。单独生成对象时没有链接阶段。

增量构建中，`cache hit` 对应整次构建复用，`modules`、`bindings`、`parser`、`ownership` 和 `incremental` 分别报告各自的复用量。静态输出复用和布局回放单列。动态链接、外部库链接及 `--emit-ir` 等额外输出不走清单捷径。详见[增量编译](../../coffee/driver/INCREMENTAL.md)。

[Tea](tea.zh-CN.md#本地依赖与-tea-deps) 将本地依赖展开成有序的 `-I` 参数。在 Linux 上，[tea build 和 tea run](tea.zh-CN.md#tea-build-和-tea-run) 每次都调用驱动，默认传 `--incremental`，加 `--whole` 改为整程序编译。`tea jit` 用 `.cflib.inputs` 单独校验编译命令、工作目录、编译器、候选源码和 CFL2 内容。`cfjit --cache` 另行复用机器码映像 `.cim`。

## 从哪里观察各阶段

- `--emit-flat` 写出驱动改写后的源码，适合排查导入和名字冲突。普通 Coffee 导入如 `from math_util import twice`，C 导入如 `from libc import write of c`。后续诊断能映射时使用原文件位置。批量检查到 parser、sema、types 或 own 可用 [corpus](../../coffee/driver/tools/corpus.md)。
- `--verify` 打开 IR 验证，`tea test` 编译测试文件时会加它。`--emit-ir` 用于查看文本 IR。详见 [IR 参考](ir.md)。
- `--emit-lib=runtime` 输出 [CFL2 模块](ir-object.md)，加 `-g` 同时写出旁边的 `.map`。`cfjit` 根据模块生成并运行机器码，跳过常规目标文件链接。除运行 `main` 外，`cfjit --worker` 支持指定入口、0 到 8 个 i64 参数、i64 或 void 返回值和可选超时。Linux 上的 `cfjit --worker --sandbox` 也能按名调用，关闭访客标准流、拒绝宿主导入，可用 `--mem=N` 限制堆。
- `--emit-obj` 停在目标文件。Win64 的普通 `main` 和导出的 `c def` 都保存非易失寄存器。导入的库受支持时，驱动默认用内置链接器将 COFF 链接成 PE。在 Linux 上交叉编译时，可用 `--dynamic` 选择 MinGW-w64。Windows 目标拒绝 `--static`。
- 在支持运行时的 Linux 目标上，若导入只需要内置运行时且外部库有相应对象或归档，驱动自动尝试静态链接。显式 `--static` 要求静态链接成功。动态链接与跨目标条件见[链接 C 库](../how-to/link-a-c-library.zh-CN.md)。

## 规则与目标

- [类型规则](../../coffee/types/RULES.md)、[存储表](../../coffee/types/STORAGE.md)、[所有权与借用](../../coffee/own/RULES.md)
- [x86-64](x86-backend.md)、[aarch64](aarch64-backend.md)、[riscv64](riscv64-backend.md)、[Windows](windows-backend.zh-CN.md)
- [命令行](cli.zh-CN.md)、[构建编译器](../how-to/build-the-compiler.zh-CN.md)、[运行测试](../how-to/run-the-tests.zh-CN.md)

第一代 Rust/LLVM 编译器要求导入关系为树，驱动和 tea 曾按顺序显式列出共享模块。现行自举编译器在驱动中处理模块依赖，已移除 LLVM 文本后端。历史背景见[自举说明](../explanation/stage0.zh-CN.md)。

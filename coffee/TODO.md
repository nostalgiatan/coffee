# 清单

在 Linux x86-64 和 AArch64 上，可以从静态种子构建当前工具链。RISC-V 64 支持交叉编译。平台验证范围见[现状](../docs/explanation/status.md)，最新体积和耗时见[性能实测](../docs/explanation/performance.md)。清单中的历史数据仅用于解释当时的优化决策。

## 已完成

- [x] 普通资源参数只读借用，`mut` 修改、`take` 接管、`__drop__` 和 `with` 清理资源
- [x] `raises`、`?`、`try/except` 和 `@catch` 按错误子类检查，拒绝处理器循环
- [x] Linux JIT 按名隔离调用（0 到 8 个 i64 参数，返回 i64 或 void），多线程宿主可启动独立 worker，支持 `--timeout-ms`
- [x] [配置示例](../library/std/examples/config.cf)使用标准库 `File` 和 `Json.parse<T>`，详见[集成记录](../docs/explanation/status.md)

- [x] 默认使用机器码后端，已移除 LLVM
- [x] 静态种子构建 `coffee2`、`tea`、`cflsp`、`cfjit`、`cfprof`，无需系统 C 编译器
- [x] `tea test` 在独立目录中并行运行各项测试，超时为 600 秒
- [x] 1023 个兼容用例全部通过，已移植 Rust 集成测试中适用于编译器的全部用例
- [x] stage0（Rust 编译器）自举达到不动点
- [x] 嵌套 def、匿名 def、模块级 `let`
- [x] 两个函数中嵌套的 `class` 同名时，驱动在运行前端前将其改名为 `名字__n<函数号>`（`driver/src/nested.cf`）
- [x] 复合赋值 `+=` `-=` `*=` `/=` `//=` `%=` 都解析成 `t = t op v`
- [x] f-string 的 `{}` 里可以是任意表达式，支持的类型有 `str`、整数、浮点、`bool`
- [x] 展开 `from m import f as g` 时，在本文件里把 `g` 换成 `f`（`driver/src/alias.cf`）
- [x] f-string 用 Coffee 自己的实现将整数和浮点数转为文本（`rt/src/fmt.cf`，最短往返），不再依赖 `snprintf`
- [x] 元组、切片、`buf<T>` 的全局变量
- [x] 使用模块别名 `import m as a` 时，展开器会去掉本文件中 `a.f(x)` 的前缀（`driver/src/alias.cf`）
- [x] f-string 的格式说明（`{x:5}`、`{n:08x}`、`{x:.2}`）、`{{` `}}` 转义、`{}` 里的字符串字面量
- [x] 浮点字面量支持任意指数和最多 18 位有效数字，按最近偶数舍入（`5e-324`、`1.7976931348623157e308`）。`float(4)` 仍只接受短字面量
- [x] `buf_ptr(b)` 借用缓冲区并返回数据指针
- [x] 启用增量编译 `--incremental dir` 后，每个源文件生成一个 `.o`，缓存键取决于本文件的记号和其他文件的接口（`driver/src/incr.cf`）。`tea build` 默认启用增量编译
- [x] `tea build`、`tea run` 使用 `coffee.toml` 中 `[build]`/`[test]` 指定的包含目录，不再使用 `tea.toml`
- [x] 或模式允许绑定变量，各分支的变量须同名同类型。穷尽性检查覆盖每个分支
- [x] `obj.assign("字段", v)` 更新需要释放的字段（`str`、类）时，先算出新值，再释放旧值
- [x] `str`、类、枚举和定长数组可作全局变量，只能就地读写，不能搬出。整体赋值前先释放旧值
- [x] 尾表达式返回、`for` 的各种形式、`&` 取址、或模式、类模式、f-string

## 编译器性能

- [x] 普通构建复用模块记号和已解析的树，局部类重名和 JSON 调用直接在树上处理，数字格式化运行时只解析追加部分。见[驱动说明](driver/README.md#reusing-the-parsed-program)和[回归测试](driver/tests/test_parse_reuse.cf)
- [x] [x86-64 整数指令](../docs/reference/x86-backend.md)复用分配寄存器，覆盖移位、除法和窄整数扩展
- [x] 自举编译从约 68 秒缩短到不到 2 秒。原先 `s[i]` 每次都要调用 `strlen` 做边界检查，词法分析和解析现已改读字节数组
- [x] `str` 在文本前 8 字节存储长度，`len` 和下标访问的时间复杂度为 O(1)。C 字符串通过 `as str` 复制进来
- [x] [增量缓存](driver/INCREMENTAL.md) 校验内置静态链接清单，命中时跳过展开和链接。按文件缓存导入索引
- [x] `-j n` 启动 n 个进程，分批编译文件。冷构建 42 个文件时，降低与代码生成的总耗时从 0.9 秒缩短到 0.35 秒。用 `--time` 查看各阶段耗时
- [x] 按记号数从多到少排列文件，依次分给当前负载最低的进程。自举编译器时，`-j 8` 的编译阶段从 378 毫秒缩短到 209 毫秒
- [x] 每个函数占一个 `.text.<名字>` 节，`cfld` 的 `gc` 和 `cc -Wl,--gc-sections` 都能移除未调用的函数
- [x] 跨文件内联将小函数和小方法（≤60 个记号，无嵌套 def）的函数体计入接口。能看到这些定义的文件会为内联再做一次降低。在循环中调用另一文件的小函数时，增量构建的耗时从 1.54 秒降至与整程序构建相同的 0.57 秒
- [x] [内置静态链接器](ld/README.md)对带 `.cf_gc1` 记录的对象按可达引用回收字符串和未使用的零初始化全局变量
- [x] `buf<类>` 的新缓冲区中元素初值为零。赋值时先判空再释放旧值，避免释放空指针时崩溃
- [x] 增量清单未命中时校验返回借用摘要，沿反向依赖重查调用者，后端按对象键复用。各文件的 `.rt` 标记决定是否链接数值格式化运行时
- [x] 增量构建按符号跟踪依赖。每个文件的键只包含本文件记号引用的接口，以及这些接口继续引用的接口。新增未使用的函数时，只需重编所在文件，以前则要全部重编
- [x] 源码未改动时，重建耗时从约 0.55 秒缩短到 0.25 秒。展开时重写别名原本要逐字符拼接，把每个文件转成 `str`，仅 `strlen` 就占了一半时间。现在词法分析直接读取字节，类名改写和解析也共用一棵树
- [ ] 清单未命中时仍需全程序展开、解析和依赖键计算。继续减少重绑定及重新解析成本

## 语言与工具链

- [x] 0.12.0 的[语法和资源回归](../docs/architecture/validation.md#sdk-0120)覆盖穷尽匹配赋值、泛型 `sizeof`、回调字段和带类型缓冲区的独立复制
- [x] 对嵌套条件中的[协程资源替换](../library/std/tests/test_async_owner_branches.cf)检查恢复、取消和析构顺序
- [x] 统一 Linux SDK 六个命令的版本查询，检查 macOS 和 Windows 上的 `tea doctor` 和递归格式化

- [x] Coffee 模块统一使用 `from … import …` 和 `import … as …`，仅 C 导入使用 `from … import … of c`
- [x] 相对入口和绝对 `-I` 指向的同一路径只加载一次，诊断保留首次加载路径
- [x] [语料检查和诊断探针](driver/tools/corpus.md)、C 名称表生成和 [QEMU 跨目标用例](ir/tools/cross_cases.md)均用 Coffee 实现
- [x] E400 检查类字段、元组、数组及经 `object` 转回的局部引用，详见[来源分析的范围](own/RULES.md#limits)
- [x] 构造使用 `T(field=value)` 或空类的 `T()`，移除旧构造、旧类型名和旧调用拼法
- [x] [可变字符串参数](ir/MUT_STR.md)可重绑，不能原地改写字节
- [x] [三个实验目标](../docs/architecture/scalar-objects.md)可写出带调用重定位的 ELF 对象，独立链接器和 QEMU 已验证固定整数接口
- [x] [标准库 FileWriter](../library/std/README.md)支持创建、追加、短写重试及可报告关闭错误
- [x] [JSON 解码](driver/JSON_DECODE.md)支持定长数组、缓冲区、泛型和通过空数组结束的递归。定长数组用循环解码并转移所有权，取消 1024 项上限

## tea

- [x] [本地版本检查、源码归档和依赖更新](../docs/reference/tea.md#版本与离线更新)
- [x] 测试与 JIT 直接遍历输入目录，JIT 与采样器使用原生参数数组
- [x] [原生语言服务器](lsp/README.md)接入项目搜索路径，支持未保存文档诊断及跨模块顶层定义跳转
- [x] 按直接、传递及缺失导入路径重检受影响的打开文档
- [x] 补全局部变量、形参、顶层声明和模块别名成员，支持 UTF-16 替换范围
- [x] 根据接收者类型补全实例字段和方法
- [x] [LSP 增量分析缓存](lsp/src/analysis_cache.cf)验证内容及缺失路径，正文变更可复用导入索引
- [x] [语言服务器](lsp/README.zh-CN.md)支持增量同步、请求取消、已打开文档中模块符号的引用查找和重命名
- [ ] 测量大项目补全延迟，覆盖未打开的文件
- [x] [协程和任务](../docs/reference/async.zh-CN.md)支持顶层暂停、整数槽、等待和取消
- [x] HTTP/1.1 客户端、独立 [TLS 和 HTTPS](../library/tls/README.zh-CN.md) 包、WebSocket 服务端
- [x] Windows Tea 用受保护的事务记录恢复被中断的更新
- [x] Linux [规则服务](../apps/cfrules/README.zh-CN.md)试运行新模块，失败时保留旧版本
- [ ] 继续缩短单改耗时并跟踪空增量缓存开销，见[对照测试](../docs/explanation/performance.md#incremental-imports--2026-12-14)
- [x] Windows Tea 与 Linux 共用本地源码包依赖锁，支持 `--locked`
- [x] Linux 与 Win64 共用阻塞式 IPv4 TCP、HTTP/1.1 消息和 [cfserver](../apps/cfserver/README.md)
- [x] Windows Tea 原生打包、带传递依赖打包和解包
- [x] [Windows 原生 CI](https://github.com/nostalgiatan/coffee/actions/runs/49187287222/job/151314145102) 拒绝向目录联接写入归档和解包目录
- [x] Windows Tea 更新本地依赖，校验版本并在锁发布失败时尝试恢复清单
- [x] Linux 与 Win64 非阻塞 TCP、就绪轮询、32 个并发 HTTP 连接及独立截止时间
- [x] [Reactor](../library/std/src/reactor.cf) 复用轮询缓冲区，支持定时器与取消。HTTP 长连接按序处理流水线请求
- [ ] 测量快慢客户端混合时的 HTTP 吞吐量、尾延迟和峰值内存

- [x] `tea prof --jit` 使用项目盘映射，`--seconds`、`--hz`、`--top` 与采样器共用范围校验
- [x] `tea test --cache` 对可复现的本地测试校验成功记录，默认仍执行测试

## 第一代(Rust)有而现在没有的

第一代编译器的[存档源码](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38)和说明（`docs/explanation/stage0.md`）可供参考。是否恢复各项功能，逐项决定。

- [x] 从 `.h` 生成 `.cfc` 时（`coffee2 -c header.h`），`coffee/driver/src/cheader.cf` 直接读取头文件文本，无需 libclang。结构体视为不透明的 `type X: object`。按值传递的结构体和 `long double` 只写入注释。工具不读 `.c`，不展开宏，也不跟随 `#include`
- [x] [本地 C 静态库依赖图](tea/NATIVE_DEPS.md)按使用者在前的顺序链接，测试缓存检查实际对象或归档
- [x] 从 `c def` 导出生成 `.h` 时（`--have-c`），只读取输入文件中带函数体的 `c def`，不导出类
- [x] `[dependencies]` 本地包及 [Tea 标准库快照](../docs/reference/tea-std-install.md)，源和目标均由命令行指定
- [x] `tea pack --deps` 收集传递源码依赖，用 [cfquery](../apps/cfquery/README.md) 验证离线复建
- [ ] 远端 `fetch` 和版本求解仍未提供
- [x] 启用 `--static` 后，驱动用 `ld/` 的链接器和 `rt/src/min.cf` 的 C 库生成不依赖 libc 的可执行文件
- [x] 编译器可用 `--static` 构建，自举产物可逐字节复现。源码中的 `printf`/`fopen` 系列调用已改用 `say` 和 `open`/`read`/`write`。`min.cf` 补齐了 `open read close remove access chmod clock_gettime fork waitpid _exit execve system fflush`
- [x] `--static` 在程序只导入 `min.cf` 已提供的 libc 函数时自动生效，因此编译器自身默认静态链接。`--dynamic` 强制使用 `cc`
- [x] `min.cf` 的 `strlen` 每次读一个字，`memcpy` 每次复制 32 字节。静态版自编译耗时 1.93 秒，动态版耗时 1.80 秒
- [x] 种子改成编译器的静态可执行文件，自举不再需要 `cc`
- [x] [静态堆](rt/README.md)按组回收空闲页，对中等映射按数量及字节设缓存上限，保留尺寸分级
- [x] `--target` 交叉编译与独立 `cfjit` 工具
- [ ] 算术溢出和除零的陷阱（现在不检查）
- [x] `&T` 禁止写聚合字段，编译器中需要写入的引用已改为 `&mut T`
- [x] [字段和方法同名](ir/tests/test_member_names.cf)，`v.ret` 读写字段，`v.ret()` 调用方法

## 后端

- [x] [Win64 原生预览](platform/windows/README.md)支持 COFF、CFL2、展开源码、独立 JIT 和可信嵌入，在 Wine 下对照自编译对象
- [x] 在 Windows x86-64 原生运行器执行 `smoke.cmd`
- [ ] 在 Windows 原生运行器验证 Unicode 路径和 DLL 回收
- [x] [内置 PE 链接](ld/src/pe.cf)、Tea 八个命令、LSP 和带超时的独立 worker 已在 Wine 验收
- [ ] 实现 Windows 沙盒的权限限制，单独验证文件、网络与子进程边界

- [x] [Win64 独立程序和 C 宿主](ir/tools/winembed/README.md)在 Wine 下验证 DLL 与静态库两种链接方式

- [x] 内置链接器支持三个 Linux 目标的静态链接，x86-64 还支持动态链接
- [x] AArch64、RISC-V 64 后端与 QEMU 自举
- [ ] 在 ARM 和 RISC-V 真机验证编译器、JIT 与沙盒

# Coffee 可移植二进制库

[English](cflib.md) · [架构目录](README.zh-CN.md) · [验证记录](validation.md#cfl2)

可移植的 `.cflib` 文件包含导出签名、函数索引和 Coffee IR。发布方负责检查语义、类型和所有权。使用方在本地选择目标平台和调用约定，沿用 CFL2 的函数编码和现有机器码后端。链接出的静态程序无需编译器或 JIT 即可运行。

完整编译器可用 `--target=x86_64-windows --shared` 或 `--target=aarch64-windows --shared` 将单份库直接转成[导出具名函数的 DLL](../../coffee/ld/tests/pe-shared.md)。macOS 的 x86-64 和 ARM64 目标可用 `--shared` 生成 [Mach-O 动态库](../../coffee/ld/README.md#mach-o-links)，仅支持部分 libSystem 导入。Tea 的共享依赖部署仍限 Linux。

[嵌套选择](../../coffee/ir/tests/test_portable_owner_tree.cf)的每个叶子都必须是具名的 `take` 参数，所有叶子类型相同，且不能重复使用同一个参数。如果类或子对象带有释放绑定，选择只能有一层，以免改变程序可观察到的释放顺序。二进制格式保持不变。

私有泛型函数可在布尔分支上返回两个同类型 `take` 参数之一。导出函数直接尾调用时，编译器在检查后将字符串或类的[选择逻辑](../../coffee/ir/tests/test_portable_owner_selector.cf)展开为两条返回路径。CFL2 内容与手写分支逐字节一致。

静态客户端可以让导入的资源类跨过 `await`。在任务定义之前，显式导入类和返回该类的库函数，两者都可使用 `as` 别名。编译器根据已校验的 CFL2 目录确认类布局和所有权。普通类无需自定义析构钩子。类或其子对象声明了释放绑定时，仍须提供对应实现。仅有 C 声明、借用参数或未导入的类都不足以证明所有权。

[示例](../../coffee/ir/tests/portable/client/frame_client.cf)同时运行两个持有 [Bundle](../../coffee/ir/tests/portable/frame_fields.cf) 的任务。正常完成时把资源移交给库，取消、调度失败和任务销毁时只清理帧里仍持有的资源。

私有泛型形参 `&T` 在 `T` 特化为 `int` 时可以接收具名共享借用。多个返回分支需要清理同一形参时，读取器可合并清理出口。已返回的所有者在对应槽位传空值，其余参数仍按逆序清理。两项改动均沿用原有二进制格式。

私有泛型函数可额外声明具体的[共享借用 `&int`](../../coffee/ir/tests/portable-generic-borrow.md)。调用时只能传入有名称的共享整数引用，匿名特化实例保留借用掩码。类型参数仍只接受 `int` 和 `bool`。私有泛型函数的[只读布尔参数](../../coffee/ir/tests/test_portable_bool_borrow.cf)可以是 `&bool` 或特化为 `bool` 的 `&T`。调用须传具名局部变量或参数的 `&flag`，函数内仅直接解引用。生产端先检查原始借用，再按值传递并复验，无须改动文件格式或公开 ABI。

## 所有权与按需读取

导出函数可以用私有泛型恒等函数 `(take T) -> T` 转发字符串或受支持资源类，也可包裹一层已经证明的二选一所有权转移。[生产端检查](../../coffee/ir/tests/test_portable_owner_forward.cf)保留具体签名和释放绑定，不增加格式标记。按需解码仍登记全部名字，只展开可达函数体。编译器的[本地导入记录](modular-bootstrap.md#checked-imports)含部分源码，不属于发布包。

## 一个接口，多种调用方式

在 Linux x86-64 用完整工具链执行[英文页的命令](cflib.md#build-once-and-choose-a-consumer)，或运行 `coffee/driver/tools/check-cflib.sh "$PWD/target/bin" target/check`，其中 `target/bin` 是已构建工具的目录。

- `coffee2 scale.cf --emit-lib` 生成 `scale.cflib`。Linux、Windows 和 macOS 上的 `tea build --lib` 写入 `target/build/<包名>.cflib`。
- `coffee2 client.cf -I scale.cflib --static` 从未解析符号出发，只解码实际引用的函数和它们调用的函数。源文件使用 `from scale import scale of c`。Windows 和 macOS 的 x86-64 与 ARM64 可用 `-I host.cflib --no-cc` 生成[带可写全局变量的程序](../../coffee/driver/tests/portable/binary.cf)。Windows 可从 CRT 导入清理函数，macOS 内置链接器可解析[49 个 libSystem 函数](../../coffee/ld/tests/mach-imports.md)。两者均可用 `--emit-obj` 读取声明，把符号解析留到最终链接。
- `--emit-obj` 从全部导出出发，按目标生成 ELF、COFF 或 Mach-O 对象。`--shared` 可生成允许部分 libc 内存操作、`strcmp`、`strlen` 和 `exit` 的 Linux 共享库（x86-64、AArch64 或 RV64）。共享库中的越界检查失败可能终止宿主。`-c scale.cflib` 导出配套的 `.cfc`。
- `cfjit --worker` 可直接调用指定导出。常驻 JIT 加载所有导出。示例中 `scale(11)` 为 40，原生客户端另加 2。

`coffee.toml` 的库依赖默认静态链接。Linux x86-64、AArch64 和 RV64 宿主可选 [`link = "shared"`](../reference/tea.zh-CN.md#可移植库)。Tea 锁定清单和库文件的 SHA-256。部署时把生成的共享库和程序放在同一目录。

```toml
[dependencies]
scale = { path = "vendor/scale.cflib", link = "static" }
```

## 包内放什么

[CFL2](../reference/ir-object.md) 统一了两种库的头部和函数编码。用 `--emit-lib` 生成可移植库，允许零到八个 `int`、`bool`、`&int`、`&mut int`、`&str`、`&[int]`、`&[int; N]`、`take str` 或无环嵌套类参数，返回 `int`、`bool` 或接管的一个所有者。至少需要一个 `c def` 导出。索引用可选掩码记录类型及借用方式。字符串和整数切片借用仅支持 `len`，分别读取字节数和元素数。整数借用仅供当前调用直接读写，写入要求独占借用，不能保存、转发或返回指针。无源码调用 `update(&mut x, &x)` 仍会报告 E401。定长数组支持界内的常量下标读取，签名保留长度。私有泛型在生产端特化为整数或布尔实例，使用方只看到具体导出。尚未支持自定义资源跨库转移。

[字符串示例](../../coffee/driver/tests/portable/formatter.cf)中的 `longer` 接管两个字符串，返回其中一个，释放另一个。返回标量时释放全部接管的字符串。链接目标决定清理代码。调用双方需要使用相同的分配器和字符串布局。继续使用已转移的值触发 E302，传入借用指针触发 E100。可移植函数暂不能保存、转发或新建所有者。

[库端](../../coffee/driver/tests/portable/boxes.cf)可声明带有整数和字符串字段的类。[调用端](../../coffee/driver/tests/portable/box_client.cf)用 `from boxes import Box, change, choose, finish of c` 同时导入类型和函数。读取用 `T` 或 `&T`，修改整数字段用 `mut p: T` 或 `p: &mut T`。`choose` 接管两个对象，返回其中一个，另一个在返回前依次释放字符串字段和对象本身。字段相同的其他类不能替代 `Box`。

每库最多 254 个命名类，每类 1 到 32 个按声明排序的字段。库与客户端须共用分配器和布局。字段可为 `int`、`bool`、`u8`、`i32`、`u32`、`str` 或同库的子类对象。[有符号 i32](../../coffee/ir/tests/portable-record-i32.md) 和[无符号 u32](../../coffee/ir/tests/portable-record-u32.md) 都占 4 字节，按 4 字节对齐。经过运算、分支汇合或循环回边后，校验器仍区分两者的扩展、比较、移位与除法规则。[布尔字段](../../coffee/driver/tests/portable/switches.cf)和[无符号字节](../../coffee/driver/tests/portable/octets.cf)各占一字节，类型独立校验。标量参数和返回值仍用 `int` 或 `bool`，整数与指针按八字节对齐。索引读取时计算字段偏移，访问和析构共用同一份布局。禁止访问填充区。独占借用可修改整数、布尔和字节字段。允许向前引用，禁止递归环。每个根展开后最多 512 个字段，同一类型的多个子对象分别计数。[嵌套示例](../../coffee/driver/tests/portable/parcels.cf)可通过独占根修改整数字段 `p.item.cost`，返回整个所有者。未返回的对象按形参逆序释放，每个对象内部按字段声明顺序递归清理。字符串只支持读取长度。暂不支持返回子对象、替换指针、继承、压缩布局、普通方法和任意析构函数体。[资源类](../../coffee/ir/tests/portable/release_fields.cf)可用 `__drop__` 把一个 `int` 字段交给[应用](../../coffee/ir/tests/portable/client/release_client.cf)定义的 `c def cf_release_类名(value: int) -> void`。静态链接时校验签名和实现，缺失时报 E115。含此绑定的库不能单独生成对象或共享库，也不能直接加载到 JIT。详见[二进制格式](../reference/ir-object.md#portable-directory)。

Linux 的 `cfjit_owner_replace` 在独占调用执行期间保留原有的传递依赖。调用结束后，存活调用方改用最新提供方，旧映像随后回收。裸地址不享受该保证。

[托管调用](../../coffee/jit/tests/leases/host.cf)可沿无环依赖链并发执行。每层模块的导入都要通过检查，末端为无状态整数或无返回值函数，或明确允许并发的宿主回调。读取期间保留调用方以及每个独立提供方。发生替换后，依赖旧地址槽的新调用暂时返回 `-6`，最后一个读者退出时更新槽位。依赖可变状态仍需独占。跨库自定义析构还处于[设计阶段](../../coffee/ir/tests/portable-drop-plan.md)。

在 Linux 上用 [Tea](../reference/tea.zh-CN.md#tea-jit) 配合 `--runner` 时，编译前会读取来宾 JIT 的文件头。可用 `qemu-aarch64 ./cfjit.aarch64 --print-target` 确认架构。操作系统、CPU、ABI 或指令集配置不匹配时，需为该目标重新生成运行时库。

用 `--emit-lib=runtime` 生成绑定目标的 JIT 库，可包含字符串、全局量和聚合类型。写入时裁掉未引用的隐式辅助函数。即使纯计算函数也可能由 `when target.arch` 选定实现，因此运行时 v2 严格校验 CPU。格式记录构建特性、各段偏移和各列行数，读取器逐一核对函数索引及签名。函数目录中包含签名、直接依赖和记录边界。受支持的托管实例先校验完整校验和及目录，再按入口解码函数体并验证 IR。无版本号和 v1 的运行时库都须从源码重建。

可移植库默认生成 `scale.cflib`，运行时库默认生成 `scale.runtime.<target>.cflib`。目标名保留 `-ms`、`-rva22` 和 `-rva23` 等 ABI 或指令集后缀。脚本依赖旧路径或需要区分构建特性时，用 `-o` 指定文件名。

不知道运行时库的编译目标时，用 `coffee2 --inspect-lib FILE` 按文件中记录的目标完整解码。部署前用 `--check-lib` 检查它是否匹配目标机器。显式指定 `--target` 后，两条命令都会拒绝目标不符的运行时库。

发往 Windows 前可以在 Linux 上执行以下检查。

```sh
coffee2 scale.cf --emit-lib=runtime --target=x86_64-windows --verify
coffee2 --check-lib scale.runtime.x86_64-windows.cflib --target=x86_64-windows --entry=scale --signature='(i64)->i64'
```

检查器读取内容并校验，文件名只标明编译目标。重命名不会改变兼容性。用 `--entry=名称` 显示入口的 IR 签名，附加 `--signature` 可比较标量签名。传入 `--features=a,b` 会比对构建特性集合，省略时仅显示已记录的特性。检查成功说明该目标能解码，宿主仍需提供导入函数、核对所有权及借用约定并实际调用入口。为不同平台分发时保留目标后缀，调试用的 `.map` 应与对应产物一起移动。

[索引](../../coffee/ir/src/cflib_index.cf)包含校验和、记录长度、参数数量和导出名。正文按函数编码，内部调用使用序号，省去私有名称和源码行号。[读取器](../../coffee/ir/src/portable_ir.cf)校验整个文件，只解码所选函数。格式仍在演进，只加载可信输入。校验和用于发现损坏，工具链可以读出 IR。

LSP 从索引提取声明，下次分析核对文件摘要。编译器在链接前再次核对输入。增量缓存按编译器、工作目录、命令行、库内容与所需导出集合区分机器码对象，损坏时重建。

## 多态与资源生命周期

[现有 JIT 宿主](../../coffee/jit/src/jit_module.cf)用唯一所有者管理上下文。同步调用和替换都要求独占借用。一个[双任务示例](../../coffee/jit/tests/isolated/task_module.cf)在取消时关闭第一个上下文，另一个恢复后替换模块，返回时自动关闭。此证明适用于单线程协作调度。Linux 上 `JitModule.replace` 使用 `cfjit_swap`。上下文有活动调用、并发修改或未回收任务时返回忙，旧模块保持可用。成功时一次完成重新绑定和旧映射回收。持有裸地址的宿主必须先停止使用这些地址。`cfjit_replace` 可保留旧映射供后续卸载。

共享接收者的接口可以用同名同签名的函数字段满足。编译器检查显式参数所有权、类型、返回和错误约定，调用时读取当前字段。完整的外部提供方函数表仍是后续设计。

[示例函数表](examples/cflib/api.h)由 ABI 主版本、表长和有类型的函数入口组成。调用方声明自己需要的最小前缀。同一主版本只允许在尾部追加字段。修改参数、调用约定、所有权或已有字段布局必须升级主版本。

有状态服务额外携带不透明实例、所属模块和释放回调。借用的缓冲区只在调用期间有效，返回的资源由原分配方释放。跨 ABI 用状态码加输出参数表达可恢复错误，明确线程约束。业务层只接触类型化实例。

替换实现时先验证候选并完成初始化。失败时旧实例继续服务。成功后新调用进入新实例，已有调用、回调、依赖和返回资源仍持有原模块。全部结束并完成析构后才能卸载。无法证明生命周期时先保留到进程退出。跨进程传消息和句柄，不能传函数地址。

## 变化时需要重做哪些工作

| 变化 | 建议的最小处理 |
|---|---|
| 静态库换实现，接口不变 | 验证对象并重新链接 |
| 共享库换实现，导出、加载名、依赖和 ABI 不变 | 验证并重新部署，启动绑定的程序重启 |
| 运行时更换实例 | 验证新实例，等待旧实例全部释放 |
| 签名、公开布局或所有权变化 | 重新检查依赖方，重生成相关调用并链接 |
| 宿主或目标配置变化 | 重选依赖，废弃不匹配的缓存计划 |

上述规则假设边界内的实现不可见。跨模块内联、公开常量和泛型正文还要单独记录依赖。

## 核心库与平台依赖

`core` 提供基础数据与分配契约，`platform` 提供宿主调用，`std` 在两者之上实现通用 API。嵌入方可以直接提供平台实现。JIT、编译器和沙盒按需加入。先发布单目标包，离线分发时再组合多个目标。

下一步扩展 ABI 和类型描述，生成版本化函数表。macOS 继续扩展内置链接器的外部导入，保留系统加载器与运行库。PE 和 Mach-O 的增量回放要逐格式对照整链结果。跨平台沙盒需要独立约束资源和宿主访问，子进程崩溃恢复只能覆盖部分需求。

## 可复现的实验

Linux x86-64 仓库根目录下，确保当前 `coffee2`、`cfjit`、`cc`、`ar` 和 `readelf` 在 PATH 中。

```bash
docs/architecture/examples/cflib/check.sh
```

[实验](examples/cflib/check.sh)用同一份 Coffee PIC 对象构建三种输入。[Coffee 调用方](examples/cflib/client.cf)直接链接对象、静态归档、启动时加载共享库，均返回 42。内置链接器完成动态客户端链接。这组独立对照用系统 C 工具链构建共享库和函数表适配层。[C 宿主](examples/cflib/host.c)同时调用内置和按需加载的实现，拒绝错误主版本及过长前缀，关闭动态库后再次调用内置实现。独立 CFL2 进程调用 `scale(11)` 得到 40，原生客户端另加 2。实验未实现清单解析、并发热替换或稳定 ABI。

此前的独立打包实验用四种 Linux ELF 变体调用同一接口，结果均为 42，另有 15 项拒绝测试通过。故意混用 x86-64 的两种调用约定时，链接成功，结果却变为 1。必须在生产端把调用约定与对象绑定。加入旧运行时模块后，示例从 5,600 字节增到 80,107 字节。缓存指纹只能发现意外变化。

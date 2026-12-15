# 增量编译与模块导入缓存

`-I name.cflib` 的静态绑定在链接前核对库内容。依赖方以导出声明参与类型检查，链接器[按未解析符号选择函数](src/portable_link.cf)。`.cflobj` 记录由构建上下文、完整库摘要和入口集合共同确定，尾部校验失败则重新生成。库文件作为显式输入时仍会重新走链接流程。`--time` 可看到解码数量或 `cflib: native cache hit`。

条件模块按本次目标、特性、调试和测试模式选择分支，不复用未选择的导入前缀。对象回执同时校验键、对象摘要和运行时标记。见[条件切换](tests/test_conditions.cf)、[回执检查](tests/test_incremental_receipts.cf)和[同源测量](../../docs/explanation/performance.md#profile-builds)。

[依赖引用测试](tests/test_incremental_references.cf)覆盖引用收集与复用。名字长度和首尾字节只用于快速排除候选，命中后仍逐字节比较并保留全部重载。令牌哈希保留紧邻标记和合成拼写。[同源对照](../../docs/explanation/performance.md#host-builds)分别记录单改、还原、整编和空缓存开销。

`--incremental DIR` 使用本机编译缓存。驱动在 [main.cf](src/main.cf) 调用 `incremental_hit`。搜索规则和名字绑定见 [MODULES.md](MODULES.md)。

[记号缓存](src/module_tokens_cache.cf)对原样复制的文件尾段复用本轮的源文件摘要，记录尾段长度，单独计算展开后的前缀摘要。无法确认尾段时仍对整段求摘要。见[尾段回归](tests/test_module_tail.cf)。

绑定缓存沿用原有记录格式。校验通过的改名补丁直接引用上一份记录的字节区间。前缀长度、各段长度、替换范围和记录末尾必须一致。即使校验和正确，只要末段被截断，也会放弃整份补丁并重新扫描。见[截断回归](tests/test_binding_reuse.cf)。

## 导出可重新链接的库

Windows PE 和 macOS Mach-O 的封闭程序也可使用 `--modules DIR` 和 `--link-modules DIR`。非 Linux 宿主使用 `-j 1`。无源码链接可以校验和复用本机对象、命中或恢复镜像。默认在库变化后重新布局。加 `--dev-link` 可复用 PE 代码区或 Mach-O 的单元容量。普通 `--incremental DIR` 源码构建仍限 Linux。

`--modules DIR` 复用增量单元划分、借用检查和静态链接回放。它另存各单元优化后的 CFL2 和清单，因此不会只依靠可执行文件跳过库校验。对象缺失时可直接从库生成。用 `--link-modules DIR -o app` 在不提供源码或对象的目录重新链接。传入 `--incremental cache` 时，`units.link` 记录摘要和可选的 ELF 布局，`units.image` 只保留一份可替换的镜像。输出缺失可核验后恢复，一个或多个对象变动且布局兼容时可回放。[多对象回放](tests/test_unit_relink_many.md)按链接顺序核对每个旧对象摘要，在输出目录暂存完整结果，校验后再重命名。输出损坏或布局不兼容则重新链接。参见[模块化自举](../../docs/architecture/modular-bootstrap.md)。

## 哪些构建能跳过链接

驱动在读取入口并处理 C 头文件选项后、展开依赖前检查 `DIR/build.manifest`。清单只记录本次实际成功的内置静态链接。自动静态链接也适用。带外部库、需要主机库、动态链接或回退到系统链接器的构建继续走正常链接流程。`--emit-obj`、`--emit-flat`、`--emit-lib=runtime`、`--have-c`、`--lines`、`--stats`、`--lint-perf` 和 `--emit-ir` 等额外输出不能由该清单代替。

`--time` 显示 `cache hit` 时，本次构建只检查了输入与产物，没有展开、解析、计算对象键或链接。日志保留 `incremental: 0 compiled, N reused`，N 沿用原有统计口径，包含按需使用的数字格式化运行时，不含 minrt。

一次命中要同时满足以下条件。

- 编译器可执行文件内容、当前工作目录和原始命令行一致。原始参数包括有序的 `-I`、目标平台、优化、调试、对齐、PIC、沙箱等。变更 `-o`、`-j`、`--time` 或参数顺序也会保守地改变对象键。
- 入口和所有直接、间接与隐式导入的源文件逐字节计算摘要后匹配。时间戳和大小不参与命中判断。
- 搜索时先前失败的每个候选路径仍不可读，包括重复导入边命中已加载模块前的尝试。新出现的同目录模块、更靠前的 `-I` 候选或标准库覆盖都会使清单失效。
- 输出仍可执行，内容与链接器生成的内容一致。`state`、本次链接使用的各个 `.o`、`.key`、`.rt` 内容一致。丢失或损坏的输出可以重链接，损坏的对象或对应记录会触发重编。

## 清单未命中时

1. `module_parse.cf` 先定位最后一条候选导入行，只对截至该行的前缀分词并检查顶层导入，保留跨行注释的上下文。正文留到绑定后按片段解析。按路径存储的 `.imports` 以编译器摘要和源码摘要为键，只保存导入记号的种类、原文偏移和行号。没有导入也可以命中。前缀分词或导入检查失败时，回退到已有的整文件词法分析与诊断流程。索引缺失或校验失败时从源码重建。
2. `flat.cf` 重新搜索路径、加载依赖并生成行映射。驱动尝试复用可独立分词的源码片段，按本轮记号构造作用域。[绑定索引](src/module_binding.cf)在导入关系和声明保持稳定时复用未变段的声明位置，满足条件时也重用别名替换。遇到隐式 `print` 候选、跨段续行或图变化时保守重查。见[模块边界](MODULES.md)。
3. [增量解析器](src/incr_parse.cf)在所有权记录校验通过后，用 `suites` 尝试省略未变文件中超过 60 个记号的普通顶层函数和 `class Name:` 的直接方法正文。继承类、泛型、装饰器、插值和嵌套声明仍完整解析。保留函数头、块边界、原记号流，按当前布局重算对象键。文件体摘要与依赖收集共享连续的记号区间，插值追加的表达式也按实际行号归组。可内联函数、泛型和被用到的传递接口仍参与对象键。普通注释修改通常可复用非调试对象，调试构建另计行位置变化。
4. `incr.cf` 在写完对象和运行时标志后写入 65 字节的 `.key`，包含对象键、对象内容摘要和单字节标志，并回读验证。旧的 32 字节键自动失效。静态链接器返回的字节与写出内容一致后才会发布清单。清单和导入索引附带记录校验值，截断或校验失败视为未命中。

### 分段记号

普通命令行编译按[导入边界](src/module_source.cf)分段。具备编译器摘要、缓存目录和增量上下文时，驱动可复用[记号记录](src/module_tokens_cache.cf)。每个 1 KiB 至不足 512 KiB、物理行数不足 8192 的段可在 `tokens-N` 保存紧凑记号。N 只是位置。记录校验覆盖编译器摘要、段长、段内全部展开字节和每一行记号数据。读取时再核对记号类型、相对位置、行号和顺序。记录超宽或无法写入时仍可正常编译。

驱动重新计算片段起点和退格位置。连续片段跨越括号、缩进、续行或块注释时，词法器在相连片段间传递状态。遇到等待函数声明的装饰器或上下文相关的异步展开时，解析器使用同一个程序游标。普通编译在冷启动、缓存损坏和补查时都不拼接全局宽字符源码。见[边界测试](tools/check-module-boundaries.sh)。未识别的同名文件保留，只有带本格式标识的记录才允许改写。摘要用于可信本地缓存，不能防止人为伪造。见[分段对照](tests/test_module_tokens.cf)。

### 改名后复用记号

[模块绑定](src/module_binding.cf)在本轮内记录原始起止位置和改名后的结束位置，新生成和从缓存恢复的替换共用同一检查。若每次替换都完整覆盖单个普通标识符，且改名后仍是普通标识符，驱动二分定位首个替换，修正后续字节偏移与同行列号，直接交给解析器。插值内部的替换按外层字符串分组，检查标识符和改写后的外层记号边界，再调整后续位置。表达式始终按新文本解析。限定名、关键字、相邻双引号、无法确认边界或位置不一致的改写回到完整分词。位置表不写入磁盘。测试逐项比较记号种类、行列与区间，并验证缓存回放。

### 冻结入口的导入

`--modules DIR` 首次联合检查成功后可在本地保存 [imports.view](src/module_view.cf)。给相同命令加 `--frozen-imports` 后，编译器只读取当前入口和已检查的依赖，忽略依赖源码的更新和新增的遮蔽文件。导入结构、接口、借用来源或库校验不匹配时命令失败。去掉该选项并恢复源码即可重新检查。加上 `--edit-module PATH` 后，只读取已记录的指定依赖文件或目录，入口和其他依赖均可离线。编译器对已修改的函数重新推导借用来源，要求与旧摘要一致，再复用离线调用方。成功后可继续切换选区。该文件含部分函数原文，只留在可信的构建目录中。分发时只取清单和库。

### Applying sparse edits

Fresh edits and cache replays collect only replacement bytes. The driver turns
their cumulative lengths into final offsets. When every edited prefix stays
at least as long as its input and the result fits the buffer, it moves
unchanged spans backwards in place. Otherwise it copies forward into an
exactly sized buffer. Both paths feed the same token checks and preserve the
disk format. [The move tests](tests/test_binding_moves.cf) compare source
bytes, token boundaries and positions across growth, shrinkage and mixed edits.

### 怎样读 `--time`

| 输出 | 含义 |
|---|---|
| `semantics: reopening N source units` | 按物理文件恢复正文，入口拆出的函数共用来源 0 |
| `semantics: C source scopes checked, R declarations only` | 实际需进入作用域检查的源码数与只保留声明的源码数，按文件去重 |
| `modules: P parsed, R reused` | 本轮重建和复用的导入索引数 |
| `bindings: S scanned, R reused, W rewrites reused` | 扫描声明、复用声明位置、复用改名记录的模块数。R 与 W 可以重叠 |
| `parser: N bodies skipped` | 经语法和所有权两层确认，省略构造正文节点的函数数 |
| `incremental: C compiled, R reused` | 进入后端编译和沿用的对象数 |
| `reused static output (identical objects)` | 输入对象字节相同，输出通过验证，直接刷新清单 |
| `replayed static link (one object)` 或 `replayed static link (N objects)` | 一至多个对象变化，全部验证后沿用静态 ELF 布局并替换代码 |

`suites` 记录上次展开长度、源码摘要、函数相对范围、记号布局和原文摘要、后代节点数。长度仅用于估算初始容量。含插值、嵌套声明、可能触发 JSON 特化或无法确定块边界的函数照常解析。调试构建和单文件程序不启用此优化。若所有权检查需要已省略的正文，驱动会补齐正文并重新分段解析，成功后刷新记录。验证见[短树回归](tests/test_incremental_suites.cf)和[记号归组对照](tests/test_incremental_keys.cf)。

### 开发布局

Linux x86-64 静态构建使用 `--incremental DIR --function-units --dev-link`，函数空间按 128 字节分档。Windows 和 macOS 使用 `--modules DIR --function-units --no-cc --dev-link`。对已有库可用 `--link-modules DIR --incremental CACHE --dev-link`。PE 回放要恢复并核验旧 COFF 摘要，Mach-O 保留代码区容量并重新计算修正项和签名。默认构建保持紧凑布局。参见[缓存边界](../../docs/architecture/compilation-sessions.md#development-linking)。

### 静态链接回放

非调试的内置静态链接可以生成 `build.relink`。它记录构建上下文、有序输入及输出摘要和存活函数的文件位置。一个或多个对象变化时，[链接器](../ld/src/relink.cf)在内存中用前一份可执行文件还原旧对象，跳过完整重定位字段。只有还原结果与旧对象摘要一致时才能写出新程序。这同时验证了符号、节长、重定位、被丢弃的代码和数据池。无需在缓存里另存旧对象。

有可读布局和可执行产物时，驱动先核对对象键、运行时标志和对象可读性。缺失对象按所属模块请求所需正文。尚可复用的源码对象在本轮缓存写入完成后、链接前逐个校验内容，布局回放直接使用这批已核对的摘要。即使布局已损坏，也要先完成内容校验。对象内容不符时收集本轮所有损坏对象，按[所属模块](#按需恢复)恢复正文并在重试时提前校验，`--time` 显示重试前已编译的对象数。新对象和额外运行时仍独立读取。该复用仅限本轮构建，不支持多个构建同时写同一缓存。

输出摘要由按顺序排列的 64 KiB 分块摘要组成。每次回放前完整读取并核对旧输出，只在本轮保留块摘要。单对象回放写到最后一个受影响的字节，保留后缀，逐字节回读整个文件直到 EOF，再重算覆盖修改区间的块。多对象回放先完整暂存并校验新镜像，再重命名发布。见[跨块回归](tests/test_replay_blocks.cf)与[多对象回归](tests/test_modules_relink_many.cf)。

批量回放先验证所有改动，再统一写回。链接器在压缩前记录活跃字面量的对象位置、压缩位置和长度。重放时重新验证活跃集合，只交换等长的字面量载荷。紧凑布局还允许单个符合条件的可写全局变量在同一 8 字节对齐区间内改变长度。布局、重定位或数据变化超出记录可验证的范围，或旧输出不可用时，驱动重新链接。链接成功后共享本轮已验证的输入摘要与输出摘要。写清单或布局前检查目标内容，防止路径别名、软链接或硬链接覆盖程序。下次命中仍逐个读取文件校验。见[重链接回归](tests/test_incremental_relink.cf)和[热冷编辑对照](tests/test_incremental_edits.cf)。

开发构建可以启用 [`--dev-link`](../../docs/architecture/compilation-sessions.md#development-linking)。静态 Linux x86-64 ELF 按 128 字节分档预留函数空间。Windows PE 可复用布局不变的代码区，macOS Mach-O 按单元预留空间，仍需重做重定位和签名。省略开关即可恢复紧凑布局。

## 按需恢复

驱动在决定省略正文前读取所有权记录。记录缺失或校验失败时直接检查所需源码。对象缺失时，若证明有效则只恢复相关物理模块，重新核验计划摘要、路径和文件内容。最多增加一次定向处理。跨模块借用来源变化时先沿导入关系恢复可能的调用方，再按函数名传播，避免把互递归中的旧来源当作固定边界。冻结模式只有在循环外且来源不变时才能继续使用离线调用方。见[恢复测试](tools/check-module-repair.sh)和[互递归测试](tools/check-loan-cycles.sh)。

## 跨文件返回借用

例如 `pick(a, b)` 原先返回 `a`，改为返回 `b` 后，旧调用 `return pick(arg, &local)` 可能把局部引用带出函数。调用方的对象键没有改变，语义检查仍须拒绝它。见[借用与空格回归](tests/test_incremental_semantics.cf)。

[增量前端](src/incr_own.cf)在一次语义检查成功后写入可选的 `DIR/ownership`。这份记录独立于对象阶段的 `state` 和链接成功后发布的清单。

- 以编译器和命令上下文、有序文件路径、C 声明、展开后的声明顺序、函数签名、类布局和泛型定义等计算全图摘要。导入和生成的声明也参与。记录缺失、校验失败或声明环境改变就检查全部正文。
- 按声明顺序将记录映射到本轮函数和方法。每条记录包含返回类型能否携带引用、返回来源参数位集，以及可能携带引用的函数体摘要。`-1` 表示来源未知或不适用，`0` 表示不依赖任何形参。前 60 个参数各占一位，之后的参数保守处理。节点号只在当前进程使用。
- 源文件记号改变时，核对该文件中可能携带引用的函数体。若其中一个改变，按标识符建立反向依赖，沿直接调用、方法及互递归传播。名字相同的无关调用可能多查一次。函数体与传递接口共用 `hash_token`，记录泛型调用和错误传播所依赖的紧邻关系。插值包括解析器追加的表达式记号。
- [还原测试](tests/test_restore.cf)要求跳过后面的函数正文时，类末方法内的同名变量不受影响，编辑后还原的程序与冷编译逐字节相同。
- 重编文件、当前需内联的外部函数、被传播影响的调用方和泛型保留正文。其余已通过校验的函数保留签名，在求解前恢复返回来源。无法恢复必要的签名或借用证明时，需要重新检查相应正文。全图摘要不匹配时，旧记录整体失效。局部类型、移动和清理信息不会跨构建复用。

`--time` 的 `ownership: C checked, R reused, I inferred` 表示本轮实际检查的函数、恢复的函数及参与来源求解的函数。I 已计入 C。顶层语句仍会检查。被跳过的函数中的嵌套函数没有单独定型，因此 C + R 不一定等于完整检查的函数数。见[并行构建、缓存损坏、间接转发与互递归测试](tests/test_incremental_origins.cf)。

## 使用边界

缓存面向可信的本地目录。双 64 位 FNV 摘要用于识别变更与意外损坏，不提供防篡改保证。一个缓存和输出应由一个构建进程写入，未实现多个独立构建间的锁和事务，也没有构建期间外部编辑源码的快照隔离。每次命中仍要读取文件，耗时会随输入、对象和可执行文件大小及存储速度变化。清单只保留最近一次可复用的静态链接。可选的 `.imports` 不参与最终产物判定，在下一次展开时单独校验。

定向回归测试见 [test_incremental_cache.cf](tests/test_incremental_cache.cf)。在全新工作目录使用已接入的 x86-64 Linux 驱动运行。测试检查跨文件依赖、搜索顺序、参数与编译器变更、损坏恢复、原生库重链接、隐式标准库和 AArch64 ELF 头。

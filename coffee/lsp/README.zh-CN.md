# Coffee 语言服务器 cflsp

[English](README.md) · 简体中文

`cflsp` 直接链接 Coffee 编译器前端。它可以分析尚未保存的缓冲区及其依赖，无需把源码写入临时文件。

## 查看编辑器诊断

服务器读取[编译器的结构化诊断](../../docs/reference/cli.zh-CN.md#源码诊断)，把字节位置换算为当前文档的 UTF-16 区间。如果编译器提供了数字错误码和帮助信息，服务器也会一并返回。

发生类型不匹配（E100）时，诊断消息会列出预期类型和实际类型，`data.expected` 和 `data.actual` 分别保留这两个类型名。如果服务器能在同一文档中找到移动或释放的位置，`relatedInformation` 就会指向那里。来自其他文件的错误消息保留原路径和行号。

## 使用可移植库

传入 `-I vendor/scale.cflib`，或在 [Tea 二进制依赖](../../docs/architecture/cflib.zh-CN.md)项目中运行 `tea lsp`。服务器读取导出索引，支持类型检查、显式导入名称和别名补全。服务器不在后台监听文件变化。下一次分析时，它会校验库内容摘要。库损坏时会返回诊断，修复后会自动重试。

例如，写入 `from handles import Handle, pass_on as forward of c` 后，在导入行的 `pass_on`、`forward` 或正文中可见的 `forward` 上[悬浮](src/hover.cf)，即可看到与补全详情相同的 `c def pass_on(take p0: Handle) -> Handle`。索引用 `p0`、`p1` 等表示参数位置。带直接或嵌套释放钩子的类会显示 `(resource)`。

悬浮提示覆盖当前文档从 `.cflib` 显式导入的函数和类，也能显示本文件或直接导入的源码顶层函数签名，保留泛型和 `raises`，支持通配导入、函数别名和模块限定调用，支持生效的 `when` 分支和字符串插值表达式。被遮蔽或有歧义的名称、成员和字符串正文返回 `null`。在函数内写 `let forward = forward(h)` 时，右侧调用仍指向导入的函数。二进制索引没有可供定义跳转的源码位置。

## 参数提示

输入 `(` 或 `,` 可触发 [`textDocument/signatureHelp`](src/signature_help.cf)。源码顶层函数和可移植库函数均可显示当前参数。别名、未保存的缓冲区与 `when` 条件沿用当前分析。嵌套调用、字符串、注释和下标里的逗号不会改变外层参数位置。

不支持构造器、实例方法、函数值和显式类型实参。名字有歧义、被遮蔽或光标位于注释和字符串正文时返回 `null`。插值表达式里的调用可以触发提示。

## 选择构建配置

`cflsp --target=aarch64-windows --features=fast,trace --test -g` 与编译器选择相同的 `when` 分支。各参数均可选。分析缓存区分配置，选中分支的坐标映射回原文。使用 [Tea](../../docs/reference/tea.zh-CN.md) 展开默认特性和条件依赖，切换配置后重启服务。

## 接入编辑器

在 Linux 上按[自举指南](../../docs/how-to/build-the-compiler.zh-CN.md)构建，确保 `tea` 和 `cflsp` 在编辑器的 PATH 里。在 Windows 上使用 [x86-64 工具包](../platform/windows/README.zh-CN.md)，将客户端的启动命令设为 `tea.exe`。为 `.cf` 文件配置使用标准输入输出的语言服务器，工作目录取 `coffee.toml` 所在目录。具体配置字段由编辑器决定。

```json
{
  "command": "tea",
  "args": ["lsp"],
  "transport": "stdio"
}
```

- `tea lsp` 在启动时依次传入额外的 `-I`、项目搜索目录和依赖。用 `--test` 加入测试目录及依赖，`--locked` 在启动前校验依赖锁，`--server PATH` 指定服务器。更改项目清单后重启服务。
- 单个文件可直接启动 `cflsp`，它和 `coffee2` 一样会查找所属 SDK 的 `library/std/src`。使用其他标准库时可执行 `cflsp -I /path/to/library/std/src`。可重复使用 `-I`。Linux 工作目录和搜索参数沿用编译器的可打印 ASCII 限制。文档 URI 支持百分号编码的空格和 Unicode 字符。Windows 支持盘符路径，如 `file:///C:/demo/main.cf`，暂不支持 UNC 路径或以 `.cfc` 文件作为搜索根。
- 标准输出专供带 `Content-Length` 帧头的 JSON-RPC 消息，启动错误写到标准错误。[VS Code 扩展](../../editors/vscode/README.md)提供高亮和 Tea 命令，需要另外配置 LSP 客户端。

## 已支持

| 请求或通知 | 行为 |
|---|---|
| `initialize`、`shutdown`、`exit` | 声明 UTF-16 坐标、增量同步（`textDocumentSync.change = 2`）、定义跳转、悬浮提示、补全、引用查找、重命名及其预检查。退出前先发 `shutdown`，再发 `exit`。 |
| `workspace/symbol` | 按名称查询打开的缓冲区和各工作区文件夹中的顶层声明和类型成员。服务器声明 `workspaceSymbolProvider: true`。 |
| `textDocument/didOpen`、`textDocument/didChange` | 打开文档及每批编辑成功后发布带版本的诊断。 |
| `textDocument/didClose` | 清空诊断，删除内存副本。下次导入从磁盘读取。 |
| `textDocument/definition` | 跳转到本文件或直接导入的顶层声明，支持别名和插值表达式中的引用。无法确定目标时返回 `null`。 |
| `textDocument/signatureHelp` | 显示函数签名并标出当前参数。 |
| `textDocument/hover` | 在可移植库导入或使用处返回纯文本导出声明和标识符的 UTF-16 范围。其他位置返回 `null`。 |
| `textDocument/completion` | 补全形参、局部变量、顶层名称、导入和成员。输入 `.` 触发补全，每个候选的文本编辑覆盖光标处的整个标识符。 |
| `textDocument/references` | 返回搜索范围内的引用位置。`context.includeDeclaration` 为 `true` 且声明文件在范围内时，结果包含声明位置。无法确定目标时返回 `[]`。 |
| `textDocument/prepareRename` | 返回标识符的 UTF-16 范围。目标不支持重命名时返回 `null`。 |
| `textDocument/rename` | 返回 `WorkspaceEdit`，其中 `changes` 按 URI 分组，由客户端应用。目标不支持重命名时返回 `null`。 |
| `$/cancelRequest` | 发送通知，在 `params.id` 中传入原请求 ID。取消成功时，原请求收到错误 `-32800`。 |

## 增量同步

对已打开的文档，发送更高的版本号和非空的 `contentChanges` 数组。[同一批编辑](src/changes.cf)可混用范围编辑和全文替换。每个范围都以应用前一项后的文本为准。要替换全文，该项只需提供 `text`。

行号和列号从零开始，列号按 UTF-16 码元计算。若提供 `rangeLength`，其值必须等于被替换文本的 UTF-16 码元数。CRLF 算一次换行，占两个码元。任一项无效（例如范围倒置或端点落在代理对中间）会导致整批被拒绝。原文和版本号保持不变，客户端可用同一版本号重发修正后的整批编辑。服务器忽略过期或重复的版本和空批次。

打开、修改或关闭文档时，服务器会对直接或间接导入该文件的其他已打开文档各重检一次，包括先前未找到该文件的文档。外部程序单独改写磁盘文件不会触发诊断。

## 工作区符号

发送 `{"jsonrpc":"2.0","id":7,"method":"workspace/symbol","params":{"query":"val"}}` 即可找到 `value` 和 `LiveValue` 等名称，无需先打开文档。查询按子串匹配，忽略 ASCII 大小写。空字符串列出全部声明，缺少 `query` 或传入非字符串时返回 `-32602`。

[符号查询](src/workspace_symbols.cf)沿用当前构建配置的声明识别规则，返回 `SymbolInformation` 数组，每项包含名称、种类、URI 和标识符的 UTF-16 范围。支持顶层函数、类、接口、枚举、类型别名和变量，类型别名使用类的种类。

类方法和接口方法签名的种类为 `6`（Method），类字段为 `8`（Field）。成员的 `containerName` 是直接声明它的类名或接口名。查询只匹配成员自身的名称。例如，查询 `size` 可以找到 `Box.size` 和 `Sized.size`，两项的名称都是 `size`。不同文件中的同名类分别保留其成员位置。导入、参数、局部变量、注释和字符串内容不参与匹配。

每次请求先检查打开的 `.cf` 缓冲区，再按下文的限制扫描所有当前根。即使磁盘文件不可读，也以打开的缓冲区为准。没有根时只查缓冲区。查询不跟随导入，也不加载 `-I` 指定的库。扫描不完整、条件分支选择失败或结果超限时，整次请求返回 `-32803`。

[符号索引](src/symbol_index.cf)按未打开文件保存全部声明的种类和字节位置，包含上次查询未匹配的声明。每次仍遍历当前根并读取源码。路径、内容摘要和构建配置一致时，服务器跳过词法分析和条件选择，按新查询词过滤并从当前文本计算 UTF-16 范围。增删根目录后，仍在范围内的文件可以继续复用。

所有文件共用独立的 256 KiB 序列化预算。放不下的文件仍会完整搜索，跳过缓存。查询成功并通过取消检查后，新索引取代旧索引，移除已删除、新打开或不再位于工作区的文件。打开的缓冲区始终直接扫描，关闭后下次查询读取当前磁盘版本。

## 引用与重命名

可从已打开文档或 `workspace/symbol` 返回的未打开 `.cf` 位置发起[引用查找](src/references.cf)、重命名预检查和重命名。未打开文件的 UTF-16 光标按本次搜索的工作区快照解析。入口文件缺失、被排除或位于所有根之外时，引用查找返回 `[]`，两种重命名请求返回 `null`。编辑器的未保存内容优先，关闭后下次请求读取磁盘。客户端负责应用编辑，服务器不写源码。

初始化时可通过 `workspaceFolders` 指定多个本地文件夹，此后可通过 `workspace/didChangeWorkspaceFolders` 通知增删根目录。服务器一次校验整批路径和 64 个根的总上限。无效或无变化的批次保留缓存。有效变更清空旧根的分析结果，已打开的文本和版本保持不变。请求位于任一根内时搜索全部根，重复或嵌套的目录只遍历一次。跨根导入沿用编译器的搜索顺序，按需传入 `-I`。工作区文件夹不会自动加入导入路径，外部 `-I` 也不会扩大索引范围。重命名要求声明已打开或被索引。

`workspaceFolders` 缺失或为 null 时使用 `rootUri`，后者缺失时使用工作目录。空数组、含有无效或非本地条目的列表、文件系统或盘符根目录、回退时显式指定的 null 根，以及所有根之外的请求，都只检查打开的文档。

每次请求建立[有界快照](src/workspace_index.cf)，复用当前构建配置的声明索引。返回工作区重命名结果前再次核对所有根的文件列表和内容。客户端应用无版本 `changes` 前仍需确认内容未变。

跳过符号链接、隐藏项、`target`、`build`、`dist` 和 `node_modules`。规范化后最多允许 64 个不同的根，每根深度上限为 12。所有根合计最多检查 16,384 条目录记录、1,024 个未打开的源文件和 16 MiB 源码。路径最长 4,096 字节，单文件最多 1 MiB。任一根遍历失败、无效 UTF-8、NUL 或超限均返回 `-32803`。排除的文件和未启用的 `when` 分支不产生磁盘编辑。

假设 `lib.cf` 定义了顶层函数 `value`，另一个已打开的文件中有以下代码。

```coffee
from lib import value as pick
import lib as m

def run() -> str:
    return f"{m.value()} {pick()}"
```

- 在 `pick` 或 `m.value` 的 `value` 上查找引用，会定位到同一声明。结果包括导入语句中的原名和别名，以及两处调用。
- 重命名 `value` 会修改声明、导入语句中的原名和 `m.value` 中的成员名。显式别名 `pick` 及其调用保持原样。
- 重命名 `pick` 只修改当前文件中的别名及其使用处。

这些操作要求顶层绑定唯一，支持通配导入，跳过被遮蔽的名称、注释和字符串中的普通文本。重命名模块别名 `m` 只修改当前文件的别名声明及其限定用法，保留模块路径与成员名。局部变量和实例成员不能作为目标。C 导出符号不能重命名。`newName` 不是合法的 Coffee 标识符时返回 `-32602`。扫描时发现名称冲突、无法验证重命名，或引用及编辑列表超出大小限制时返回 `-32803`。

## 请求取消

[取消通知](src/cancel.cf)适用于工作区符号查询、定义跳转、悬浮提示、补全、引用查找、重命名预检查和重命名。ID 的类型和值必须匹配（`1` 和 `"1"` 不同）。服务器预读消息时不会提前应用后续编辑。队列达到 128 条消息或正文累计达到 16 MiB 时暂停预读。先于请求发送的取消通知对该请求无效。文档同步通知和诊断不受取消影响。

[Linux](src/lsp_host.cf) 可以终止并回收正在分析的子进程。[Windows](windows/lsp_host.cf) 在进程内分析前后检查取消通知。请求可能在服务器读到取消通知之前完成。

## 实例成员

```coffee
class Widget:
    width: int

    def doubled(self) -> int:
        return self.width * 2

def measure(item: Widget) -> int:
    return item.width
```

将光标放在 `item.` 之后，即可看到字段 `width` 和方法 `doubled`。[补全](src/completion.cf)使用编辑器快照中的模块绑定、声明和接收者类型，支持显式类型、构造推断、导入别名、`self` 和继承。局部绑定可遮蔽模块。字段和实例方法的候选类型分别为 5 和 2。实例候选排除静态方法和 `__drop__`。普通字符串和注释中不提供候选，插值表达式内仍可补全。

接收者类型不明确、导入失败或无法可靠恢复语法时，成员补全可能返回空列表。部分模式绑定的候选尚不完整。定义跳转目前只支持顶层声明。

## 分析与局限

[协议层](src/wire.cf)限制帧头 8 KiB、正文 16 MiB。[前端](src/frontend.cf)串行分析。诊断检查语法、作用域、类型和所有权，不运行用户代码。如果没有任何错误能映射到当前文件，服务器会在文件开头提示检查失败。Linux 在无法复用分析结果时派生短生命周期的子进程。在 Windows 上，前端崩溃后需要重启服务。两个平台都使用编译器的[模块搜索](../driver/src/flat.cf)和[声明索引](../driver/src/module_scope.cf)。

[分析缓存](src/analysis_cache.cf)最多保留 32 份诊断（包括错误）、定义跳转、悬浮提示和补全结果。工作区符号查询、引用查找、重命名预检查和重命名均绕过这份缓存。每槽的回复、依赖记录和可选导入索引合计最多 256 KiB。键包含源码内容、路径、搜索顺序、请求类型和光标偏移。命中前重新检查未保存的文档、磁盘内容和先前未找到的候选路径。`-I` 指定 `.cfc` 文件时跳过缓存。

引用查找另有[逐文件索引](src/reference_index.cf)，最多保留 32 个目标，共享 256 KiB 的序列化预算，包含报告头、路径、位置和依赖记录。目标由声明文件、行号、名称、工作目录和构建选项确定。空间不足时淘汰最久未使用的目标。每次仍遍历工作区并读取源码。未打开的导入文件在内容、传递依赖、编辑器覆盖及先前缺失的路径均通过校验时，可跳过解析和绑定。声明文件和已打开文档每次重新检查，切换 `includeDeclaration` 仍能复用其他文件。超限记录、解析失败、库输入和规范化后发生变化的依赖路径会跳过存储。查询成功且通过取消检查后只替换当前目标的记录，其他目标在下次查询时逐文件校验。根目录集合变化时清空全部目标。重命名和预检查始终重新解析。

编辑正文时，若导入前缀与依赖未变，可复用[导入索引](src/import_index.cf)。名称绑定与检查会重新执行，导入变化时重新搜索。[回归测试](tests/test_analysis_cache.cf)对比冷、热结果，覆盖缺失路径、循环导入和传递依赖变化。

## 验证

[悬浮提示专测](tests/test_cflib_hover.cf)覆盖遮蔽、源码导入冲突、等长替换和损坏恢复，还会启动 stdio 服务核对能力声明、UTF-16 范围和空结果。将新构建的 `cflsp` 放入 PATH，或用 `CFLSP` 指定其绝对路径，在 `coffee/lsp` 下运行 `tea test --compiler "$(command -v coffee2)" -j 1 tests/test_cflib_hover.cf`。

在 Linux 上用当前源码构建 `coffee2`、`tea` 和 `cflsp` 后，从仓库根目录执行以下定向测试。

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$PWD/target" TMP="$PWD/target" TEMP="$PWD/target"
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 1 \
  tests/test_changes.cf tests/test_cancel.cf tests/test_cancel_worker.cf \
  tests/test_references.cf tests/test_workspace_index.cf tests/test_workspace_session.cf \
  tests/test_workspace_folders.cf tests/test_symbol_index.cf)
```

这八项测试覆盖[批量编辑](tests/test_changes.cf)、[取消与版本处理](tests/test_cancel.cf)、[Linux 子进程回收](tests/test_cancel_worker.cf)、[引用与重命名](tests/test_references.cf)、[工作区索引](tests/test_workspace_index.cf)、[单根会话](tests/test_workspace_session.cf)、[多根会话](tests/test_workspace_folders.cf)和[符号索引](tests/test_symbol_index.cf)。

符号索引测试对照冷、热查询结果，检查跨目录复用、等长改写、删除重建、缓冲区遮蔽、构建配置变化、扫描失败与超限回退。多根会话会核对同名类的字段和方法、接口方法签名、条件分支及 UTF-16 范围。取消测试还会复用已取消的请求 ID 再次查询成员。

另有[会话测试](tests/test_session.cf)对照直接启动与通过 Tea 启动的响应，以及[诊断](tests/test_diagnostics.cf)、[帧与坐标](tests/test_wire.cf)和[定义与遮蔽](tests/test_definition.cf)测试。

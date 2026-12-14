# Coffee 语言服务器 cflsp

[English](README.md) · 简体中文

在 Linux 上按[自举指南](../../docs/how-to/build-the-compiler.zh-CN.md)构建，确保 `tea` 和 `cflsp` 在编辑器的 PATH 里。服务器用 Coffee 编写，直接链接编译器前端。分析时无需额外的解释器、外部编译进程或临时源文件。

在 [Windows x86-64 工具包](../platform/windows/README.zh-CN.md)中，使用 `tea.exe lsp` 或 `cflsp.exe -I src`。支持盘符路径（例如 `file:///C:/demo/main.cf`），暂不支持 UNC 或以 `.cfc` 文件作为搜索根。[Windows 适配](windows/lsp_host.cf)在服务器进程内串行分析，前端进程崩溃需要重启服务。下文的进程隔离和测试命令适用于 Linux。

## 接入编辑器

为 `.cf` 配置一个使用标准输入输出的 LSP 客户端。项目的工作目录取 `coffee.toml` 所在目录。以下为客户端配置示意，具体字段名由编辑器决定。

```json
{
  "command": "tea",
  "args": ["lsp"],
  "transport": "stdio"
}
```

- `tea lsp` 在启动时解析项目，依次传入额外的 `-I`、项目搜索目录和依赖。用 `--test` 加入测试目录及依赖，`--locked` 要求磁盘清单与锁一致，`--server PATH` 指定服务器。更改项目依赖后重启服务。
- 对于没有项目清单的文件，可直接启动 `cflsp -I /path/to/library/std/src`。可重复使用 `-I`。Linux 工作目录和搜索参数沿用编译器的可打印 ASCII 限制。文档 URI 支持百分号编码的本地绝对路径，包括空格和中文。
- 标准输出专供 JSON-RPC，启动错误写到标准错误。进程等待客户端发送带 `Content-Length` 的帧，在终端直接键入一行 JSON 不会触发请求。[VS Code 语法包](../../editors/vscode/README.md)仅提供高亮，需要另外配置 LSP 客户端。

## 已支持

| 请求或通知 | 行为 |
|---|---|
| `initialize`、`shutdown`、`exit` | 声明 UTF-16 坐标、全文同步、定义跳转和补全。退出前应调用 shutdown。 |
| `textDocument/didOpen`、`didChange` | 对当前文档发布带版本的诊断。忽略过期版本，批量全文变更采用最后一份文本。 |
| `textDocument/didClose` | 清空诊断，删除内存副本。下次导入从磁盘读取。 |
| `textDocument/definition` | 跳转到本文件或直接导入的顶层声明，支持选择导入、通配、别名和插值中的引用。无法确定目标时返回 null。 |
| `textDocument/completion` | 按前缀补全局部变量、形参、顶层名称、选择导入、通配导入和别名。输入模块别名或实例与 `.` 触发成员补全，返回 UTF-16 `textEdit` 覆盖整个当前名称。 |

[协议层](src/wire.cf)限制头部 8 KiB、正文 16 MiB，按 UTF-16 码元换算位置。[前端](src/frontend.cf)在分析缓存未命中时派生一个短生命周期的 Linux 子进程，使用同一份已打开文档快照。驱动的 [Flat](../driver/src/flat.cf) 负责搜索模块，[声明索引](../driver/src/module_scope.cf)提供定义位置。诊断经过解析、作用域、类型和所有权检查，不运行用户代码。导入文件报错且无法映射时，在当前文件开头给出提示。

[分析缓存](src/analysis_cache.cf)跨请求保留至多 32 份结果，包括完整的错误诊断。每槽的回复、依赖记录与可选导入索引合计最多 256 KiB。键包含源码内容、路径、搜索顺序、请求类型和光标偏移。命中前重新检查未保存的文档、磁盘内容和先前未找到的候选路径。`-I` 指定 `.cfc` 文件时跳过缓存。

编辑正文时，若导入前缀与依赖未变，可复用[导入索引](src/import_index.cf)。名称绑定与检查会重新执行，导入变化时重新搜索。[回归测试](tests/test_analysis_cache.cf)对比冷、热结果，覆盖缺失路径、循环导入和传递依赖变化。

[补全](src/completion.cf)利用编辑器快照中的导入关系与声明索引，未保存的依赖也可参与。局部同名绑定会遮蔽模块。普通字符串和注释中不提供候选，插值表达式内仍可补全。复杂模式绑定的候选尚不完整。

实例补全用编译器的声明环境及类型检查分析接收者。支持显式类型、构造推断、`self`、继承和导入别名，字段与实例方法分别使用 LSP 类型 5 和 2。静态方法和 `__drop__` 不作为实例候选。接收者无法确定、导入失败或语法错误影响解析时可返回空列表。

当前串行处理请求。打开、修改或关闭文档会重检直接或间接导入它的其他已打开文档。每份文档只重检一次。分析时记录实际查找的路径，包括未找到的候选项，因此打开缺失模块或关闭遮蔽磁盘文件的缓冲区也能更新诊断。外部程序单独改写磁盘文件不会触发此流程。尚未实现增量范围编辑、全项目后台重检、取消请求、普通实例成员导航。对残缺语法或复杂遮蔽的定位仍有局限。

## 验证

在仓库根目录执行，使用上面构建的工具目录。

```bash
W="$PWD/target/coffee-seed"
export PATH="$W:$PATH" TMPDIR="$W" TMP="$W" TEMP="$W"
(cd coffee/lsp && tea test --compiler "$W/coffee2" -j 2)
```

[会话测试](tests/test_session.cf)对照直接启动与按项目启动的响应，覆盖中文路径、表情字符、未保存的导入、关闭后回退磁盘以及锁失效。[诊断测试](tests/test_diagnostics.cf)检查协议错误恢复和三类编译错误。其他用例覆盖[帧与坐标](tests/test_wire.cf)和[定义与遮蔽](tests/test_definition.cf)。

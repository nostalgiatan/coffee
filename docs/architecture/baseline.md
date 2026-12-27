# 现状追踪：从源码到清理路径

[目录](README.md) · [下一篇：目标数据流](dataflow.md)

在 `dc27ead` 的常规原生构建中，可以沿函数名追踪源码从读入到生成清理路径的过程。文中的编号取自这次编译，后续版本可能重新编号。独立副本的差异见[路线表](roadmap.md)。

## 一个足够暴露问题的函数

[标准库配置示例](../../library/std/examples/config.cf)同时用到了跨模块名称、泛型特化、资源析构、错误传播和函数级恢复。

```coffee
def load_config(path: str) -> Config raises Error:
    file = File.open(path)?
    text = file.read()?
    return Json.parse<Config>(text)?
```

编译器需要确定 `File` 来自哪个模块、如何解码 `Config` 的字段，以及每个可能失败的位置有哪些资源已经归当前函数所有。

### 名字和语法何时确定

| 进入点 | 当前读写 | 可省掉的工作 |
|---|---|---|
| [Flat.flatten_with_scope、include_unit](../../coffee/driver/src/flat.cf) | 解析导入路径，记录源文件、行映射、导入边及展开文本 | 把单文件导入索引留给后续模块查找，记录搜索中落空的候选路径 |
| [ModuleScope.resolve](../../coffee/driver/src/module_scope.cf) | 对展开文本做词法分析，隐式加入标准库后可能再扫描，按绑定重写名字 | 保留绑定到声明的对应关系。内容改变后禁止继续沿用旧字节偏移 |
| [驱动 main](../../coffee/driver/src/main.cf) | 调用 [parse_bytes_flat](../../coffee/parser/src/parser.cf)，[嵌套类重命名](../../coffee/driver/src/nested.cf)或 [expand_json_calls](../../coffee/driver/src/json_decode.cf) 改写后分别重解析 | 保留原始位置，局部更新调用与名字，只解析新增声明 |
| [build_txt、build_bytes、prepare](../../coffee/ir/src/drive.cf) | 再复制文本，`prints_numbers` 扫描格式化需求，必要时追加运行时，`prepare` 再从字节解析 | 驱动把已解析的树交给已有的 `prepare_ast`，补齐类提升和运行时注入 |
| IR 模块输出（[现行运行时库入口](../../coffee/ir/src/cflib_emit.cf)） | 另行处理用户函数与运行时重名、数值格式化、最小运行时和变量映射 | 共享源程序的解析结果，单独处理模块所需的运行时和映射 |

`--emit-flat` 的实际片段展示了重写。原调用的实参和 `?` 保留下来，生成的函数按字段读取。

```coffee
    return __cf_json_4_parse_Config(text)?

def __cf_json_4_parse_Config(text: str) -> Config raises Error:
    let v0 = __cfm4_json_field_str(&text, "host")?
    let v1 = __cfm4_json_field_int(&text, "port")?
    return Config(host=take v0, port=v1)
```

这里做一次小实验就能看出接口依赖。只改 `port` 的类型，即使 `load_config` 原文没变，生成函数选择的读取器也可能改变。缓存必须包含目标类布局、实际绑定的 JSON 模块和生成规则。以后可以把文本输出保留给 `--emit-flat`，普通编译按符号引用生成的函数。

### 哪些分析已经算过

[prepare_ast](../../coffee/ir/src/drive.cf) 先登记 C 声明和模块，再做[作用域检查](../../coffee/sema/src/sema.cf)、[类型声明](../../coffee/types/src/declare.cf)、[函数类型检查](../../coffee/types/src/typer.cf)与[所有权分析](../../coffee/own/src/own.cf)。现有代码的关键边界如下，省略了诊断打印。

```coffee
    let ty = check_types(t, g, &mut a, m)
    let fl = check_own(t, g, &a, &ty)
    # 省略根据各阶段诊断设置 ok 的过程
    return Prep(a=a, ty=ty, ok=ok)
```

`Flow` 产生了 `moved_at` 和 `exit_of`，但 `Prep` 只保存树、类型检查器和成功标志。类型表和符号表由调用方持有。[Lower.consume、drop_scope、route_error](../../coffee/ir/src/lower.cf) 仍根据类型、局部变量持有标志、临时值及作用域生成清理指令。

这是最值得实验的数据交接点。先导出每个函数的移动位置、退出边和已构造资源，对照实际生成的清理。仅凭一个节点上的移动标志无法描述分支汇合后的部分初始化状态。长时间保留整个 `Flow` 还会留住求解工作区。

### IR 必须保留的效果

下表依据本次 `--emit-ir` 中的 `load_config`。只看本函数持有的资源，解码器内部构造到一半的字段由解码器自己清理。

| 路径 | 本函数要完成的动作 | 本次 IR 观察 |
|---|---|---|
| 打开失败 | 转交错误，不能析构尚未取得的文件 | `bb1` 写错误槽后返回 |
| 读取失败 | 释放文件，再转交错误 | `bb3` 有 `drop %57` |
| 解析失败 | 清理文本和文件，把错误交给调用方 | 文本非空时经 `bb7` 释放，`bb8` 释放文件并写错误槽 |
| 解析成功 | 清理文本和文件，返回仍然有效的配置 | 文本非空时经 `bb9` 释放，`bb10` 释放文件并返回 `%25` |

`get_config` 的 `@catch(fallback)` 在传播到该层后恢复。生成结果必须保持释放次数、顺序、错误类型和可观察输出。不要把块号、寄存器编号或生成名称作为测试契约。

## 在本机复现

先[构建工具](../how-to/build-the-compiler.md)。从仓库根目录在 Bash 中运行，使用独立目录，避免改动自己的配置文件。

```bash
set -eu
W="$PWD/target/coffee-seed"
src="$PWD/library/std/examples/config.cf"
lib="$PWD/library"
D=$(mktemp -d "$W/architecture.XXXXXX")
export TMPDIR="$D" TMP="$D" TEMP="$D"
cd "$D"
"$W/coffee2" "$src" -I "$lib" --emit-flat -j 1 -o config.flat
"$W/coffee2" "$src" -I "$lib" -j 1 --verify --emit-ir -o config > config.ir
grep -n 'parse_Config' config.flat
sed -n '/^def load_config(/,/^def fallback(/p' config.ir
printf '%s\n' '{"host":"coffee","port":4096}' > config.json
./config
printf '%s\n' '{}' > config.json
./config
for run in 1 2; do
    "$W/coffee2" "$src" -I "$lib" --incremental cache --time -j 1 -o inc
done
./inc
```

2026-12-13 在 Linux x86-64 上，合法输入输出 `coffee:4096`。缺失字段时先报告 `JSON missing field 'host'`，再输出 `localhost:8080`。第一次增量编译生成 12 个单元，第二次复用全部 12 个，仍打印展开、改名、解析、哈希、依赖键和链接耗时。增量产物也走到了同一恢复路径。

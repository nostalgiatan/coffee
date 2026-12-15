<a id="coffee-编译器架构演进"></a>

# Coffee compiler architecture roadmap

English · [简体中文](README.zh-CN.md) · [Coffee](../../README.md) · [Documentation](../README.md)

**Parse each source file once, share analysis results across stages and run
independent tasks in parallel.** When inputs are unchanged, the shortest build
path is to validate and reuse the existing output.

This directory records proposed changes, their rationale and the evidence for
keeping them. The first analysis used `dc27ead` on 2026-12-13. For the compiler
as it works today, see the [architecture overview](../explanation/architecture.md),
[pipeline reference](../reference/pipeline.md) and [project status](../explanation/status.md).

The first seven workstreams have been integrated. The [roadmap](roadmap.md)
tracks subsequent changes. The [performance report](performance-paths.md)
separates source edits, source-free replay and full-link fallbacks.

- The compiler reuses analysis results that identify where returned borrows originate and which values have their addresses taken.
- Incremental builds can skip eligible long function bodies in unchanged files and reuse the layout of a previous static link.
- Type checking and lowering share a function declaration index. Ownership analysis follows graph construction order. Five loop transformations share the same logic for identifying back edges.
- The experiment with direct SSA generation for a subset of integer operations is on hold.

<a id="从一个问题开始"></a>

The [optimizer study](optimizer.md) follows one function through the
passes, documents twenty experiments and explains when cached facts expire.

## Where to start

| Question | Suggested reading |
| --- | --- |
| How should the compiler reuse work across edits? | [Linux build sessions, module-local bindings and IR scheduling](compilation-sessions.md) |
| Can the compiler rebuild itself from binary modules? | [Modular bootstrap and source-free linking](modular-bootstrap.md) |
| How do I distribute a binary library? | [`.cflib` format, consumers and ABI experiment](cflib.md) |
| Can I ship just one backend? | [Linux compiler profiles](../reference/profiles.md) |
| Why did the compiler parse a configuration example more than once? | [Follow `load_config` from source to error exits](baseline.md) |
| Which tasks can share a scan or run in parallel? | [Data flow, dependencies and scheduling](dataflow.md) |
| How does information about moves and borrows reach the IR? | [Control flow and resource cleanup](ownership.md) |
| Can the parser emit typed SSA directly? | [Experiments with shorter AST lifetimes](short-ast.md) |
| How do I build, test and rebuild offline from an empty directory? | [Tea project workflow](../reference/tea.md#新项目) · [What was tested](validation.md#离线开发工具链2026-12-13) |
| How can the editor read unsaved modules? | [Native language server](../../coffee/lsp/README.md) · [Offline updates and cross-architecture tests](validation.md#原生语言服务器与离线包2026-12-13) |
| How will the standalone JIT, bindings and developer tools ship? | [Phase 2 JIT and phase 3 ecosystem](jit-ecosystem.md) |
| Which of the seven workstreams can proceed together, and which should merge first? | [Roadmap, decisions and handoffs](roadmap.md) |
| What code do the new CPU targets share, and what can they run? | [Three experimental backends and their test coverage](targets.md) |
| How do we check speed, correctness and cache reuse? | [Validation methods and results](validation.md) |

<a id="目标数据流"></a>

## Proposed data flow

Each arrow points from a prerequisite to its consumer. Start with the two
shortcuts near the top. A build can reuse the final output or skip code
generation for a valid object.

```mermaid
flowchart TD
    A["Build request and ordered search paths"] --> B{"Do inputs, build settings and output match?"}
    B -->|Yes| Z["Reuse final output"]
    B -->|No| C["Parse changed files and reuse unchanged module records"]
    C --> D["Import graph, declarations and interfaces"]
    C --> E["Source locations and diagnostic index"]
    D --> F{"Has the function or any dependency changed?"}
    F -->|No| G["Reuse object file"]
    F -->|Yes| H["Name binding, types and control flow"]
    H --> I["Reference origins, moves and error exits"]
    H --> J["Draft local SSA"]
    I --> K["Insert cleanup on each path and verify"]
    J --> K
    E --> K
    K --> L["Optimize and freeze portable IR"]
    L --> M["Target-specific transformations and machine code"]
    L --> N["CFL2 and debug maps"]
    G --> O["Link in deterministic order"]
    M --> O
    N --> P["Load into the JIT"]
```

A normal build can skip CFL2 generation. The compiler tracks the origins of
returned borrows per function or method and caches object files per source
file. It can reuse an object only if all functions in that object and all
other dependencies are still valid.

<a id="推进约定"></a>

## Working on the roadmap

1. Choose an item on the [roadmap](roadmap.md). Identify the repeated work to remove, the upstream results you need and the files you expect to change. Agree on a merge order for shared files.
2. Instrument real programs first. Record the baseline, counterexamples and stopping criteria in the [validation record](validation.md). Compare identical inputs and keep metrics that explain the difference.
3. Update mainline status only after the integrated build passes the relevant checks. Update the affected references, READMEs, tests and architecture notes together. For bootstrap changes, update and verify the seeds.
4. When the plan changes, add the evidence, the earlier conclusion and the new decision to the [decision log](roadmap.md#决策记录). Keep the environment and scope of earlier experiments on record.

**Three priorities can proceed in parallel.**

- **Application testing.** The [C, Rust and Python hosts](../../coffee/jit/bindings/README.md) passed the same embedding examples. See the [JIT and ecosystem roadmap](jit-ecosystem.md) for applications and bindings.
- **Concurrency performance.** The [validation record](validation.md) covers performance and resource cleanup for [concurrent calls on one instance, threaded batches and fault isolation](dataflow.md#嵌入式-jit-的并发边界).
- **Incremental front end.** Even when the static linker reuses object digests, a single edit still requires source expansion and scope reconstruction. In a separate [comparison using identical inputs](../explanation/performance.md), IR optimization took about 450 ms in a full build.

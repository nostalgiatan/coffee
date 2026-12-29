<a id="coffee-文档"></a>

# Coffee documentation

English · [简体中文](README.zh-CN.md) · [Coffee](../README.md)

Coffee uses indentation for blocks and checks types before execution.
You can call C from Coffee and export Coffee functions to C.

The [compiler](../coffee/) is written in Coffee. It generates code for
x86-64, AArch64 and RV64, plus [three experimental Linux targets](architecture/targets.md).
You can link with Coffee's own linker or with `cc`. The JIT also offers
a sandbox. The [original Rust compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38) is archived.

The [Diátaxis](https://diataxis.fr) sections separate tutorials, how-to guides,
references and design notes. All six how-to guides are available in English
and Simplified Chinese. Some backend notes and historical reports are in Chinese only.

<a id="教程"></a>

## Tutorials

- [Write, compile and run your first program](tutorials/first-program.md)
- [Explore ownership, JSON, typed errors and the embeddable JIT](../GUIDE.md)

<a id="操作指南"></a>

## How-to guides

- [Choose and verify a Linux, macOS or Windows SDK](../GUIDE.md#download-and-verify)
- [Run the macOS tools and embed trusted JIT modules](../coffee/platform/macos/sdk/README.md)
- [Bootstrap the compiler](how-to/build-the-compiler.md)
- [Set local version constraints and create offline archives](reference/tea.md#版本与离线更新)
- [Configure the Coffee language server](../coffee/lsp/README.md)
- [Filter streaming JSONL with cfquery](../apps/cfquery/README.md)
- [Run a local HTTP service with cfserver](../apps/cfserver/README.md)
- [Use the compiler, Tea, LSP, JIT and embedding examples on Windows x86-64](../coffee/platform/windows/README.md)
- [Link a Coffee DLL or static library into a Windows host](../coffee/ir/tools/winembed/README.md)
- [Link a C library](how-to/link-a-c-library.md)
- [Process large files and JSONL input one line at a time](../library/std/README.md#流式逐行读取)
- [Generate machine code](how-to/emit-machine-code.md)
- [Run tests](how-to/run-the-tests.md)
- [Profile native and JIT programs](how-to/find-hot-spots.md)
- [Add a test](how-to/add-a-test.md)

<a id="参考"></a>

## Reference

- [v0.13.0 release notes and upgrade instructions](releases/v0.13.0.md)
- [dev3 platform checks and performance](reference/dev3-platform.md)
- [CFL2 profiles, target names and validation](reference/ir-object.md) · [JSON inventory](reference/ir-object.md#read-a-machine-readable-inventory)
- [Managed JIT, runtime v2 migration and first-call costs (0.13 development)](reference/managed-runtime.md)
- [Short-lived contexts and direct FFI calls against v0.13.0](reference/managed-runtime.md#short-lived-contexts-and-direct-calls)
- [Command-line options](reference/cli.md)
- [Compiler pipeline](reference/pipeline.md)
- [Intermediate representation (IR)](reference/ir.md)
- [x86-64 backend](reference/x86-backend.md)
- [AArch64 backend](reference/aarch64-backend.md)
- [Windows target](reference/windows-backend.md)
- [RISC-V 64-bit backend](reference/riscv64-backend.md)
- [New Tea projects](reference/tea.md#新项目) · [Dependency locks](reference/tea.md#tea-lock) · [Checking and formatting](reference/tea.md#tea-check-与-tea-fmt) · [Offline standard library installation](reference/tea-std-install.md) · [Local C static libraries](../coffee/tea/NATIVE_DEPS.md)
- [cfprof sampling options and counting rules](reference/cfprof.md)
- [Relocatable objects for experimental targets](architecture/scalar-objects.md)
- [Current syntax and differences from the first compiler](../SYNTAX.md)
- [Type storage table](../coffee/types/STORAGE.md)
- [Ownership rules](../coffee/own/RULES.md)

<a id="说明"></a>

## Explanation

- [Compiler architecture and compilation stages](explanation/architecture.md)
- [Compiler architecture roadmap](architecture/README.md) explains data flow, where work can run in parallel and what happened when the compiler freed syntax trees earlier.
- [Compiler size, build times and native benchmarks](explanation/performance.md)
- [Bootstrap fixed points and retirement of the Rust compiler](explanation/stage0.md)
- [How the compiler implements ownership and cleanup](explanation/ownership-and-drop.md)
- [IR design](explanation/ir-design.md)
- [Machine code backend trade-offs](explanation/backend-choices.md)
- [Project status, known issues and limitations](explanation/status.md)

<a id="存档"></a>

## Archives

Use the [build guide](how-to/build-the-compiler.md), [test guide](how-to/run-the-tests.md)
and [syntax reference](../SYNTAX.md) for this checkout. Git history preserves
the [early plans](https://github.com/nostalgiatan/coffee/tree/0b888a57f230a9f639a94f7155e855bb46ba3d5d/docs/superpowers) and [Rust 0.3.9 documentation](https://github.com/nostalgiatan/coffee/tree/0b888a57f230a9f639a94f7155e855bb46ba3d5d/docs/legacy-rust)
with the paths and measurements used at the time.

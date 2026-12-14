<a id="coffee-文档"></a>

# Coffee documentation

English · [简体中文](README.zh-CN.md) · [Coffee](../README.md)

Coffee is a statically typed language with Python-style indentation. Coffee
programs can call C functions and export functions to C.

The [self-hosted compiler](../coffee/) targets x86-64, AArch64 and RV64.
It also supports [three experimental Linux targets](architecture/targets.md).
The toolchain includes a linker and a JIT with an optional sandbox. The driver
can also use `cc` for linking. See [the last Rust compiler](https://github.com/nostalgiatan/coffee/tree/d131e6e68b458fccc5b2edc815e11f6d8ccdac38) for the original implementation.

The documentation follows [Diátaxis](https://diataxis.fr). All six how-to guides
have English and Simplified Chinese editions. Some backend references and
historical reports remain in Chinese.

<a id="教程"></a>

## Tutorials

Start here to learn the language by running a small program.

- [Write, compile and run your first program](tutorials/first-program.md)
- [Explore ownership, JSON, typed errors and the embeddable JIT](../GUIDE.md)

<a id="操作指南"></a>

## How-to guides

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
- [Compiler architecture roadmap](architecture/README.md) covers a source walkthrough, the proposed data flow, opportunities for parallel work, experiments with shorter AST lifetimes and validation results.
- [Compiler size, build times and native benchmarks](explanation/performance.md)
- [Bootstrap fixed points and retirement of the Rust compiler](explanation/stage0.md)
- [How the compiler implements ownership and cleanup](explanation/ownership-and-drop.md)
- [IR design](explanation/ir-design.md)
- [Machine code backend trade-offs](explanation/backend-choices.md)
- [Project status, known issues and limitations](explanation/status.md)

<a id="存档"></a>

## Archives

Historical designs, experiments and validation reports retain the commands,
measurements and paths used at the time. Temporary build directories have been
removed. For current instructions, see the [build guide](how-to/build-the-compiler.md),
[test guide](how-to/run-the-tests.md) and [syntax reference](../SYNTAX.md).

- [Design notes and plans by date](superpowers)
- [Rust compiler documentation through version 0.3.9](legacy-rust/README.md)

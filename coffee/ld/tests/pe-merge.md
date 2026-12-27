# Native COFF merge benchmark

Put the seed compiler on PATH and run the benchmark from the source root.
Give each build a separate scratch directory on disk. To measure the
baseline, build the same benchmark source with the original linker.

```bash
mkdir -p work/new
coffee2 coffee/ld/tests/bench/pe_merge.cf -I coffee/driver/src -I coffee/ir/src \
    -I coffee/ld/src -I coffee/lexer/src -j 1 --verify -o work/new/run
(cd work/new && /usr/bin/time -f '%e %M' ./run)
cmp work/base/merge-34404.exe work/new/merge-34404.exe
cmp work/base/merge-43620.exe work/new/merge-43620.exe
```

Each process generates 192 Coffee COFF objects per architecture with
6,144 reachable functions, cyclic references, global data and a shared
CRT import. It performs 20 complete in-memory links per target, checks
the machine and writable section size, compares each repeat against
the first image and writes the two images. The images contain cyclic calls for
relocation tests. Do not run them as applications.

On Linux x86-64, three runs per version gave the following process medians.
The measurement includes object generation, both targets, comparisons and
file output. It is a local observation, not a performance threshold.

| Version | Elapsed seconds | Peak RSS in KiB |
| --- | ---: | ---: |
| bbc4411 | 1.15 | 27052 |
| Span lookup and per-object reachability | 0.83 | 25868 |

Both comparisons matched exactly. AMD64 merged 2,049,176 bytes into
348,672 bytes. ARM64 merged 2,086,040 bytes into 250,368 bytes.

## Image buffer sizing against 1e07f45

The linker grows a section destination at most once per copied span.
After writing the section table it uses the final padded file offset to
size the output buffer before appending section payloads. The benchmark
prints the retained capacity in Coffee integer slots. Each slot holds one
PE byte. The capacity count gives the number of reserved slots. It does not
measure resident memory.

| Target | Baseline slots | New slots | File bytes |
| --- | ---: | ---: | ---: |
| AMD64 | 592034 | 348672 | 348672 |
| ARM64 | 395456 | 250368 | 250368 |

Both images matched the baseline byte for byte. Across three local runs
per build, median elapsed time went from 0.84 to 0.76 seconds. Median
peak RSS was similar at 26460 and 26324 KiB. This measures repeated
linking of in-memory objects, including the setup and checks above.
It does not measure driver cache lookup or Windows execution.

[test_pe_relayout.cf](test_pe_relayout.cf) checks exact capacity alongside
golden image fingerprints for two provider layouts. It moves both the
constant pool and writable global by a page, then restores the provider
and compares against the original image.

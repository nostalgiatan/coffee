# Native COFF merge benchmark

Run from the source root with the seed compiler on PATH and temporary
directories on disk. Use a separate scratch directory for each build.
For the baseline, use the same benchmark source with the original linker.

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
the first image and writes the two images. These are relocation fixtures
with cyclic calls. Do not run the images as applications.

On Linux x86-64, three runs per version gave the following process medians.
The measurement includes object generation, both targets, comparisons and
file output. It is a local observation, not a performance threshold.

| Version | Elapsed seconds | Peak RSS in KiB |
| --- | ---: | ---: |
| bbc4411 | 1.15 | 27052 |
| Span lookup and per-object reachability | 0.83 | 25868 |

Both comparisons matched exactly. AMD64 merged 2,049,176 bytes into
348,672 bytes. ARM64 merged 2,086,040 bytes into 250,368 bytes.

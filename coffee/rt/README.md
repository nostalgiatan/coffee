# Static runtime

## Allocation

[The Coffee runtime](src/min.cf) supplies the single-threaded heap in
statically linked Linux programs, including the self-hosted compiler.
The 16-byte header preserves 16-byte alignment. For requests up to
262128 bytes, the allocator picks the smallest power of two that fits
both payload and header, with a minimum of 32 bytes. It looks up the
class in a 256-byte bit-length table on the state page, avoiding a list
search.

| Size including header, rounded for cached blocks | Ownership and release |
| --- | --- |
| 32 B through 8 KiB | A 64 KiB slab contains one class. Only non-full slabs are linked. Keep an empty slab only when it is the sole available slab in its class. |
| 16 through 256 KiB | Each block has its own mapping. Cache at most 14 blocks and 512 KiB per class, whichever fills first. Unmap excess blocks. |
| Above 256 KiB | Map the exact request plus header. The first word stores the negative length. Unmap immediately on free. Linux rounds both calls to page boundaries. |

The first word of a cached block is its slab address or a class number
from 9 to 13 for an independent mapping. The second word links freed
blocks. Each slab tracks its live count, local free list and untouched
tail. Freeing the first block of a full slab puts it back on its class list. The incoming
link and next pointer allow constant-time removal even from the middle
of the list. Save both before unmapping and update only the neighbors
on success. No other slab holds pointers to the released blocks.
Only new anonymous pages and untouched slots can skip clearing in
`calloc`. A recycled block is cleared for the entire requested product.

With successful Linux unmaps and 4 KiB pages, empty caches hold at most
9 × 64 KiB plus 2208 KiB in 42 independent mappings, plus one state page.
Live objects can pin partial slabs. The bound excludes them. Linux uses
`munmap` number 11 on x86-64 and 215 on AArch64 and RV64. When a sandbox
rejects unmapping, cached-size blocks stay reusable and the cache bound
does not apply. Direct large mappings still require working `munmap`.
Generated code assumes successful allocation. A failed kernel mapping
still faults on initialization, including at the JIT heap quota.

## Static memory copies

The bundled `memcpy` advances two pointers per 32-byte group, then uses
one offset for up to three words. Some callers overlap the ranges. Preserve
the forward order, including all four loads before the first store in each
group and the final word ending at the requested length. For fewer than
eight bytes, copy individual bytes forward. Use `memmove` when the entire
source must behave as a snapshot.

[Copy checks](tests/test_memcpy.cf) compare the complete buffer and return
address against a byte model for lengths 0 through 105. Both shift directions,
equal pointers, unaligned starts and disjoint ranges are covered. A right
shift by one byte catches a store moved ahead of the other loads.

## Build and checks

The compiler building a binary supplies its runtime. Run `sh coffee/rt/gen.sh`
from the repository root to regenerate [the embedded source](../ir/src/minrt.cf).
This also generates the formatting runtime. To update only the heap source,
stage the generator and its inputs under a scratch directory with sibling
`rt/src` and `ir/src` directories, then copy back only `minrt.cf`. Build two compiler
generations before profiling the new allocator in the compiler process.
Rebuild modules together because the internal block headers changed.

With `C` set to the absolute path of the rebuilt compiler, run from the
repository root on Linux with procfs mounted.

```sh
(cd coffee/rt && tea test -j 1 --compiler "$C" tests/test_memcpy.cf tests/test_heap.cf \
  tests/test_heap_blocks.cf tests/test_heap_reclaim.cf tests/test_heap_reuse.cf)
"$C" coffee/rt/tools/bench_heap.cf -I coffee/lexer/src --static -O1 -j 1 -o "$TMPDIR/bench_heap"
"$TMPDIR/bench_heap"
```

- [Buffer checks](tests/test_heap.cf) exercise partial pages, growth and a live neighbor.
- [Block checks](tests/test_heap_blocks.cf) cover alignment, zero and overflow requests, dirty reuse at every boundary and 65,536 deterministic replacements with live canaries.
- [Reclamation](tests/test_heap_reclaim.cf) checks mapped size during execution, a pinned survivor and three sweeps of 8 MiB per class. The warm footprint must stay bounded. RSS is reported separately.
- [Reuse](tests/test_heap_reuse.cf) also runs as CFL2 with `cfjit --sandbox --mem=2` to exercise rejected unmaps.
- [Timing](tools/bench_heap.cf) measures 8 million small pairs and 4 million replacements with 256 slots on the monotonic clock. Compare identical inputs and report reclamation time separately.

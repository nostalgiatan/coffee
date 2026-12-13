# Static runtime allocation

[The Coffee runtime](src/min.cf) implements the heap used by statically
linked Linux programs, including the self-hosted compiler.

Blocks up to 256 KiB including the 16-byte header use power-of-two free
lists. Blocks up to 64 KiB come from 1 MiB chunks. Larger cached blocks
have their own mappings. A nonnegative first header word is the size
class. Reused blocks must be cleared by `calloc`.

Above 256 KiB the runtime maps the requested size including the header.
The negative length in the header marks the mapping for `munmap` on
`free`. A new anonymous mapping is already zero-filled. Linux rounds
the mapping and unmapping lengths to page boundaries. x86-64 uses
system call 11 and AArch64 and RV64 use 215.

Run `sh coffee/rt/gen.sh` at the repository root after changing the
runtime to refresh [the embedded source](../ir/src/minrt.cf).
The compiler building a binary supplies that binary's runtime. When
starting from an older compiler, build two generations before measuring
the new allocator in the compiler process.

[Heap tests](tests/test_heap.cf) cover the cache boundary, partial pages,
zero initialization, a live neighboring allocation and buffer growth.

# Direct PE constant and global emission

The linker records aligned offsets and lengths for constant and writable
sections during layout. Relocation needs these addresses but does not
modify the payloads. After fixing code, the linker copies each placed
pool from its original COFF object directly into the final image. This
avoids two intermediate merged buffers. The aligned main pointer still
terminates the constant section. An empty writable section gets one byte.

[test_pe_pools.cf](test_pe_pools.cf) checks initialized bytes and alignment
gaps in two objects and compares native linking with a portable client
whose selected provider is surrounded by two empty inputs.

Run [pe_pools.cf](bench/pe_pools.cf) using the [merge benchmark](pe-merge.md)
commands with source stem `pe_pools` and output prefix `pools-`. Run the
same source against both linkers. These synthetic images are for byte
comparison only. Each process generates 64 live objects with non-aligned
constant and writable sections per architecture, checks both ends of each
span and its padding, and performs six links per architecture.

Three local process medians, including generation, verification and output:

| Workload | a0160e8 seconds | Direct seconds | a0160e8 peak KiB | Direct peak KiB |
| --- | ---: | ---: | ---: | ---: |
| Large pools | 0.74 | 0.26 | 66628 | 49664 |
| Function-heavy merge | 0.84 | 0.84 | 25976 | 25924 |

All four AMD64 and ARM64 files matched the original linker byte for byte.
The memory benefit depends on the size of the payloads. Future support
for relocations inside data must also patch the emitted bytes.

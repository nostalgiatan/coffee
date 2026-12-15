# Private literal relocation and native text sizing

Coffee COFF uses symbol zero for each object's private constant pool.
The patch loop resolves that symbol on first use and reuses its validated
RVA within the same object. Instruction addends remain independent.
[test_pe_literals.cf](test_pe_literals.cf) checks two addresses on opposite
sides of a page boundary with a nonzero section symbol value. It compares
single-client and native links and rejects an ARM64 branch after a cache hit.

Native tracing also totals the aligned sizes of reachable functions.
After import stubs have been selected, that total and the aligned stub
prefix give a capacity estimate with at most 15 bytes of final padding.
The exact layout and its range checks still run in original object order.

Run [pe_literals.cf](bench/pe_literals.cf) using the instructions for
[pe_merge.cf](pe-merge.md), replacing the source stem with pe_literals
and output prefix with literals-. Each process links 64 modules ten times
on each target. Each module takes 1,024 private addresses with varying
addends. ARM64 uses two relocations per address. The resulting images
are comparison fixtures only.

| Three-run process medians | ed1addd | Candidate |
| --- | ---: | ---: |
| Literal workload seconds | 0.37 | 0.30 |
| Literal workload peak KiB | 27904 | 27664 |
| Merge workload seconds | 0.79 | 0.73 |
| Merge workload peak KiB | 26100 | 25252 |

Both AMD64 and ARM64 outputs matched byte for byte in both benchmarks.
Local times include object generation, linking, checking and file output.
They do not measure driver startup or module compilation.

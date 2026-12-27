# Deferred COFF references

The native PE linker checks every external name, common symbol and
definition at index time. For each validated but undefined symbol, the
linker stores the negative name length in the unit's existing lookup table. The first reachable
relocation resolves it against all definitions and previously selected
imports. Later relocations reuse the slot. Conflicting strong definitions
still cause a link error even if neither provider is reachable.

Run [pe_sparse.cf](bench/pe_sparse.cf) with the same instructions as
[pe_merge.cf](pe-merge.md), replacing the source name and the output
prefix `merge-` with `sparse-`. Use both harnesses against the same
linker versions. The sparse benchmark links a chain of 64 objects for
each architecture. Each object also contains an unreachable client of
512 distinct external functions. Ten links per architecture must match
the image without those clients byte for byte. Only use these fixtures
for linking and comparison.

Three local runs per version yielded these process medians. Measurements
include COFF generation, both architectures, output checking and writing.

| Workload | a3a633c seconds | Deferred seconds | a3a633c peak KiB | Deferred peak KiB |
| --- | ---: | ---: | ---: | ---: |
| Sparse | 0.63 | 0.17 | 27420 | 17152 |
| Dense merge | 0.75 | 0.79 | 26344 | 26180 |

The dense workload pays for rereading the symbol location on first use.
The observed benefit depends on how many references are unreachable.

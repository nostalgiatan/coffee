# Reachability in native multi-object PE links

Put the seed tools on PATH and choose a disk location for temporary
directories. Run the test from the repository root.

```bash
(cd coffee/ld && tea test --compiler "$(command -v coffee2)" -j 1 tests/test_pe_prune.cf)
```

The test builds AMD64 and ARM64 COFF inputs with Coffee's writer and links
them in memory. A reachable reference to a global keeps its provider even
if none of that provider's functions are reachable. Taking a function address also keeps
its transitive dependencies. The test decodes both addresses in the PE.

Inserting an unreachable object with a large constant pool and writable
data must leave the image byte-for-byte unchanged. All inputs still undergo
indexing, so duplicate strong definitions fail even in unused objects.
The expected negative cases print diagnostics for `missing_dependency` and
`unused_fn` on each target. Both status values should be zero.

This is whole-object pruning for data. Live objects retain their complete
constant pools and writable sections. The native reader rejects non-code
relocations, so no further traversal through data is required.

# Linux shared library diagnostics and lookup

From the repository root, run
`bash coffee/ld/tests/shared_panic/run.sh work/coffee2 work/prices`
with a rebuilt compiler and a fresh directory.

A pricing library exports a checked division and 24 fixed pack sizes.
The linker uses the host's `write` for Coffee's panic diagnostic. Like
`exit`, this import is resolved by name, so an explicit call to libc
`write` is also supported. A panic terminates the host process.

The test walks the SysV hash chains in all three Linux images and checks
that all 25 definitions occur exactly once, neither import occurs in a
chain, and both imports have relocations. The longest chain must be less
than half the original 25 entries. This measures lookup work, not elapsed
time. Each additional bucket costs four bytes before segment alignment.

Only the native image is loaded. A subprocess resolves all 25 names through
the host loader, checks their results and triggers the failing case. The
runner requires exit status 1 and an exact stderr match.

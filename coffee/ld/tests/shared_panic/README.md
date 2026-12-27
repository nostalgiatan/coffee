# Linux shared library diagnostics and lookup

From the repository root, run
`bash coffee/ld/tests/shared_panic/run.sh work/coffee2 work/prices`
with a rebuilt compiler and a fresh directory.

The pricing library exports checked division and 24 fixed pack sizes.
On panic, Coffee reports the error through the host's `write` and terminates
the host process. The linker resolves this import by name just as it does
`exit`, so the library may also call libc `write` explicitly.

The test walks the SysV hash chains in all three Linux images and checks
that all 25 definitions occur exactly once, neither import occurs in a
chain, and both imports have relocations. The longest chain must be less
than half the original 25 entries. The chain length measures lookup work.
The test does not time the lookup. Each additional bucket costs four bytes before segment alignment.

Only the native image is loaded. A subprocess resolves all 25 names through
the host loader, checks their results and triggers the failing case. The
runner requires exit status 1 and an exact stderr match.

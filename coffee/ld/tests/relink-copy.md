# Testing ELF replay without a second copy of instruction bytes

To measure the driver's replay path, use the mutable receipt it owns and
call `begin_replay` and `replay_row` directly. The convenience function
`replay_layout_span` makes a private copy so its caller can reuse the plan.
That copy would add work the driver never does.

## What to check

The ELF reader still uses original object offsets. Only the header and
the bytes starting at the recorded text limit are copied into the parser
buffer. The section table must end at EOF and start at or after the limit.
The ordinary ELF reader checks the object, then `relink_sections` requires
empty prefix sections and keeps all non-code tables outside the omitted
range. Live instructions, saved dead instructions and the full input
digest use the actual object. The parser buffer retains its original
capacity. No reduction in allocated capacity is assumed.

Run the following from the source root with the compiler on PATH and
a private disk directory named work.

```bash
set -eu
for t in test_relink test_relink_fields test_relink_span test_replay_matches; do
    coffee2 coffee/ld/tests/$t.cf -I coffee/driver/src -I coffee/ir/src \
        -I coffee/ld/src -I coffee/lexer/src -I coffee/ld/kit \
        -j 1 --static --verify -o work/$t
    work/$t
done
```

For a differential check use the two-function object in
[test_relink.cf](test_relink.cf). Run the same cases with each linker.

1. Flip one bit at a time in the first 120 executable bytes. Compare
   header acceptance and both cursor bounds for every accepted image.
   Include ignored fields so the check also catches excess rejection.
2. Flip the low bit of each byte in a fresh edited object. Compare
   replay success and exact reconstructed-object equality separately.
   The driver requires both replay and the previous digest.
3. Point each non-code section at byte 64, one at a time. Also try a
   section table starting there, a nonempty prefix section and a text
   section retyped as RELA. Each must fail before digest comparison.

## Timing

Use a fixed compiler source snapshot and separate caches. Change the
Linux usage exit code from 2 to 3 and back. Require single-object replay,
compare outputs on each edit and restore, and run the binaries. Alternate
tool order. Time the CLI and the in-memory loop separately.

For the loop, keep the sealed receipt's payload, original executable
and edited object in memory. Start a fresh cursor on every pass, replay
only the entry row as changed and validate all remaining rows through
EOF. After pass one the object must equal the original. After an even
number of passes the object must equal the edit and the image must equal
the original executable. Run a separate unchanged-row control.

On the e62a873 Linux x86-64 fixture, the text limit was 38,736 in a
108,360-byte object. The parser skipped 38,672 wide elements. Across five
samples of 1,000 passes, median changed-row replay including the other
148 rows went from 1.224 to 1.028 ms per pass. Unchanged passes took
0.096 and 0.095 ms. Twenty paired CLI edits and restores had a median
link phase of 25 ms for both tools. The isolated result does not establish
an end-to-end speedup.

# Dense token spans

The span reader estimates one packed word per three input bytes plus the
magic and two checksum words. A full first read can mean an exact fit or a
dense record. Continue from the same descriptor up to the previous capacity
bound and still check EOF and both checksum lanes. On a miss the lexer
determines the actual row count before the writer reserves more space.
Positions are validated relative to their span and rebased when stored.
Only a successful batch advances the token count. CTOKENS1 is unchanged.

Run from the root with a native compiler and a private disk directory.

```bash
mkdir -p work
export TMPDIR="$PWD/work" TMP="$PWD/work" TEMP="$PWD/work"
inc=()
for d in driver ir ld own types sema parser lexer; do inc+=(-I coffee/$d/src); done
coffee2 coffee/driver/tests/test_module_dense_span.cf "${inc[@]}" --verify -j 1 -o work/dense
(cd work && ./dense)
```

The fixture checks a dense nested suite with CRLF, interpolation and a
following declaration. It compares all five token columns to a full lex
on a miss, a hit, a damaged trailer, truncation at the first read boundary
and subsequent repairs. Also run test_module_tokens, test_module_packed,
test_module_search and test_module_tail for unsafe cuts, invalid rows,
negative probes and source suffixes.

On Linux x86-64, seven alternating pairs of e62a873 compiler builds on
CPU 11 changed the final usage return from 2 to 3 and back. Both tools
compiled identical unmodified baseline sources except for that edit,
using separate warm caches with --incremental, --static, --verify,
--time and -j 1. A temporary clock around lex_spans recorded microseconds.
Median edit and restore times inside lex_spans went from 14.324 to 13.643 ms
and 14.456 to 13.412 ms. Scratch capacity fell from 175668 to 58559
eight-byte words. Whole-process medians moved in opposite directions
(176.014 to 175.055 ms and 175.386 to 176.575 ms). This sample does
not establish an end-to-end speedup or a reduction in peak process RSS.

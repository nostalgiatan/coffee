# Single-file edit and suite reuse

In one pass, the disk reader copies the unchanged suffix of the original
packed input, including native imports left in the wide prefix. Conditional
selection and editor inputs continue to use the text they receive.

For an unchanged unit, the parser can use a sealed suite row to locate
the closing Dedent. It checks the bounds and both ends, then hashes the
current token kinds, relative positions, widths and bytes. If the hash
matches, the parser can skip a second scan. Otherwise it finds the end and
parses the body. The ownership check is independent.

[The regression](test_incremental_suites.cf) reseals an out-of-range
length and a stale body digest separately. Each affected body must be
parsed while its neighbour remains reusable. The next edit must reuse
both. Run in a private directory with the candidate coffee2 on PATH.

## Linux x86-64 measurements

Build both tools from the same seed with `-j 1 --verify`. Use the same
untouched copy of the 27467e3 compiler sources as input, separate caches
and outputs, CPU 7 and `--static -j 1 --time --incremental DIR`. Check
manifest hits, then alternate tool order over ten pairs. Change the
last return in usage() from 2 to 3 and back, preserving mtime. Medians
are in milliseconds. Sum the two phases before taking the median.

| Measurement | Baseline | Candidate |
|---|---:|---:|
| Edit wall | 158.89 | 157.99 |
| Restore wall | 159.27 | 158.13 |
| Flatten, all | 42 | 42.5 |
| Rename, all | 15 | 15 |
| Flatten + rename, all | 58 | 57 |
| Wall, all | 158.99 | 158.09 |

All 40 builds compiled one unit, reused 145, skipped 1,537 bodies
and replayed the static link. Outputs matched byte for byte and ran
with the expected exit codes. Restored suite payloads matched after
excluding the context and seal. Wall ranges overlap. There was no
measurable standalone flatten speedup.

# Whole-program AST capacity

The driver reports the combined time for `parse_flattened` and
`specialize_calls` under `rename`. When building the compiler itself, the
module resolver gives the parser a complete token stream. We measured one
main parse and 102 compound assignments. The parser reads each compound
assignment target twice to build independent nodes and, where needed,
independent interpolation streams.

## Allocation policy

`Ast.parse_program` estimates two rows per three main tokens. The compiler
input used about three per five. Keep the existing growth path if the
estimate fits within one ordinary growth step. Limit an initial reservation
to 327,680 rows (2.5 MiB per column on this target). `new_ast` continues
to start with 64 rows so clients that only need source bytes or that parse
selected items can make their own decision.

`Ast.reserve_nodes(skipped)` also serves the incremental driver. It
subtracts the prior sum of eligible descendants before applying the cap.
An obsolete estimate can only affect allocation. The driver verifies each
suite independently and records the actual gaps in the current tree.

`Ast.grow_nodes(cap)` resizes all nine columns together. Call it only for
a larger capacity. The live row count, token indices, diagnostics and
cursor are independent of capacity. `Ast.add` still initializes every row,
including reused rows on replay, and grows on demand. Interpolation streams,
duplicated assignment targets, generated declarations and later semantic
rewrites can all exceed the estimate. The estimate places no limit on
the number of nodes.

## Isolated measurements

On Linux x86-64 at baseline `6754181`, both drivers read identical
compiler sources. The flattened program had 1,614,680 bytes, 444,450 main
tokens, 445,214 tokens including interpolation streams and 264,621 nodes.
The nine columns grew 12 times before the change and once afterwards.
The final capacities were 270,334 and 296,300 rows respectively. The
resizes copied 270,246 old rows per column before and 64 afterwards.

Nine alternating runs per driver used `-j 1 --emit-flat --time` and
compared the emitted bytes. Median `flatten` was 97 ms in both runs.
Median `rename` fell from 101 to 69 ms and process peak RSS from
56,216 to 55,124 KiB. Separate timings of the ordinary path with flat
edits disabled put `parse_program` at 72.24 and 41.44 ms. A small
nested-class example took about 20 µs for the whole phase in both
versions. These timings describe the isolated copy under concurrent
load. The driver measurement ends after flat output.

The reservation trades address space for fewer copies. For example, a
520,003-token input of unmatched opening parentheses reached `TooDeep`
after just three nodes but reserved the maximum 22.5 MiB across the
nine columns. The Linux runtime maps large fresh buffers on demand.
An allocator that eagerly touches every page can show higher resident
memory. The cap applies only to the initial estimate.

[Growth and replay tests](tests/test_short_ast.cf) compare full and
deferred parses across different growth points, including a dense
interpolation stream, nested generics, a nested declaration and an error
after a deferred body.

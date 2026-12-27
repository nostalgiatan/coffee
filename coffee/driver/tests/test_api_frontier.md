# Cross-file API edits

Run [test_api_frontier.cf](test_api_frontier.cf) in a private working
directory with the candidate coffee2 first on PATH. The test uses a static
Linux build with one compiler worker and leaves a numbered directory for
inspection.

For each edit the test runs two builds with the same paths and arguments.
The second starts in an empty output directory. Only the first build's cache
persists into the next edit. Successful runs must match the expected exit value and
produce byte-identical executables. Rejections must match the expected
finding and the complete clean diagnostic. No stale executable is run.

* Cold and warm return 41. Warm must reuse all three objects.
* A large function changes only the returned argument. A relay swaps the
  arguments, exposing an escaping local two files away (E400).
* Repair and then change a small helper from +2 to +3. The intermediate
  wrapper and caller are untouched. Expect 42 and 43.
* Grow the helper beyond the 60-token eligibility limit. Expect 45.
  Change only its parameter from int to bool (E100), restore it (45),
  then shrink the helper back to +4 (44).

The test checks observable correctness across the eligibility boundary.
It does not require a particular inlining decision or rebuild count on edits.

# Cross-file API edits

Run [test_api_frontier.cf](test_api_frontier.cf) in a private working
directory with the tested coffee2 first on PATH. The test keeps a numbered
directory for inspection. It requires a Linux static build and uses one
compiler worker.

Each edit builds twice with identical paths and arguments. The second
build starts with an empty output directory. Only the first cache survives
into the next edit. Successful runs must match the expected exit value and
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

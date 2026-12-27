# C string input to a Linux shared library

From the repository root, run
`bash coffee/ld/tests/shared_cstr/run.sh work/coffee2 work/cstr`
with a rebuilt compiler and a fresh output directory.

The caller must keep its NUL-terminated buffer alive until the call returns.
The provider uses the host's `strlen` to find the prefix, copies it into an
owned Coffee string, trims it with `std.strings` and returns only the byte count. The client
checks empty, whitespace-only and embedded-NUL input. No allocation crosses
the ABI. Passing a null or unterminated pointer is outside this contract.

The negative case uses the same conversion in `std.posix.environment`.
The shared linker must still reject `getenv` by name.

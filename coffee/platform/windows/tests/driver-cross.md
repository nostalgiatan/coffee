# Cross-build checks for the compiler host

On Linux, put a current coffee2, the x86-64 MinGW-w64 compiler and binutils
on PATH. Run the check from the repository root using a scratch filesystem
that supports symbolic links. Leave the checkout unchanged during the build.

```sh
out="$PWD/target/driver-cross"
coffee/driver/tools/build-win64.sh "$out/win64"
coffee/platform/windows/tests/driver-cross.sh "$out/win64"
```

The check reads the unstripped COFF and PE from the driver build. It
requires a local definition of `clock_gettime`, references to the Windows
performance counter functions and no pthread symbols in the executable.
The SDK still uses MinGW-w64 for the C host and the final link. Other SDK
tools have their own link options.

The Linux test selects the Windows standard library clock through a private
include directory. Coffee stand-ins supply counter readings and API
failures. The test checks the two output words, a guard word, the driver's
millisecond conversion, invalid arguments and failure without partial
writes. It also checks the IR adapter selection and rejects a missing
adapter. The separate [Wine check](check.sh) runs the Windows compiler
with `--time` and compares its COFF with the Linux cross build.

## Check the shared source layout

```sh
coffee/platform/windows/arm64/build.sh "$out/arm64"
coffee/platform/macos/build.sh "$out/mac"
coffee/platform/macos/tea/build.sh "$out/tea"
```

For a staging-only change, compare all three ARM64 objects and all six
Mach-O objects byte for byte with a build from the same compiler and
original source layout. Check that the exported macOS editor adapter is
a regular file. The temporary source links must stay out of the output.
Native linking and smoke tests remain separate steps on the destination
systems.

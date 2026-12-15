# Joint optimizer regression

The [joint check](../../driver/tools/check-optimizer.sh) includes a
[synchronous transfer across nested calls](test_call_cleanup_pipeline.cf)
and an [async client](portable/client/frame_client.cf) that owns a portable
record. The first checks drop order through inlining and failures. The
second checks cancellation, failed scheduling and invalidation after a
library update. Run the script with the compiler and a fresh output directory.

Compile [test_joint_pipeline.cf](test_joint_pipeline.cf) as a standalone executable.
It needs no imports. Run this Bash loop from the source root with coffee2 and
both QEMU user emulators on PATH and TMPDIR set to a writable build directory.

```bash
set -eu
for arch in x86_64 aarch64 riscv64; do
    runner=()
    if [[ $arch != x86_64 ]]; then runner=("qemu-$arch"); fi
    for opt in O0 O1; do
        exe="${TMPDIR:?}/joint-$arch-$opt"
        coffee2 coffee/ir/tests/test_joint_pipeline.cf -j 1 --verify "-$opt" "--target=$arch-linux" -o "$exe"
        "${runner[@]}" "$exe"
    done
done
```

Success exits 0. Codes 1–7 identify the first failing call in main. Each call
checks the score and all five bytes against literals. To derive those literals
with wide integers, start at 3. At each visited index i, increment byte
(i + offset) modulo 5 by 3i + 1, reducing the result modulo 256. Read byte i
**after** the write. For a byte b at least 128 the next score is 3s + b − 256.
Otherwise it is 3s + b + 256.

Offset zero tests an immediate alias. Offset one feeds the next iteration and
wraps the final store to byte zero. For one iteration the two scores are
9 − 128 and 9 + 127 + 256. The negative path uses continue, the other falls
through. The accumulator is updated by address on both paths. Limits 0, 1,
4, 5 and 6 exercise empty, singleton, partial, full and guarded traversal.
The last two offset-one cases must agree. No out-of-bounds access is intended.

When changing inlining, memory forwarding, narrow conversions or loop cleanup,
run both optimization levels against these same literals. Inspect check with
--emit-ir if a result changes. A reused byte must reflect the indexed store,
and the signed and unsigned extensions must retain their separate meanings.

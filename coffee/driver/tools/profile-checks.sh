#!/usr/bin/env bash
# CI records wall time, never gates on runner speed.
set -euo pipefail
cc=$(realpath "${1:?pass a Linux coffee2 executable}")
mkdir -p -- "${2:?pass an output directory}"
out=$(realpath "$2")
export TMPDIR="$out" TMP="$out" TEMP="$out" LC_ALL=C
cd "$(dirname "$0")/../../.."
host=$(uname -m)
builder=coffee/driver/tools/build-profile.sh
report="$out/measurements.md"
printf '| Profile | Bytes | Build (ms) |\n|---|---:|---:|\n' > "$report"
measure() {
    local label=$1 file=$2 start end
    shift 2
    start=${EPOCHREALTIME/./}
    "$builder" "$cc" "$out/$label" "$@"
    end=${EPOCHREALTIME/./}
    printf '| %s | %d | %d |\n' "$label" "$(wc -c < "$out/$label/$file")" "$(((end-start)/1000))" >> "$report"
}
measure full coffee2 full
cmp "$cc" "$out/full/coffee2"
cat > "$out/app.cf" <<'CF'
def main() -> int:
    when target.arch == "aarch64":
        return 43
    elif target.arch == "riscv64":
        return 44
    else:
        return 42
CF
for cpu in x86_64 aarch64 riscv64; do
    name=target-$cpu
    if [[ $cpu == "$host" ]]; then
        name=native
        measure native coffee2 native
        "$builder" "$out/native/coffee2" "$out/again" native
        cmp "$out/native/coffee2" "$out/again/coffee2"
    else
        measure "$name" coffee2 target "$cpu-linux"
    fi
    slim="$out/$name/coffee2"
    test "$(wc -c < "$slim")" -lt "$(wc -c < "$cc")"
    "$cc" "$out/app.cf" --target="$cpu-linux" --static -j 1 -o "$out/ref"
    "$slim" "$out/app.cf" --static -j 1 -o "$out/app"
    cmp "$out/ref" "$out/app"
    if "$slim" "$out/app.cf" --target=wasm32-none -o "$out/bad"; then
        echo "$name accepted a disabled target" >&2
        exit 1
    fi
    if [[ $name == native ]]; then
        rc=0
        "$out/app" || rc=$?
        case "$host:$rc" in x86_64:42|aarch64:43|riscv64:44) ;; *) exit 1 ;; esac
    fi
done
measure embedded cfjit.o embedded
coffee/jit/portable/test-linux.sh "$cc" "$out" "$out/embedded/cfjit.o"
cat "$report"
if [[ -n ${GITHUB_STEP_SUMMARY-} ]]; then cat "$report" >> "$GITHUB_STEP_SUMMARY"; fi

#!/usr/bin/env bash
# Run from a clean source tree on Linux x86-64 or AArch64.
set -euo pipefail
cd "$(dirname "$0")/../../.."
case $(uname -m) in
    x86_64) arch=x86_64 ;;
    aarch64|arm64) arch=aarch64 ;;
    *) echo "Expected Linux x86-64 or AArch64" >&2; exit 2 ;;
esac
mkdir -p target
work=$(mktemp -d "$PWD/target/measure.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work" LC_ALL=C
echo "Logs and binaries in $work"
# Copy sources only. Edits and the compiler cache stay in the new directory.
tar --exclude=target -cf - coffee | tar -xf - -C "$work"
cd "$work"
gzip -dc "coffee/driver/seed/coffee2-$arch.gz" > seed
chmod +x seed
main=coffee/driver/src/main.cf
args=("$main" --static -j 1 --time)
for stage in driver ir ld own types sema parser lexer; do
    args+=(-I "coffee/$stage/src")
done
cp "$main" original
sed '/^def usage()/,/^def main()/s/^    return 2$/    return 3/' original > edited
if cmp -s original edited; then echo "Could not find the usage exit code" >&2; exit 1; fi
measure() {
    local name=$1
    shift
    /usr/bin/time -f "$name %e %M" -a -o measurements.txt "$@" >"$name.log" 2>&1 ||
        { cat "$name.log" >&2; return 1; }
    tail -1 measurements.txt
}
echo 'stage seconds peak_RSS_KiB' | tee measurements.txt
measure gen1 ./seed "${args[@]}" -o gen1
measure gen2 ./gen1 "${args[@]}" -o gen2
cmp gen1 gen2
cmp seed gen2
sha256sum seed gen1 gen2
args+=(--incremental cache -o app)
for mode in cold hit edit restore; do
    expected=2
    case $mode in
        edit) cp edited "$main"; expected=3 ;;
        restore) cp original "$main" ;;
    esac
    measure "$mode" ./gen2 "${args[@]}"
    status=0
    ./app >"$mode.usage" 2>&1 || status=$?
    if [[ $status != "$expected" ]]; then
        echo "$mode returned $status, expected $expected" >&2
        exit 1
    fi
    grep -E '^(incremental:|  cache hit)' "$mode.log"
    if [[ $mode == cold ]]; then cp app baseline; fi
    if [[ $mode == hit || $mode == restore ]]; then cmp baseline app; fi
done
grep -q '^incremental: 0 compiled, .*manifest hit' hit.log
grep -q '^incremental: 1 compiled, ' edit.log
grep -q '^incremental: 1 compiled, ' restore.log
echo "Bootstrap, cache hit, single edit and restore verified"

#!/usr/bin/env bash
# Linux + GNU time. Usage: measure-memory.sh COMPILER SCRATCH
# Three fresh processes compile identical driver sources without incremental
# state. "first" does not imply a cold OS page cache. No cache flushing.
set -euo pipefail
unset CDPATH
export LC_ALL=C

fail() {
    echo "measure-memory: $*" >&2
    exit 1
}

if (( $# != 2 )) || [[ -z $1 || -z $2 ]]; then
    echo "Usage: $0 COMPILER SCRATCH" >&2
    exit 2
fi
[[ $(uname -s) == Linux && -x /usr/bin/time ]] || fail "expected Linux and GNU /usr/bin/time"
compiler=$1
if [[ ! -f $compiler ]]; then
    compiler=$(type -P -- "$1") || fail "compiler not found: $1"
fi
compiler=$(realpath -- "$compiler")
[[ -f $compiler && -x $compiler ]] || fail "not executable: $compiler"
mkdir -p -- "$2"
scratch=$(realpath -- "$2")
work=$(mktemp -d -- "$scratch/measure-memory.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
echo "Results in $work"

cd "$(dirname "$0")/../../.."
build=("$compiler" coffee/driver/src/main.cf)
for pkg in driver ir ld own types sema parser lexer; do
    cp -L --parents "coffee/$pkg/src/"*.cf "$work/"
    build+=(-I "coffee/$pkg/src")
done
cd "$work"
build+=(-j 1 --verify)
sha256sum -- "$compiler" coffee/*/src/*.cf > inputs.sha256
uname -srm > environment.txt
printf 'run\tpeak_rss_kib\twall_seconds\n' > samples.tsv
for run in first repeat1 repeat2; do
    printf '%q ' "${build[@]}" -o "$run.app" >> commands.txt
    echo >> commands.txt
    /usr/bin/time -f '%M %e' -o "$run.time" "${build[@]}" -o "$run.app" > "$run.log" 2>&1 ||
        fail "$run compile failed (see $work/$run.log)"
    [[ -s $run.app ]] || fail "$run missing compiler output"
    read -r peak elapsed < "$run.time"
    [[ $peak =~ ^[1-9][0-9]*$ && $elapsed =~ ^[0-9]+([.][0-9]+)?$ ]] ||
        fail "$run invalid GNU time sample"
    printf '%s\t%s\t%s\n' "$run" "$peak" "$elapsed" >> samples.tsv
done
cat samples.tsv

# An optional fourth build keeps perf overhead out of all RSS measurements.
# Exit status alone is insufficient: perf can report <not counted> on success.
events=cycles,instructions,cache-references,cache-misses
if ! command -v perf >/dev/null; then
    status="unavailable (perf not installed)"
elif ! perf stat -e "$events" -- true > perf-probe.log 2>&1; then
    status="unavailable (see perf-probe.log)"
elif ! perf stat -x, -e "$events" -o perf.csv -- "${build[@]}" -o perf.app > perf.log 2>&1; then
    status="unavailable (perf or extra compile failed, see perf.log and perf.csv)"
elif [[ ! -s perf.app ]] || ! grep -Eq '^[0-9]+,' perf.csv; then
    status="unavailable (missing output or counters, see perf.log and perf.csv)"
elif grep -q '<not ' perf.csv; then
    status="partial (unavailable counters marked in perf.csv)"
else
    status="available (see perf.csv)"
fi
echo "perf: $status" | tee perf-status.txt

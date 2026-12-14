#!/usr/bin/env bash
# Linux native JIT baseline. See bench-native.md for the measurement boundaries.
set -euo pipefail
export LC_ALL=C
root=$(cd "$(dirname "$0")/../../.." && pwd)
bin=${1:-${B:-"$root/target/coffee-seed"}}
if (( $# > 1 || BASH_VERSINFO[0] < 5 )) || [[ ! -x /usr/bin/time ]]; then
    echo "Usage: $0 [tool-dir] (requires Bash 5 and GNU time at /usr/bin/time)" >&2
    exit 2
fi
case $(uname -sm) in
    "Linux x86_64")  target=() ;;
    "Linux aarch64") target=(--target=aarch64) ;;
    *) echo "Expected native Linux x86-64 or AArch64" >&2; exit 2 ;;
esac

base=${TMPDIR:-"$root/target"}
mkdir -p "$base"
work=$(mktemp -d "$base/jitbench.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export TMPDIR="$work" TMP="$work" TEMP="$work"
args=("$root/coffee/jit/tools/bench_native.cf" -I "$root/coffee/lexer/src" -j 1 -O1 --verify)
"$bin/coffee2" "${args[@]}" --emit-lib=runtime -o "$work/bench.cflib"
"$bin/coffee2" "${args[@]}" --static --no-cc -o "$work/aot"
printf s > "$work/short"
printf l > "$work/long"

fail() {
    echo "jitbench: round $round $kind: $1" >&2
    cat "$work/log" >&2
    exit 1
}

sample() {
    local kind=$1 input=$2 steps=$3 state=$4 wall=- rss=- start end log result
    shift 4
    # Keep GNU time's process launch outside the timed samples.
    if [[ $round == rss ]]; then
        /usr/bin/time -f %M -o "$work/rss" "$@" < "$work/$input" > "$work/log" 2>&1 || fail "command failed"
        rss=$(<"$work/rss")
        [[ $rss =~ ^[0-9]+$ ]] || fail "missing peak RSS"
    else
        start=$EPOCHREALTIME
        "$@" < "$work/$input" > "$work/log" 2>&1 || fail "command failed"
        end=$EPOCHREALTIME
        wall=$((${end/./} - ${start/./}))
        (( wall > 0 )) || fail "invalid elapsed time"
    fi

    log=$(<"$work/log")
    result="steps=$steps state=$state loop_ns=([1-9][0-9]*)"
    if [[ $kind != aot ]]; then
        # Only the final timing and the workload result appear on a cache hit.
        result="cfjit: after the drop of the IR [0-9]+ ms"$'\n'"$result"
        if [[ $kind == cold ]]; then
            [[ $log == *"cfjit: read .cflib "*"cfjit: generate "* ]] || fail "expected generation"
            result=".*"$'\n'"$result"
        elif [[ $log == *"cfjit: read .cflib "* || $log == *"cfjit: generate "* ]]; then
            fail "expected a cache hit"
        fi
    fi
    [[ $log =~ ^$result$ ]] || fail "expected valid timing, $steps steps and state $state"
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$round" "$kind" "$wall" "${BASH_REMATCH[1]}" "$rss" "$steps" "$state"
}

printf 'round\tcase\twall_us\tloop_ns\tpeak_kib\tsteps\tstate\n'
for round in 1 2 3 4 5 rss; do
    # A fresh path per round, identical .cflib bytes and JIT flags within each triplet.
    cp "$work/bench.cflib" "$work/$round.cflib"
    jit=("$bin/cfjit" "$work/$round.cflib" "${target[@]}" --cache --time)
    sample cold short 10000 1043618065 "${jit[@]}"
    sample hit short 10000 1043618065 "${jit[@]}"
    sample compute long 10000000 1768507984 "${jit[@]}"
    sample aot long 10000000 1768507984 "$work/aot"
done

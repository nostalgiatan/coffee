#!/usr/bin/env bash
# Linux, Bash 5+, procfs and GNU time. Run against a trusted native compiler.
# Pair 0 primes both caches and measures one-shot peak RSS outside the timer.
# Each timed pair uses the same files and alternates which mode goes first.
set -euo pipefail
unset CDPATH
export LC_ALL=C

fail() {
    echo "measure-session: $*" >&2
    exit 1
}

pairs=${3-30}
if (( $# < 2 || $# > 3 )) || [[ ! $pairs =~ ^[1-9][0-9]*$ || $((pairs)) != "$pairs" ]]; then
    echo "Usage: $0 compiler scratch-dir [pairs] (default 30)" >&2
    exit 2
fi
(( BASH_VERSINFO[0] >= 5 )) && [[ -r /proc/self/status && -x /usr/bin/time ]] ||
    fail "expected Bash 5+, Linux procfs and GNU time at /usr/bin/time"
compiler=$1
if [[ ! -f $compiler ]]; then
    compiler=$(type -P -- "$1") || fail "compiler not found: $1"
fi
compiler=$(realpath -- "$compiler")
[[ -x $compiler && -f $compiler ]] || fail "not executable: $compiler"
mkdir -p -- "$2"
scratch=$(realpath -- "$2")
work=$(mktemp -d "$scratch/measure-session.XXXXXXXX")
export TMPDIR="$work" TMP="$work" TEMP="$work"
echo "Results in $work"

cd "$(dirname "$0")/../../.."
entry=coffee/driver/src/main.cf
args=("$entry")
for pkg in driver ir ld own types sema parser lexer; do
    cp -L --parents "coffee/$pkg/src/"*.cf "$work/"
    args+=(-I "coffee/$pkg/src")
done
cd "$work"
mkdir one-shot session
flags=(--function-units -j 1 --verify)
once=("$compiler" "${args[@]}" --incremental one-shot/cache "${flags[@]}" -o one-shot/app)
server=("$compiler" --session "${args[@]}" --incremental session/cache "${flags[@]}" -o session/app)
sha256sum -- "$compiler" coffee/*/src/*.cf > inputs.sha256

# Leave the nested single-target and Windows returns untouched.
cp "$entry" original
line=$(awk '
    /^def / { usage = ($0 == "def usage() -> int:") }
    usage && /^    return 2$/ { line = NR; n++ }
    END { if (n != 1) exit 1; print line }
' original) || fail "expected one top-level return 2 in usage()"
sed "${line}s/2$/3/" original > edited

printf 'pair\tmode\tstage\twall_us\n' > samples.tsv
printf 'pair\tmode\tstage\tpeak_kib\trss_kib\n' > rss.tsv
exec {log}>one-shot/compiler.log

# Keep the compiler itself as the coprocess PID for /proc measurements.
pid=
cleanup() {
    if [[ -n $pid && $pid == "${SESSION_PID:-}" ]]; then
        kill "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

expect_byte() {
    local byte
    IFS= read -r -d '' -n 1 -t 120 -u "$rx" byte ||
        fail "$2: session timeout or EOF (see session/compiler.log)"
    [[ $byte == "$1" ]] || fail "$2: expected '$1', got ${byte@Q} (see session/compiler.log)"
}

session_memory() {
    local key value unit peak= rss=
    while read -r key value unit; do
        case "$key" in
            VmHWM:) peak=$value ;;
            VmRSS:) rss=$value ;;
        esac
    done < "/proc/$pid/status"
    [[ $peak =~ ^[0-9]+$ && $rss =~ ^[0-9]+$ ]] || fail "missing session RSS"
    printf '%s\tsession\t%s\t%s\t%s\n' "$pair" "$1" "$peak" "$rss" >> rss.tsv
}

sample() {
    local mode=$1 stage=$2 want=$3 start end peak status=0
    local label="pair $pair $mode $stage" app=$mode/app
    case "$stage" in
        edit) cp edited "$entry" ;;
        restore) cp original "$entry" ;;
    esac

    if [[ $mode == session ]]; then
        start=${EPOCHREALTIME/./}
        printf B >&"$tx"
        expect_byte 0 "$label"
    elif (( pair == 0 )); then
        /usr/bin/time -f %M -o one-shot/peak "${once[@]}" >&"$log" 2>&1 ||
            fail "$label failed (see one-shot/compiler.log)"
        peak=$(<one-shot/peak)
        [[ $peak =~ ^[0-9]+$ ]] || fail "$label missing peak RSS"
        printf '0\tone-shot\t%s\t%s\t-\n' "$stage" "$peak" >> rss.tsv
    else
        start=${EPOCHREALTIME/./}
        "${once[@]}" >&"$log" 2>&1 || fail "$label failed (see one-shot/compiler.log)"
    fi
    # Stop at a successful reply/exit with the executable in place. Leave
    # the previous app available to both modes for incremental relinking.
    [[ -s $app && -x $app ]] || fail "$label missing executable"
    end=${EPOCHREALTIME/./}

    if [[ $mode == session ]]; then
        session_memory "$stage"
    fi
    "./$app" >/dev/null 2>&1 || status=$?
    (( status == want )) || fail "$label returned $status, expected $want"
    if [[ $pair == 0 && $mode == one-shot && ( $stage == cold || $stage == edit ) ]]; then
        cp "$app" "ref.$want"
    fi
    cmp "ref.$want" "$app" || fail "$label output differs from one-shot reference"
    if (( pair > 0 )); then
        (( end > start )) || fail "$label invalid wall clock interval"
        printf '%s\t%s\t%s\t%d\n' "$pair" "$mode" "$stage" "$((end-start))" >> samples.tsv
    fi
}

sequence() {
    sample "$1" unchanged 2
    sample "$1" edit 3
    sample "$1" restore 2
}

pair=0
sample one-shot cold 2
sequence one-shot
coproc SESSION { exec "${server[@]}" 2>session/compiler.log; }
pid=$SESSION_PID
tx=${SESSION[1]}
exec {rx}<&"${SESSION[0]}"
expect_byte R startup
sample session cold 2
sequence session

for ((pair=1; pair<=pairs; pair++)); do
    if (( pair % 2 )); then
        sequence one-shot
        sequence session
    else
        sequence session
        sequence one-shot
    fi
done
printf Q >&"$tx"
exec {tx}>&-
# A clean EOF also rules out extra protocol bytes after the last success.
rc=0
IFS= read -r -d '' -n 1 -t 10 -u "$rx" extra || rc=$?
(( rc == 1 )) || fail "expected session EOF after Q"
wait "$pid" || fail "session failed on shutdown"
pid=
sha256sum --check --status inputs.sha256 || fail "compiler or restored sources changed"

# Sort latency only. Read RSS in request order so the last retained value
# is independent of latency rank. p50 is the median, p95 uses nearest rank.
echo "Peak KiB: one-shot warm-up per stage, session lifetime through stage. Last RSS: session only."
sort -k4,4n samples.tsv | awk -v pairs="$pairs" '
    NR == FNR { peak[$2,$3] = $4; last[$2,$3] = $5; next }
    $1 != "pair" { k = $2 SUBSEP $3; t[k,++n[k]] = $4 }
    END {
        print "mode\tstage\tn\tp50_ms\tp95_ms\tpeak_kib\tlast_rss_kib\tpeak_scope"
        split("one-shot session", modes)
        split("unchanged edit restore", stages)
        for (i = 1; i <= 2; i++) for (j = 1; j <= 3; j++) {
            k = modes[i] SUBSEP stages[j]
            if (n[k] != pairs || !(k in peak)) exit 1
            mid = (t[k,int((pairs+1)/2)] + t[k,int(pairs/2)+1]) / 2
            p95 = t[k,int((95*pairs+99)/100)]
            scope = (modes[i] == "session" ? "lifetime" : "warm-up")
            printf "%s\t%s\t%d\t%.3f\t%.3f\t%s\t%s\t%s\n", modes[i], stages[j], pairs,
                mid/1000, p95/1000, peak[k], last[k], scope
        }
    }
' rss.tsv - | tee summary.tsv

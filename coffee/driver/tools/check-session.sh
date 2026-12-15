#!/usr/bin/env bash
# Linux, Bash coproc and coreutils. Usage: check-session.sh COMPILER SCRATCH-DIR
set -euo pipefail
export LC_ALL=C
unset CDPATH
ulimit -c 0
if [[ $# != 2 || -z ${1:-} || -z ${2:-} ]]; then
    echo "usage: check-session.sh COMPILER SCRATCH-DIR" >&2
    exit 2
fi
cc=$1
if [[ $cc != */* && ! -f $cc ]]; then cc=$(command -v "$cc" || :); fi
[[ -f $cc && -x $cc ]] || { echo "not executable: $1" >&2; exit 2; }
[[ $cc == /* ]] || cc=$PWD/$cc
mkdir -p -- "$2"
cd -P -- "$2"
run=$(mktemp -d "$PWD/session.XXXXXXXX")
cd "$run"
export TMPDIR="$run" TMP="$run" TEMP="$run"
echo "work=$run"
args=(input.cf --incremental cache --function-units -j 1 --verify -o app)
diagnostic='input.cf:3: scope error E200'
worker=
step=setup

fail() {
    echo "FAIL $step: $*" >&2
    exit 1
}

cleanup() {
    if [[ -n $worker ]]; then
        kill -TERM "$worker" 2>/dev/null || :
        wait "$worker" 2>/dev/null || :
    fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM PIPE

check_app() {
    local rc=0
    [[ -s app && -x app ]] || fail "missing executable"
    timeout -k 1s 3s ./app </dev/null || rc=$?
    [[ $rc == "$1" ]] || fail "app exited $rc, expected $1"
}

# Generate each distinct reference once, in the very same cwd with no
# previous app or cache. Preserve mtimes across the equal-length edits.
reference() {
    local name=$1 rc=0
    step=one-shot-$name
    mkdir "$name"
    printf 'from leaf import value\ndef offset() -> int:\n    return %s\ndef main() -> int:\n    return value() + offset()\n' "$2" >input.cf
    printf 'def value() -> int:\n    return %s\n' "$3" >leaf.cf
    touch -r stamp input.cf leaf.cf
    timeout -k 1s 10s "$cc" "${args[@]}" </dev/null >"$name/build.log" 2>&1 || rc=$?
    if [[ $4 == error ]]; then
        [[ $rc == 1 && ! -e app ]] && grep -Fq "$diagnostic" "$name/build.log" ||
            fail "expected rejection, got $rc (see $name/build.log)"
    else
        [[ $rc == 0 ]] || fail "compiler exited $rc (see $name/build.log)"
        check_app "$4"
        mv app "$name/"
    fi
    mv input.cf leaf.cf "$name/"
    if [[ -d cache ]]; then mv cache "$name/"; fi
}

# LC_ALL=C makes -n 1 count bytes. An empty delimiter makes NUL an
# unexpected empty reply, and leaves a stray newline visible.
expect() {
    local byte rc=0
    IFS= read -r -d '' -n 1 -t 5 -u "$reader" byte || rc=$?
    if [[ $1 == EOF && $rc == 1 ]]; then return; fi
    if (( rc > 128 )); then fail "expected $1, timed out (see session.err)"; fi
    [[ $rc == 0 && $byte == "$1" ]] ||
        fail "expected $1, got $(printf '%q' "$byte") (read status $rc, see session.err)"
}

start() {
    step=$1
    # Also bound wait if the process closes stdout without exiting.
    coproc SESSION { exec timeout -k 1s 30s "$cc" --session "${args[@]}" 2>>session.err; }
    worker=$!
    writer=${SESSION[1]}
    # Bash closes the original descriptor when it notices a child exit.
    exec {reader}<&"${SESSION[0]}"
    expect R
}

send() {
    if read -r -t 0 -u "$reader"; then fail "unsolicited stdout before $1"; fi
    if [[ $1 == EOF ]]; then
        exec {writer}>&-
    else
        printf '%s' "$1" >&"$writer" || fail "cannot send $1"
    fi
}

stop() {
    step=stop-$1
    # Keep stdin open for Q so an implementation ignoring it cannot pass.
    send "$1"
    expect EOF
    local rc=0
    wait "$worker" || rc=$?
    worker=
    exec {reader}<&-
    [[ $rc == 0 ]] || fail "worker exited $rc"
}

build() {
    step=$1
    send B
    expect 0
    if grep -Fq "$diagnostic" session.err; then fail "stale error on successful build"; fi
    cmp "$2/app" app || fail "different from clean $2"
    check_app "$3"
    echo "ok $step"
}

: >stamp
reference cold 10 31 41
reference entry 11 31 42
reference dependency 11 32 43
reference broken missing 32 error
reference fixed 12 32 44

cp -p cold/*.cf .
start startup
build cold cold 41
build unchanged cold 41
cp -p entry/input.cf .
build same-size-entry entry 42
cp -p dependency/leaf.cf .
build same-size-import dependency 43

step=rejection
cp cache/build.manifest last.manifest
cp -p broken/input.cf .
: >session.err
send B
expect 1
grep -Fq "$diagnostic" session.err || fail "missing diagnostic on stderr"
cp session.err rejection.err
: >session.err
[[ -x app ]] && cmp dependency/app app || fail "rejection damaged last executable"
cmp last.manifest cache/build.manifest || fail "rejection changed last manifest"
cp -p fixed/input.cf .
build repair fixed 44

# A valid app must not hide a damaged function object. Change one byte
# without truncating, then require the object itself to be restored.
step=object-damage
objects=(cache/fn_*.o)
[[ ${#objects[@]} == 1 && -s ${objects[0]} ]] || fail "expected one split function"
cp "${objects[0]}" saved.o
printf '!' | dd of="${objects[0]}" conv=notrunc status=none
if cmp -s saved.o "${objects[0]}"; then fail "object unchanged"; fi
build object-damage fixed 44
cmp saved.o "${objects[0]}" || fail "object not repaired"
cp cache/build.manifest saved.manifest
printf broken >cache/build.manifest
build manifest-damage fixed 44
cmp saved.manifest cache/build.manifest || fail "manifest not republished"
stop Q

start restart
build restart fixed 44
cp cold/app app
build stale-output fixed 44
cp -p cold/*.cf .
build restore cold 41
stop EOF
echo 'PASS session protocol, clean equivalence, edits, recovery and restart'

# Make the provider large enough to project its function body. Both
# qualified names refer to the same file, but only one is a local alias.
mkdir projected
cd projected
args=(entry.cf --incremental cache --function-units -j 1 --verify --time -o app)
provider() {
    {
        printf 'def value() -> int:\n    let x = %s\n' "$1"
        for ((i=0; i<18; i++)); do echo '    x += 1'; done
        echo '    return x'
    } >provider.cf
}
entry() {
    printf 'import provider as lib\ndef main() -> int:\n    %s\n' "$1" >entry.cf
}
projected() {
    local rc=0
    step=$1
    : >session.err
    send B
    expect 0
    if [[ $3 = hit ]]; then
        grep -q '^session: reused 1 bound imports,' session.err || fail "no bound prefix reuse"
    elif grep -q '^session: reused ' session.err; then
        fail "unexpected bound prefix reuse"
    fi
    check_app "$2"
    mv cache previous
    mv app previous/app
    "$cc" "${args[@]}" >once.log 2>&1 || fail "clean build failed"
    cmp app previous/app || fail "session and clean outputs differ"
    mv cache "clean-$1"
    mv previous/app app
    mv previous cache
    echo "ok $step"
}
provider 20
entry 'return lib.value() + 1'
start projection
projected seed 39 miss
entry 'return lib.value() + 2'
projected capture 40 miss
entry $'let extra = 3\n    return extra + lib.value()'
projected multiline 41 hit
entry $'let msg = f"{lib.value()}"\n    return lib.value() + 4'
projected interpolation 42 hit
entry 'return lib.value() + 5'
provider 21
projected changed-dependency 44 miss
entry 'return lib.value() + 6'
projected recapture 45 miss
entry 'return lib.value() + 7'
projected reacquired 46 hit
echo 'def extra() -> int: return 1' >>entry.cf
projected new-declaration 46 miss
printf 'broken' >cache/imports.view
entry 'return lib.value() + 8'
projected damaged-view 47 miss
step=unknown-frame
send '?'
expect 1
check_app 47
stop Q
echo 'PASS session binding, projected imports and invalidation'

# Opt in to a longer run with SESSION_EDITS=1000. Sample the compiler
# itself after each reply (no timeout wrapper process between us).
edits=${SESSION_EDITS:-0}
[[ $edits =~ ^(0|[1-9][0-9]{0,5})$ ]] || fail "invalid SESSION_EDITS"
if (( edits )); then
    step=stress
    coproc SESSION { exec "$cc" --session "${args[@]}" 2>stress.err; }
    worker=$!
    writer=${SESSION[1]}
    exec {reader}<&"${SESSION[0]}"
    expect R
    printf 'edit\trss_kib\tpeak_kib\tdescriptors\n' >memory.tsv
    for ((n=1; n<=edits; n++)); do
        entry "return lib.value() + $n"
        send B
        expect 0
        check_app "$(( (39 + n) % 256 ))"
        if (( n == 1 || n == 10 || n % 100 == 0 || n == edits )); then
            fds=(/proc/"$worker"/fd/*)
            awk -v n="$n" -v count="${#fds[@]}" '
                /^VmRSS:/ { rss=$2 }
                /^VmHWM:/ { peak=$2 }
                END { if (!rss || !peak) exit 1
                      printf "%d\t%d\t%d\t%d\n", n, rss, peak, count }
            ' "/proc/$worker/status" >>memory.tsv
        fi
    done
    stop Q
    cat memory.tsv
    hits=$(grep -c '^session: reused 1 bound imports,' stress.err || :)
    if (( edits > 2 && hits < edits - 2 )); then fail "only $hits local edits"; fi
    echo "PASS $edits consecutive edits, $hits local"
fi
